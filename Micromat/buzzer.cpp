#include "buzzer.h"
#include "config.h"
#include "settings.h"
#include "eggs.h"
#include "debug_log.h"

static constexpr uint8_t RES_BITS = 10;
static constexpr uint16_t NOTE_GAP_MS = 25;  // silence after each note (every note is longer)

// Für Elise (Beethoven, public domain), the opening, two octaves up: the
// piezo is loud at 1.7-2.7 kHz and quiet much below. Eighth note = 150 ms.
// (N_ prefix: A6 etc. are Arduino pin names.)
enum : uint16_t { N_C6 = 1047, N_E6 = 1319, N_GS6 = 1661, N_A6 = 1760, N_B6 = 1976, N_C7 = 2093, N_D7 = 2349, N_DS7 = 2489, N_E7 = 2637 };
static const Note FUR_ELISE[] = {
  { N_E7, 150 }, { N_DS7, 150 }, { N_E7, 150 }, { N_DS7, 150 }, { N_E7, 150 }, { N_B6, 150 }, { N_D7, 150 }, { N_C7, 150 },
  { N_A6, 300 }, { N_C6, 150 }, { N_E6, 150 }, { N_A6, 150 },
  { N_B6, 300 }, { N_E6, 150 }, { N_GS6, 150 }, { N_B6, 150 },
  { N_C7, 300 }, { 0, 150 },
  { N_E7, 150 }, { N_DS7, 150 }, { N_E7, 150 }, { N_DS7, 150 }, { N_E7, 150 }, { N_B6, 150 }, { N_D7, 150 }, { N_C7, 150 },
  { N_A6, 450 },
};

// Christmas carols (issue #19): traditional, public domain, the opening of each,
// arranged here and pitched into the piezo's loud range (G6..F7).
enum : uint16_t { N_G6 = 1568, N_CS7 = 2217, N_F7 = 2794 };
// Jingle Bells (chorus), in A. Quarter = 250 ms.
static const Note JINGLE_BELLS[] = {
  { N_CS7, 250 }, { N_CS7, 250 }, { N_CS7, 500 },
  { N_CS7, 250 }, { N_CS7, 250 }, { N_CS7, 500 },
  { N_CS7, 250 }, { N_E7, 250 }, { N_A6, 375 }, { N_B6, 125 },
  { N_CS7, 1000 },
  { N_D7, 250 }, { N_D7, 250 }, { N_D7, 375 }, { N_D7, 125 },
  { N_D7, 250 }, { N_CS7, 250 }, { N_CS7, 250 }, { N_CS7, 125 }, { N_CS7, 125 },
  { N_E7, 250 }, { N_E7, 250 }, { N_D7, 250 }, { N_B6, 250 },
  { N_A6, 1000 },
};
// We Wish You a Merry Christmas, in C (3/4). Quarter = 300 ms.
static const Note WE_WISH_YOU[] = {
  { N_G6, 300 },
  { N_C7, 300 }, { N_C7, 150 }, { N_D7, 150 }, { N_C7, 150 }, { N_B6, 150 },
  { N_A6, 300 }, { N_A6, 300 }, { N_A6, 300 },
  { N_D7, 300 }, { N_D7, 150 }, { N_E7, 150 }, { N_D7, 150 }, { N_C7, 150 },
  { N_B6, 300 }, { N_G6, 300 }, { N_G6, 300 },
  { N_E7, 300 }, { N_E7, 150 }, { N_F7, 150 }, { N_E7, 150 }, { N_D7, 150 },
  { N_C7, 300 }, { N_A6, 300 }, { N_G6, 150 }, { N_G6, 150 },
  { N_A6, 300 }, { N_D7, 300 }, { N_B6, 300 },
  { N_C7, 900 },
};
// Deck the Halls (first line, twice), in A. Quarter = 250 ms.
static const Note DECK_THE_HALLS[] = {
  { N_E7, 375 }, { N_D7, 125 }, { N_CS7, 250 }, { N_B6, 250 },
  { N_A6, 250 }, { N_B6, 250 }, { N_CS7, 250 }, { N_A6, 250 },
  { N_B6, 125 }, { N_CS7, 125 }, { N_D7, 125 }, { N_B6, 125 }, { N_CS7, 375 }, { N_B6, 125 },
  { N_A6, 250 }, { N_GS6, 250 }, { N_A6, 500 },
  { N_E7, 375 }, { N_D7, 125 }, { N_CS7, 250 }, { N_B6, 250 },
  { N_A6, 250 }, { N_B6, 250 }, { N_CS7, 250 }, { N_A6, 250 },
  { N_B6, 125 }, { N_CS7, 125 }, { N_D7, 125 }, { N_B6, 125 }, { N_CS7, 375 }, { N_B6, 125 },
  { N_A6, 250 }, { N_GS6, 250 }, { N_A6, 750 },
};
// O Tannenbaum (O Christmas Tree), in C (3/4). Quarter = 400 ms.
static const Note O_TANNENBAUM[] = {
  { N_G6, 400 },
  { N_C7, 300 }, { N_C7, 100 }, { N_C7, 600 }, { N_D7, 200 },
  { N_E7, 300 }, { N_E7, 100 }, { N_E7, 600 }, { N_E7, 200 },
  { N_D7, 200 }, { N_E7, 200 }, { N_F7, 400 }, { N_B6, 400 },
  { N_D7, 400 }, { N_C7, 800 },
};

struct Tune {
  const char *name;  // for the log (English)
  const Note *notes;
  uint8_t count;
};
#define TUNE(name, notes) { name, notes, sizeof(notes) / sizeof(notes[0]) }
static const Tune CAROLS[] = {
  TUNE("Jingle Bells", JINGLE_BELLS),
  TUNE("We Wish You a Merry Christmas", WE_WISH_YOU),
  TUNE("Deck the Halls", DECK_THE_HALLS),
  TUNE("O Tannenbaum", O_TANNENBAUM),
};
#undef TUNE
static constexpr uint8_t NUM_CAROLS = sizeof(CAROLS) / sizeof(CAROLS[0]);

void Buzzer::begin() {
  ledcAttach(PIN_BUZZER, BEEP_FREQ_HZ, RES_BITS);
  freq_ = BEEP_FREQ_HZ;
  ledcWrite(PIN_BUZZER, 0);
}

void Buzzer::sound(bool on) {
  on_ = on;
  uint16_t duty = full_ ? VOLUME_DUTY[NUM_VOLUME - 1] : VOLUME_DUTY[settings.volume];
  ledcWrite(PIN_BUZZER, on ? duty : 0);  // up to a 50 % square wave, or silent
}

void Buzzer::setFreq(uint16_t hz) {
  if (hz == freq_) return;
  ledcChangeFrequency(PIN_BUZZER, hz, RES_BITS);
  freq_ = hz;
}

void Buzzer::beep(uint8_t count, uint16_t onMs, uint16_t offMs) {
  notes_ = nullptr;  // a beep cuts a melody short
  full_ = false;
  sound(false);
  setFreq(BEEP_FREQ_HZ);
  remaining_ = count;
  onMs_ = onMs;
  offMs_ = offMs;
  active_ = count > 0;
  phaseStart_ = millis() - offMs;  // start the first beep on the next update()
}

void Buzzer::melody(const Note *notes, uint8_t count) {
  sound(false);
  full_ = false;
  remaining_ = 0;
  notes_ = notes;
  noteCount_ = count;
  noteIndex_ = 0;
  phase_ = Phase::Gap;
  active_ = count > 0;
  phaseStart_ = millis() - NOTE_GAP_MS;  // first note on the next update()
}

void Buzzer::update(uint32_t now) {
  if (!active_) return;
  uint32_t elapsed = now - phaseStart_;
  if (notes_) {  // melody: a note (or rest), then a short gap, then the next note
    if (phase_ == Phase::Note) {
      if (elapsed >= (uint32_t)notes_[noteIndex_].ms - NOTE_GAP_MS) {
        sound(false);
        phase_ = Phase::Gap;
        phaseStart_ = now;
        noteIndex_++;
      }
    } else if (elapsed >= NOTE_GAP_MS) {
      if (noteIndex_ >= noteCount_) {
        notes_ = nullptr;
        active_ = false;
        setFreq(BEEP_FREQ_HZ);
        return;
      }
      const Note &n = notes_[noteIndex_];
      if (n.hz) {
        setFreq(n.hz);
        sound(true);
      }
      phase_ = Phase::Note;
      phaseStart_ = now;
    }
    return;
  }
  if (on_) {
    if (elapsed >= onMs_) {
      sound(false);
      phaseStart_ = now;
      if (remaining_ == 0) active_ = false;
    }
  } else if (elapsed >= offMs_) {
    if (remaining_ == 0) {
      active_ = false;
      return;
    }
    remaining_--;
    sound(true);
    phaseStart_ = now;
  }
}

void Buzzer::click() {
  if (settings.keyClicks) beep(1, 30, 0);
}

void Buzzer::playEndMelody() {
  melody(FUR_ELISE, sizeof(FUR_ELISE) / sizeof(FUR_ELISE[0]));
  full_ = true;
}

// A random carol, never the same one twice in a row.
void Buzzer::playCarol() {
  static uint8_t last = NUM_CAROLS;  // none yet
  uint8_t i = esp_random() % NUM_CAROLS;
  if (i == last) i = (i + 1 + esp_random() % (NUM_CAROLS - 1)) % NUM_CAROLS;
  last = i;
  Log.printf("[%7lu] buzzer: carol \"%s\"\n", millis(), CAROLS[i].name);
  melody(CAROLS[i].notes, CAROLS[i].count);
  full_ = true;
}

void Buzzer::done() {
  if (settings.christmas) {  // wins over the melody egg (issue #19)
    playCarol();
  } else if (eggs.melody) {
    playEndMelody();
  } else {
    beep(3, 1000, 150);
    full_ = true;
  }
}
