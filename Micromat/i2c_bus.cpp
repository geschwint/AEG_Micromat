#include "i2c_bus.h"

// Created during static initialisation (FreeRTOS allows that before the scheduler
// starts), so it exists before setup() and before any task can use the bus.
SemaphoreHandle_t i2cBusMutex = xSemaphoreCreateRecursiveMutex();
