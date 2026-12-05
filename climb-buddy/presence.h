#pragma once

// Presence: how the board keeps a climber company through the day. Left
// alone, the screen dims and then sleeps. At night the climber's place goes
// dark and the climber sleeps, and a climb after dark wears a headlamp.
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

// The headlamp a climber wears on a night climb. Each picture fits art that
// faces its way as stored, and drawAccessory mirrors it with the actor.
struct LampPicture {
  Accessory art;
  AccessoryAnchor pin;
  // The pixel the light leaves from.
  uint8_t lensX;
  uint8_t lensY;
};

const int kLampSideW = 7;
const int kLampSideH = 5;
const int kLampFrontW = 7;
const int kLampFrontH = 6;
// k outline, h the lit top of the housing, m the housing, L lens, W the
// bright middle of a lens seen head on, s the strap across the head.
const char *const kLampSideRows[kLampSideH] = {
  ".kkkk..",
  "khhhhk.",
  "kmmmmkL",
  "kkkkkk.",
  "sssssss",
};
const char *const kLampFrontRows[kLampFrontH] = {
  "..kkk..",
  ".kLLLk.",
  "khLWLhk",
  ".kLLLk.",
  "..kkk..",
  "sssssss",
};

uint16_t lampInk(char c) {
  switch (c) {
    case 'k': return rgb565(24, 24, 32);
    case 'h': return rgb565(124, 130, 152);
    case 'm': return rgb565(70, 74, 92);
    case 'L': return rgb565(255, 236, 150);
    case 'W': return rgb565(255, 255, 235);
    default: return rgb565(56, 150, 168);
  }
}

// Into the art arrays' format: byte-swapped words, kClear where '.'.
void paintLamp(uint16_t *out, const char *const *rows, int w, int h, bool mirror) {
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      char c = rows[y][mirror ? w - 1 - x : x];
      uint16_t ink = lampInk(c);
      out[y * w + x] = c == '.' ? kClear : (uint16_t)((ink >> 8) | (ink << 8));
    }
  }
}

const LampPicture &lampPicture(Facing drawn) {
  static uint16_t right[kLampSideW * kLampSideH];
  static uint16_t left[kLampSideW * kLampSideH];
  static uint16_t front[kLampFrontW * kLampFrontH];
  static bool painted = false;
  if (!painted) {
    paintLamp(right, kLampSideRows, kLampSideW, kLampSideH, false);
    paintLamp(left, kLampSideRows, kLampSideW, kLampSideH, true);
    paintLamp(front, kLampFrontRows, kLampFrontW, kLampFrontH, false);
    painted = true;
  }
  // The strap crosses the head a pixel below its top, and a side lamp sits
  // toward the face.
  static const LampPicture pictures[3] = {
    {{left, kLampSideW, kLampSideH}, {4, 3}, 0, 2},
    {{front, kLampFrontW, kLampFrontH}, {3, 4}, 3, 2},
    {{right, kLampSideW, kLampSideH}, {2, 3}, 6, 2},
  };
  return pictures[(int)drawn + 1];
}

struct Lamp {
  bool on;
};

const LampPicture &wornLamp(const Actor &actor) {
  return lampPicture(actor.frame->facing);
}

Rect lampRect(const Lamp &lamp, const Actor &actor) {
  if (!lamp.on || !actor.frame) {
    return kNoRect;
  }
  const LampPicture &picture = wornLamp(actor);
  return accessoryRect(picture.art, actor, picture.pin);
}

void lampLens(const Actor &actor, int &x, int &y) {
  const LampPicture &picture = wornLamp(actor);
  Rect r = accessoryRect(picture.art, actor, picture.pin);
  x = r.x + (actor.flip ? picture.art.w - 1 - picture.lensX : picture.lensX);
  y = r.y + picture.lensY;
}

// Facing left or right the light is a cone that tips a little toward the
// ground. Facing out of the screen it is a glow around the lens.
const int kBeamLength = 64;
const int kGlowRadius = 13;
const uint16_t kLampLight = rgb565(255, 240, 190);

int beamHalf(int along) {
  return 1 + along / 4;
}

int beamDrop(int along) {
  return along / 6;
}

Rect beamRect(const Lamp &lamp, const Actor &actor) {
  if (!lamp.on || !actor.frame) {
    return kNoRect;
  }
  int x, y;
  lampLens(actor, x, y);
  Facing facing = shownFacing(actor);
  if (facing == Facing::Front) {
    return {x - kGlowRadius, y - kGlowRadius, 2 * kGlowRadius + 1, 2 * kGlowRadius + 1};
  }
  int half = beamHalf(kBeamLength);
  int left = facing == Facing::Right ? x + 1 : x - kBeamLength;
  return {left, y - half, kBeamLength, 2 * half + beamDrop(kBeamLength) + 1};
}

void glowDisc(M5Canvas &canvas, int cx, int cy, int radius, uint8_t alpha) {
  for (int dy = -radius; dy <= radius; dy++) {
    int half = (int)sqrtf((float)(radius * radius - dy * dy));
    canvas.fillRectAlpha(cx - half, cy + dy, 2 * half + 1, 1, alpha, kLampLight);
  }
}

void drawBeam(M5Canvas &canvas, const Lamp &lamp, const Actor &actor) {
  if (!meetsClip(canvas, beamRect(lamp, actor))) {
    return;
  }
  int x, y;
  lampLens(actor, x, y);
  Facing facing = shownFacing(actor);
  if (facing == Facing::Front) {
    glowDisc(canvas, x, y, kGlowRadius, 34);
    glowDisc(canvas, x, y, kGlowRadius * 2 / 3, 44);
    glowDisc(canvas, x, y, kGlowRadius / 3, 64);
    return;
  }
  int step = facing == Facing::Right ? 1 : -1;
  for (int along = 1; along <= kBeamLength; along++) {
    int fade = kBeamLength - along;
    int half = beamHalf(along);
    int middle = y + beamDrop(along);
    int col = x + step * along;
    canvas.fillRectAlpha(col, middle - half, 1, 2 * half + 1, (uint8_t)(80 * fade / kBeamLength), kLampLight);
    canvas.fillRectAlpha(col, middle - half / 3, 1, 2 * (half / 3) + 1, (uint8_t)(56 * fade / kBeamLength), kLampLight);
  }
}

void drawLamp(M5Canvas &canvas, const Lamp &lamp, const Actor &actor) {
  if (!lamp.on || !actor.frame) {
    return;
  }
  const LampPicture &picture = wornLamp(actor);
  drawAccessory(canvas, picture.art, actor, picture.pin);
}
