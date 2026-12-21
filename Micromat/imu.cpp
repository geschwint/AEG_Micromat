#include "imu.h"
#include "config.h"
#include "debug_log.h"
#include "i2c_bus.h"
#include <Wire.h>
#include <math.h>

// QMI8658 registers (from the SensorLib driver, lewisxhe/SensorLib, MIT)
static constexpr uint8_t R_WHOAMI = 0x00, WHOAMI_VAL = 0x05;
static constexpr uint8_t R_CTRL1 = 0x02;   // bit 6: address auto-increment; bit 5 clear: little endian
static constexpr uint8_t R_CTRL2 = 0x03;   // accel: bits 6:4 range (1 = 4 g), bits 3:0 ODR (3 = 1000 Hz)
static constexpr uint8_t R_CTRL5 = 0x06;   // low-pass filters (0 = off)
static constexpr uint8_t R_CTRL7 = 0x08;   // bit 0: accel on
static constexpr uint8_t R_CTRL8 = 0x09;   // bit 7: STATUS_INT bit 7 is the CTRL9 handshake
static constexpr uint8_t R_CTRL9 = 0x0A;   // host commands
static constexpr uint8_t R_FIFO_WTM = 0x13, R_FIFO_CTRL = 0x14, R_FIFO_CNT = 0x15, R_FIFO_DATA = 0x17;
static constexpr uint8_t R_STATUS_INT = 0x2D;
static constexpr uint8_t R_RESET = 0x60, RESET_VAL = 0xB0;
static constexpr uint8_t CMD_ACK = 0x00, CMD_RST_FIFO = 0x04, CMD_REQ_FIFO = 0x05;
static constexpr uint8_t FIFO_MODE = 0x0C | 0x02;  // 128 samples, stream mode
static constexpr float MG_PER_LSB = 4000.0f / 32768.0f;  // +-4 g

static constexpr uint8_t CHUNK = 20;      // samples per I2C read (120 bytes, within Wire's 128-byte buffer)
static constexpr uint8_t RING = 64;       // raw sample history for the comb (power of two)
static constexpr uint8_t RATE_SLOTS = 13; // rate checkpoints, one per 5 s: measured over up to 60 s

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool watching = false, consoleWatch = false;
static ImuStats st = {};
static double absSum = 0;
static uint32_t absCount = 0;

// Every access holds the bus lock for the whole transaction (i2c_bus.h): the reads
// from Wire's buffer included, or loop()'s touch/RTC reads on the other core replace it.
static bool writeReg(uint8_t reg, uint8_t val) {
  I2cLock lock;
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

static bool readRegs(uint8_t reg, uint8_t *buf, size_t n) {
  I2cLock lock;
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)IMU_ADDR, n) != n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

// CTRL9 command with the STATUS_INT bit 7 handshake: done, then ACK, then cleared.
static bool command(uint8_t cmd) {
  uint8_t s = 0;
  if (!writeReg(R_CTRL9, cmd)) return false;
  int i = 0;
  for (; i < 50; i++) {
    if (readRegs(R_STATUS_INT, &s, 1) && (s & 0x80)) break;
    delayMicroseconds(100);
  }
  if (i == 50) return false;
  writeReg(R_CTRL9, CMD_ACK);
  for (i = 0; i < 50; i++) {
    if (readRegs(R_STATUS_INT, &s, 1) && !(s & 0x80)) return true;
    delayMicroseconds(100);
  }
  return false;
}

static bool chipSetup() {
  uint8_t id = 0;
  if (!readRegs(R_WHOAMI, &id, 1) || id != WHOAMI_VAL) {
    Log.printf("imu: no QMI8658 at 0x%02X (who-am-i 0x%02X)\n", IMU_ADDR, id);
    return false;
  }
  writeReg(R_RESET, RESET_VAL);
  vTaskDelay(pdMS_TO_TICKS(20));  // the chip NACKs while it resets
  bool ok = writeReg(R_CTRL1, 0x40) && writeReg(R_CTRL8, 0x80) && writeReg(R_CTRL7, 0x00) && command(CMD_RST_FIFO) &&
            writeReg(R_CTRL2, (1 << 4) | 3) && writeReg(R_CTRL5, 0x00) && writeReg(R_FIFO_WTM, 64) &&
            writeReg(R_FIFO_CTRL, FIFO_MODE) && writeReg(R_CTRL7, 0x01);
  Log.printf("imu: QMI8658 %s (accelerometer +-4 g, 1 kHz, FIFO)\n", ok ? "ready" : "set-up FAILED");
  return ok;
}

// --- Mains-locked comb filter (task only) -----------------------------------------------
// y[n] = x[n] - x[n - D], D = k periods of the mains (IMU_HUM_HZ, 50 Hz): cancels gravity,
// the 50 Hz of the fan/turntable motors and the transformer's 100 Hz with all harmonics.
// The chip's rate isn't a multiple of 50 Hz (817 Hz measured), so D isn't a whole number
// of samples: k (1..3) is picked so D is closest to one, and the rest is interpolated
// (cubic Lagrange over 4 samples). The old filter used a whole 10 ms (8 samples at 817 Hz
// = 9.8 ms) and left ~13 % of the 100 Hz hum: ~100 mg background with the magnetron on.
// D is kept below the knock dead time, so the delayed copy of a knock falls into it.
static int16_t ring[RING][3];
static uint8_t ringPos = 0, ringFill = 0;  // ringPos = next write; ring[ringPos-1] = x[n-1]
static int combInt = 0;                    // whole part of D (0 = rate not known yet)
static float combH[4];                     // weights for x[n-(combInt-1)] .. x[n-(combInt+2)]
static float combD = 0;
static uint8_t combK = 0;

static void setComb(float rate) {
  float period = rate / IMU_HUM_HZ;
  float maxD = fminf(RING - 3, IMU_KNOCK_DEAD_MS * rate / 1000.0f);
  float best = 0;
  uint8_t bestK = 0;
  for (uint8_t k = 1; k <= 3; k++) {
    float d = k * period;
    if (d > maxD) break;
    if (!bestK || fabsf(d - roundf(d)) < fabsf(best - roundf(best)) - 0.01f) { best = d; bestK = k; }
  }
  if (!bestK || best < 2) { combInt = 0; return; }
  int di = (int)floorf(best);
  float u = best - di;  // 0..1, between x[n-di] and x[n-di-1]
  // Lagrange weights at offsets -1, 0, 1, 2 from di, evaluated at u
  combH[0] = -u * (u - 1) * (u - 2) / 6;
  combH[1] = (u + 1) * (u - 1) * (u - 2) / 2;
  combH[2] = -(u + 1) * u * (u - 2) / 2;
  combH[3] = (u + 1) * u * (u - 1) / 6;
  combInt = di;
  combD = best;
  combK = bestK;
}

// Knock detector state (task only)
static float bg = 0;
static bool inKnock = false;
static float knockPeak = 0, knockBg = 0;
static uint32_t knockStartMs = 0, knockAbove = 0, quietUntil = 0;

static void sample(const int16_t a[3], uint32_t tMs) {
  float ax = a[0] * MG_PER_LSB, ay = a[1] * MG_PER_LSB, az = a[2] * MG_PER_LSB;
  float absA = sqrtf(ax * ax + ay * ay + az * az);
  bool full = combInt >= 2 && ringFill >= combInt + 3;
  float m = 0;
  if (full) {
    float d2 = 0;
    for (uint8_t j = 0; j < 3; j++) {
      float delayed = 0;
      for (uint8_t t = 0; t < 4; t++) delayed += combH[t] * ring[(ringPos - (combInt - 1 + t)) & (RING - 1)][j];
      float d = (a[j] - delayed) * MG_PER_LSB;
      d2 += d * d;
    }
    m = sqrtf(d2);
  }
  memcpy(ring[ringPos], a, sizeof(ring[0]));
  ringPos = (ringPos + 1) & (RING - 1);
  if (ringFill < RING) ringFill++;

  portENTER_CRITICAL(&mux);
  st.samples++;
  absSum += absA;
  absCount++;
  if (m > st.peakMg) st.peakMg = m;
  portEXIT_CRITICAL(&mux);
  if (!full) return;
  if (bg == 0) bg = m;

  float threshold = fmaxf(bg * IMU_KNOCK_RATIO, IMU_KNOCK_MIN_MG);
  if (m > threshold && (int32_t)(tMs - quietUntil) >= 0) {
    if (!inKnock) {
      inKnock = true;
      knockStartMs = tMs;
      knockPeak = 0;
      knockAbove = 0;
      knockBg = bg;
    }
    knockAbove++;
    if (m > knockPeak) knockPeak = m;
  } else {
    bg += (m - bg) / 512.0f;  // ~0.6 s; not fed by knocks
  }
  if (inKnock && tMs - knockStartMs >= IMU_KNOCK_DEAD_MS) {  // one event per knock, bounces included
    inKnock = false;
    quietUntil = tMs;
    if (watching || consoleWatch) {
      portENTER_CRITICAL(&mux);
      st.knocks++;
      portEXIT_CRITICAL(&mux);
      Log.printf("[%7lu] KNOCK peak %.1f mg, background %.1f mg (x%.0f), %lu samples above\n", (unsigned long)knockStartMs,
                 knockPeak, knockBg, knockBg > 0 ? knockPeak / knockBg : 0.0f, (unsigned long)knockAbove);
    }
  }
}

// --- Sample rate ------------------------------------------------------------------------
// The comb needs the rate to ~0.05 %: a 5 s window measured with millis() at 20 ms reads is
// only good to ~0.4 % (0.2 samples of D). Checkpoints every 5 s give the rate over the last
// 60 s; they start over when samples may have been lost (FIFO overflow, failed read).
static uint32_t cpMs[RATE_SLOTS], cpCount[RATE_SLOTS];
static uint8_t cpN = 0, cpHead = 0;  // cpHead = next slot
static uint32_t readTotal = 0;       // samples read, for the checkpoints

static void rateRestart() { cpN = 0; }

static void rateCheckpoint(uint32_t now) {
  if (cpN && now - cpMs[(cpHead + RATE_SLOTS - 1) % RATE_SLOTS] < 5000) return;
  cpMs[cpHead] = now;
  cpCount[cpHead] = readTotal;
  cpHead = (cpHead + 1) % RATE_SLOTS;
  if (cpN < RATE_SLOTS) cpN++;
  if (cpN < 2) return;
  uint8_t oldest = (cpHead + RATE_SLOTS - cpN) % RATE_SLOTS;
  float rate = (readTotal - cpCount[oldest]) * 1000.0f / (now - cpMs[oldest]);
  setComb(rate);
  portENTER_CRITICAL(&mux);
  st.rateHz = rate;
  st.rateWindowS = (now - cpMs[oldest]) / 1000.0f;
  st.combSamples = combInt ? combD : 0;
  st.combPeriods = combInt ? combK : 0;
  portEXIT_CRITICAL(&mux);
}

static void task(void *) {
  vTaskDelay(pdMS_TO_TICKS(500));
  bool ok = chipSetup();
  portENTER_CRITICAL(&mux);
  st.ok = ok;
  portEXIT_CRITICAL(&mux);
  if (!ok) vTaskDelete(nullptr);

  uint8_t buf[CHUNK * 6];
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(20));
    uint8_t c[2];
    if (!readRegs(R_FIFO_CNT, c, 2)) { st.readErrors++; continue; }
    if (c[1] & 0x20) { st.overflows++; rateRestart(); }
    uint32_t n = (2u * (((c[1] & 0x03) << 8) | c[0])) / 6;
    if (n == 0) continue;
    if (!command(CMD_REQ_FIFO)) { st.readErrors++; writeReg(R_FIFO_CTRL, FIFO_MODE); continue; }
    uint32_t now = millis();
    uint32_t done = 0;
    float period = st.rateHz > 100 ? 1000.0f / st.rateHz : 1.0f;
    while (done < n) {
      uint8_t k = (uint8_t)min<uint32_t>(CHUNK, n - done);
      if (!readRegs(R_FIFO_DATA, buf, k * 6)) { st.readErrors++; rateRestart(); break; }
      for (uint8_t i = 0; i < k; i++) {
        int16_t a[3];
        for (uint8_t j = 0; j < 3; j++) a[j] = (int16_t)(buf[i * 6 + j * 2] | (buf[i * 6 + j * 2 + 1] << 8));
        // time of this sample: the newest is "now", one period apart
        sample(a, now - (uint32_t)((n - 1 - (done + i)) * period));
      }
      done += k;
    }
    writeReg(R_FIFO_CTRL, FIFO_MODE);  // leaves the FIFO read mode
    readTotal += done;
    rateCheckpoint(now);
    portENTER_CRITICAL(&mux);
    st.backgroundMg = bg;
    portEXIT_CRITICAL(&mux);
  }
}

namespace Imu {

void begin() {
  xTaskCreatePinnedToCore(task, "imu", 4096, nullptr, 1, nullptr, 0);
}

void setConsoleWatch(bool on) { consoleWatch = on; }

void stats(ImuStats &s, bool resetPeak) {
  portENTER_CRITICAL(&mux);
  s = st;
  s.meanAbsMg = absCount ? (float)(absSum / absCount) : 0;
  if (resetPeak) {
    st.peakMg = 0;
    absSum = 0;
    absCount = 0;
  }
  portEXIT_CRITICAL(&mux);
}

void update(uint32_t now, bool cooking) {
  static bool was = false;
  static uint32_t lastSummary = 0, knocksAtStart = 0;
  bool w = cooking || consoleWatch;
  watching = cooking;
  if (w && !was) {
    ImuStats s;
    stats(s, true);
    knocksAtStart = s.knocks;
    lastSummary = now;
    Log.printf("[%7lu] imu: watching for knocks (%s), %.2f Hz, comb %u x 20 ms = %.2f samples\n", now,
               cooking ? "cooking" : "console", s.rateHz, s.combPeriods, s.combSamples);
  }
  if (w && now - lastSummary >= IMU_SUMMARY_MS) {
    lastSummary = now;
    ImuStats s;
    stats(s, true);
    Log.printf("[%7lu] imu: background %.1f mg, peak %.1f mg, %lu knocks so far, |a| %.0f mg, %lu overflows, %lu errors\n",
               now, s.backgroundMg, s.peakMg, (unsigned long)(s.knocks - knocksAtStart), s.meanAbsMg,
               (unsigned long)s.overflows, (unsigned long)s.readErrors);
  }
  if (!w && was) {
    ImuStats s;
    stats(s);
    Log.printf("[%7lu] imu: stopped watching, %lu knocks\n", now, (unsigned long)(s.knocks - knocksAtStart));
  }
  was = w;
}

}  // namespace Imu
