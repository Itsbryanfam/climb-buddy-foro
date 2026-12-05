#pragma once

// Presence: how the board keeps a climber company through the day. Left
// alone, the screen dims and then sleeps. At night the climber's place goes
// dark and the climber sleeps.
// play.h includes this just before the play scene, so the marks here can use
// the scene's geometry and drawing.

#include <M5Unified.h>
#include "switches.h"

// Awake and Dim show the scene. Asleep turns the display off and light-sleeps
// the board until a touch.
enum class Presence : uint8_t { Awake, Dim, Asleep };

// From the last touch.
const uint32_t kDimAfterMs = 60000;
const uint32_t kSleepAfterMs = 90000;

// Night runs from 21:00 to 07:00. A log in those hours is a night climb.
const int kNightFrom = 21;
const int kNightUntil = 7;

bool nightHour(int hour) {
  return hour >= kNightFrom || hour < kNightUntil;
}

// Backlight levels for M5.Display.setBrightness(). 127 is the level M5GFX
// sets at boot. The night screen glows at half that, and a dimmed screen
// keeps a third of its light.
const uint8_t kLightDay = 127;
const uint8_t kLightNight = 64;
const uint8_t kDimDivisor = 3;

uint8_t lightFor(Presence presence, bool night) {
  uint8_t full = night ? kLightNight : kLightDay;
  return presence == Presence::Dim ? full / kDimDivisor : full;
}

// Each place after dark, and the frame each climber sleeps in. A build
// without night leaves the art out of flash.
#ifndef CLIMB_BUDDY_NO_NIGHT
#include "generated/night_art.h"
const uint16_t *const kNightPlaces[kCharacterCount] = {dusty_bg_night, kip_bg_night, craggy_bg_night, momo_bg_night};
const ArtClip kSleeping[kCharacterCount] = {
  {dusty_fr_sleep, dusty_n_sleep, 0},
  {kip_fr_sleep, kip_n_sleep, 0},
  {craggy_fr_sleep, craggy_n_sleep, 0},
  {momo_fr_sleep, momo_n_sleep, 0},
};
#else
const uint16_t *const kNightPlaces[kCharacterCount] = {};
const ArtClip kSleeping[kCharacterCount] = {};
#endif

// A sleeping climber rises a pixel and settles, once per breath.
const uint32_t kBreathMs = 1600;
