#pragma once

// What growth shows on the scene: the gear each climber wears for its stage,
// and the level-up moment when a log reaches a new stage. play.h includes
// this after the drawing helpers it uses, and the sketch fills the scene
// from the pet.

#include "stages.h"
#include "switches.h"
#include "generated/gear_art.h"

// A ROOKIE wears none.
const GearArt *gearFor(int who, int stage) {
  if (!kGrowth || stage < 1 || stage >= kStageCount) {
    return nullptr;
  }
  return &kGearArt[who][stage - 1];
}

Accessory gearPicture(const GearArt &gear) {
  return {gear.pixels, gear.w, gear.h};
}

AccessoryAnchor gearAnchor(const GearArt &gear) {
  return {gear.anchorX, gear.anchorY};
}

Rect gearRect(const Actor &actor, const GearArt *gear) {
  if (!gear) {
    return kNoRect;
  }
  return accessoryRect(gearPicture(*gear), actor, gearAnchor(*gear));
}

void drawGear(M5Canvas &canvas, const Actor &actor, const GearArt *gear) {
  if (gear && meetsClip(canvas, gearRect(actor, gear))) {
    drawAccessory(canvas, gearPicture(*gear), actor, gearAnchor(*gear));
  }
}

// The gear at twice its size, centered in box. A locked one is drawn in ink
// alone, as a shadow of what is to come.
void drawGearIcon(M5Canvas &canvas, const GearArt &gear, const Rect &box, bool locked, uint16_t ink) {
  int left = box.x + (box.w - 2 * gear.w) / 2;
  int top = box.y + (box.h - 2 * gear.h) / 2;
  for (int y = 0; y < gear.h; y++) {
    for (int x = 0; x < gear.w; x++) {
      uint16_t word = gear.pixels[y * gear.w + x];
      if (word == kClear) {
        continue;
      }
      uint16_t color = locked ? ink : (uint16_t)((word >> 8) | (word << 8));
      canvas.fillRect(left + 2 * x, top + 2 * y, 2, 2, color);
    }
  }
}

// A log that reaches a new stage starts the level-up moment. The points pop
// goes first. Then a banner pops up with the stage's name, the climber puts
// on the new gear with sparkles around it, and confetti falls from the
// banner. A send climbs up under the banner, so after a send the banner
// waits until the climber is home again. Undoing the log takes the moment
// back, and leaving the climber ends it.
const uint32_t kLevelUpDelayMs = 900;
const uint32_t kLevelUpShowMs = 2200;
// LEVEL UP! flashes for the banner's first part, and the sparkles twinkle a
// little longer.
const int kLevelUpFlashMs = 900;
const int kSparkleMs = 1500;

struct LevelUpClock {
  bool on;
  uint32_t at;
  uint32_t waitMs;  // from the log until the banner pops up
  int from;
  int to;
};

LevelUpClock gLevelUp = {};

// who is the climber, and act the action its log plays.
void startLevelUp(int from, int to, uint32_t now, int who, int act) {
  if (kGrowth && to > from) {
    uint32_t waitMs = act == kActClimb ? std::max(kLevelUpDelayMs, scriptMs(who, act)) : kLevelUpDelayMs;
    gLevelUp = {true, now, waitMs, from, to};
    traceLine("level up %s", kStages[to].name);
  }
}

void endLevelUp() {
  gLevelUp = {};
}

// An undo keeps the moment only while the pet still has the stage it shows.
void undoLevelUp(int stage) {
  if (gLevelUp.on && stage < gLevelUp.to) {
    endLevelUp();
  }
}

bool levelUpOver(uint32_t now) {
  return now - gLevelUp.at >= gLevelUp.waitMs + kLevelUpShowMs;
}

// A finished moment is cleared, or it would show again when millis() wraps.
void expireLevelUp(uint32_t now) {
  if (gLevelUp.on && levelUpOver(now)) {
    endLevelUp();
  }
}

bool levelUpWaiting(uint32_t now) {
  return gLevelUp.on && now - gLevelUp.at < gLevelUp.waitMs;
}

// From the log until the banner goes.
bool levelingUp(uint32_t now) {
  return gLevelUp.on && !levelUpOver(now);
}

// The climber keeps its old gear until the banner pops up.
int shownStage(int stage, uint32_t now) {
  return levelUpWaiting(now) ? gLevelUp.from : stage;
}

struct LevelUp {
  bool on;
  int stage;
  int sinceMs;
};

LevelUp levelUpAt(uint32_t now) {
  if (!gLevelUp.on || levelUpWaiting(now) || levelUpOver(now)) {
    return {};
  }
  return {true, gLevelUp.to, (int)(now - gLevelUp.at - gLevelUp.waitMs)};
}

// Wide enough for SCRAMBLER at twice the size, and big enough that its
// coming and going count as big changes to tools/eval/record.py. It stops
// short of the UNDO chip and sits above every climber's gear at home.
constexpr Rect kLevelUpRect = {70, kSceneTop + 4, 180, 46};

bool levelUpFlash(const LevelUp &l) {
  return l.sinceMs < kLevelUpFlashMs && (l.sinceMs / 150) % 2 == 1;
}

bool sameBanner(const LevelUp &a, const LevelUp &b) {
  if (!a.on || !b.on) {
    return a.on == b.on;
  }
  return a.stage == b.stage && levelUpFlash(a) == levelUpFlash(b);
}

void drawLevelUpBanner(M5Canvas &canvas, int theme, const LevelUp &l) {
  const Rect &r = kLevelUpRect;
  drawFill(canvas, theme, r.x, r.y, r.w, r.h, kBtnSlice, false);
  drawFrame(canvas, theme, false, r.x, r.y, r.w, r.h);
  int innerX = r.x + kBtnSlice;
  int innerW = r.w - 2 * kBtnSlice;
  int lines = kCapPx + 6 + 2 * kCapPx;
  int top = r.y + kBtnSlice + (r.h - 2 * kBtnSlice - lines) / 2;
  drawCenteredText(canvas, innerX, top, innerW, kCapPx, "LEVEL UP!", 1, levelUpFlash(l) ? kPaper : kName);
  drawCenteredText(canvas, innerX, top + kCapPx + 6, innerW, 2 * kCapPx, kStages[l.stage].name, 2, kPaper);
}

// confettiDots starts its dots 30px above the feet it is given. These start
// behind the banner's bottom edge, so they pour out of it.
Confetti levelUpConfetti(const LevelUp &l) {
  if (!l.on) {
    return {};
  }
  return {true, kLevelUpRect.x + kLevelUpRect.w / 2, kLevelUpRect.y + kLevelUpRect.h - kSceneTop + 24, l.sinceMs};
}

const int kSparkles = 4;
const int kSparklePx = 7;

bool sparkleOn(const LevelUp &l, int i) {
  return l.on && l.sinceMs < kSparkleMs && ((l.sinceMs / 120) + i) % 3 != 0;
}

// Two at the gear's sides, one above it, and one low at its far side.
Rect sparkleRect(const Rect &gear, int i) {
  if (rectEmpty(gear)) {
    return kNoRect;
  }
  const int xs[kSparkles] = {gear.x - kSparklePx - 2, gear.x + gear.w + 2, gear.x + gear.w / 2 - kSparklePx / 2, gear.x + gear.w};
  const int ys[kSparkles] = {gear.y, gear.y - 5, gear.y - kSparklePx - 4, gear.y + gear.h - 3};
  return {xs[i], ys[i], kSparklePx, kSparklePx};
}

Rect shownSparkleRect(const LevelUp &l, const Rect &gear, int i) {
  return sparkleOn(l, i) ? sparkleRect(gear, i) : kNoRect;
}

void drawSparkle(M5Canvas &canvas, const Rect &r) {
  int cx = r.x + kSparklePx / 2;
  int cy = r.y + kSparklePx / 2;
  canvas.drawFastHLine(r.x, cy, kSparklePx, kName);
  canvas.drawFastVLine(cx, r.y, kSparklePx, kName);
  canvas.drawFastHLine(cx - 1, cy, 3, kPaper);
  canvas.drawFastVLine(cx, cy - 1, 3, kPaper);
}

// Drawn after the climber and its pop, under the UNDO chip.
void drawLevelUp(M5Canvas &canvas, int theme, const LevelUp &l, const Rect &gear) {
  if (!l.on) {
    return;
  }
  Confetti burst = levelUpConfetti(l);
  drawConfetti(canvas, burst.x, burst.feet, burst.sinceCheerMs);
  if (meetsClip(canvas, kLevelUpRect)) {
    drawLevelUpBanner(canvas, theme, l);
  }
  for (int i = 0; i < kSparkles; i++) {
    Rect r = shownSparkleRect(l, gear, i);
    if (!rectEmpty(r) && meetsClip(canvas, r)) {
      drawSparkle(canvas, r);
    }
  }
}

bool sameRect(const Rect &a, const Rect &b) {
  return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

const int kGrowthDamage = 2 + 1 + kConfettiDots + 2 * kSparkles;

// What growth changed on screen between two frames, as rects for the
// scene's damage. Returns how many it wrote, at most kGrowthDamage.
int growthRects(const Actor &wasActor, const GearArt *wasGear, const LevelUp &was,
                const Actor &nowActor, const GearArt *nowGear, const LevelUp &now, Rect rects[]) {
  int count = 0;
  Rect gearWas = gearRect(wasActor, wasGear);
  Rect gearNow = gearRect(nowActor, nowGear);
  if (wasGear != nowGear || !sameRect(gearWas, gearNow) || (nowGear && wasActor.flip != nowActor.flip)) {
    rects[count++] = gearWas;
    rects[count++] = gearNow;
  }
  if (!sameBanner(was, now)) {
    rects[count++] = kLevelUpRect;
  }
  Confetti burstWas = levelUpConfetti(was);
  Confetti burstNow = levelUpConfetti(now);
  if (!sameConfetti(burstWas, burstNow)) {
    confettiRects(burstWas, burstNow, rects + count);
    count += kConfettiDots;
  }
  for (int i = 0; i < kSparkles; i++) {
    Rect before = shownSparkleRect(was, gearWas, i);
    Rect after = shownSparkleRect(now, gearNow, i);
    if (!sameRect(before, after)) {
      rects[count++] = before;
      rects[count++] = after;
    }
  }
  return count;
}
