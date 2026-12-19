// Mains zero-cross input and the magnetron's switch-on at the voltage peak
// (HARDWARE.md, "Magnetron by triac").
//
// The detector gives one pulse per half-cycle, starting at the zero crossing
// (measured 2026-11-07: the leading edge at the crossing, the pulse ~760 us long).
// An interrupt time-stamps both edges with a 1 MHz hardware timer; the leading
// edge is the crossing (its delay is ZC_DELAY_US, adjustable with the console);
// the trailing edge only gives the width, for the plausibility check.
// A crossing counts only if the pulse width and the time since the previous
// one are plausible (one pulse per half-cycle, 45-55 Hz) and agree with the
// running average; ZC_GOOD_NEEDED in a row make the signal valid.
//
// Switch-on: Outputs arms it; the next good crossing sets a one-shot timer
// alarm a quarter period later (the peak), and the alarm interrupt switches
// PIN_MAGNETRON on (the opto-triac driver's LED, then on for as long as the
// magnetron runs, so the triac fires every half-cycle). This interrupt is the
// only code outside Outputs that writes an output pin. An alarm that comes
// more than ZC_LATE_MAX_US late (interrupts held off, e.g. by a flash write)
// doesn't switch on; the next half-cycle tries again. Without a valid signal
// it never switches on: a random moment can mean the worst-case inrush.
// Switch-off is immediate (release()); the triac stops at the next current zero.
#pragma once
#include <Arduino.h>

struct ZcStats {
  bool valid;
  uint32_t halfPeriodUs;   // running average
  uint32_t widthUs;        // last pulse
  uint32_t pulses;         // all pulses seen
  uint32_t goodRun;        // good crossings in a row
  uint32_t bad;            // rejected crossings (they restart the good run)
  uint32_t noise;          // ignored edges: within ZC_BLANK_US of a pulse, or pulses < ZC_PULSE_MIN_US
  uint32_t sinceLastUs;    // since the last good crossing
  int32_t delayUs;         // detector delay in use
  uint32_t fires;          // switch-ons at the peak
  int32_t lastLateUs;      // alarm interrupt after the planned moment
  int32_t maxLateUs;       // since the last stats(reset = true)
  int32_t lastAfterLeadUs; // switch-on, measured from the pulse's leading edge
  uint32_t lateSkips;      // switch-ons skipped because the alarm came too late
};

namespace ZeroCross {
void begin();
bool valid();
void arm();      // switch the magnetron on at the next peak (needs a valid signal)
void release();  // magnetron off now; also cancels a pending switch-on
bool armed();
bool fired();    // switched on (pin on)
void stats(ZcStats &s, bool resetMax = false);
void update(uint32_t now);    // from loop(): logs the signal's state (start-up, and while it flickers)
void setDelayUs(int32_t us);  // console: try another detector delay (not saved)
}
