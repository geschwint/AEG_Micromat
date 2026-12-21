#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// One lock for the shared I2C bus (touch 0x15, IMU 0x6B, RTC 0x51), held for a whole
// transaction: write + requestFrom + every Wire.read(). Wire's own lock isn't enough:
// requestFrom() gives it back as soon as the transfer ends, and read() then copies from
// Wire's shared receive buffer, which another task's transaction can overwrite in between.
// The IMU task (core 0) and loop() (core 1: touch every 30 ms, RTC 4x a second) did that:
// the IMU got touch/RTC bytes or 0xFF as samples (issue #11). Recursive, so a locked
// helper may call another. Every I2C access in this sketch must take it:
//   { I2cLock lock; Wire.beginTransmission(..); ...; Wire.read(); }
extern SemaphoreHandle_t i2cBusMutex;

class I2cLock {
public:
  I2cLock() { xSemaphoreTakeRecursive(i2cBusMutex, portMAX_DELAY); }
  ~I2cLock() { xSemaphoreGiveRecursive(i2cBusMutex); }
  I2cLock(const I2cLock &) = delete;
  I2cLock &operator=(const I2cLock &) = delete;
};
