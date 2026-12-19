#include "zero_cross.h"
#include "config.h"
#include "debug_log.h"
#include <soc/gpio_reg.h>
#include <soc/soc.h>

// The interrupts read and write the GPIO registers directly (fast, no driver calls).
static_assert(PIN_ZERO_CROSS < 32 && PIN_MAGNETRON < 32, "the interrupts use the GPIO registers for pins 0-31");

static hw_timer_t *timer = nullptr;  // 1 MHz, free running: all times below are its counts (us)
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// Measurement (written by the edge interrupt)
static volatile bool inPulse = false;
static volatile uint64_t leadAt = 0, lastLead = 0, lastGoodLead = 0;
static volatile uint32_t lastWidth = 0, pulses = 0, goodRun = 0, bad = 0, noise = 0;
static volatile int32_t avgHalf = 0;
static volatile int32_t delayUs = ZC_DELAY_US;

// Switch-on
static volatile bool armedFlag = false, firedFlag = false, pending = false;
static volatile uint64_t fireAt = 0, fireLead = 0;
static volatile uint32_t fires = 0, lateSkips = 0;
static volatile int32_t lastLate = 0, maxLate = 0, lastAfterLead = 0;

static inline void IRAM_ATTR magnetronPin(bool on) {
  bool high = on != MAGNETRON_ACTIVE_LOW;
  REG_WRITE(high ? GPIO_OUT_W1TS_REG : GPIO_OUT_W1TC_REG, 1UL << PIN_MAGNETRON);
}

// A pulse ended at t: check it, update the average. True if a switch-on should be scheduled.
// The leading edge is the reference (the detector's pulse starts at the crossing; its end
// depends on the opto's threshold and the mains voltage).
static bool IRAM_ATTR crossing(uint64_t t) {
  uint32_t width = (uint32_t)(t - leadAt);
  uint64_t lead = leadAt;
  uint32_t interval = lastLead ? (uint32_t)(lead - lastLead) : 0;
  lastLead = lead;
  lastWidth = width;
  pulses++;
  bool good = width <= ZC_PULSE_MAX_US && interval >= ZC_HALF_MIN_US && interval <= ZC_HALF_MAX_US;
  // After a bad one the average starts over from the next plausible interval.
  if (good && goodRun > 0 && abs((int32_t)interval - avgHalf) > (int32_t)ZC_JITTER_US) good = false;
  if (!good) {
    goodRun = 0;
    bad++;
    return false;
  }
  avgHalf = goodRun == 0 ? (int32_t)interval : avgHalf + ((int32_t)interval - avgHalf) / 8;
  goodRun++;
  lastGoodLead = lead;
  if (goodRun < ZC_GOOD_NEEDED || !armedFlag || firedFlag || pending) return false;
  fireLead = lead;
  fireAt = lead + avgHalf / 2 - delayUs;  // the real crossing is delayUs before the edge; peak a quarter period on
  pending = true;
  return true;
}

// Noise filter (the line has only the pin's weak internal pull-up, so its slow rise at
// the end of a pulse can toggle the input a few times): a leading edge within
// ZC_BLANK_US of the last pulse's is ignored, and a "pulse" shorter than
// ZC_PULSE_MIN_US is dropped (the next leading edge may be the real one). Both
// only count as noise; they don't break the run of good crossings.
static void ARDUINO_ISR_ATTR onEdge() {
  uint64_t t = timerRead(timer);
  bool active = ((REG_READ(GPIO_IN_REG) >> PIN_ZERO_CROSS) & 1) == ZC_ACTIVE_LEVEL;
  bool schedule = false;
  uint64_t at = 0;
  portENTER_CRITICAL_ISR(&mux);
  if (active) {
    if (!inPulse) {
      if (lastLead && t - lastLead < ZC_BLANK_US) {
        noise++;
      } else {
        leadAt = t;
        inPulse = true;
      }
    }
  } else if (inPulse) {
    inPulse = false;
    if (t - leadAt < ZC_PULSE_MIN_US) {
      noise++;
    } else {
      schedule = crossing(t);
      at = fireAt;
    }
  }
  portEXIT_CRITICAL_ISR(&mux);
  if (schedule) timerAlarm(timer, at, false, 0);
}

static void ARDUINO_ISR_ATTR onAlarm() {
  uint64_t t = timerRead(timer);
  portENTER_CRITICAL_ISR(&mux);
  if (pending) {
    pending = false;
    int32_t late = (int32_t)(t - fireAt);
    if (armedFlag && !firedFlag) {
      if (late <= (int32_t)ZC_LATE_MAX_US) {
        magnetronPin(true);
        firedFlag = true;
        fires++;
        lastLate = late;
        if (late > maxLate) maxLate = late;
        lastAfterLead = (int32_t)(t - fireLead);
      } else {
        lateSkips++;
      }
    }
  }
  portEXIT_CRITICAL_ISR(&mux);
}

namespace ZeroCross {

void begin() {
  // Internal pull-up: the detector's opto only pulls the line low (no external pull-up).
  pinMode(PIN_ZERO_CROSS, INPUT_PULLUP);
  timer = timerBegin(1000000);
  if (!timer) {
    Log.println("zero-cross: no hardware timer, the magnetron can't be switched at the peak");
    return;
  }
  timerAttachInterrupt(timer, onAlarm);
  attachInterrupt(PIN_ZERO_CROSS, onEdge, CHANGE);
}

bool valid() {
  if (!timer) return false;
  uint64_t now = timerRead(timer);
  portENTER_CRITICAL(&mux);
  bool ok = goodRun >= ZC_GOOD_NEEDED && now - lastGoodLead < ZC_LOST_US;
  portEXIT_CRITICAL(&mux);
  return ok;
}

void arm() {
  portENTER_CRITICAL(&mux);
  armedFlag = true;
  firedFlag = false;
  portEXIT_CRITICAL(&mux);
}

void release() {
  portENTER_CRITICAL(&mux);
  armedFlag = false;
  firedFlag = false;
  pending = false;
  magnetronPin(false);
  portEXIT_CRITICAL(&mux);
}

bool armed() { return armedFlag; }
bool fired() { return firedFlag; }

void stats(ZcStats &s, bool resetMax) {
  uint64_t now = timer ? timerRead(timer) : 0;
  portENTER_CRITICAL(&mux);
  s.halfPeriodUs = avgHalf;
  s.widthUs = lastWidth;
  s.pulses = pulses;
  s.goodRun = goodRun;
  s.bad = bad;
  s.noise = noise;
  s.sinceLastUs = lastGoodLead ? (uint32_t)min<uint64_t>(now - lastGoodLead, UINT32_MAX) : UINT32_MAX;
  s.delayUs = delayUs;
  s.fires = fires;
  s.lastLateUs = lastLate;
  s.maxLateUs = maxLate;
  s.lastAfterLeadUs = lastAfterLead;
  s.lateSkips = lateSkips;
  if (resetMax) maxLate = 0;
  portEXIT_CRITICAL(&mux);
  s.valid = timer && s.goodRun >= ZC_GOOD_NEEDED && s.sinceLastUs < ZC_LOST_US;
}

// The log has the signal's state: once ~3 s after start-up, then once a minute while it
// keeps changing between valid and lost (quiet while it is steady).
void update(uint32_t now) {
  static bool lastValid = false, first = true;
  static uint32_t changes = 0, validMs = 0, lastNow = 0, lastLog = 0;
  bool v = valid();
  if (lastValid) validMs += now - lastNow;
  lastNow = now;
  if (v != lastValid) {
    changes++;
    lastValid = v;
  }
  if (first ? now < 3000 : now - lastLog < 60000) return;
  if (first || changes) {
    ZcStats s;
    stats(s);
    uint32_t span = first ? now : now - lastLog;
    unsigned long hz100 = s.halfPeriodUs ? 50000000UL / s.halfPeriodUs : 0;
    Log.printf("[%7lu] zc: %s, valid %lu%% of the last %lu s, %lu changes | %lu.%02lu Hz, pulse %lu us | "
               "totals: %lu pulses, %lu rejected, %lu noise edges ignored\n",
               now, v ? "OK" : "NO SIGNAL", span ? (unsigned long)((uint64_t)validMs * 100 / span) : 0UL,
               (unsigned long)(span / 1000), (unsigned long)changes, hz100 / 100, hz100 % 100, (unsigned long)s.widthUs,
               (unsigned long)s.pulses, (unsigned long)s.bad, (unsigned long)s.noise);
  }
  first = false;
  lastLog = now;
  changes = 0;
  validMs = 0;
}

void setDelayUs(int32_t us) {
  us = constrain(us, -3000, 3000);
  portENTER_CRITICAL(&mux);
  delayUs = us;
  portEXIT_CRITICAL(&mux);
}

}  // namespace ZeroCross
