#pragma once
#include <Arduino.h>

// Popcorn probe (issue #11): the board's QMI8658 IMU (I2C 0x6B) as a knock sensor.
// A background task (core 0) reads the accelerometer's FIFO (~817 Hz measured, +-4 g) every
// 20 ms, removes gravity and the mains hum (50 Hz motors, 100 Hz transformer, harmonics)
// with a comb filter locked to whole mains periods (imu.cpp), and logs each "knock" (a burst
// well above the background) while watching: while the oven cooks, or after the console's
// `imu watch on`. Log only; nothing acts on it yet. All I2C goes through I2cLock (i2c_bus.h).

struct ImuStats {
  bool ok;                 // chip found and set up
  uint32_t samples;        // samples read since start-up
  uint32_t overflows;      // FIFO overflows seen (samples lost)
  uint32_t readErrors;     // failed I2C reads or command handshakes
  uint32_t knocks;         // knocks detected since start-up (while watching)
  float rateHz;            // measured sample rate
  float rateWindowS;       // ... over this many seconds (up to 60)
  float combSamples;       // comb delay in samples (0 = no rate yet)
  uint8_t combPeriods;     // ... = this many mains periods
  float backgroundMg;      // tracked background level after the comb filter
  float peakMg;            // largest filtered sample since the last stats(..., true)
  float meanAbsMg;         // mean |a| (gravity, ~1000 mg) since the last stats(..., true)
};

namespace Imu {
void begin();                              // after Wire is started; the set-up runs in the task
void update(uint32_t now, bool cooking);   // from loop(): watching state, 5 s summaries
void setConsoleWatch(bool on);             // log knocks even when not cooking (tap test)
void stats(ImuStats &s, bool resetPeak = false);
}
