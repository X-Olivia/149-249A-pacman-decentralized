#pragma once
#include <Arduino.h>

// 1: send CAM:/UWB: lines to the USB Serial Monitor, 0: to the Pololu (Serial1)
#define DEBUG_TO_SERIAL_MONITOR 0
#if DEBUG_TO_SERIAL_MONITOR
  #define ROBOT_OUT Serial
#else
  #define ROBOT_OUT Serial1
#endif

inline SemaphoreHandle_t robot_out_mutex = xSemaphoreCreateMutex();

#define ROBOT_PRINTF(...)                              \
  do {                                                 \
    xSemaphoreTake(robot_out_mutex, portMAX_DELAY);    \
    ROBOT_OUT.printf(__VA_ARGS__);                     \
    xSemaphoreGive(robot_out_mutex);                   \
  } while (0)
