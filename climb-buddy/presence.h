#pragma once

// Presence: how the board keeps a climber company through the day. Left
// alone, the screen dims and then sleeps. play.h includes this just before
// the play scene, so the marks here can use the scene's geometry and drawing.

#include <M5Unified.h>
#include "switches.h"

// Awake and Dim show the scene. Asleep turns the display off and light-sleeps
// the board until a touch.
enum class Presence : uint8_t { Awake, Dim, Asleep };

// From the last touch.
const uint32_t kDimAfterMs = 60000;
const uint32_t kSleepAfterMs = 90000;

// Backlight levels for M5.Display.setBrightness(). 127 is the level M5GFX
// sets at boot. A dimmed screen keeps a third of its light.
const uint8_t kLightDay = 127;
const uint8_t kDimDivisor = 3;

uint8_t lightFor(Presence presence) {
  return presence == Presence::Dim ? kLightDay / kDimDivisor : kLightDay;
}
