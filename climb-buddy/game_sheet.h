#pragma once

// The PLAY sheet's view of Catch (game.h). play.h includes this where its
// sheets are drawn, so it uses play.h's rects, text, and buttons, and
// play.h's drawGame and addGameDamage call drawRound and gameDamage.

#include "game.h"

// The round plays in a field under the title line. The score sits before
// BACK while a round runs, and AGAIN beside BACK once it ends.
const Rect kFieldRect = {kPanelX + kPanelSlice + kTileGap, kTileTop, kFieldW, kFieldH};
static_assert(kFieldW == kPanelW - 2 * (kPanelSlice + kTileGap), "the field fills the sheet across");
static_assert(kTileTop + kFieldH == kPanelY + kPanelH - kPanelSlice - kTileGap, "the field fills the sheet under its title line");
const Rect kRoundBarRect = {kFieldRect.x, kFieldRect.y, kFieldRect.w, 3};
// The bar is drawn over the field's top rows, so holds and confetti there are hidden.
const Rect kFieldUnderBar = {kFieldRect.x, kFieldRect.y + kRoundBarRect.h, kFieldRect.w, kFieldRect.h - kRoundBarRect.h};
const Rect kHintRect = {kFieldRect.x, kFieldRect.y + 30, kFieldRect.w, 14};
const Rect kResultsRect = {kFieldRect.x, kFieldRect.y + 8, kFieldRect.w, 60};
const char kTiltHint[] = "< TILT TO RUN >";
const char kWidestScore[] = "SCORE 999";
const uint32_t kHintMs = 4000;
const uint32_t kCatchCheerMs = 250;
const uint32_t kScoreLitMs = 300;
const uint32_t kCatchPopMs = 600;
const int kCatchPopRise = 14;
const uint32_t kSparkMs = 200;
const uint32_t kRunFrameMs = 120;
const uint32_t kTwinkleMs = 160;
const uint32_t kEndHopMs = 300;
const int kGameConfetti = 14;
const uint32_t kGameConfettiMs = 2500;
// The bar turns orange for the last fifth of the round.
const int kRoundBarLate = kFieldW / 5;

Rect againChipRect() {
  Rect back = backChipRect();
  int w = labelledWidth("AGAIN");
  return {back.x - kTileGap - w, back.y, w, kSheetChipH};
}

// The score ends where the log sheet's total does, 8px before the chip.
Rect scoreRect() {
  int w = (int)(sizeof(kWidestScore) - 1) * kGlyphPx;
  int top = inkTopIn(kPanelY + kPanelSlice, kSheetChipH, 1);
  return {backChipRect().x - 8 - w, top, w + kShadowPx, kGlyphPx + kShadowPx};
}

struct GameHold {
  bool on;
  uint8_t look;  // kHoldLooks and kHoldLooks + 1 are a gold hold's two twinkles
  int x;
  int y;
};

struct GamePop {
  bool on;
  uint8_t points;
  int x;  // the catch's middle
  int y;  // the points' top
  bool spark;
  int sparkY;
};

struct GameSheet {
  bool backDown;
  bool againDown;
  bool on;
  bool over;
  int score;
  bool scoreLit;
  int best;
  bool newBest;
  int barW;
  bool hint;
  const ArtFrame *frame;
  int spriteX;
  int spriteY;
  bool flip;
  bool half;
  const GearArt *gear;
  GameHold holds[kMaxHolds];
  GamePop pops[kCatches];
  int confettiMs;  // into the end's confetti, or -1
};

// Three hold shapes, a jug, a crimp and a sloper, then a gold jug in two
// twinkles. '#' is the color, 'h' its light, 'd' its shade, 'k' the outline
// and the bolt, and 'w' a glint.
const char *const kHoldArt[kHoldLooks + 2][kHoldSize] = {
  {"...kkkkkkkk...", ".kkhhhhhhhhkk.", "khhh######hhhk", "kh#kkkkkkkk##k", "k#kddddddddk#k", "k##kkkkkkkk##k", "k############k",
   "k#####kk#####k", "k#####kk#####k", "k############k", ".k##########k.", ".kdd######ddk.", "..kkddddddkk..", "....kkkkkk...."},
  {"..............", "..............", "...kkkkkkkk...", ".kkhhhhhhhhkk.", "khhh######hhhk", "k#####kk#####k", "k#####kk#####k",
   "kd##########dk", ".kdd######ddk.", "..kkddddddkk..", "....kkkkkk....", "..............", "..............", ".............."},
  {"....kkkkkk....", "..kkhhhh##kk..", ".khhh#######k.", ".kh#########k.", "kh###########k", "kh####kk#####k", "k#####kk####dk",
   "k###########dk", "k##########ddk", ".k#########dk.", ".kd#######ddk.", "..kkddddddkk..", "....kkkkkk....", ".............."},
  {"...kkkkkkkk.w.", ".kkhhhhhhhhkww", "khhh######hhhk", "kh#kkkkkkkk##k", "k#kddddddddk#k", "k##kkkkkkkk##k", "k#h##########k",
   "k#####kk#####k", "k#####kk#####k", "k############k", ".k##########k.", ".kdd######ddk.", "..kkddddddkk..", "....kkkkkk...."},
  {"...kkkkkkkk...", ".kkhhhhhhhhkk.", "khhh######hhhk", "kh#kkkkkkkk##k", "k#kddddddddk#k", "k##kkkkkkkk##k", "k############k",
   "k#####kk#####k", "k#####kk#####k", "k############k", ".k##########k.", "wkdd######ddk.", "wwkkddddddkk..", "w...kkkkkk...."},
};

struct HoldColors {
  uint16_t color;
  uint16_t light;
  uint16_t shade;
};

const HoldColors kHoldColors[kHoldLooks + 2] = {
  {rgb565(232, 76, 150), rgb565(255, 150, 200), rgb565(160, 40, 100)},
  {rgb565(250, 196, 40), rgb565(255, 236, 140), rgb565(190, 130, 20)},
  {rgb565(40, 196, 186), rgb565(150, 240, 230), rgb565(20, 130, 130)},
  {rgb565(255, 196, 40), rgb565(255, 246, 190), rgb565(196, 126, 16)},
  {rgb565(255, 196, 40), rgb565(255, 246, 190), rgb565(196, 126, 16)},
};

const uint16_t kHoldInk = rgb565(34, 26, 38);
const uint16_t kHoldGlint = rgb565(255, 255, 255);
const uint16_t kWall = rgb565(70, 84, 108);
const uint16_t kWallNut = rgb565(48, 58, 78);
const uint16_t kPad = rgb565(44, 120, 190);
const uint16_t kPadEdge = rgb565(110, 180, 235);
const uint16_t kPadSeam = rgb565(30, 88, 146);
const uint16_t kRoundLate = rgb565(255, 120, 40);
const int kNutStep = 16;
const int kPadSeamStep = 65;

const uint16_t kConfettiColors[] = {
  rgb565(255, 214, 90), rgb565(255, 120, 140), rgb565(120, 210, 255), rgb565(150, 235, 130), rgb565(255, 255, 255)
};

// The three bigger climbers play at half their size, so every climber stands
// about as tall as Kip in the field.
bool gameHalf(int who) {
  const ArtFrame &f = clipFrame(kCharacters[who].happy, 0);
  return f.opaqueBottom - f.opaqueTop + 1 > kSpriteH / 2;
}

// gear is what the climber wears on the scene, or nullptr.
GameSheet gameSheet(const Game &g, int who, uint32_t now, const GearArt *gear) {
  const Character &c = kCharacters[who];
  GameSheet s = {};
  s.on = true;
  s.gear = gear;
  s.over = g.over;
  s.score = g.score;
  s.best = g.best;
  s.newBest = g.newBest;
  s.confettiMs = -1;
  uint32_t ms = g.ms;
  const Catch *last = g.lastCatch >= 0 ? &g.catches[g.lastCatch] : nullptr;
  bool fresh = !g.over && last && last->on;
  s.scoreLit = fresh && ms - last->ms < kScoreLitMs;
  s.barW = g.over ? 0 : (int)(kFieldW * (kRoundMs - ms) / kRoundMs);
  s.hint = !g.over && !g.moved && ms < kHintMs;
  int hop = 0;
  const ArtFrame *frame = &clipFrame(c.happy, now);
  if (g.over) {
    uint32_t after = now - g.startMs - kRoundMs;
    if (g.score > 0) {
      frame = &clipFrame(c.sendCheer, now);
      hop = (after / kEndHopMs) % 2 ? 4 : 0;
      if (after < kGameConfettiMs) {
        s.confettiMs = (int)after;
      }
    } else {
      frame = &clipFrame(c.sad, now);
    }
  } else if (fresh && ms - last->ms < kCatchCheerMs) {
    frame = &clipFrame(c.sendCheer, now);
  } else if ((g.v256 > 20 * 256 || g.v256 < -20 * 256) && (ms / kRunFrameMs) % 2) {
    frame = &clipFrame(c.happyHop, now);
  }
  s.frame = frame;
  s.half = gameHalf(who);
  s.flip = flipToFace(*frame, !g.facingLeft);
  int size = s.half ? kSpriteW / 2 : kSpriteW;
  int bottom = s.half ? frame->opaqueBottom / 2 : frame->opaqueBottom;
  s.spriteX = kFieldRect.x + climberX(g) - size / 2;
  s.spriteY = kFieldRect.y + kPadTop - 1 - bottom - hop;
  for (int i = 0; i < kMaxHolds; i++) {
    const Hold &h = g.holds[i];
    if (h.state == HoldState::Gone) {
      continue;
    }
    uint8_t look = h.gold ? (uint8_t)(kHoldLooks + (ms / kTwinkleMs) % 2) : h.look;
    s.holds[i] = {true, look, kFieldRect.x + h.x - kHoldSize / 2, kFieldRect.y + (h.y256 >> 8)};
  }
  for (int i = 0; i < kCatches; i++) {
    const Catch &k = g.catches[i];
    if (g.over || !k.on || ms - k.ms >= kCatchPopMs) {
      continue;
    }
    uint32_t age = ms - k.ms;
    int y = kFieldRect.y + kCatchY - 12 - (int)(kCatchPopRise * age / kCatchPopMs);
    s.pops[i] = {true, k.points, kFieldRect.x + k.x, y, age < kSparkMs, kFieldRect.y + kCatchY - 4};
  }
  return s;
}

Rect gameClimberRect(const GameSheet &s) {
  if (!s.on || !s.frame) {
    return kNoRect;
  }
  const ArtFrame &f = *s.frame;
  int shift = s.half ? 1 : 0;
  int size = kSpriteW >> shift;
  int left = f.opaqueLeft >> shift;
  int right = f.opaqueRight >> shift;
  if (s.flip) {
    int mirrored = size - 1 - right;
    right = size - 1 - left;
    left = mirrored;
  }
  int top = f.opaqueTop >> shift;
  int bottom = f.opaqueBottom >> shift;
  return {s.spriteX + left, s.spriteY + top, right - left + 1, bottom - top + 1};
}

Rect gameHoldRect(const GameHold &h) {
  return h.on ? Rect{h.x, h.y, kHoldSize, kHoldSize} : kNoRect;
}

Rect popPointsRect(const GamePop &p) {
  return p.on ? Rect{p.x - kGlyphPx, p.y, 2 * kGlyphPx + kShadowPx, kGlyphPx + kShadowPx} : kNoRect;
}

Rect popSparkRect(const GamePop &p) {
  return p.on && p.spark ? Rect{p.x - 3, p.sparkY - 3, 7, 7} : kNoRect;
}

// Each dot drifts down from its own start above the field, swaying a little.
Rect confettiDotRect(int i, int ms) {
  if (ms < 0) {
    return kNoRect;
  }
  const int sway[] = {0, 1, 2, 1};
  int speed = 30 + (i * 23) % 40;
  int x = kFieldRect.x + 6 + (i * 53 + 17) % (kFieldW - 12) + sway[(ms / 120 + i) % 4];
  int y = kFieldRect.y - 4 - (i * 29) % 60 + ms * speed / 1000;
  return {x, y, 3, 3};
}

Rect roundBarChange(int was, int now) {
  bool lateWas = was < kRoundBarLate;
  bool lateNow = now < kRoundBarLate;
  if (lateWas != lateNow) {
    return kRoundBarRect;
  }
  int lo = was < now ? was : now;
  int hi = was < now ? now : was;
  return {kRoundBarRect.x + lo, kRoundBarRect.y, hi - lo, kRoundBarRect.h};
}

// A 2x2 block of a w x h picture becomes one pixel, the average of its opaque
// pixels, when at least two are opaque. A block past an odd edge counts the
// missing pixels as clear. Halved rows top to bottom are drawn, with the
// halved picture's top left at x, y. A picture wider than a sprite is cut at
// the sprite's width. Its words are byte-swapped like the art's.
void blitHalfRows(M5Canvas &canvas, const uint16_t *pixels, int w, int h, int top, int bottom, int x, int y, bool flip) {
  const int halfW = std::min((w + 1) / 2, kSpriteW / 2);
  uint16_t row[kSpriteW / 2];
  for (int oy = top; oy <= bottom; oy++) {
    for (int ox = 0; ox < halfW; ox++) {
      int n = 0;
      int r = 0;
      int g = 0;
      int b = 0;
      for (int i = 0; i < 4; i++) {
        int px = 2 * ox + i % 2;
        int py = 2 * oy + i / 2;
        uint16_t word = px < w && py < h ? pixels[py * w + px] : kClear;
        if (word == kClear) {
          continue;
        }
        uint16_t c = (uint16_t)((word >> 8) | (word << 8));
        r += c >> 11;
        g += (c >> 5) & 63;
        b += c & 31;
        n++;
      }
      uint16_t out = kClear;
      if (n >= 2) {
        uint16_t c = (uint16_t)(((r / n) << 11) | ((g / n) << 5) | (b / n));
        out = (uint16_t)((c >> 8) | (c << 8));
        if (out == kClear) {
          out ^= 0x0100;
        }
      }
      row[flip ? halfW - 1 - ox : ox] = out;
    }
    canvas.pushImage(x, y + oy, halfW, 1, row, kClear);
  }
}

void blitHalf(M5Canvas &canvas, const ArtFrame &frame, int x, int y, bool flip) {
  blitHalfRows(canvas, frame.pixels, kSpriteW, kSpriteH, frame.opaqueTop / 2, frame.opaqueBottom / 2, x, y, flip);
}

// The climber wears its gear in the field as on the scene, halved with the
// climbers that play at half size.
Rect gameGearRect(const GameSheet &s) {
  if (!s.on || !s.frame || !s.gear) {
    return kNoRect;
  }
  if (!s.half) {
    return gearRect({s.frame, s.spriteX, s.spriteY, s.flip}, s.gear);
  }
  const ArtFrame &f = *s.frame;
  const GearArt &g = *s.gear;
  int w = (g.w + 1) / 2;
  int left = f.headX / 2 - g.anchorX / 2;
  if (s.flip) {
    left = kSpriteW / 2 - left - w;
  }
  return {s.spriteX + left, s.spriteY + f.headY / 2 - g.anchorY / 2, w, (g.h + 1) / 2};
}

void drawGameGear(M5Canvas &canvas, const GameSheet &s) {
  Rect r = gameGearRect(s);
  if (rectEmpty(r) || !meetsClip(canvas, r)) {
    return;
  }
  if (s.half) {
    blitHalfRows(canvas, s.gear->pixels, s.gear->w, s.gear->h, 0, r.h - 1, r.x, r.y, s.flip);
  } else {
    drawGear(canvas, {s.frame, s.spriteX, s.spriteY, s.flip}, s.gear);
  }
}

void drawHold(M5Canvas &canvas, const GameHold &h) {
  if (!meetsClip(canvas, gameHoldRect(h))) {
    return;
  }
  const HoldColors &c = kHoldColors[h.look];
  for (int y = 0; y < kHoldSize; y++) {
    const char *row = kHoldArt[h.look][y];
    for (int x = 0; x < kHoldSize; x++) {
      char p = row[x];
      if (p == '.') {
        continue;
      }
      uint16_t color = p == '#' ? c.color : p == 'h' ? c.light : p == 'd' ? c.shade : p == 'w' ? kHoldGlint : kHoldInk;
      canvas.drawPixel(h.x + x, h.y + y, color);
    }
  }
}

void drawWall(M5Canvas &canvas, const Rect &clip) {
  const Rect &f = kFieldRect;
  canvas.fillRect(f.x, f.y, f.w, kPadTop, kWall);
  for (int row = 0; 8 + row * kNutStep < kPadTop; row++) {
    int y = f.y + 8 + row * kNutStep;
    if (y + 2 <= clip.y || y >= clip.y + clip.h) {
      continue;
    }
    for (int x = f.x + 8 + (row % 2) * (kNutStep / 2); x < f.x + f.w; x += kNutStep) {
      if (x + 2 > clip.x && x < clip.x + clip.w) {
        canvas.fillRect(x, y, 2, 2, kWallNut);
      }
    }
  }
  int padY = f.y + kPadTop;
  canvas.fillRect(f.x, padY, f.w, kFieldH - kPadTop, kPad);
  canvas.drawFastHLine(f.x, padY, f.w, kPadEdge);
  for (int x = f.x + kPadSeamStep - 1; x < f.x + f.w; x += kPadSeamStep) {
    canvas.drawFastVLine(x, padY + 2, kFieldH - kPadTop - 2, kPadSeam);
  }
}

void drawSpark(M5Canvas &canvas, int x, int y) {
  canvas.drawFastHLine(x - 3, y, 7, kHoldGlint);
  canvas.drawFastVLine(x, y - 3, 7, kHoldGlint);
  canvas.drawPixel(x, y, kName);
}

void drawResults(M5Canvas &canvas, const GameSheet &s) {
  const Rect &r = kResultsRect;
  const int lines = 2 * kCapPx + 8 + kCapPx + 6 + kCapPx;
  int top = r.y + (r.h - lines) / 2;
  canvas.fillRectAlpha(r.x + 48, top - 7, r.w - 96, lines + 14, 150, kInk);
  drawCenteredText(canvas, r.x, top, r.w, 2 * kCapPx, "TIME!", 2, kName);
  char line[16];
  snprintf(line, sizeof(line), "SCORE %d", s.score);
  drawCenteredText(canvas, r.x, top + 2 * kCapPx + 8, r.w, kCapPx, line, 1, kPaper);
  if (s.newBest) {
    snprintf(line, sizeof(line), "NEW BEST!");
  } else {
    snprintf(line, sizeof(line), "BEST %d", s.best);
  }
  drawCenteredText(canvas, r.x, top + 3 * kCapPx + 14, r.w, kCapPx, line, 1, s.newBest ? kName : kPaper);
}

// Everything in the field stays inside it: a hold slides in under its top edge.
void drawField(M5Canvas &canvas, const GameSheet &s) {
  int32_t cx, cy, cw, ch;
  canvas.getClipRect(&cx, &cy, &cw, &ch);
  Rect clip = clipRect({(int)cx, (int)cy, (int)cw, (int)ch}, kFieldRect);
  if (rectEmpty(clip)) {
    return;
  }
  canvas.setClipRect(clip.x, clip.y, clip.w, clip.h);
  drawWall(canvas, clip);
  for (const GameHold &h : s.holds) {
    if (h.on && h.y + kHoldSize > kFieldRect.y + kPadTop) {
      drawHold(canvas, h);
    }
  }
  if (s.frame && meetsClip(canvas, gameClimberRect(s))) {
    if (s.half) {
      blitHalf(canvas, *s.frame, s.spriteX, s.spriteY, s.flip);
    } else {
      blitPicture(canvas, s.frame->pixels, s.spriteX, s.spriteY, kSpriteW, kSpriteH, s.flip);
    }
  }
  drawGameGear(canvas, s);
  for (const GameHold &h : s.holds) {
    if (h.on && h.y + kHoldSize <= kFieldRect.y + kPadTop) {
      drawHold(canvas, h);
    }
  }
  for (const GamePop &p : s.pops) {
    if (p.spark && meetsClip(canvas, popSparkRect(p))) {
      drawSpark(canvas, p.x, p.sparkY);
    }
    if (p.on && meetsClip(canvas, popPointsRect(p))) {
      char points[4];
      snprintf(points, sizeof(points), "+%d", p.points);
      drawPx(canvas, p.x - kGlyphPx, p.y, points, 1, kName);
    }
  }
  if (s.hint) {
    drawCenteredText(canvas, kHintRect.x, kHintRect.y, kHintRect.w, kHintRect.h, kTiltHint, 1, kPaper);
  }
  if (s.over) {
    drawResults(canvas, s);
  }
  for (int i = 0; i < kGameConfetti && s.confettiMs >= 0; i++) {
    Rect dot = confettiDotRect(i, s.confettiMs);
    canvas.fillRect(dot.x, dot.y, dot.w, dot.h, kConfettiColors[i % (sizeof(kConfettiColors) / sizeof(kConfettiColors[0]))]);
  }
  const Rect &bar = kRoundBarRect;
  canvas.fillRect(bar.x, bar.y, bar.w, bar.h, kTrack);
  canvas.fillRect(bar.x, bar.y, s.barW, bar.h, s.barW < kRoundBarLate ? kRoundLate : kName);
  canvas.setClipRect(cx, cy, cw, ch);
}

// The round under the PLAY sheet's title line, which play.h draws with BACK.
void drawRound(M5Canvas &canvas, int theme, const GameSheet &sheet) {
  if (!sheet.on) {
    return;
  }
  if (sheet.over) {
    Rect again = againChipRect();
    drawRockButton(canvas, theme, again.x, again.y, again.w, again.h, "AGAIN", sheet.againDown);
  } else {
    char line[16];
    snprintf(line, sizeof(line), "SCORE %d", sheet.score);
    drawRightText(canvas, backChipRect().x - 8, kPanelY + kPanelSlice, kSheetChipH, line, 1, sheet.scoreLit ? kName : kPaper);
  }
  canvas.drawRect(kFieldRect.x - 1, kFieldRect.y - 1, kFieldRect.w + 2, kFieldRect.h + 2, kInk);
  drawField(canvas, sheet);
}

bool sameGameClimber(const GameSheet &a, const GameSheet &b) {
  return a.frame == b.frame && a.spriteX == b.spriteX && a.spriteY == b.spriteY && a.flip == b.flip && a.half == b.half
      && a.gear == b.gear;
}

bool sameGameHold(const GameHold &a, const GameHold &b) {
  if (!a.on || !b.on) {
    return a.on == b.on;
  }
  return a.look == b.look && a.x == b.x && a.y == b.y;
}

bool sameGamePop(const GamePop &a, const GamePop &b) {
  if (!a.on || !b.on) {
    return a.on == b.on;
  }
  return a.points == b.points && a.x == b.x && a.y == b.y && a.spark == b.spark && a.sparkY == b.sparkY;
}

// The most rects gameDamage adds in one frame: where each thing that moves
// was and is (the climber and its gear, the holds, the pops with their
// sparks, and the confetti), plus AGAIN, the score, the round's bar, and the
// hint.
const int kRoundDamage = 2 * (2 + kMaxHolds + 2 * kCatches + kGameConfetti) + 4;

// A round that starts or ends redraws the sheet. In between, each thing that
// moves in the field damages where it was and where it is. add takes a Rect.
template <typename Add>
void gameDamage(const GameSheet &was, const GameSheet &now, Add add) {
  auto moved = [&](const Rect &before, const Rect &after) {
    add(clipRect(before, kFieldUnderBar));
    add(clipRect(after, kFieldUnderBar));
  };
  if (was.on != now.on || was.over != now.over) {
    add(kPanelRect);
    return;
  }
  if (!now.on) {
    return;
  }
  if (was.againDown != now.againDown) {
    add(againChipRect());
  }
  if (was.score != now.score || was.scoreLit != now.scoreLit) {
    add(scoreRect());
  }
  if (was.barW != now.barW) {
    add(roundBarChange(was.barW, now.barW));
  }
  if (was.hint != now.hint) {
    add(kHintRect);
  }
  if (!sameGameClimber(was, now)) {
    moved(gameClimberRect(was), gameClimberRect(now));
    moved(gameGearRect(was), gameGearRect(now));
  }
  for (int i = 0; i < kMaxHolds; i++) {
    if (!sameGameHold(was.holds[i], now.holds[i])) {
      moved(gameHoldRect(was.holds[i]), gameHoldRect(now.holds[i]));
    }
  }
  for (int i = 0; i < kCatches; i++) {
    if (!sameGamePop(was.pops[i], now.pops[i])) {
      moved(popPointsRect(was.pops[i]), popPointsRect(now.pops[i]));
      moved(popSparkRect(was.pops[i]), popSparkRect(now.pops[i]));
    }
  }
  if (was.confettiMs != now.confettiMs) {
    for (int i = 0; i < kGameConfetti; i++) {
      moved(confettiDotRect(i, was.confettiMs), confettiDotRect(i, now.confettiMs));
    }
  }
}
