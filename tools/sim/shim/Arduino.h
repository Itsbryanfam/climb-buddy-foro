// Host stand-in for the parts of the ESP32 Arduino core that climb-buddy/trace.h uses, used only by tools/sim.
//
// Serial prints to stderr. micros() reads the host clock, so paint times show which paints cost more,
// not how long the Core2 takes. The heap, PSRAM, and stack queries have nothing to measure here and return 0.
#pragma once

#include <chrono>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#define ARDUINO_BOARD "sim"

uint32_t millis(void);

inline uint32_t micros(void)
{
  using namespace std::chrono;
  return (uint32_t)duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

struct HostSerial
{
  size_t setTxBufferSize(size_t size) { return size; }
  void begin(unsigned long) {}
  size_t printf(const char *format, ...)
  {
    va_list args;
    va_start(args, format);
    int n = vfprintf(stderr, format, args);
    va_end(args);
    return n < 0 ? 0 : (size_t)n;
  }
};
inline HostSerial Serial;

struct HostEsp
{
  uint32_t getFreeHeap(void) { return 0; }
  uint32_t getPsramSize(void) { return 0; }
  uint32_t getFreePsram(void) { return 0; }
};
inline HostEsp ESP;

inline size_t getArduinoLoopTaskStackSize(void) { return 0; }
inline unsigned uxTaskGetStackHighWaterMark(void *) { return 0; }
inline bool esp_ptr_external_ram(const void *) { return false; }
