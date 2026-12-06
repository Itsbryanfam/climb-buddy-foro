#pragma once

// The PLAY sheet's game, Catch. Holds drop down a gym wall, and the climber,
// steered by tilting the board, runs along the crash pad to catch them. A
// round lasts kRoundMs and scores a point a hold, kGoldPoints for a gold one.
// The first holds teach the tilt: one to the left, one at the left wall, one
// back to the right, and a gold one where a climber who came back stands.
// The game earns no happiness and saves nothing. The best score lasts until
// the board restarts.

#include <stdint.h>
#include "switches.h"

// The field in its own pixels: x from its left wall, y down from its top.
const int kFieldW = 260;
const int kFieldH = 124;
// The crash pad's top, under the climber's feet.
const int kPadTop = 110;
const int kHoldSize = 14;
// A hold whose bottom reaches this line meets the climber's raised hands, and
// can still be caught kCatchBand lower.
const int kCatchY = kPadTop - 24;
const int kCatchBand = 12;
// How far from the climber's middle a hold is caught.
const int kCatchReach = 18;
// The climber stops this far from a wall.
const int kClimberHalf = 15;
const uint32_t kRoundMs = 25000;
const uint32_t kGameTickMs = 10;
// The climber's top speed at 1 g of tilt, in px/s. A board held within
// kTiltDeadMg of flat counts as flat.
const int kRunPxPerG = 240;
const int kTiltDeadMg = 80;
const int kMaxHolds = 6;
const int kGoldEvery = 6;
const int kGoldPoints = 3;
// A missed hold lies on the pad this long.
const uint32_t kLandedMs = 500;
const int kHoldLooks = 3;

enum class HoldState : uint8_t { Gone, Falling, Landed };

struct Hold {
  HoldState state;
  bool gold;
  uint8_t look;
  int16_t x;  // middle
  int32_t y256;  // top, in 1/256 px
  int16_t speed;  // px/s
  uint32_t landedMs;
};

struct Catch {
  bool on;
  int16_t x;
  uint8_t points;
  uint32_t ms;
};

const int kCatches = 2;

struct Game {
  bool over;
  uint32_t startMs;  // millis() at the start
  uint32_t ms;  // round time stepped so far
  int32_t x256;  // the climber's middle, in 1/256 px
  int32_t v256;  // its speed, px/s in 1/256
  bool facingLeft;
  bool moved;
  int score;
  int best;
  bool newBest;
  int dropped;
  uint32_t nextDropMs;
  // Rounds started since the board did, which picks where the holds fall, so
  // each round's holds differ and the same tilts always score the same.
  int round;
  uint32_t rng;
  Hold holds[kMaxHolds];
  Catch catches[kCatches];
  int lastCatch;
};

struct Drop {
  uint32_t ms;
  int16_t x;
};

// Timed so the day scripts' tilts, left from 1.2 s and right from 2 s, catch
// them all, and a climber who never tilts catches none.
const Drop kOpening[] = {{0, 70}, {340, 20}, {1050, 105}, {1640, 150}};
const int kOpeningDrops = sizeof(kOpening) / sizeof(kOpening[0]);

inline int clampInt(int v, int lo, int hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

inline uint32_t nextRandom(uint32_t &state) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

inline int climberX(const Game &g) {
  return g.x256 >> 8;
}

// Holds fall faster and come closer together as the round goes on.
inline int holdSpeed(uint32_t ms) {
  return 55 + (int)(45 * ms / kRoundMs);
}

inline uint32_t dropGap(uint32_t ms) {
  return 950 - 400 * ms / kRoundMs;
}

inline void startGame(Game &g, uint32_t now) {
  int best = g.best;
  int round = g.round + 1;
  g = {};
  g.best = best;
  g.round = round;
  g.startMs = now;
  g.x256 = (kFieldW / 2) << 8;
  g.rng = ((uint32_t)round * 2654435761u) | 1u;
  g.nextDropMs = kOpening[0].ms;
  g.lastCatch = -1;
}

inline void dropHold(Game &g) {
  int x;
  if (g.dropped < kOpeningDrops) {
    x = kOpening[g.dropped].x;
  } else {
    x = kHoldSize / 2 + 2 + (int)(nextRandom(g.rng) % (uint32_t)(kFieldW - kHoldSize - 4));
  }
  bool gold = g.dropped % kGoldEvery == kOpeningDrops - 1;
  uint8_t look = (uint8_t)(nextRandom(g.rng) % kHoldLooks);
  for (Hold &h : g.holds) {
    if (h.state == HoldState::Gone) {
      h = {HoldState::Falling, gold, look, (int16_t)x, -kHoldSize * 256, (int16_t)holdSpeed(g.ms), 0};
      break;
    }
  }
  g.dropped++;
  uint32_t at = g.nextDropMs;
  g.nextDropMs = g.dropped < kOpeningDrops ? kOpening[g.dropped].ms : at + dropGap(at);
}

inline void catchHold(Game &g, Hold &h) {
  int points = h.gold ? kGoldPoints : 1;
  g.score += points;
  g.lastCatch = (g.lastCatch + 1) % kCatches;
  g.catches[g.lastCatch] = {true, h.x, (uint8_t)points, g.ms};
  h.state = HoldState::Gone;
}

inline void endRound(Game &g) {
  g.over = true;
  for (Hold &h : g.holds) {
    h.state = HoldState::Gone;
  }
  g.newBest = g.score > g.best;
  if (g.newBest) {
    g.best = g.score;
  }
}

inline void tickGame(Game &g, int tiltMg) {
  int tilt = clampInt(tiltMg, -1000, 1000);
  if (tilt > -kTiltDeadMg && tilt < kTiltDeadMg) {
    tilt = 0;
  }
  int32_t target = tilt * kRunPxPerG * 256 / 1000;
  g.v256 += (target - g.v256) / 5;
  g.x256 += g.v256 / 100;
  int32_t lo = kClimberHalf << 8;
  int32_t hi = (kFieldW - kClimberHalf) << 8;
  if (g.x256 <= lo || g.x256 >= hi) {
    g.x256 = g.x256 <= lo ? lo : hi;
    g.v256 = 0;
  }
  if (g.v256 > 20 * 256 || g.v256 < -20 * 256) {
    g.facingLeft = g.v256 < 0;
    g.moved = true;
  }
  g.ms += kGameTickMs;
  while (g.ms >= g.nextDropMs) {
    dropHold(g);
  }
  int x = climberX(g);
  for (Hold &h : g.holds) {
    if (h.state == HoldState::Falling) {
      h.y256 += h.speed * 256 / 100;
      int bottom = (h.y256 >> 8) + kHoldSize;
      int off = h.x - x;
      if (bottom >= kCatchY && bottom <= kCatchY + kCatchBand && off >= -kCatchReach && off <= kCatchReach) {
        catchHold(g, h);
      } else if (bottom >= kPadTop) {
        h.state = HoldState::Landed;
        h.y256 = (kPadTop - kHoldSize + 2) * 256;
        h.landedMs = g.ms;
      }
    } else if (h.state == HoldState::Landed && g.ms - h.landedMs >= kLandedMs) {
      h.state = HoldState::Gone;
    }
  }
  if (g.ms >= kRoundMs) {
    endRound(g);
  }
}

// Plays the round up to now, in fixed steps, with the board's tilt in
// thousandths of g along its x axis: below 0 when it leans toward its left
// edge, which runs the climber left.
inline void stepGame(Game &g, uint32_t now, int tiltMg) {
  uint32_t elapsed = now - g.startMs;
  while (!g.over && g.ms + kGameTickMs <= elapsed) {
    tickGame(g, tiltMg);
  }
}
