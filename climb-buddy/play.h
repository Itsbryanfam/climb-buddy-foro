#pragma once

// Draws the climber on the painted background, the bars, the panels,
// and the select screen. Where the climber stands comes from motion.h.
// Each paint describes the screen as a Scene, compares it with the Scene
// already on the panel, and redraws and sends only the rects that differ.

#include <math.h>
#include <M5Unified.h>
#include "characters.h"
#include "day.h"
#include "motion.h"
#include "generated/ui_art.h"
#include "generated/select_art.h"
#include "generated/press_start_2p.h"

const int kScreenW = 320;
const int kScreenH = 240;
const int kSceneTop = 20;
const int kButtonY = 200;

const int kOverlayNone = 0;
const int kOverlayLog = 1;
const int kOverlaySummary = 2;
const int kOverlayClock = 3;

// One panel size for the log, the summary, and the clock. play.h and the
// sketch both use these numbers.
const int kPanelX = 16;
const int kPanelY = 20;
const int kPanelW = 288;
const int kPanelH = 180;
// The log sheet: "LOG" and the day's total on top, then four activity
// tiles in two rows and SESSION, CLIMBER, CLOCK under them. Tiles sit 4px
// apart and 4px inside the border, and every one is at least 36px tall.
const int kTileGap = 4;
const int kTileTop = kPanelY + kPanelSlice + 22;
const int kWorkTileW = 128;
const int kWorkTileH = 44;
const int kToolTileW = 84;
const int kToolTileH = 38;
const int kLogTiles = 7;
// Set-clock screen. Six fields in two columns, each with a 40px - and +.
// Left column is the date (month, day, year). Right column is the time
// (hour, minute, AM/PM). SAVE sits under them.
// Control ids: 1..6 are minus, 7..12 are plus, kClockSave is the save button.
// Field numbers stay 0 hour, 1 minute, 2 AM/PM, 3 month, 4 day, 5 year.
const int kClockRows = 3;
const int kClockBtn = 40;
const int kClockGap = 8;
const int kClockColW = 130;
const int kClockSave = 13;
const int kClockCancel = 14;

struct Rect {
  int x;
  int y;
  int w;
  int h;
};

const Rect kNoRect = {0, 0, 0, 0};
const Rect kWholeScreen = {0, 0, kScreenW, kScreenH};
const Rect kStatusRect = {0, 0, kScreenW, kSceneTop};
const Rect kSceneRect = {0, kSceneTop, kScreenW, kButtonY - kSceneTop};
const Rect kButtonRect = {0, kButtonY, kScreenW, kScreenH - kButtonY};
const Rect kPanelRect = {kPanelX, kPanelY, kPanelW, kPanelH};

bool rectEmpty(const Rect &r) {
  return r.w <= 0 || r.h <= 0;
}

Rect clipRect(const Rect &r, const Rect &to) {
  int x0 = r.x > to.x ? r.x : to.x;
  int y0 = r.y > to.y ? r.y : to.y;
  int x1 = r.x + r.w < to.x + to.w ? r.x + r.w : to.x + to.w;
  int y1 = r.y + r.h < to.y + to.h ? r.y + r.h : to.y + to.h;
  if (x1 <= x0 || y1 <= y0) {
    return kNoRect;
  }
  return {x0, y0, x1 - x0, y1 - y0};
}

Rect unionRect(const Rect &a, const Rect &b) {
  if (rectEmpty(a)) {
    return b;
  }
  if (rectEmpty(b)) {
    return a;
  }
  int x0 = a.x < b.x ? a.x : b.x;
  int y0 = a.y < b.y ? a.y : b.y;
  int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
  int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
  return {x0, y0, x1 - x0, y1 - y0};
}

// True when r reaches into the canvas clip, so drawing there can change a pixel.
bool meetsClip(M5Canvas &canvas, const Rect &r) {
  int32_t x, y, w, h;
  canvas.getClipRect(&x, &y, &w, &h);
  return !rectEmpty(clipRect(r, {x, y, w, h}));
}

const char *kMonthNames[] = {
  "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
  "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};

const uint16_t kInk = rgb565(24, 28, 38);
const uint16_t kPaper = rgb565(236, 236, 226);
const uint16_t kName = rgb565(255, 214, 120);
const uint16_t kTrack = rgb565(60, 64, 78);
const uint16_t kButton = rgb565(44, 50, 66);
const uint16_t kAttempt = rgb565(90, 150, 230);
const uint16_t kSend = rgb565(90, 200, 120);

// The generated art arrays are byte-swapped RGB565, the canvas's own
// rgb565_2Byte order. With setSwapBytes left false, pushImage reads a
// uint16_t pointer as swap565_t and copies each word unconverted, and it
// compares kClear with the raw words. fillRect, lines, and text take plain
// rgb565() colors and convert them once per call.
void blitSprite(M5Canvas &canvas, const uint16_t *pixels, int x, int y, bool flip) {
  if (!flip) {
    canvas.pushImage(x, y, kSpriteW, kSpriteH, pixels, kClear);
    return;
  }
  uint16_t mirrored[kSpriteW];
  for (int row = 0; row < kSpriteH; row++) {
    const uint16_t *src = pixels + row * kSpriteW;
    for (int col = 0; col < kSpriteW; col++) {
      mirrored[col] = src[kSpriteW - 1 - col];
    }
    canvas.pushImage(x, y + row, kSpriteW, 1, mirrored, kClear);
  }
}

// A climber frame and the screen spot of its top-left corner. frame is
// null when there is no climber.
struct Actor {
  const ArtFrame *frame;
  int x;
  int y;
  bool flip;
};

Actor placeActor(const ArtFrame &frame, int centerX, int anchorY, bool flip, bool hang) {
  int top = hang ? anchorY - frame.top : anchorY - kSpriteH;
  return {&frame, centerX - (kSpriteW / 2), kSceneTop + top, flip};
}

Actor stepActor(const Step &step, uint32_t now) {
  return placeActor(clipFrame(*step.clip, now), step.x, step.y, step.flip, step.hang);
}

// Poses change on the tick. The spot slides from this step's spot to the
// next one's over the tick, `part` ms in.
Actor scriptActor(const Step &step, const Step &next, int part, uint32_t now) {
  Actor from = stepActor(step, now);
  Actor to = stepActor(next, now);
  return {from.frame, mix(from.x, to.x, part, kTickMs), mix(from.y, to.y, part, kTickMs), from.flip};
}

// The box round the frame's opaque pixels on screen, mirrored when flipped.
Rect actorRect(const Actor &actor) {
  if (!actor.frame) {
    return kNoRect;
  }
  const ArtFrame &f = *actor.frame;
  int left = actor.flip ? kSpriteW - 1 - f.right : f.left;
  return {actor.x + left, actor.y + f.top, f.right - f.left + 1, f.bottom - f.top + 1};
}

// Where a tap pets the climber: its drawn pixels, grown around their center
// to at least a fingertip, since Kip's goat is only 25x28.
const int kPetMinPx = 48;

Rect petRect(const Actor &actor) {
  Rect r = actorRect(actor);
  if (rectEmpty(r)) {
    return r;
  }
  int w = r.w < kPetMinPx ? kPetMinPx : r.w;
  int h = r.h < kPetMinPx ? kPetMinPx : r.h;
  return {r.x + r.w / 2 - w / 2, r.y + r.h / 2 - h / 2, w, h};
}

// A heart, confetti, rain, a zzz, the shadow, landing dust, or a place's
// ambience, in screen coordinates. t is the ms since the cheer began for
// confetti, the ms into the rain loop, the zzz bob, how high the shadow's
// feet are, the ms since the dust's feet landed, or the ms into the place's
// ambience loop. An effect that is off is all zero, so it compares equal to
// any other effect that is off.
struct Effect {
  bool on;
  int x;
  int y;
  int t;
};

// Feet this far above the ground cast no shadow.
const int kShadowRise = 24;

// Half the width of a shadow under feet `lift` px up: halfW on the ground,
// shrinking to half that as the shadow fades out.
int shadowHalf(int halfW, int lift) {
  return halfW * (2 * kShadowRise - lift) / (2 * kShadowRise);
}

Rect shadowRect(const Effect &shadow, int halfW) {
  if (!shadow.on) {
    return kNoRect;
  }
  int half = shadowHalf(halfW, shadow.t);
  return {shadow.x - half, shadow.y - 1, 2 * half, 6};
}

// A soft dark ellipse from the row above y, the soles' row, to four rows
// below it, centered on x: a lighter rim round a darker core, both smaller
// and lighter the higher the feet. Each pixel is blended once, and only
// when the shadow reaches into the clip.
void drawShadow(M5Canvas &canvas, const Effect &shadow, int halfW) {
  int32_t cx, cy, cw, ch;
  canvas.getClipRect(&cx, &cy, &cw, &ch);
  if (rectEmpty(clipRect(shadowRect(shadow, halfW), {cx, cy, cw, ch}))) {
    return;
  }
  const uint8_t rim[] = {9, 14, 16, 16, 14, 9};
  const uint8_t core[] = {0, 8, 11, 11, 8, 0};
  uint16_t shade = rgb565(28, 18, 8);
  int half = shadowHalf(halfW, shadow.t);
  int fade = kShadowRise - shadow.t;
  int light = 120 * fade / kShadowRise;
  int dark = light + (72 * fade / kShadowRise) * (255 - light) / 255;
  for (int row = 0; row < 6; row++) {
    int outer = half * rim[row] / 16;
    int inner = half * core[row] / 16;
    int y = shadow.y - 1 + row;
    canvas.fillRectAlpha(shadow.x - outer, y, outer - inner, 1, light, shade);
    canvas.fillRectAlpha(shadow.x + inner, y, outer - inner, 1, light, shade);
    if (inner > 0) {
      canvas.fillRectAlpha(shadow.x - inner, y, 2 * inner, 1, dark, shade);
    }
  }
}

// The shadow under feet `lift` px above `ground`, a screen row, with
// `shown` of kTickMs of it faded in. Fading counts as rising, so the
// shadow shrinks as it goes. Off when it would not show.
Effect shadowAt(int x, int ground, int lift, int shown) {
  int rise = (lift > 0 ? lift : 0) + kShadowRise * (kTickMs - shown) / kTickMs;
  if (rise >= kShadowRise) {
    return {};
  }
  return {true, x, ground, rise};
}

// The screen row of the soles of a step standing on its ground.
int groundRow(const Step &step, uint32_t now) {
  return kSceneTop + step.ground - kSpriteH + clipFrame(*step.clip, now).bottom;
}

// The shadow under a script `part` ms into the tick from `step` to `next`.
// Over level ground it slides along. It fades out as the feet leave the
// ground and in as they land, and a step onto another ledge does both, so
// it never slides up a wall.
Effect scriptShadow(const Step &step, const Step &next, const Actor &actor, int part, uint32_t now) {
  bool from = step.ground >= 0;
  bool to = next.ground >= 0;
  int x = actor.x + kSpriteW / 2;
  int feet = actor.y + actor.frame->bottom;
  if (sameGround(step, next)) {
    int ground = mix(groundRow(step, now), groundRow(next, now), part, kTickMs);
    return shadowAt(x, ground, ground - feet, kTickMs);
  }
  if (from && to) {
    if (part < kTickMs / 2) {
      return shadowAt(x, groundRow(step, now), 0, kTickMs - 2 * part);
    }
    return shadowAt(x, groundRow(next, now), 0, 2 * part - kTickMs);
  }
  if (from) {
    int ground = groundRow(step, now);
    return shadowAt(x, ground, ground - feet, kTickMs - part);
  }
  if (to) {
    int ground = groundRow(next, now);
    return shadowAt(x, ground, ground - feet, part);
  }
  return {};
}

const int kDustMs = 300;
const int kDustMotes = 6;

// Mote i of a puff t ms after feet landed at x on screen row y: three
// motes each side flung out from the feet, up, and back down, 2 px across
// until they settle to 1 px for the last third.
Rect dustMote(const Effect &dust, int i, int halfW) {
  const int reach[] = {6, 10, 14};
  const int height[] = {4, 2, 5};
  int rank = i / 2;
  int side = (i % 2) ? 1 : -1;
  int t = dust.t;
  int size = t < 2 * kDustMs / 3 ? 2 : 1;
  int out = halfW / 2 + rank * 2 + reach[rank] * t * (2 * kDustMs - t) / (kDustMs * kDustMs);
  int x = dust.x + side * out - (side < 0 ? size : 0);
  int y = dust.y - size - height[rank] * 4 * t * (kDustMs - t) / (kDustMs * kDustMs);
  return {x, y, size, size};
}

void drawDust(M5Canvas &canvas, const Effect &dust, int halfW) {
  uint16_t light = rgb565(240, 230, 210);
  int alpha = 230 * (kDustMs - dust.t) / kDustMs;
  for (int i = 0; i < kDustMotes; i++) {
    Rect r = dustMote(dust, i, halfW);
    canvas.fillRectAlpha(r.x, r.y, r.w, r.h, alpha, light);
  }
}

// Each mote gets its own rect: where it was and where it is now.
void dustRects(const Effect &was, const Effect &now, int halfW, Rect rects[]) {
  for (int i = 0; i < kDustMotes; i++) {
    Rect before = was.on ? dustMote(was, i, halfW) : kNoRect;
    Rect after = now.on ? dustMote(now, i, halfW) : kNoRect;
    rects[i] = unionRect(before, after);
  }
}

void drawHeart(M5Canvas &canvas, int x, int y) {
  const char *rows[] = {".##.##.", "#######", ".#####.", "..###..", "...#..."};
  uint16_t red = rgb565(240, 80, 110);
  for (int row = 0; row < 5; row++) {
    for (int col = 0; rows[row][col] != 0; col++) {
      if (rows[row][col] == '#') {
        canvas.drawPixel(x + col, y + row, red);
      }
    }
  }
}

Rect heartRect(const Effect &heart) {
  if (!heart.on) {
    return kNoRect;
  }
  return {heart.x, heart.y, 7, 5};
}

const int kConfettiDots = 22;

// Top-left corner of each 2x2 dot, in screen coordinates, t ms into the cheer.
void confettiDots(int centerX, int feetY, int t, int xs[], int ys[]) {
  uint32_t rng = 3;
  for (int i = 0; i < kConfettiDots; i++) {
    rng = rng * 1664525u + 1013904223u;
    int ang = (int)(rng % 140) - 160;
    rng = rng * 1664525u + 1013904223u;
    int speed = 3 + (int)(rng % 3);
    xs[i] = centerX + (ang * speed * t) / (80 * kTickMs);
    ys[i] = kSceneTop + (feetY - 30) + ((ang > 0 ? ang : -ang) * speed * t) / (220 * kTickMs) + (t * t) / (5 * kTickMs * kTickMs);
  }
}

void drawConfetti(M5Canvas &canvas, int centerX, int feetY, int t) {
  uint16_t colors[] = {
    rgb565(255, 214, 90), rgb565(255, 120, 140), rgb565(120, 210, 255),
    rgb565(150, 235, 130), rgb565(255, 255, 255)
  };
  int xs[kConfettiDots];
  int ys[kConfettiDots];
  confettiDots(centerX, feetY, t, xs, ys);
  for (int i = 0; i < kConfettiDots; i++) {
    canvas.fillRect(xs[i], ys[i], 2, 2, colors[i % 5]);
  }
}

// Every dot moves each paint, so each dot gets its own rect: where it was
// and where it is now.
void confettiRects(const Effect &was, const Effect &now, Rect rects[]) {
  int wasX[kConfettiDots];
  int wasY[kConfettiDots];
  int nowX[kConfettiDots];
  int nowY[kConfettiDots];
  confettiDots(was.x, was.y, was.t, wasX, wasY);
  confettiDots(now.x, now.y, now.t, nowX, nowY);
  for (int i = 0; i < kConfettiDots; i++) {
    Rect before = was.on ? Rect{wasX[i], wasY[i], 2, 2} : kNoRect;
    Rect after = now.on ? Rect{nowX[i], nowY[i], 2, 2} : kNoRect;
    rects[i] = unionRect(before, after);
  }
}

const int kRainDrops = 36;
// Each drop falls a whole number of rows per tick and wraps every 190 rows,
// so after 190 ticks every drop is back where it started.
const uint32_t kRainLoopMs = 190 * kTickMs;

// Top of drop i's shade line, t ms into the rain loop.
void rainDrop(int i, int t, int &x, int &y) {
  x = (i * 37 + 11) % 340 - 10;
  y = kSceneTop + (i * 53 + t * (9 + (i % 4)) / kTickMs) % 190 - 6;
}

Rect dropRect(const Effect &rain, int i) {
  if (!rain.on) {
    return kNoRect;
  }
  int x, y;
  rainDrop(i, rain.t, x, y);
  return {x - 2, y, 4, 7};
}

// Each paint redraws one small rect per drop, so only the drops that reach
// into the clip are drawn.
void drawRain(M5Canvas &canvas, int t) {
  uint16_t drop = rgb565(214, 226, 242);
  uint16_t shade = rgb565(70, 80, 96);
  int32_t cx, cy, cw, ch;
  canvas.getClipRect(&cx, &cy, &cw, &ch);
  Rect clip = {cx, cy, cw, ch};
  for (int i = 0; i < kRainDrops; i++) {
    int sx, sy;
    rainDrop(i, t, sx, sy);
    if (rectEmpty(clipRect({sx - 2, sy, 4, 7}, clip))) {
      continue;
    }
    canvas.drawLine(sx, sy, sx - 2, sy + 6, shade);
    canvas.drawLine(sx + 1, sy, sx - 1, sy + 6, drop);
  }
}

// A little life painted into each place's okay and happy scenes. Each moving
// piece is a Mark: a mask written like drawHeart's rows, at a screen spot, in
// that scene's own colors. Where it is follows from the ms into its place's
// loop alone.
struct Mask {
  int w;
  int h;
  const char *rows[3];
};

// '#' pixels take ink and '+' pixels take soft. Off when mask is null.
struct Mark {
  const Mask *mask;
  int x;
  int y;
  uint16_t ink;
  uint16_t soft;
};

Rect markRect(const Mark &mark) {
  if (!mark.mask) {
    return kNoRect;
  }
  return {mark.x, mark.y, mark.mask->w, mark.mask->h};
}

bool sameMark(const Mark &a, const Mark &b) {
  return a.mask == b.mask && a.x == b.x && a.y == b.y && a.ink == b.ink && a.soft == b.soft;
}

int roundToInt(float v) {
  return (int)floorf(v + 0.5f);
}

// Dusty's hawk circles high in the purple, wings flat across the sky and
// banked into each turn.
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

// Two birds cross Kip's sky now and then, from the left edge to behind Half
// Dome, flapping in bursts between short glides.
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

// Motes drift down Craggy's brightest light ray and now and then catch the light.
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

// Two gulls wheel over Momo's bay, gliding on held wings with a slow flap
// now and then.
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

// A place's moving pieces. behindRock marks show only over open sky, so
// they pass behind the rock.
struct Ambience {
  uint32_t loopMs;
  int marks;
  Mark (*mark)(int i, int t);
  bool behindRock;
};

// In kCharacters order.
const Ambience kAmbience[] = {
  {kDustyLoopMs, 1, dustyHawk, false},
  {kKipLoopMs, 2, kipBird, true},
  {kCraggyLoopMs, kMotes, craggyMote, false},
  {kMomoLoopMs, 2, momoGull, false},
};

// Sky is clearly bluer than it is red. Half Dome's bluish shadows are not.
bool overSky(const uint16_t *backdrop, int x, int y) {
  if (x < 0 || x >= kBgW) {
    return false;
  }
  uint16_t c = backdrop[(y - kSceneTop) * kBgW + x];
  c = (uint16_t)((c >> 8) | (c << 8));
  return (c & 31) > (c >> 11) + 4;
}

void drawMark(M5Canvas &canvas, const Mark &mark, const uint16_t *sky) {
  for (int row = 0; row < mark.mask->h; row++) {
    for (int col = 0; col < mark.mask->w; col++) {
      char c = mark.mask->rows[row][col];
      int x = mark.x + col;
      int y = mark.y + row;
      if (c == '.' || (sky && !overSky(sky, x, y))) {
        continue;
      }
      canvas.drawPixel(x, y, c == '#' ? mark.ink : mark.soft);
    }
  }
}

void drawAmbience(M5Canvas &canvas, int who, const uint16_t *backdrop, int t) {
  const Ambience &place = kAmbience[who];
  for (int i = 0; i < place.marks; i++) {
    Mark mark = place.mark(i, t);
    if (meetsClip(canvas, markRect(mark))) {
      drawMark(canvas, mark, place.behindRock ? backdrop : nullptr);
    }
  }
}

// Press Start 2P caps are 7px tall. They sit in the top of an 8px cell
// (yOffset -8, height 7). `top` is the top of that ink.
const int kCapPx = 7;

// LovyanGFX's default datum is top_left, not the Adafruit baseline.
// LGFXBase::write subtracts FontMetrics::y_offset, and GFXfont::drawChar
// adds it back, so the two cancel. The bitmap is then drawn at
// cursor_y + (ascent + glyph.yOffset) * size. Ascent is 8 and a cap's
// yOffset is -8, so the 7px ink starts on the cursor. Passing the
// baseline (top + 8) dropped every label by 8px. On the Core2 that put
// ATTEMPT / LOG / SEND on the bottom edge of the button.
void drawPx(M5Canvas &canvas, int x, int top, const char *text, int scale, uint16_t color) {
  canvas.setFont(&PressStart2P);
  canvas.setTextSize(scale);
  canvas.setTextDatum(lgfx::textdatum_t::top_left);
  canvas.setTextColor(rgb565(12, 8, 6));
  canvas.setCursor(x + 1, top + 1);
  canvas.print(text);
  canvas.setTextColor(color);
  canvas.setCursor(x, top);
  canvas.print(text);
}

int pxWidth(M5Canvas &canvas, const char *text, int scale) {
  canvas.setFont(&PressStart2P);
  canvas.setTextSize(scale);
  return canvas.textWidth(text);
}

int inkTopIn(int boxY, int boxH, int scale) {
  return boxY + (boxH - kCapPx * scale) / 2;
}

// Center the visible cap in the box. The box is the inner area, inside the rock border.
void drawCenteredText(M5Canvas &canvas, int x, int y, int w, int h, const char *text, int scale, uint16_t color) {
  int width = pxWidth(canvas, text, scale);
  drawPx(canvas, x + (w - width) / 2, inkTopIn(y, h, scale), text, scale, color);
}

void drawLeftText(M5Canvas &canvas, int x, int y, int h, const char *text, int scale, uint16_t color) {
  drawPx(canvas, x, inkTopIn(y, h, scale), text, scale, color);
}

void drawRightText(M5Canvas &canvas, int right, int y, int h, const char *text, int scale, uint16_t color) {
  int width = pxWidth(canvas, text, scale);
  drawPx(canvas, right - width, inkTopIn(y, h, scale), text, scale, color);
}

const char *monthName(int month) {
  if (month < 1 || month > 12) {
    return "???";
  }
  return kMonthNames[month - 1];
}

// "DEC 4 3:05 PM". Year is left off so this fits the status bar.
void formatWhen(char *buf, size_t n, int month, int day, int hour, int minute) {
  snprintf(buf, n, "%s %d %d:%02d %s", monthName(month), day, hourTo12(hour), minute, hourIsPm(hour) ? "PM" : "AM");
}

void formatWhenFull(char *buf, size_t n, int year, int month, int day, int hour, int minute) {
  snprintf(buf, n, "%s %d %d  %d:%02d %s", monthName(month), day, year, hourTo12(hour), minute, hourIsPm(hour) ? "PM" : "AM");
}

void drawStatus(M5Canvas &canvas, const Character &who, int happiness, int month, int day, int hour, int minute) {
  canvas.fillRect(0, 0, kScreenW, kSceneTop, kInk);
  int textY = inkTopIn(0, kSceneTop, 1);
  drawPx(canvas, 4, textY, "HAPPY", 1, kPaper);

  // Narrower than before so the date and 12-hour clock fit before the name.
  const int barX = 48;
  const int barW = 46;
  canvas.fillRect(barX, 6, barW, 8, kTrack);
  // Sad, okay, happy: the meter changes color when the climber's mood does.
  const uint16_t fills[] = {rgb565(110, 140, 200), rgb565(240, 180, 60), rgb565(232, 72, 96)};
  uint16_t fill = fills[moodFromHappiness(happiness)];
  int width = ((barW - 2) * happiness) / 100;
  if (width > 0) {
    canvas.fillRect(barX + 1, 7, width, 6, fill);
  }
  char number[8];
  snprintf(number, sizeof(number), "%d", happiness);
  int numX = barX + barW + 4;
  drawPx(canvas, numX, textY, number, 1, kPaper);

  int nameWidth = pxWidth(canvas, who.name, 1);
  int nameX = kScreenW - 4 - nameWidth;
  char when[24];
  formatWhen(when, sizeof(when), month, day, hour, minute);
  int whenX = nameX - 6 - pxWidth(canvas, when, 1);
  if (whenX > numX + pxWidth(canvas, number, 1) + 2) {
    drawPx(canvas, whenX, textY, when, 1, kPaper);
  }
  drawPx(canvas, nameX, textY, who.name, 1, kName);
}

// Where the status bar's clock can sit, sized for the longest time
// formatWhen writes, "SEP 30 12:59 PM". Every glyph advances 8px.
Rect statusWhenRect(const Character &who) {
  int nameX = kScreenW - 4 - (int)strlen(who.name) * 8;
  return {nameX - 6 - 15 * 8, 0, 15 * 8 + 6, kSceneTop};
}

struct RockStrips {
  const uint16_t *top;
  const uint16_t *bottom;
  const uint16_t *left;
  const uint16_t *right;
  const uint16_t *corners;
  int thick;
  int hlen;
  int vlen;
};

RockStrips stripsFor(int theme, bool panel) {
  if (!panel) {
    if (theme == 1) return { kip_btn_top, kip_btn_bottom, kip_btn_left, kip_btn_right, kip_btn_corners, kBtnSlice, kBtnHLen, kBtnVLen };
    if (theme == 2) return { craggy_btn_top, craggy_btn_bottom, craggy_btn_left, craggy_btn_right, craggy_btn_corners, kBtnSlice, kBtnHLen, kBtnVLen };
    if (theme == 3) return { momo_btn_top, momo_btn_bottom, momo_btn_left, momo_btn_right, momo_btn_corners, kBtnSlice, kBtnHLen, kBtnVLen };
    return { dusty_btn_top, dusty_btn_bottom, dusty_btn_left, dusty_btn_right, dusty_btn_corners, kBtnSlice, kBtnHLen, kBtnVLen };
  }
  if (theme == 1) return { kip_panel_top, kip_panel_bottom, kip_panel_left, kip_panel_right, kip_panel_corners, kPanelSlice, kPanelHLen, kPanelVLen };
  if (theme == 2) return { craggy_panel_top, craggy_panel_bottom, craggy_panel_left, craggy_panel_right, craggy_panel_corners, kPanelSlice, kPanelHLen, kPanelVLen };
  if (theme == 3) return { momo_panel_top, momo_panel_bottom, momo_panel_left, momo_panel_right, momo_panel_corners, kPanelSlice, kPanelHLen, kPanelVLen };
  return { dusty_panel_top, dusty_panel_bottom, dusty_panel_left, dusty_panel_right, dusty_panel_corners, kPanelSlice, kPanelHLen, kPanelVLen };
}

uint16_t themeFill(int theme) {
  if (theme == 1) return kip_fill;
  if (theme == 2) return craggy_fill;
  if (theme == 3) return momo_fill;
  return dusty_fill;
}

uint16_t scale565(uint16_t color, int numer, int denom) {
  int r = ((color >> 11) & 31) * numer / denom;
  int g = ((color >> 5) & 63) * numer / denom;
  int b = (color & 31) * numer / denom;
  if (r > 31) r = 31;
  if (g > 63) g = 63;
  if (b > 31) b = 31;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

void blitSheet(M5Canvas &canvas, const uint16_t *sheet, int sheetW,
               int sx, int sy, int sw, int sh, int dx, int dy) {
  if (sw == sheetW) {
    canvas.pushImage(dx, dy, sw, sh, sheet + sy * sheetW);
    return;
  }
  for (int row = 0; row < sh; row++) {
    canvas.pushImage(dx, dy + row, sw, 1, sheet + (sy + row) * sheetW + sx);
  }
}

// The strips are longer than the buttons and the panel, so each edge is
// one continuous piece of the wall. ox/oy pick where along that wall to start.
void drawStripFrame(M5Canvas &canvas, RockStrips frame, int x, int y, int w, int h) {
  int t = frame.thick;
  int hw = w - 2 * t;
  int vh = h - 2 * t;
  if (hw < 1 || vh < 1) {
    return;
  }
  int hx = x;
  if (hx + hw > frame.hlen) {
    hx = frame.hlen - hw;
  }
  if (hx < 0) {
    hx = 0;
  }
  int hy = y;
  if (hy + vh > frame.vlen) {
    hy = frame.vlen - vh;
  }
  if (hy < 0) {
    hy = 0;
  }
  canvas.startWrite();
  for (int which = 0; which < 4; which++) {
    int dx = (which == 1 || which == 3) ? x + w - t : x;
    int dy = (which >= 2) ? y + h - t : y;
    blitSheet(canvas, frame.corners + which * t * t, t, 0, 0, t, t, dx, dy);
  }
  blitSheet(canvas, frame.top, frame.hlen, hx, 0, hw, t, x + t, y);
  blitSheet(canvas, frame.bottom, frame.hlen, hx, 0, hw, t, x + t, y + h - t);
  blitSheet(canvas, frame.left, t, 0, hy, t, vh, x, y + t);
  blitSheet(canvas, frame.right, t, 0, hy, t, vh, x + w - t, y + t);
  canvas.endWrite();
}

void drawFrame(M5Canvas &canvas, int theme, bool panel, int x, int y, int w, int h) {
  drawStripFrame(canvas, stripsFor(theme, panel), x, y, w, h);
}

RockStrips limeFrame() {
  return { limestone_top, limestone_bottom, limestone_left, limestone_right, limestone_corners, kLimeSlice, kLimeHLen, kLimeVLen };
}

void drawLimeBox(M5Canvas &canvas, int x, int y, int w, int h, uint16_t fill) {
  canvas.fillRect(x, y, w, h, fill);
  drawStripFrame(canvas, limeFrame(), x, y, w, h);
}

void drawFill(M5Canvas &canvas, int theme, int x, int y, int w, int h, int frame, bool pressed) {
  uint16_t fill = themeFill(theme);
  if (pressed) {
    fill = scale565(fill, 3, 4);
  }
  canvas.fillRect(x, y, w, h, fill);
  uint16_t shadow = scale565(fill, 2, 3);
  canvas.drawFastHLine(x + frame, y + frame, w - frame * 2, shadow);
  canvas.drawFastVLine(x + frame, y + frame, h - frame * 2, shadow);
}

void drawRockButton(M5Canvas &canvas, int theme, int x, int y, int w, int h, const char *label, bool pressed) {
  drawFill(canvas, theme, x, y, w, h, kBtnSlice, pressed);
  drawFrame(canvas, theme, false, x, y, w, h);
  int nudge = pressed ? 1 : 0;
  drawCenteredText(canvas, x + kBtnSlice, y + kBtnSlice + nudge, w - 2 * kBtnSlice, h - 2 * kBtnSlice, label, 1, pressed ? kName : kPaper);
}

// 1 ATTEMPT, 2 LOG, 3 SEND. 0 is none.
Rect buttonRect(int button) {
  if (button == 0) {
    return kNoRect;
  }
  int x = 4 + (button - 1) * 106;
  int w = button == 3 ? kScreenW - x - 4 : 100;
  return {x, kButtonY + 4, w, 32};
}

// While the log sheet is open the middle button reads CLOSE, and ATTEMPT
// and SEND are dimmed because they do nothing.
void drawButtons(M5Canvas &canvas, int theme, bool sheetOpen, int pressed) {
  const char *labels[] = {"ATTEMPT", sheetOpen ? "CLOSE" : "LOG", "SEND"};
  canvas.fillRect(0, kButtonY, kScreenW, kScreenH - kButtonY, kInk);
  for (int button = 1; button <= 3; button++) {
    Rect r = buttonRect(button);
    drawRockButton(canvas, theme, r.x, r.y, r.w, r.h, labels[button - 1], pressed == button);
    if (sheetOpen && button != 2) {
      canvas.fillRectAlpha(r.x, r.y, r.w, r.h, 150, kInk);
    }
  }
}

void drawPanel(M5Canvas &canvas, int theme, int x, int y, int w, int h) {
  drawFill(canvas, theme, x, y, w, h, kPanelSlice, false);
  drawFrame(canvas, theme, true, x, y, w, h);
}

bool inRect(const Rect &r, int x, int y) {
  return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

// Tiles 1..4 are warm-up, training, endurance, and rest. 5..7 are SESSION,
// CLIMBER, and CLOCK.
Rect logTileRect(int tile) {
  int left = kPanelX + kPanelSlice + kTileGap;
  if (tile <= 4) {
    int col = (tile - 1) % 2;
    int row = (tile - 1) / 2;
    return {left + col * (kWorkTileW + kTileGap), kTileTop + row * (kWorkTileH + kTileGap), kWorkTileW, kWorkTileH};
  }
  return {left + (tile - 5) * (kToolTileW + kTileGap), kTileTop + 2 * (kWorkTileH + kTileGap), kToolTileW, kToolTileH};
}

// 0 is a miss, including the gaps between tiles.
int logTileAt(int x, int y) {
  for (int tile = 1; tile <= kLogTiles; tile++) {
    if (inRect(logTileRect(tile), x, y)) {
      return tile;
    }
  }
  return 0;
}

// An activity tile: its name, and the points it is worth in gold under it.
void drawTile(M5Canvas &canvas, int theme, const Rect &r, const char *label, const char *points, bool pressed) {
  drawFill(canvas, theme, r.x, r.y, r.w, r.h, kBtnSlice, pressed);
  drawFrame(canvas, theme, false, r.x, r.y, r.w, r.h);
  int innerX = r.x + kBtnSlice;
  int innerW = r.w - 2 * kBtnSlice;
  int top = r.y + (r.h - (kCapPx * 2 + 5)) / 2 + (pressed ? 1 : 0);
  drawCenteredText(canvas, innerX, top, innerW, kCapPx, label, 1, pressed ? kName : kPaper);
  drawCenteredText(canvas, innerX, top + kCapPx + 5, innerW, kCapPx, points, 1, kName);
}

// The day's total turns gold once the daily cap is reached.
void drawLogMenu(M5Canvas &canvas, int theme, int down, int gained) {
  const char *labels[] = {"WARM-UP", "TRAINING", "ENDURANCE", "REST", "SESSION", "CLIMBER", "CLOCK"};
  const int points[] = {kGainWarmup, kGainTraining, kGainEndurance, kGainRest};
  drawPanel(canvas, theme, kPanelX, kPanelY, kPanelW, kPanelH);
  int innerY = kPanelY + kPanelSlice;
  drawPx(canvas, kPanelX + kPanelSlice + 8, innerY + 3, "LOG", 2, kName);
  char line[16];
  snprintf(line, sizeof(line), "TODAY +%d/%d", gained, kDailyCap);
  drawRightText(canvas, kPanelX + kPanelW - kPanelSlice - 8, innerY + 3, 14, line, 1, gained >= kDailyCap ? kName : kPaper);
  for (int tile = 1; tile <= kLogTiles; tile++) {
    Rect r = logTileRect(tile);
    if (tile <= 4) {
      snprintf(line, sizeof(line), "+%d", points[tile - 1]);
      drawTile(canvas, theme, r, labels[tile - 1], line, down == tile);
    } else {
      drawRockButton(canvas, theme, r.x, r.y, r.w, r.h, labels[tile - 1], down == tile);
    }
  }
}

// "Tap to close" across the inner panel. Its cap top leaves 12px under it,
// so a descender and 4px of clear panel still fit. The p's descender inks
// the whole 8px cell, then the shadow and the 1px press add a row each.
Rect summaryFootRect() {
  return {kPanelX + kPanelSlice, kPanelY + kPanelH - kPanelSlice - 12, kPanelW - 2 * kPanelSlice, 8 + 2};
}

// The date line, from its left margin to the inner border.
Rect summaryDateRect() {
  int x = kPanelX + kPanelSlice + 8;
  return {x, summaryFootRect().y - 20, kPanelX + kPanelW - kPanelSlice - x, kCapPx + 1};
}

void drawSummary(M5Canvas &canvas, int theme, int attempts, int sends, int warm, int train, int endure, int rest, int gained, int year, int month, int day, int hour, int minute, bool pressed) {
  drawPanel(canvas, theme, kPanelX, kPanelY, kPanelW, kPanelH);
  int x = kPanelX + kPanelSlice + 8;
  int innerY = kPanelY + kPanelSlice;
  drawPx(canvas, x, innerY + 3, "Session", 2, kName);
  const char *labels[] = {"Attempts", "Sends", "Warm-ups", "Training", "Endurance", "Rest"};
  int values[] = {attempts, sends, warm, train, endure, rest};
  char line[48];
  // One column. The right edge sits 24px inside the panel's inner border.
  int valueRight = kPanelX + kPanelW - kPanelSlice - 24;
  int row = innerY + 20;
  int pitch = 14;
  for (int i = 0; i < 6; i++) {
    drawLeftText(canvas, x, row, pitch, labels[i], 1, kPaper);
    snprintf(line, sizeof(line), "%d", values[i]);
    drawRightText(canvas, valueRight, row, pitch, line, 1, kPaper);
    row += pitch;
  }
  drawLeftText(canvas, x, row, pitch, "Today", 1, kName);
  snprintf(line, sizeof(line), "+%d", gained);
  drawRightText(canvas, valueRight, row, pitch, line, 1, kName);
  formatWhenFull(line, sizeof(line), year, month, day, hour, minute);
  Rect date = summaryDateRect();
  drawPx(canvas, date.x, date.y, line, 1, kPaper);
  Rect foot = summaryFootRect();
  drawCenteredText(canvas, foot.x, foot.y + (pressed ? 1 : 0), foot.w, kCapPx, "Tap to close", 1, pressed ? kPaper : kName);
}

void clockCell(int index, int &x, int &y) {
  // 0..2 are the time fields, drawn in the right column.
  // 3..5 are the date fields, drawn in the left column.
  int col = index < kClockRows ? 1 : 0;
  int row = index % kClockRows;
  x = kPanelX + kPanelSlice + col * (kClockColW + kClockGap);
  y = kPanelY + kPanelSlice + row * kClockBtn;
}

void clockActionRect(int which, int &x, int &y, int &w, int &h) {
  // which 0 is CANCEL, 1 is SAVE. They split the strip under the fields.
  int stripX = kPanelX + kPanelSlice;
  int stripW = kPanelW - 2 * kPanelSlice;
  y = kPanelY + kPanelSlice + kClockRows * kClockBtn;
  h = kPanelH - 2 * kPanelSlice - kClockRows * kClockBtn;
  w = (stripW - kClockGap) / 2;
  x = stripX + which * (w + kClockGap);
}

// 0 is a miss. 1..6 step that field down, 7..12 step it up, kClockSave saves.
int clockControlAt(int x, int y) {
  for (int i = 0; i < 6; i++) {
    int cx, cy;
    clockCell(i, cx, cy);
    if (y < cy || y >= cy + kClockBtn) {
      continue;
    }
    // The drawn buttons are 40px. The rest of the row counts too, so a
    // tap on the label still hits minus (left) or plus (right).
    if (x >= cx && x < cx + kClockColW / 2) {
      return i + 1;
    }
    if (x >= cx + kClockColW / 2 && x < cx + kClockColW) {
      return i + 7;
    }
  }
  int sx, sy, sw, sh;
  clockActionRect(0, sx, sy, sw, sh);
  if (x >= sx && y >= sy && x < sx + sw && y < sy + sh) {
    return kClockCancel;
  }
  clockActionRect(1, sx, sy, sw, sh);
  if (x >= sx && y >= sy && x < sx + sw && y < sy + sh) {
    return kClockSave;
  }
  return 0;
}

// The drawn button for a control, numbered as clockControlAt. 0 is none.
Rect clockControlRect(int control) {
  Rect r = kNoRect;
  if (control == kClockCancel || control == kClockSave) {
    clockActionRect(control == kClockSave ? 1 : 0, r.x, r.y, r.w, r.h);
  } else if (control != 0) {
    clockCell((control - 1) % 6, r.x, r.y);
    if (control > 6) {
      r.x += kClockColW - kClockBtn;
    }
    r.w = kClockBtn;
    r.h = kClockBtn;
  }
  return r;
}

// The label and value stack between a field's - and +.
int clockStackTop(int field) {
  int cx, cy;
  clockCell(field, cx, cy);
  return cy + (kClockBtn - (kCapPx + 4 + kCapPx)) / 2;
}

// A field's value, under its label, with drawPx's 1px shadow.
Rect clockValueRect(int field) {
  Rect minus = clockControlRect(field + 1);
  return {minus.x + kClockBtn, clockStackTop(field) + kCapPx + 4, kClockColW - 2 * kClockBtn, kCapPx + 1};
}

void drawZzz(M5Canvas &canvas, int x, int y, int bob) {
  drawPx(canvas, x, y - bob, "z", 1, kPaper);
  drawPx(canvas, x + 10, y - 10 - bob, "z", 1, kPaper);
  drawPx(canvas, x + 20, y - 20 - bob, "Z", 1, kPaper);
}

// Each glyph inks inside its 8px cell, and drawPx's shadow adds 1px right and down.
Rect zzzRect(const Effect &zzz) {
  if (!zzz.on) {
    return kNoRect;
  }
  return {zzz.x, zzz.y - 20 - zzz.t, 20 + 8, 20 + 9};
}

void drawClock(M5Canvas &canvas, int theme, int year, int month, int day, int hour, int minute, int down) {
  drawPanel(canvas, theme, kPanelX, kPanelY, kPanelW, kPanelH);
  const char *labels[] = {"HOUR", "MIN", "AM/PM", "MONTH", "DAY", "YEAR"};
  char value[8];
  for (int i = 0; i < 6; i++) {
    Rect minus = clockControlRect(i + 1);
    Rect plus = clockControlRect(i + 7);
    drawRockButton(canvas, theme, minus.x, minus.y, minus.w, minus.h, "-", down == i + 1);
    drawRockButton(canvas, theme, plus.x, plus.y, plus.w, plus.h, "+", down == i + 7);
    if (i == 0) {
      snprintf(value, sizeof(value), "%d", hourTo12(hour));
    } else if (i == 1) {
      snprintf(value, sizeof(value), "%02d", minute);
    } else if (i == 2) {
      snprintf(value, sizeof(value), "%s", hourIsPm(hour) ? "PM" : "AM");
    } else if (i == 3) {
      snprintf(value, sizeof(value), "%s", monthName(month));
    } else if (i == 4) {
      snprintf(value, sizeof(value), "%d", day);
    } else {
      snprintf(value, sizeof(value), "%d", year);
    }
    Rect zone = clockValueRect(i);
    drawCenteredText(canvas, zone.x, clockStackTop(i), zone.w, kCapPx, labels[i], 1, kName);
    drawCenteredText(canvas, zone.x, zone.y, zone.w, kCapPx, value, 1, kPaper);
  }
  Rect cancel = clockControlRect(kClockCancel);
  drawRockButton(canvas, theme, cancel.x, cancel.y, cancel.w, cancel.h, "CANCEL", down == kClockCancel);
  Rect save = clockControlRect(kClockSave);
  drawRockButton(canvas, theme, save.x, save.y, save.w, save.h, "SAVE", down == kClockSave);
}

struct Summary {
  int attempts;
  int sends;
  int warm;
  int train;
  int endure;
  int rest;
};

struct StatusBar {
  int happiness;
  int month;
  int day;
  int hour;
  int minute;
};

struct ButtonBar {
  bool sheetOpen;
  int pressed;
};

// Fields the open panel does not show stay zero, so they never mark it changed.
// gained is today's happiness from logging, on the log sheet and the summary.
struct Overlay {
  int kind;
  Summary summary;
  int gained;
  int year;
  int month;
  int day;
  int hour;
  int minute;
  int down;
};

// The control under the finger, from touch-down until release. part is the
// group and index the control in it, counted from 1; index 0 is nothing.
// Every screen draws it pressed and acts on release only if the finger is
// still on it. repeating marks a clock + or - that has stepped on its own.
const int kHeldBar = 1;    // 1 ATTEMPT, 2 LOG, 3 SEND
const int kHeldPanel = 2;  // the open panel's control, numbered as Overlay.down
const int kHeldCave = 3;   // grid: 1..4 a climber, 5 BACK. Note: 1 BACK, 2 CONFIRM
const int kHeldPet = 4;    // 1 the climber
const int kHeldUndo = 5;   // 1 the UNDO chip
const int kCaveBack = 5;

struct Held {
  int part;
  int index;
  bool repeating;
};

const int kPopNone = 0;
const int kPopPoints = 1;
const int kPopMax = 2;
const int kPopUndone = 3;
const int kPopHearts = 4;

// A note floating up from above the climber: the points a log earned, MAX
// when the daily cap left none, UNDONE, or two hearts for a pat. x is the
// center and y the top. Off is all zero, so it equals any other pop that is off.
struct Pop {
  int kind;
  int value;
  int scale;
  int x;
  int y;
};

void popText(const Pop &pop, char *buf, size_t n) {
  if (pop.kind == kPopPoints) {
    snprintf(buf, n, "+%d", pop.value);
  } else {
    snprintf(buf, n, pop.kind == kPopMax ? "MAX" : "UNDONE");
  }
}

int popLeft(const Pop &pop, const char *text) {
  return pop.x - (int)strlen(text) * 8 * pop.scale / 2;
}

// Each glyph inks inside its 8px cell at any scale, and the outline adds
// 1px all around.
Rect popRect(const Pop &pop) {
  if (pop.kind == kPopNone) {
    return kNoRect;
  }
  if (pop.kind == kPopHearts) {
    return {pop.x - 9, pop.y, 18, 7};
  }
  char text[8];
  popText(pop, text, sizeof(text));
  return {popLeft(pop, text) - 1, pop.y - 1, (int)strlen(text) * 8 * pop.scale + 2, 8 * pop.scale + 2};
}

// Text is outlined, not just shadowed, so it reads on the bright skies and the pale rock.
void drawPop(M5Canvas &canvas, const Pop &pop) {
  if (pop.kind == kPopHearts) {
    drawHeart(canvas, pop.x - 9, pop.y + 2);
    drawHeart(canvas, pop.x + 2, pop.y);
    return;
  }
  char text[8];
  popText(pop, text, sizeof(text));
  int left = popLeft(pop, text);
  canvas.setFont(&PressStart2P);
  canvas.setTextSize(pop.scale);
  canvas.setTextDatum(lgfx::textdatum_t::top_left);
  canvas.setTextColor(rgb565(12, 8, 6));
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      canvas.setCursor(left + dx, pop.y + dy);
      canvas.print(text);
    }
  }
  canvas.setTextColor(pop.kind == kPopUndone ? kPaper : kName);
  canvas.setCursor(left, pop.y);
  canvas.print(text);
}

// The UNDO chip at the top right of the scene. left is how much of its
// draining line remains, in pixels. Off is all zero.
const Rect kUndoRect = {252, 24, 64, 36};
const int kUndoLineW = 36;
const int kUndoLabelY = kUndoRect.y + kBtnSlice + 4;
const int kUndoLineY = kUndoLabelY + kCapPx + 4;

struct Chip {
  bool on;
  int left;
  bool pressed;
};

// The stretch of the draining line between two lengths.
Rect undoLineRect(int a, int b) {
  int lo = a < b ? a : b;
  int hi = a < b ? b : a;
  return {kUndoRect.x + (kUndoRect.w - kUndoLineW) / 2 + lo, kUndoLineY, hi - lo, 2};
}

void drawChip(M5Canvas &canvas, int theme, const Chip &chip) {
  const Rect &r = kUndoRect;
  drawFill(canvas, theme, r.x, r.y, r.w, r.h, kBtnSlice, chip.pressed);
  drawFrame(canvas, theme, false, r.x, r.y, r.w, r.h);
  int nudge = chip.pressed ? 1 : 0;
  drawCenteredText(canvas, r.x + kBtnSlice, kUndoLabelY + nudge, r.w - 2 * kBtnSlice, kCapPx, "UNDO", 1, chip.pressed ? kName : kPaper);
  Rect track = undoLineRect(0, kUndoLineW);
  canvas.fillRect(track.x, track.y, track.w, track.h, scale565(themeFill(theme), 1, 2));
  canvas.fillRect(track.x, track.y, chip.left, track.h, kName);
}

// screen is kSelectOff for play, kSelectGrid or kSelectInfo for the cave,
// or kScreenNone before the first paint.
const int kScreenNone = -1;

// Everything one paint shows. drawScene reads nothing else, so wherever
// two scenes match they draw the same pixels. The cave uses only screen,
// infoIndex, hop, canReturn, and caveDown; the play screen uses the rest.
struct Scene {
  int screen;
  int who;
  const uint16_t *backdrop;
  Actor actor;
  Effect ambience;
  Effect rain;
  Effect heart;
  Effect confetti;
  Effect zzz;
  Effect shadow;
  Effect dust;
  StatusBar status;
  ButtonBar buttons;
  Overlay overlay;
  int infoIndex;
  bool hop;
  bool canReturn;
  int caveDown;
  Pop pop;
  Chip undo;
};

// The play screen's backdrop, climber, and effects at `now`. Call
// settleAction first, so an attempt or send that ran out is already idle.
void stageClimber(Scene &scene, int whoIndex, int happiness, uint32_t now) {
  const Character &who = kCharacters[whoIndex];
  int mood = moodFromHappiness(happiness);
  uint32_t elapsed = now - gActStart;
  Step step = {};
  step.clip = &who.happy;
  bool acting = (gAct == kActTry || gAct == kActClimb) && actionStep(who, whoIndex, gAct, (int)(elapsed / kTickMs), step);
  Step next = step;
  Step later;
  if (acting && actionStep(who, whoIndex, gAct, (int)(elapsed / kTickMs) + 1, later)) {
    next = later;
  }
  int part = (int)(elapsed % kTickMs);

  bool petting = gAct == kActPet;
  bool sending = gAct != kActIdle && !petting;
  int painted = sending ? kMoodHappy : mood;
  scene.backdrop = who.backgrounds[painted];
  if (painted != kMoodSad) {
    scene.ambience = {true, 0, 0, (int)(now % kAmbience[whoIndex].loopMs)};
  }

  int x = who.homeX;
  int anchor = who.homeFeet;
  bool flip = false;
  const ArtClip *clip = &who.happy;

  if (gAct == kActRest) {
    clip = &who.okay;
  } else if (gAct == kActBoost || petting) {
    anchor -= (int)(sinf(3.1415926f * (elapsed % 240) / 240.0f) * 6.0f);
    clip = &who.happyHop;
  } else if (!acting) {
    idlePlace(who, mood, elapsed, x, anchor, flip, clip);
    int beat = (int)(now % 2000);
    if (mood == kMoodHappy && beat >= 1000 && beat < 1750) {
      int rise = (beat - 1000) * 2 / kTickMs;
      scene.heart = {true, x + 12, kSceneTop + who.homeFeet - who.heartLift - rise, 0};
    }
  }

  if (acting) {
    scene.actor = scriptActor(step, next, part, now);
    scene.shadow = scriptShadow(step, next, scene.actor, part, now);
    Step landing;
    int age = lastLanding(who, whoIndex, (int)(elapsed / kTickMs), part, kDustMs, landing);
    if (age >= 0) {
      scene.dust = {true, landing.x, groundRow(landing, now), age};
    }
  } else {
    const ArtFrame &frame = clipFrame(*clip, now);
    scene.actor = placeActor(frame, x, anchor, flip, false);
    scene.shadow = shadowAt(x, kSceneTop + who.homeFeet - kSpriteH + frame.bottom, who.homeFeet - anchor, kTickMs);
  }
  if ((gAct == kActIdle || petting) && mood == kMoodSad) {
    scene.rain = {true, 0, 0, (int)(now % kRainLoopMs)};
  }
  if (acting && step.cheer >= 0) {
    scene.confetti = {true, who.topX, who.topFeet, step.cheer * kTickMs + part};
  }
  if (gAct == kActRest) {
    scene.zzz = {true, x + 18, kSceneTop + who.homeFeet - 70, (int)((now / 120) % 6)};
  }
}

// Full-screen cave picker. Not the play scene: no status bar, no bottom buttons.
const int kSelectOff = 0;
const int kSelectGrid = 1;
const int kSelectInfo = 2;

const int kSelectXs[4] = {40, 120, 200, 280};
const int kSelectFeet = 186;
const int kSelectLabelY = 192;
const int kSelectLabelW = 70;
// 5px border on each side, 7px cap, 3px padding above and below.
const int kSelectLabelH = 23;
const int kSelectTitleX = 70;
const int kSelectTitleY = 6;
const int kSelectTitleW = 180;
const int kSelectTitleH = 23;
// Shown on the cave only when a climber is already saved. Sits left of the title.
const int kSelectBackX = 4;
const int kSelectBackY = 6;
const int kSelectBackW = 60;
const int kSelectBackH = 23;
const int kInfoBtnY = 181;
const int kInfoBtnH = 24;
const int kInfoBtnW = 104;
const char *kSelectNames[4] = {"DUSTY", "KIP", "CRAGGY", "MOMO"};
const char *kSelectKinds[4] = {"THE GECKO", "THE GOAT", "THE BOULDER", "THE MONKEY"};
const uint16_t kKindInk = rgb565(200, 190, 170);
const uint16_t kConfirmInk = rgb565(170, 230, 160);

const uint16_t *selectPixels(int index, bool hop) {
  if (index == 1) {
    return hop ? select_kip_hop : select_kip_happy;
  }
  const Character &who = kCharacters[index];
  const ArtClip &clip = hop ? who.happyHop : who.happy;
  return clip.frames[0].pixels;
}

// Draw one blurb line, splitting it if it is wider than maxW. Returns the next y.
int drawFitLine(M5Canvas &canvas, int center, int y, int maxW, const char *text, uint16_t color) {
  char pending[72];
  pending[0] = 0;
  const char *p = text;
  while (*p) {
    while (*p == ' ') {
      p++;
    }
    if (*p == 0) {
      break;
    }
    const char *word = p;
    while (*p && *p != ' ') {
      p++;
    }
    int wlen = (int)(p - word);
    char trial[72];
    if (pending[0]) {
      snprintf(trial, sizeof(trial), "%s %.*s", pending, wlen, word);
    } else {
      snprintf(trial, sizeof(trial), "%.*s", wlen, word);
    }
    if (pending[0] && pxWidth(canvas, trial, 1) > maxW) {
      int width = pxWidth(canvas, pending, 1);
      drawPx(canvas, center - width / 2, y, pending, 1, color);
      y += 11;
      snprintf(pending, sizeof(pending), "%.*s", wlen, word);
    } else {
      snprintf(pending, sizeof(pending), "%s", trial);
    }
  }
  if (pending[0]) {
    int width = pxWidth(canvas, pending, 1);
    drawPx(canvas, center - width / 2, y, pending, 1, color);
    y += 11;
  }
  return y;
}

int selectAt(int x, int y) {
  if (y < 100 || y >= kSelectLabelY + kSelectLabelH) {
    return -1;
  }
  if (x < 0 || x >= kScreenW) {
    return -1;
  }
  return x / 80;
}

// The cave BACK and the note's buttons are drawn 23 and 24px tall. Their
// touch areas reach into the empty stone around them to be 40px tall.
bool selectBackAt(int x, int y) {
  return x >= 0 && x < kSelectBackX + kSelectBackW + 4 && y >= 0 && y < 40;
}

// 1 is BACK, 2 is CONFIRM.
int selectInfoAt(int x, int y) {
  if (y < kInfoBtnY - 8 || y >= kInfoBtnY + kInfoBtnH + 8) {
    return 0;
  }
  if (x >= 44 && x < 44 + kInfoBtnW) {
    return 1;
  }
  if (x >= 172 && x < 172 + kInfoBtnW) {
    return 2;
  }
  return 0;
}

Rect caveClimberRect(int index, bool hop) {
  int bob = hop ? 2 : 0;
  return {kSelectXs[index] - kSpriteW / 2, kSelectFeet - bob - kSpriteH, kSpriteW, kSpriteH};
}

Rect infoClimberRect(bool hop) {
  int feet = hop ? 114 : 116;
  return {120, feet - kSpriteH, kSpriteW, kSpriteH};
}

// A cave button. Pressed, the stone darkens and the label turns gold and drops 1px.
void drawLimeButton(M5Canvas &canvas, const Rect &r, uint16_t fill, const char *label, uint16_t ink, bool pressed) {
  drawLimeBox(canvas, r.x, r.y, r.w, r.h, pressed ? scale565(fill, 3, 4) : fill);
  int nudge = pressed ? 1 : 0;
  drawCenteredText(canvas, r.x + kLimeSlice, r.y + kLimeSlice + nudge, r.w - 2 * kLimeSlice, r.h - 2 * kLimeSlice, label, 1, pressed ? kName : ink);
}

// The cave button numbered as Scene.caveDown: on the grid 1..4 are the name
// plates and kCaveBack is BACK, on the note 1 is BACK and 2 is CONFIRM.
Rect caveButtonRect(bool info, int index) {
  if (info) {
    return {index == 1 ? 44 : 172, kInfoBtnY, kInfoBtnW, kInfoBtnH};
  }
  if (index == kCaveBack) {
    return {kSelectBackX, kSelectBackY, kSelectBackW, kSelectBackH};
  }
  return {kSelectXs[index - 1] - kSelectLabelW / 2, kSelectLabelY, kSelectLabelW, kSelectLabelH};
}

void drawSelectInfo(M5Canvas &canvas, int index, bool hop, int down) {
  drawLimeBox(canvas, 30, 28, 259, 185, limestone_fill);
  Rect at = infoClimberRect(hop);
  blitSprite(canvas, selectPixels(index, hop), at.x, at.y, false);
  int innerX = 30 + kLimeSlice;
  int innerW = 259 - 2 * kLimeSlice;
  drawCenteredText(canvas, innerX, 126, innerW, kCapPx, kSelectNames[index], 1, kName);
  drawCenteredText(canvas, innerX, 138, innerW, kCapPx, kSelectKinds[index], 1, kKindInk);
  int textY = drawFitLine(canvas, 30 + 259 / 2, 154, innerW - 6, kSelectBlurbs[index][0], kPaper);
  drawFitLine(canvas, 30 + 259 / 2, textY, innerW - 6, kSelectBlurbs[index][1], kPaper);
  drawLimeButton(canvas, caveButtonRect(true, 1), limestone_fill, "BACK", kPaper, down == 1);
  drawLimeButton(canvas, caveButtonRect(true, 2), limestone_confirm, "CONFIRM", kConfirmInk, down == 2);
}

void drawSelect(M5Canvas &canvas, bool hop, int infoIndex, bool canReturn, int down) {
  canvas.pushImage(0, 0, kScreenW, kScreenH, cave_select_bg);
  uint16_t shade = rgb565(28, 18, 8);
  for (int i = 0; i < 4; i++) {
    int x = kSelectXs[i];
    canvas.fillRectAlpha(x - 16, kSelectFeet - 4, 32, 4, 100, shade);
    canvas.fillRectAlpha(x - 10, kSelectFeet - 6, 20, 3, 70, shade);
    Rect at = caveClimberRect(i, hop);
    blitSprite(canvas, selectPixels(i, hop), at.x, at.y, false);
    bool pressed = infoIndex < 0 && down == i + 1;
    drawLimeButton(canvas, caveButtonRect(false, i + 1), limestone_fill, kSelectNames[i], kPaper, pressed);
  }
  drawLimeBox(canvas, kSelectTitleX, kSelectTitleY, kSelectTitleW, kSelectTitleH, limestone_fill);
  drawCenteredText(canvas, kSelectTitleX + kLimeSlice, kSelectTitleY + kLimeSlice, kSelectTitleW - 2 * kLimeSlice, kSelectTitleH - 2 * kLimeSlice, "CHOOSE CLIMBER", 1, kName);
  if (canReturn) {
    drawLimeButton(canvas, caveButtonRect(false, kCaveBack), limestone_fill, "BACK", kPaper, infoIndex < 0 && down == kCaveBack);
  }
  if (infoIndex >= 0) {
    canvas.fillRectAlpha(0, 0, kScreenW, kScreenH, 130, rgb565(0, 0, 0));
    drawSelectInfo(canvas, infoIndex, hop, down);
  }
}

// True when the canvas clip sits between the bars and clear of an open
// panel, so the bars and the panel would draw nothing in it.
bool clipInPlayfield(M5Canvas &canvas, const Scene &scene) {
  int32_t x, y, w, h;
  canvas.getClipRect(&x, &y, &w, &h);
  Rect clip = {x, y, w, h};
  bool inScene = y >= kSceneTop && y + h <= kButtonY;
  bool underPanel = scene.overlay.kind != kOverlayNone && !rectEmpty(clipRect(clip, kPanelRect));
  return inScene && !underPanel;
}

void drawScene(M5Canvas &canvas, const Scene &scene) {
  if (scene.screen != kSelectOff) {
    drawSelect(canvas, scene.hop, scene.infoIndex, scene.canReturn, scene.caveDown);
    return;
  }
  canvas.pushImage(0, kSceneTop, kBgW, kBgH, scene.backdrop);
  if (scene.ambience.on) {
    drawAmbience(canvas, scene.who, scene.backdrop, scene.ambience.t);
  }
  if (scene.shadow.on) {
    drawShadow(canvas, scene.shadow, kCharacters[scene.who].shadowHalf);
  }
  // A mirrored climber is 80 one-row blits, so skip rects it cannot reach.
  if (scene.actor.frame && meetsClip(canvas, actorRect(scene.actor))) {
    blitSprite(canvas, scene.actor.frame->pixels, scene.actor.x, scene.actor.y, scene.actor.flip);
  }
  if (scene.dust.on) {
    drawDust(canvas, scene.dust, kCharacters[scene.who].shadowHalf);
  }
  if (scene.rain.on) {
    drawRain(canvas, scene.rain.t);
  }
  if (scene.heart.on) {
    drawHeart(canvas, scene.heart.x, scene.heart.y);
  }
  if (scene.confetti.on) {
    drawConfetti(canvas, scene.confetti.x, scene.confetti.y, scene.confetti.t);
  }
  if (scene.zzz.on) {
    drawZzz(canvas, scene.zzz.x, scene.zzz.y, scene.zzz.t);
  }
  if (scene.pop.kind != kPopNone) {
    drawPop(canvas, scene.pop);
  }
  if (scene.undo.on) {
    drawChip(canvas, scene.who, scene.undo);
  }
  if (clipInPlayfield(canvas, scene)) {
    return;
  }
  const StatusBar &status = scene.status;
  drawStatus(canvas, kCharacters[scene.who], status.happiness, status.month, status.day, status.hour, status.minute);
  const Overlay &panel = scene.overlay;
  if (panel.kind == kOverlayLog) {
    drawLogMenu(canvas, scene.who, panel.down, panel.gained);
  } else if (panel.kind == kOverlaySummary) {
    const Summary &s = panel.summary;
    drawSummary(canvas, scene.who, s.attempts, s.sends, s.warm, s.train, s.endure, s.rest, panel.gained, panel.year, panel.month, panel.day, panel.hour, panel.minute, panel.down != 0);
  } else if (panel.kind == kOverlayClock) {
    drawClock(canvas, scene.who, panel.year, panel.month, panel.day, panel.hour, panel.minute, panel.down);
  }
  drawButtons(canvas, scene.who, scene.buttons.sheetOpen, scene.buttons.pressed);
}

// The screen area one paint redraws. Overlapping rects merge, and past
// kDamageCap they all collapse into their bounding box. Every rain drop and
// confetti dot has its own rect, so the cap leaves room for all of them.
const int kDamageCap = 64;

struct Damage {
  Rect rects[kDamageCap];
  int count;
};

void addDamage(Damage &damage, Rect r) {
  r = clipRect(r, kWholeScreen);
  if (rectEmpty(r)) {
    return;
  }
  for (int i = 0; i < damage.count;) {
    if (!rectEmpty(clipRect(damage.rects[i], r))) {
      r = unionRect(r, damage.rects[i]);
      damage.rects[i] = damage.rects[--damage.count];
      i = 0;
    } else {
      i++;
    }
  }
  if (damage.count == kDamageCap) {
    for (int i = 0; i < damage.count; i++) {
      r = unionRect(r, damage.rects[i]);
    }
    damage.count = 0;
  }
  damage.rects[damage.count++] = r;
}

// Scene pixels show only between the bars, and an open panel hides the ones under it.
void addSceneDamage(Damage &damage, const Scene &scene, const Rect &r) {
  Rect seen = clipRect(r, kSceneRect);
  if (scene.overlay.kind == kOverlayNone) {
    addDamage(damage, seen);
    return;
  }
  addDamage(damage, clipRect(seen, {0, kSceneTop, kScreenW, kPanelY - kSceneTop}));
  addDamage(damage, clipRect(seen, {0, kPanelY + kPanelH, kScreenW, kButtonY - kPanelY - kPanelH}));
  addDamage(damage, clipRect(seen, {0, kPanelY, kPanelX, kPanelH}));
  addDamage(damage, clipRect(seen, {kPanelX + kPanelW, kPanelY, kScreenW - kPanelX - kPanelW, kPanelH}));
}

void addMoved(Damage &damage, const Scene &scene, const Rect &was, const Rect &now) {
  addSceneDamage(damage, scene, was);
  addSceneDamage(damage, scene, now);
}

bool sameActor(const Actor &a, const Actor &b) {
  return a.frame == b.frame && a.x == b.x && a.y == b.y && a.flip == b.flip;
}

bool sameEffect(const Effect &a, const Effect &b) {
  return a.on == b.on && a.x == b.x && a.y == b.y && a.t == b.t;
}

bool samePop(const Pop &a, const Pop &b) {
  return a.kind == b.kind && a.value == b.value && a.scale == b.scale && a.x == b.x && a.y == b.y;
}

bool sameStatus(const StatusBar &a, const StatusBar &b) {
  return a.happiness == b.happiness && a.month == b.month && a.day == b.day && a.hour == b.hour && a.minute == b.minute;
}

// The control `down` names on a panel of this kind, numbered as Overlay.down.
Rect panelControlRect(int kind, int down) {
  if (down == 0) {
    return kNoRect;
  }
  if (kind == kOverlayLog) {
    return logTileRect(down);
  }
  if (kind == kOverlaySummary) {
    return summaryFootRect();
  }
  return clockControlRect(down);
}

// A panel that stays open redraws only the controls whose press changed and
// the values that changed. Opening, closing, or new counts redraw all of it.
void addPanelDamage(Damage &damage, const Overlay &was, const Overlay &now) {
  const Summary &s = was.summary;
  const Summary &t = now.summary;
  if (was.kind != now.kind || was.gained != now.gained
      || s.attempts != t.attempts || s.sends != t.sends || s.warm != t.warm || s.train != t.train
      || s.endure != t.endure || s.rest != t.rest) {
    addDamage(damage, kPanelRect);
    return;
  }
  if (was.down != now.down) {
    addDamage(damage, panelControlRect(now.kind, was.down));
    addDamage(damage, panelControlRect(now.kind, now.down));
  }
  // Numbered as the clock's fields: hour, minute, AM/PM, month, day, year.
  // The summary shows them all on its date line; the log sheet shows none.
  const bool changed[] = {was.hour != now.hour, was.minute != now.minute, was.hour != now.hour,
                          was.month != now.month, was.day != now.day, was.year != now.year};
  for (int i = 0; i < 6; i++) {
    if (changed[i]) {
      addDamage(damage, now.kind == kOverlayClock ? clockValueRect(i) : summaryDateRect());
    }
  }
}

// Every screen pixel that can differ between the scene on the panel and the next one.
Damage sceneDamage(const Scene &was, const Scene &now) {
  Damage damage = {};
  if (was.screen != now.screen || was.who != now.who || was.infoIndex != now.infoIndex || was.canReturn != now.canReturn) {
    addDamage(damage, kWholeScreen);
  } else if (now.screen != kSelectOff) {
    if (was.hop != now.hop) {
      for (int i = 0; i < 4; i++) {
        addDamage(damage, caveClimberRect(i, was.hop));
        addDamage(damage, caveClimberRect(i, now.hop));
      }
      if (now.infoIndex >= 0) {
        addDamage(damage, infoClimberRect(was.hop));
        addDamage(damage, infoClimberRect(now.hop));
      }
    }
    if (was.caveDown != now.caveDown) {
      bool info = now.infoIndex >= 0;
      if (was.caveDown) {
        addDamage(damage, caveButtonRect(info, was.caveDown));
      }
      if (now.caveDown) {
        addDamage(damage, caveButtonRect(info, now.caveDown));
      }
    }
  } else {
    if (was.backdrop != now.backdrop) {
      addSceneDamage(damage, now, kSceneRect);
    }
    if (!sameActor(was.actor, now.actor)) {
      addMoved(damage, now, actorRect(was.actor), actorRect(now.actor));
    }
    if (!sameEffect(was.ambience, now.ambience)) {
      const Ambience &place = kAmbience[now.who];
      for (int i = 0; i < place.marks; i++) {
        Mark before = was.ambience.on ? place.mark(i, was.ambience.t) : Mark{};
        Mark after = now.ambience.on ? place.mark(i, now.ambience.t) : Mark{};
        if (!sameMark(before, after)) {
          addMoved(damage, now, markRect(before), markRect(after));
        }
      }
    }
    if (!sameEffect(was.shadow, now.shadow)) {
      int halfW = kCharacters[now.who].shadowHalf;
      addMoved(damage, now, shadowRect(was.shadow, halfW), shadowRect(now.shadow, halfW));
    }
    if (!sameEffect(was.dust, now.dust)) {
      Rect motes[kDustMotes];
      dustRects(was.dust, now.dust, kCharacters[now.who].shadowHalf, motes);
      for (int i = 0; i < kDustMotes; i++) {
        addSceneDamage(damage, now, motes[i]);
      }
    }
    if (!sameEffect(was.rain, now.rain)) {
      for (int i = 0; i < kRainDrops; i++) {
        addMoved(damage, now, dropRect(was.rain, i), dropRect(now.rain, i));
      }
    }
    if (!sameEffect(was.heart, now.heart)) {
      addMoved(damage, now, heartRect(was.heart), heartRect(now.heart));
    }
    if (!sameEffect(was.confetti, now.confetti)) {
      Rect dots[kConfettiDots];
      confettiRects(was.confetti, now.confetti, dots);
      for (int i = 0; i < kConfettiDots; i++) {
        addSceneDamage(damage, now, dots[i]);
      }
    }
    if (!sameEffect(was.zzz, now.zzz)) {
      addMoved(damage, now, zzzRect(was.zzz), zzzRect(now.zzz));
    }
    if (!samePop(was.pop, now.pop)) {
      addMoved(damage, now, popRect(was.pop), popRect(now.pop));
    }
    if (was.undo.on != now.undo.on || was.undo.pressed != now.undo.pressed) {
      addSceneDamage(damage, now, kUndoRect);
    } else if (was.undo.left != now.undo.left) {
      addSceneDamage(damage, now, undoLineRect(was.undo.left, now.undo.left));
    }
    if (was.status.happiness != now.status.happiness) {
      addDamage(damage, kStatusRect);
    } else if (!sameStatus(was.status, now.status)) {
      addDamage(damage, statusWhenRect(kCharacters[now.who]));
    }
    addPanelDamage(damage, was.overlay, now.overlay);
    if (was.buttons.sheetOpen != now.buttons.sheetOpen) {
      addDamage(damage, kButtonRect);
    } else if (was.buttons.pressed != now.buttons.pressed) {
      addDamage(damage, buttonRect(was.buttons.pressed));
      addDamage(damage, buttonRect(now.buttons.pressed));
    }
  }
#ifdef CLIMB_BUDDY_FULL_REDRAW
  if (damage.count > 0) {
    damage.rects[0] = kWholeScreen;
    damage.count = 1;
  }
#endif
  return damage;
}

// Redraws the scene inside each damaged rect, then sends only those rects
// to the panel.
void showScene(M5Canvas &canvas, const Scene &scene, const Damage &damage) {
  for (int i = 0; i < damage.count; i++) {
    const Rect &r = damage.rects[i];
    canvas.setClipRect(r.x, r.y, r.w, r.h);
    drawScene(canvas, scene);
  }
  canvas.clearClipRect();
  for (int i = 0; i < damage.count; i++) {
    const Rect &r = damage.rects[i];
    M5.Display.setClipRect(r.x, r.y, r.w, r.h);
    canvas.pushSprite(0, 0);
  }
  M5.Display.clearClipRect();
}
