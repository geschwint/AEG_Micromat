// Pin map, hardware options and timing constants (see HARDWARE.md / PLAN.md).
#pragma once
#include <Arduino.h>

// --- Outputs ----------------------------------------------------------------
// Every load is switched by a triac (since 2026-12): a high output turns on a transistor that
// lights a random-phase opto-triac driver's LED (MOC3021 type); held high, the triac fires
// every half-cycle.
constexpr uint8_t PIN_MAGNETRON    = 17;  // magnetron triac (was the K1 relay); onboard pull-down
// Set true if the magnetron's driver switches on LOW (only the magnetron has this option).
constexpr bool MAGNETRON_ACTIVE_LOW = false;
// How the magnetron is switched (HARDWARE.md, "Magnetron by triac"):
//  false: switched at once (the old K1 relay).
//  true:  switched on at the mains voltage peak, timed from the zero-cross input
//         (zero_cross.h). No valid zero-cross pulses: the magnetron is not switched on
//         (error on screen).
constexpr bool MAGNETRON_TRIAC = true;
constexpr uint8_t PIN_FAN          = 18;  // fan triac (was K2), switched at once
constexpr uint8_t PIN_TURNTABLE    = 8;   // turntable triac (was K3), switched at once
constexpr uint8_t PIN_LAMP         = 9;   // lamp triac (was K4), switched at once
constexpr uint8_t PIN_LED_ROTATE   = 43;  // panel LED "rotation active"
constexpr uint8_t PIN_LED_MAXPOWER = 44;  // panel LED "max power"
constexpr uint8_t PIN_BUZZER       = 15;  // via NPN + flyback diode

// --- Inputs -----------------------------------------------------------------
constexpr uint8_t PIN_DOOR   = 14;  // pull-up; level when closed = DOOR_CLOSED_LEVEL
constexpr uint8_t PIN_LADDER = 4;   // ADC1: panel buttons on a resistor ladder (10k pull-up)
constexpr uint8_t PIN_POT    = 2;   // ADC1: power potentiometer
constexpr uint8_t PIN_ENC_A  = 11;
constexpr uint8_t PIN_ENC_B  = 12;
constexpr uint8_t PIN_ENC_SW = 13;  // encoder push, to GND

// Mains zero-cross detector (opto output): one LOW pulse per half-cycle, starting at the
// crossing (scope 2026-11-07: ~760 us long, sharp edges, both half-cycles alike).
// On the wire that went to the spare relay K5 (GPIO10; GPIO16 until 2026-12). No external
// pull-up: the pin's internal one (~45 kOhm) is used. Measured always (console `zc`,
// service screen); used when MAGNETRON_TRIAC.
constexpr uint8_t  PIN_ZERO_CROSS  = 10;
constexpr uint8_t  ZC_ACTIVE_LEVEL = LOW;     // level during the pulse (opto transistor pulls low)
// Detector delay: the pulse's leading edge comes this long after the real crossing (0 on the
// scope, within ~50 us; negative if it comes before). Console `zc delay N` tries values.
constexpr int32_t  ZC_DELAY_US     = 0;
// Noise filter (2026-12-19: with only the internal pull-up the signal flickered between valid
// and "no signal"): a pulse shorter than ZC_PULSE_MIN_US is dropped, and a leading edge within
// ZC_BLANK_US of the last one is ignored. Neither breaks the run of good crossings.
constexpr uint32_t ZC_PULSE_MIN_US = 200;     // the real pulse is ~760 us
constexpr uint32_t ZC_BLANK_US     = 8000;    // < ZC_HALF_MIN_US
constexpr uint32_t ZC_PULSE_MAX_US = 3000;    // longer: rejected (restarts the good run)
constexpr uint32_t ZC_HALF_MIN_US  = 9000;    // one pulse per half-cycle: 45-55 Hz
constexpr uint32_t ZC_HALF_MAX_US  = 11100;
constexpr uint32_t ZC_JITTER_US    = 300;     // a half-period this far off the average is rejected
constexpr uint8_t  ZC_GOOD_NEEDED  = 8;       // good crossings in a row before the signal is valid
constexpr uint32_t ZC_LOST_US      = 25000;   // no good crossing this long: signal lost
// Switch-on at the peak: an alarm interrupt this late (interrupts held off, e.g. by a
// flash write) doesn't switch on; the next half-cycle tries again. 500 us = 9 degrees.
constexpr uint32_t ZC_LATE_MAX_US  = 500;
constexpr uint32_t ZC_WAIT_MS      = 500;     // not switched on this long after the request: error

// Popcorn probe (issue #11, imu.*): the board's QMI8658 accelerometer as a knock sensor.
// A knock = the comb-filtered signal above IMU_KNOCK_RATIO x the background and above
// IMU_KNOCK_MIN_MG; one event per IMU_KNOCK_DEAD_MS. Starting values, to tune from the log.
// The comb filter's delay is 1-3 periods of IMU_HUM_HZ (the mains), at most the dead time.
constexpr uint8_t  IMU_ADDR          = 0x6B;
constexpr float    IMU_HUM_HZ        = 50.0f;
constexpr float    IMU_KNOCK_RATIO   = 4.0f;
constexpr float    IMU_KNOCK_MIN_MG  = 5.0f;
constexpr uint32_t IMU_KNOCK_DEAD_MS = 80;
constexpr uint32_t IMU_SUMMARY_MS    = 5000;    // a summary line this often while watching

// Ladder windows in mV, between measured button voltages. Contact resistance
// varies (worn carbon pads / return wire): first readings Stop 287, Quick start
// 809, Program 1574, Rotate 2268; later Stop 375-562, Quick start 890-1017,
// Program 1718-1724, Rotate 2311-2370; none 3149. With the first windows
// (Stop < 550) a Stop at 560 mV was taken as Quick start. A third run: Stop
// 317-614, Quick start 1003-1085 (still rising).
constexpr uint16_t LADDER_STOP_MAX    = 800;
constexpr uint16_t LADDER_QUICK_MAX   = 1350;
constexpr uint16_t LADDER_PROGRAM_MAX = 2000;
constexpr uint16_t LADDER_ROTATE_MAX  = 2700;

constexpr uint32_t INPUT_POLL_MS       = 10;
constexpr uint8_t  INPUT_STABLE_COUNT  = 3;   // identical polls before a button change counts
// Carbon contacts close gradually, so a press sweeps down through the windows
// of higher keys (Rotate -> Program -> Quick start -> Stop). A ladder key acts
// only after its reading has settled this long; the lowest key seen wins.
constexpr uint32_t LADDER_SETTLE_MS    = 60;
// Encoder type: quadrature steps (A/B edges) per click. The bench encoder gives
// one pulse per click = half an A/B cycle = 2 steps (measured); the oven's
// 2-bit quadrature encoder gives 2 pulses per click = a full cycle = 4 steps.
constexpr int8_t   ENC_STEPS_ONE_PULSE  = 2;  // bench encoder
constexpr int8_t   ENC_STEPS_TWO_PULSES = 4;  // the oven's encoder
constexpr int8_t   ENC_STEPS_PER_DETENT = ENC_STEPS_TWO_PULSES;
constexpr int8_t   ENC_DIRECTION        = 1;  // set to -1 if clockwise decreases the time
// Encoder acceleration when setting the time: the turning speed (clicks per
// second, smoothed) gives a multiplier for the steps per click. Slow turning
// is always one step per click.
constexpr uint16_t ENC_ACCEL_CPS[]  = { 8, 14, 22 };  // speed thresholds
constexpr uint8_t  ENC_ACCEL_MULT[] = { 2, 3, 5 };    // steps per click above each threshold
constexpr uint32_t ENC_ACCEL_RESET_MS = 200;          // a pause this long starts over at one step
constexpr uint16_t POT_HYSTERESIS_MV    = 80;

// --- Onboard (Waveshare ESP32-S3-Touch-LCD-2) ---------------------------------
constexpr uint8_t PIN_LCD_SCLK = 39;
constexpr uint8_t PIN_LCD_MOSI = 38;
constexpr uint8_t PIN_LCD_MISO = 40;
constexpr uint8_t PIN_LCD_DC   = 42;
constexpr uint8_t PIN_LCD_CS   = 45;
constexpr uint8_t PIN_LCD_BL   = 1;
constexpr uint8_t PIN_SD_CS    = 41;  // microSD card, on the LCD's SPI bus
constexpr uint8_t PIN_I2C_SDA  = 48;  // touch 0x15, IMU 0x6B, RTC 0x51
constexpr uint8_t PIN_I2C_SCL  = 47;

constexpr int16_t SCREEN_W = 320;  // landscape
constexpr int16_t SCREEN_H = 240;

// --- Hardware present ---------------------------------------------------------
// true: door state comes from the service screen/serial instead of PIN_DOOR.
// Preferred wiring: switch connects PIN_DOOR to GND when closed (DOOR_CLOSED_LEVEL = LOW),
// so an open/broken wire reads as OPEN. Bench wiring is currently HIGH when closed.
constexpr uint8_t DOOR_CLOSED_LEVEL = HIGH;
constexpr bool SIMULATE_DOOR = false;

// --- Cooking ------------------------------------------------------------------
constexpr uint32_t MAX_COOK_SECONDS = 9 * 3600 + 59 * 60 + 59;  // 9:59:59 (one-digit hour)
// Watts, highest first: the original oven's steps (manual) plus 300 and 200 W
// (issue #12). 0 W = timer only: counts down and beeps, no relays at all.
constexpr uint16_t POWER_LEVELS[] = { 750, 700, 600, 500, 450, 350, 300, 250, 200, 150, 80, 0 };
constexpr uint8_t NUM_POWER_LEVELS = sizeof(POWER_LEVELS) / sizeof(POWER_LEVELS[0]);
constexpr uint16_t MAX_POWER_W = POWER_LEVELS[0];
// Magnetron power is on/off only: watts / MAX_POWER_W = share of this period with the magnetron on.
constexpr uint32_t DUTY_PERIOD_MS = 24000;

// The level closest to `watts` (ties: the higher one).
inline uint16_t nearestPowerW(int32_t watts) {
  uint16_t best = POWER_LEVELS[0];
  for (uint16_t w : POWER_LEVELS) {
    if (abs(w - watts) < abs(best - watts)) best = w;
  }
  return best;
}

// --- Safety / timing ----------------------------------------------------------
constexpr uint32_t FAN_LEAD_MS     = 1000;    // fan must run this long before the magnetron may start
// Fan run-on (as the original oven): only after heavy use, i.e. when heating
// ends and at least FAN_RUNON_MIN_HEAT_S of the last FAN_RUNON_WINDOW_S were
// spent heating (e.g. the second bag of popcorn in a row, not the first).
constexpr uint32_t FAN_RUNON_MS         = 300000;  // fan keeps cooling this long
constexpr uint16_t FAN_RUNON_WINDOW_S   = 240;
constexpr uint16_t FAN_RUNON_MIN_HEAT_S = 180;
constexpr uint32_t DOOR_SLEEP_MS   = 120000;  // door open this long without use: sleep, lamp off
constexpr uint32_t IDLE_CLEAR_MS   = 30000;   // door closed this long without use: a set or paused time is cleared
constexpr uint32_t DOOR_DEBOUNCE_MS = 30;

// --- User interface -------------------------------------------------------------
// Brightness, dimmed level and dim delay are user settings (settings.h).
constexpr uint32_t MENU_TIMEOUT_MS  = 30000;   // menu closes after 30 s without use
constexpr uint32_t SERVICE_HOLD_MS  = 5000;    // hold Program this long for the service screen
constexpr uint32_t TOAST_MS         = 2000;    // short on-screen messages
constexpr uint32_t ZERO_TO_CLOCK_MS = 10000;   // timer at 00:00 this long -> clock view
constexpr uint32_t SPLASH_MS = 5000;           // start-up splash (logo, model, firmware); any input ends it
constexpr uint32_t POWER_VIEW_MS    = 1000;    // big watts on the main screen after the knob last moved
constexpr uint32_t END_BIG_MS       = 10000;   // large "End" this long -> clock view (small "End")
constexpr uint32_t PAUSE_BLINK_MS   = 1000;    // paused: the remaining time blinks, this period...
constexpr uint32_t PAUSE_BLINK_ON_MS = 600;    // ...shown this long of it (starts shown; restarts on a change)
constexpr uint32_t TOUCH_POLL_MS    = 30;
constexpr int32_t BIG_DIGIT_PX      = 77;      // big digit font size (Tiny TTF)
// Easter eggs (eggs.h): door open, hold Rotate at least MIN, release before MAX.
constexpr uint32_t EGG_HOLD_MIN_MS  = 10000;
constexpr uint32_t EGG_HOLD_MAX_MS  = 14000;

// --- Debug log on the SD card (debug_log.h) -----------------------------------
constexpr uint32_t LOG_FLUSH_MS    = 5000;             // buffered text goes to the card this often
constexpr uint32_t MEM_LOG_MS      = 3600000;          // free memory logged every hour (leak check)
constexpr size_t   LOG_BUF_BYTES   = 32768;            // RAM buffer (PSRAM)
constexpr size_t   LOG_CHUNK_BYTES = 4096;             // at most this much per loop() pass
constexpr size_t   LOG_FILE_MAX    = 1024UL * 1024;    // then the file rolls over (two are kept)
constexpr uint32_t LOG_SD_HZ       = 20000000;         // SPI clock for the card

// --- Sound --------------------------------------------------------------------
constexpr uint16_t BEEP_FREQ_HZ = 2700;  // buzzer is loudest around 2.5-3 kHz

// --- Time zone ----------------------------------------------------------------
// The RTC holds UTC; this POSIX rule gives Swedish local time with DST.
#define LOCAL_TZ "CET-1CEST,M3.5.0,M10.5.0/3"
