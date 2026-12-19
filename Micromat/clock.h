// Wall clock from the PCF85063A RTC (I2C 0x51). The RTC holds UTC; local time
// comes from LOCAL_TZ. update() re-reads the RTC a few times per second.
#pragma once
#include <Arduino.h>
#include <time.h>

class Clock {
public:
  void begin();  // Wire must already be started
  void update(uint32_t now);
  bool valid() const { return valid_; }  // RTC answered and its time is trustworthy
  const struct tm &local() const { return local_; }
  bool setUtc(const char *text);  // "YYYY-MM-DD HH:MM:SS"
  bool setUtcEpoch(time_t t);     // e.g. from NTP
  bool setLocalTime(int hour, int minute);  // today's date kept, seconds = 0
  // True once after the RTC lost its time while running (WifiTime then syncs at once).
  bool takeSyncRequest() {
    bool r = syncRequest_;
    syncRequest_ = false;
    return r;
  }
  uint32_t restores() const { return restores_; }

private:
  bool writeUtc(const struct tm &utc);
  void setLocal(time_t epoch);
  time_t estimate(uint32_t now) const { return goodEpoch_ + (time_t)((now - goodAt_) / 1000); }
  bool valid_ = false;
  struct tm local_ = {};
  uint32_t lastRead_ = 0;
  // Last trustworthy reading, to restore the RTC after interference (see update()).
  bool haveGood_ = false;
  time_t goodEpoch_ = 0;
  uint32_t goodAt_ = 0;
  uint8_t badReads_ = 0;
  bool lostLogged_ = false;
  bool syncRequest_ = false;
  uint32_t restores_ = 0;
  uint32_t lastRestoreAt_ = 0;
};
