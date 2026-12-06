// Host stand-in for ESP-IDF's esp_sleep.h, used only by tools/sim.
//
// The causes keep their ESP32 values. The sim's M5.Power.lightSleep() wakes
// on a touch as ext0, the Core2's touch interrupt on GPIO39, or on its timer.
#pragma once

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
  extern esp_sleep_wakeup_cause_t wakeCause;
}

inline esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause(void) { return sim::wakeCause; }
