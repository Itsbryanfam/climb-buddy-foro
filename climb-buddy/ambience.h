#pragma once

#include <math.h>
#include "anim.h"
#include "layout.h"

struct Mask {
  int w;
  int h;
  const char *rows[3];
};

struct Mark {
  const Mask *mask;
  int x;
  int y;
  uint16_t ink;
  uint16_t soft;
};

int roundToInt(float v) {
  return (int)floorf(v + 0.5f);
}

const uint32_t kDustyLoopMs = 12000;
const Mask kHawkFlat = {7, 2, {"##...##", "..###.."}};
const Mask kHawkBankLeft = {7, 3, {".....##", "..###..", "##....."}};
const Mask kHawkBankRight = {7, 3, {"##.....", "..###..", ".....##"}};

Mark dustyHawk(int i, int t) {
  float turn = 6.2831853f * t / kDustyLoopMs;
  float across = cosf(turn);
  const Mask *mask = across > 0.85f ? &kHawkBankLeft : across < -0.85f ? &kHawkBankRight : &kHawkFlat;
  return {mask, 64 + roundToInt(20.0f * across) - 3, kSceneTop + 15 + roundToInt(5.0f * sinf(turn)), rgb565(29, 22, 26), 0};
}

const uint32_t kKipLoopMs = 20000;
const int kKipFlightMs = 6500;
const Mask kWingsUp = {5, 2, {"#...#", ".#.#."}};
const Mask kWingsLevel = {5, 2, {"##.##", "..#.."}};
const Mask kWingsDown = {5, 2, {".###.", "#...#"}};

Mark kipBird(int i, int t) {
  int flown = t - 1000 - i * 450;
  if (flown < 0 || flown >= kKipFlightMs) {
    return {};
  }
  int beat = (flown + i * 130) % 1800;
  const Mask *strokes[] = {&kWingsUp, &kWingsLevel, &kWingsDown, &kWingsLevel};
  bool gliding = beat >= 1200;
  const Mask *mask = gliding ? &kWingsLevel : strokes[(beat / 70) % 4];
  int x = -6 + 140 * flown / kKipFlightMs;
  return {mask, x, kSceneTop + 62 + i * 3 + (gliding ? 1 : 0), rgb565(63, 60, 66), 0};
}

const uint32_t kCraggyLoopMs = 18000;
const int kMotes = 5;
const Mask kMote = {1, 1, {"#"}};
const Mask kGlint = {3, 3, {".+.", "+#+", ".+."}};

Mark craggyMote(int i, int t) {
  const int lane[] = {-1, 5, -6, 2, -3};
  const int glintAt[] = {5200, 11800, 2600, 15400, 8700};
  int u = (t + i * (int)(kCraggyLoopMs / kMotes)) % kCraggyLoopMs;
  int y = 8 + 44 * u / kCraggyLoopMs;
  int x = 121 + y * 8 / 15 + lane[i] + roundToInt(2.0f * sinf(6.2831853f * u / 4500.0f + i));
  uint16_t pale = rgb565(239, 237, 151);
  uint16_t white = rgb565(251, 247, 255);
  int since = u - glintAt[i];
  if (since >= 80 && since < 220) {
    return {&kGlint, x - 1, kSceneTop + y - 1, white, pale};
  }
  return {&kMote, x, kSceneTop + y, since >= 0 && since < 300 ? white : pale, 0};
}

const uint32_t kMomoLoopMs = 24000;
const Mask kGullGlide = {7, 2, {".##.##.", "#..#..#"}};
const Mask kGullUp = {7, 3, {"#.....#", ".##.##.", "...#..."}};

Mark momoGull(int i, int t) {
  const int cx[] = {34, 42};
  const int cy[] = {60, 68};
  const int rx[] = {24, 16};
  const int ry[] = {5, 4};
  const int laps[] = {1, -2};
  float turn = 6.2831853f * laps[i] * t / kMomoLoopMs + i * 2.0f;
  int x = cx[i] + roundToInt(rx[i] * cosf(turn)) - 3;
  int y = kSceneTop + cy[i] + roundToInt(ry[i] * sinf(turn));
  int beat = (t + i * 2900) % 6000;
  if (beat < 600 && beat % 300 < 150) {
    return {&kGullUp, x, y - 1, rgb565(45, 95, 94), 0};
  }
  return {&kGullGlide, x, y, rgb565(45, 95, 94), 0};
}

struct Ambience {
  uint32_t loopMs;
  int marks;
  Mark (*mark)(int i, int t);
  bool behindRock;
};
