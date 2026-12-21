#include "clock.h"
#include "config.h"
#include "debug_log.h"
#include "i2c_bus.h"
#include <Wire.h>

static constexpr uint8_t RTC_ADDR = 0x51;
static constexpr uint8_t REG_CONTROL_1 = 0x00;
static constexpr uint8_t REG_SECONDS = 0x04;  // bit 7 = OS (oscillator stopped)
static constexpr uint8_t CTRL1_STOP = 0x20;
static constexpr uint32_t READ_INTERVAL_MS = 250;
static constexpr uint8_t BAD_READS_MAX = 8;  // 2 s of failed or garbled reads: time not valid
static constexpr uint32_t RESTORE_GAP_MS = 60000;

static uint8_t bcd2bin(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t bin2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

static bool rtcRead(uint8_t reg, uint8_t *buf, uint8_t len) {
  I2cLock lock;  // the whole transaction, reads included (i2c_bus.h)
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(RTC_ADDR, len) != len) return false;
  for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
  return true;
}

static bool rtcWrite(uint8_t reg, const uint8_t *buf, uint8_t len) {
  I2cLock lock;
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(reg);
  Wire.write(buf, len);
  return Wire.endTransmission() == 0;
}

// UTC struct tm -> epoch (days from the civil date, as timegm()). Out-of-range
// days roll over, e.g. Feb 31 = Mar 3. Not via setenv("TZ") + mktime(): newlib's
// setenv leaks the old string when the value grows, and this ran 4 times a
// second, so memory ran out after ~12 h (2026-10: watchdog resets while idle).
static time_t utcToEpoch(const struct tm &t) {
  int y = t.tm_year + 1900;
  int m = t.tm_mon + 1;  // 1..12
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  int yoe = y - era * 400;
  int doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + t.tm_mday - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = (int64_t)era * 146097 + doe - 719468;
  return (time_t)(days * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec);
}

void Clock::begin() {
  setenv("TZ", LOCAL_TZ, 1);
  tzset();
  update(millis() + READ_INTERVAL_MS);
}

void Clock::setLocal(time_t epoch) { localtime_r(&epoch, &local_); }

// Interference (seen 2026-11-03 and -07: the door opened while the magnetron was on) can
// make the RTC set its oscillator-stopped flag, or garble an I2C read. Until 1.5.0 the time
// then stayed "not valid" (--:--) until the next daily NTP sync. Now the board carries on
// with its own count from the last good reading: a few bad reads are bridged, and a set
// flag is cleared by writing that time back (logged), then NTP is asked to correct it.
void Clock::update(uint32_t now) {
  if (now - lastRead_ < READ_INTERVAL_MS) return;
  lastRead_ = now;

  uint8_t r[7];  // seconds, minutes, hours, days, weekdays, months, years
  struct tm utc = {};
  bool readOk = rtcRead(REG_SECONDS, r, sizeof(r));
  if (readOk) {
    utc.tm_sec = bcd2bin(r[0] & 0x7F);
    utc.tm_min = bcd2bin(r[1] & 0x7F);
    utc.tm_hour = bcd2bin(r[2] & 0x3F);
    utc.tm_mday = bcd2bin(r[3] & 0x3F);
    utc.tm_mon = bcd2bin(r[5] & 0x1F) - 1;
    utc.tm_year = bcd2bin(r[6]) + 100;
    readOk = utc.tm_mon >= 0 && utc.tm_mon <= 11 && utc.tm_mday >= 1 && utc.tm_hour <= 23 && utc.tm_min <= 59 &&
             utc.tm_sec <= 59;  // otherwise garbage
  }
  if (!readOk) {
    if (badReads_ < BAD_READS_MAX) badReads_++;
    if (valid_ && badReads_ < BAD_READS_MAX) {
      setLocal(estimate(now));  // bridge it with the board's own count
    } else if (valid_) {
      valid_ = false;
      Log.printf("[%7lu] RTC: no valid answer for %lu ms, time not valid\n", now,
                 (unsigned long)(BAD_READS_MAX * READ_INTERVAL_MS));
    }
    return;
  }
  badReads_ = 0;
  time_t epoch = utcToEpoch(utc);

  if (r[0] & 0x80) {  // oscillator-stopped flag: the RTC's time may be wrong
    // Not again within a minute of the last restore: then the oscillator really stops.
    if (haveGood_ && (restores_ == 0 || now - lastRestoreAt_ > RESTORE_GAP_MS)) {
      time_t t = estimate(now);
      struct tm fix;
      gmtime_r(&t, &fix);
      bool ok = writeUtc(fix);  // also clears the flag
      if (!lostLogged_ || ok)
        Log.printf("[%7lu] RTC: oscillator-stopped flag set (interference?); it read %02d:%02d:%02d UTC, "
                   "%s %02d:%02d:%02d UTC from the board's own count\n",
                   now, utc.tm_hour, utc.tm_min, utc.tm_sec, ok ? "restored to" : "could NOT restore", fix.tm_hour,
                   fix.tm_min, fix.tm_sec);
      syncRequest_ = true;
      if (ok) {
        restores_++;
        lastRestoreAt_ = now;
        lostLogged_ = false;
        goodEpoch_ = t;
        goodAt_ = now;
        setLocal(t);
        valid_ = true;
        return;
      }
      lostLogged_ = true;
    }
    if (valid_) Log.printf("[%7lu] RTC: time not valid\n", now);
    valid_ = false;
    setLocal(epoch);
    return;
  }
  haveGood_ = true;
  goodEpoch_ = epoch;
  goodAt_ = now;
  lostLogged_ = false;
  setLocal(epoch);
  valid_ = true;
}

// Same command format as Test_RTC, so Test_RTC/set_rtc_time.ps1 works here too.
// STOP is held while writing, so the clock restarts when STOP is released.
bool Clock::setUtc(const char *text) {
  int Y, M, D, h, m, s;
  if (sscanf(text, "%d-%d-%d %d:%d:%d", &Y, &M, &D, &h, &m, &s) != 6) return false;
  if (Y < 2000 || Y > 2099 || M < 1 || M > 12 || D < 1 || D > 31 || h > 23 || m > 59 || s > 59) return false;
  struct tm t = {};
  t.tm_year = Y - 1900;
  t.tm_mon = M - 1;
  t.tm_mday = D;
  t.tm_hour = h;
  t.tm_min = m;
  t.tm_sec = s;
  time_t epoch = utcToEpoch(t);
  struct tm check;
  gmtime_r(&epoch, &check);
  if (check.tm_mday != D) return false;  // e.g. 2026-02-31
  return writeUtc(check);
}

bool Clock::setUtcEpoch(time_t t) {
  struct tm utc;
  gmtime_r(&t, &utc);
  if (utc.tm_year < 100 || utc.tm_year > 199) return false;  // RTC holds 2000-2099
  return writeUtc(utc);
}

bool Clock::setLocalTime(int hour, int minute) {
  struct tm t = local_;
  if (t.tm_year < 100) {  // RTC never read: use a placeholder date (NTP fixes it)
    t = {};
    t.tm_year = 126;
    t.tm_mday = 1;
  }
  t.tm_hour = hour;
  t.tm_min = minute;
  t.tm_sec = 0;
  t.tm_isdst = -1;  // let mktime work out DST for that date
  time_t epoch = mktime(&t);  // local TZ is active
  return epoch != (time_t)-1 && setUtcEpoch(epoch);
}

bool Clock::writeUtc(const struct tm &utc) {
  uint8_t ctrl1;
  if (!rtcRead(REG_CONTROL_1, &ctrl1, 1)) return false;
  uint8_t stopped = ctrl1 | CTRL1_STOP;
  if (!rtcWrite(REG_CONTROL_1, &stopped, 1)) return false;
  uint8_t r[7] = { bin2bcd(utc.tm_sec), bin2bcd(utc.tm_min), bin2bcd(utc.tm_hour), bin2bcd(utc.tm_mday),
                   (uint8_t)utc.tm_wday, bin2bcd(utc.tm_mon + 1), bin2bcd(utc.tm_year - 100) };
  bool ok = rtcWrite(REG_SECONDS, r, sizeof(r));  // also clears the OS flag
  uint8_t running = ctrl1 & ~CTRL1_STOP;
  ok = rtcWrite(REG_CONTROL_1, &running, 1) && ok;
  lastRead_ = millis() - READ_INTERVAL_MS;  // refresh on next update()
  return ok;
}
