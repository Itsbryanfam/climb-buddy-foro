#pragma once

// A serial trace for a real Core2, at 115200 baud: paint times, memory, the
// loop task's stack, touches, logs, and saves. Define CLIMB_BUDDY_TRACE to
// turn it on. Off, every trace call compiles to nothing.

#include <Preferences.h>

#ifdef CLIMB_BUDDY_TRACE

#include <Arduino.h>
#include <stdarg.h>

struct TraceSecond {
  uint32_t since;
  uint32_t loops;
  uint32_t paints;
  uint32_t rects;
  uint32_t pixels;
  uint32_t slowestUs;
};

TraceSecond traceSecond = {};
uint32_t traceLoopFrom = 0;
uint32_t tracePaintFrom = 0;
uint32_t traceTouchAt = 0;
bool traceTouchOpen = false;

void traceLine(const char *format, ...) {
  char line[128];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  Serial.printf("cb %u %s\n", (unsigned)millis(), line);
}

void traceBoot(const void *canvasPixels) {
  // Without a TX buffer, a burst of lines blocks the loop while 115200 baud drains it.
  Serial.setTxBufferSize(1024);
  Serial.begin(115200);
  traceLine("boot board=%s heap=%u psram=%u psram_free=%u canvas=%s stack=%u", ARDUINO_BOARD,
            (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFreePsram(),
            !canvasPixels ? "none" : esp_ptr_external_ram(canvasPixels) ? "psram" : "ram", (unsigned)getArduinoLoopTaskStackSize());
  traceSecond.since = millis();
}

void traceLoop() {
  traceLoopFrom = micros();
  TraceSecond &s = traceSecond;
  s.loops += 1;
  uint32_t ms = millis() - s.since;
  if (ms < 1000) {
    return;
  }
  traceLine("sec paints=%u rects=%u px=%u slowest_us=%u loop_us=%u heap=%u stack_free=%u", (unsigned)s.paints,
            (unsigned)s.rects, (unsigned)s.pixels, (unsigned)s.slowestUs, (unsigned)(ms * 1000 / s.loops),
            (unsigned)ESP.getFreeHeap(), (unsigned)uxTaskGetStackHighWaterMark(NULL));
  s = {};
  s.since = millis();
}

void tracePaintStart() {
  tracePaintFrom = micros();
}

void tracePushed(int pixels) {
  traceSecond.rects += 1;
  traceSecond.pixels += pixels;
}

void tracePaintEnd() {
  uint32_t us = micros() - tracePaintFrom;
  traceSecond.paints += 1;
  if (us > traceSecond.slowestUs) {
    traceSecond.slowestUs = us;
  }
  if (traceTouchOpen) {
    traceTouchOpen = false;
    traceLine("drawn us=%u", (unsigned)(micros() - traceTouchAt));
  }
}

// The next paint reports how long after the start of this loop, which read the touch, it finished.
void traceTouched() {
  traceTouchAt = traceLoopFrom;
  traceTouchOpen = true;
}

// Reads each key before writing it to count the keys a save changes, and times only the writes.
class TracedPreferences : public Preferences {
 public:
  size_t putInt(const char *key, int32_t value) {
    changed += !isKey(key) || getInt(key) != value;
    uint32_t from = micros();
    size_t wrote = Preferences::putInt(key, value);
    writeUs += micros() - from;
    return wrote;
  }
  size_t putUChar(const char *key, uint8_t value) {
    changed += !isKey(key) || getUChar(key) != value;
    uint32_t from = micros();
    size_t wrote = Preferences::putUChar(key, value);
    writeUs += micros() - from;
    return wrote;
  }
  size_t putBytes(const char *key, const void *value, size_t len) {
    static uint8_t old[512];
    changed += len > sizeof(old) || !isKey(key) || getBytes(key, old, sizeof(old)) != len || memcmp(old, value, len) != 0;
    uint32_t from = micros();
    size_t wrote = Preferences::putBytes(key, value, len);
    writeUs += micros() - from;
    return wrote;
  }
  void end() {
    Preferences::end();
    traceLine("nvs keys=%d us=%u", changed, (unsigned)writeUs);
  }

 private:
  int changed = 0;
  uint32_t writeUs = 0;
};

#else

#define traceLine(...)
#define traceBoot(...)
#define traceLoop(...)
#define tracePaintStart(...)
#define tracePushed(...)
#define tracePaintEnd(...)
using TracedPreferences = Preferences;

#endif
