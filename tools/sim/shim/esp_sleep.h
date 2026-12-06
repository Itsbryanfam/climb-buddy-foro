// Host stand-in for ESP-IDF's esp_sleep.h, used only by tools/sim.
//
// The causes keep their ESP32 values. The sim's M5.Power.lightSleep() wakes
// on a touch as ext0, the Core2's touch interrupt on GPIO39, on its timer, or
// on both when the finger lands in the ms the timer runs out.
#pragma once

#include <cstdint>

typedef enum
{
  ESP_SLEEP_WAKEUP_UNDEFINED,
  ESP_SLEEP_WAKEUP_ALL,
  ESP_SLEEP_WAKEUP_EXT0,
  ESP_SLEEP_WAKEUP_EXT1,
  ESP_SLEEP_WAKEUP_TIMER,
  ESP_SLEEP_WAKEUP_TOUCHPAD,
  ESP_SLEEP_WAKEUP_ULP,
  ESP_SLEEP_WAKEUP_GPIO,
} esp_sleep_source_t;
typedef esp_sleep_source_t esp_sleep_wakeup_cause_t;

namespace sim
{
  // A bit for each cause of the last wake, BIT(cause) as ESP-IDF sets them.
  extern uint32_t wakeCauses;
}

inline uint32_t esp_sleep_get_wakeup_causes(void) { return sim::wakeCauses; }

// One cause, picked as ESP-IDF v5.5.4's sleep_modes.c picks it: the timer
// before GPIO before ext0, so a touch in the timer's ms reads as the timer.
inline esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause(void)
{
  const esp_sleep_wakeup_cause_t order[] = {ESP_SLEEP_WAKEUP_TIMER, ESP_SLEEP_WAKEUP_GPIO, ESP_SLEEP_WAKEUP_EXT0};
  for (esp_sleep_wakeup_cause_t cause : order)
  {
    if (sim::wakeCauses & (1u << cause)) { return cause; }
  }
  return ESP_SLEEP_WAKEUP_UNDEFINED;
}
