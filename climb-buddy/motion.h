#pragma once

// Where the climber is and which pose it holds: idle pacing for each mood,
// and the scripted attempt, send, rest, and boost. Poses change on the
// 125 ms tick, as pixel art does, and positions move every paint. See
// "Adding frames" in the README.

#include <math.h>
#include <M5Unified.h>
#include "characters.h"

const int kTickMs = 125;
const uint32_t kHopMs = 4 * kTickMs;
const uint32_t kClimbMs = 14 * kTickMs;
const uint32_t kCheerMs = 18 * kTickMs;
const uint32_t kTryMs = 500;

const int kActIdle = 0;
const int kActTry = 1;
const int kActClimb = 2;
const int kActCheer = 3;
const int kActRest = 4;
const int kActBoost = 5;
const int kActPet = 6;
const uint32_t kPetMs = 480;

int gAct = kActIdle;
uint32_t gActStart = 0;

// How far round its 4 s walk the climber is, `ms` into idle, in turns. The
// walk starts at home, where every act but a send leaves the climber.
float pacePhase(const Character &who, uint32_t ms) {
  float start = 0.0f;
  if (!who.paceInPlace) {
    float home = (float)(who.homeX - who.paceA) / (float)(who.paceB - who.paceA);
    start = acosf(1.0f - 2.0f * home) / 6.2831853f;
  }
  return (ms % 4000) / 4000.0f + start;
}

// Idle placement `ms` after the climber went idle.
void idlePlace(const Character &who, int mood, uint32_t ms, int &x, int &feet, bool &flip, const ArtClip *&clip) {
  int tick = (int)((ms / kTickMs) % 32);
  flip = false;
  x = who.homeX;
  feet = who.homeFeet;
  if (mood == kMoodSad) {
    if (who.okayStyle == 3) {
      bool slump = tick < 22;
      clip = slump ? &who.sadAlt : &who.sad;
      feet += (slump && ((tick / 6) % 2)) ? 1 : 0;
    } else {
      clip = (tick < 20) ? &who.sad : &who.sadAlt;
      feet += ((tick / 6) % 2) ? 1 : 0;
    }
    return;
  }
  if (mood == kMoodOkay) {
    if (who.okayStyle == 1) {
      float phase = pacePhase(who, ms);
      float wave = 0.5f - 0.5f * cosf(phase * 6.2831853f);
      x = who.paceA + (int)((who.paceB - who.paceA) * wave + 0.5f);
      flip = sinf(phase * 6.2831853f) <= 0.0f;
      clip = ((tick / 2) % 2) ? &who.okayAlt : &who.okay;
      return;
    }
    bool alt = false;
    if (who.okayStyle == 3) {
      alt = tick < 20;
    } else if (who.okayStyle == 2) {
      alt = tick >= 18 && tick <= 27;
    } else {
      alt = (tick % 16) >= 12;
    }
    clip = alt ? &who.okayAlt : &who.okay;
    return;
  }

  float phase = pacePhase(who, ms);
  float wave = 0.5f - 0.5f * cosf(phase * 6.2831853f);
  bool movingRight = sinf(phase * 6.2831853f) > 0.0f;
  if (who.paceInPlace) {
    int sway = who.hopTenths < 10 ? 4 : 10;
    x = who.homeX + (int)(sway * sinf(phase * 6.2831853f));
  } else {
    x = who.paceA + (int)((who.paceB - who.paceA) * wave + 0.5f);
    // Dusty's drawing faces left. Kip's faces right. Both turn toward the way they walk.
    flip = who.facesLeft ? movingRight : !movingRight;
  }
  int hopPhase = tick % 4;
  float hop = sinf(3.1415926f * (ms % kHopMs) / kHopMs) * 7.0f * who.hopTenths / 10.0f;
  feet = who.homeFeet - (int)hop;
  clip = (hopPhase == 1 || hopPhase == 2) ? &who.happyHop : &who.happy;
}

struct Step {
  int x;
  int y;
  bool flip;
  bool hang;
  int cheer;  // ticks into the cheer on top, -1 before it
  int ground; // feet row of the ground or ledge under the climber, -1 off it
  const ArtClip *clip;
};

int climbX(const Character &who, int index) { return who.climb[index * 2]; }
int climbY(const Character &who, int index) { return who.climb[index * 2 + 1]; }

int mix(int a, int b, int t, int span) {
  if (span <= 0) {
    return b;
  }
  return a + (b - a) * t / span;
}

const ArtClip *goatHopClip(const Character &who, int step, int steps) {
  if (steps == 5) {
    const ArtClip *poses[] = {&who.crouch, &who.leap, &who.scramble, &who.scrambleAlt, &who.land};
    return poses[step];
  }
  const ArtClip *poses[] = {&who.crouch, &who.leap, &who.scrambleAlt, &who.land};
  return poses[step];
}

void goatHop(const Character &who, int step, int steps, int arc, int ax, int ay, int bx, int by, Step &out) {
  int last = steps - 1;
  float u = (float)step / (float)last;
  if (step == 0) {
    out.x = ax;
    out.y = ay;
  } else if (step == last) {
    out.x = bx;
    out.y = by;
  } else {
    out.x = ax + (int)((bx - ax) * u);
    out.y = ay + (int)((by - ay) * u) - (int)(arc * sinf(3.1415926f * u));
  }
  out.flip = bx < ax;
  out.hang = false;
  out.cheer = -1;
  out.ground = step == 0 ? ay : (step == last ? by : -1);
  out.clip = goatHopClip(who, step, steps);
}

// One frame of an attempt or a send. Returns false when the sequence is over.
bool actionStep(const Character &who, int whoIndex, int act, int frame, Step &out) {
  out.flip = false;
  out.hang = false;
  out.cheer = -1;
  out.ground = -1;
  int sx = who.homeX;
  int sy = who.homeFeet;

  if (whoIndex == 0 && act == kActTry) {
    if (frame < 8) {
      out.x = mix(sx, climbX(who, 0), frame, 7);
      out.y = sy;
      out.ground = sy;
      out.clip = (frame % 2) ? &who.happy : &who.okay;
      return true;
    }
    frame -= 8;
    if (frame < 7) {
      const ArtClip *poses[] = {
        &who.cling, &who.clingReachR, &who.clingReachL, &who.clingJam, &who.clingJam, &who.clingSlip, &who.clingSlip
      };
      const int up[] = {0, 6, 12, 18, 18, 8, 0};
      out.x = climbX(who, 0);
      out.y = climbY(who, 0) - up[frame];
      out.clip = poses[frame];
      return true;
    }
    frame -= 7;
    if (frame < 8) {
      out.x = mix(climbX(who, 0), sx, frame, 7);
      out.y = sy;
      out.ground = sy;
      out.flip = true;
      out.clip = frame < 3 ? &who.sad : &who.okay;
      return true;
    }
    return false;
  }

  if (whoIndex == 3 && act == kActTry) {
    if (frame < 6) {
      out.x = sx;
      out.y = sy;
      out.ground = sy;
      out.clip = frame < 4 ? &who.okay : &who.happy;
      return true;
    }
    frame -= 6;
    if (frame < 7) {
      const ArtClip *poses[] = {
        &who.hang, &who.hangReachR, &who.hangReachL, &who.hangStrain, &who.hangStrain, &who.hangOne, &who.hangSad
      };
      const int drop[] = {0, -8, -16, -16, -14, -4, 6};
      out.x = climbX(who, 0);
      out.y = climbY(who, 0) + drop[frame];
      out.hang = true;
      out.clip = poses[frame];
      return true;
    }
    frame -= 7;
    if (frame < 6) {
      out.x = sx;
      out.y = sy;
      out.ground = sy;
      out.clip = frame < 3 ? &who.sadAlt : &who.okay;
      return true;
    }
    return false;
  }

  if (whoIndex == 2 && act == kActTry) {
    if (frame < 8) {
      out.x = mix(sx, climbX(who, 0) - 24, frame, 7);
      out.y = sy;
      out.ground = sy;
      out.clip = &who.okay;
      return true;
    }
    frame -= 8;
    if (frame < 6) {
      const int dx[] = {0, 4, 8, 10, 8, 4};
      const int dy[] = {0, -8, -14, -14, -6, 0};
      out.x = climbX(who, 1) - 16 + dx[frame];
      out.y = climbY(who, 1) + dy[frame] + 2;
      out.ground = dy[frame] == 0 ? climbY(who, 1) + 2 : -1;
      out.clip = frame == 5 ? &who.okayAlt : &who.sendClimb;
      return true;
    }
    frame -= 6;
    if (frame < 9) {
      out.x = mix(climbX(who, 1) - 12, sx, frame, 8);
      out.y = sy;
      out.ground = sy;
      out.clip = frame < 3 ? &who.sad : &who.okay;
      return true;
    }
    return false;
  }

  if (whoIndex == 1 && act == kActTry) {
    int bx = climbX(who, 0);
    int by = climbY(who, 0);
    int l4x = climbX(who, 1);
    int l4y = climbY(who, 1);
    int n1x = climbX(who, 2);
    int n1y = climbY(who, 2);
    if (frame < 5) {
      out.x = mix(sx, bx, frame, 4);
      out.y = sy;
      out.ground = sy;
      out.flip = true;
      out.clip = (frame % 2) ? &who.okayAlt : &who.okay;
      return true;
    }
    frame -= 5;
    if (frame < 5) {
      goatHop(who, frame, 5, 9, bx, by, l4x, l4y, out);
      return true;
    }
    frame -= 5;
    if (frame == 0) {
      out.x = l4x;
      out.y = l4y;
      out.ground = l4y;
      out.clip = &who.happy;
      return true;
    }
    frame -= 1;
    if (frame < 5) {
      goatHop(who, frame, 5, 9, l4x, l4y, n1x, n1y, out);
      return true;
    }
    frame -= 5;
    if (frame < 2) {
      out.x = n1x + 1;
      out.y = n1y - 1;
      out.ground = n1y - 1;
      out.flip = true;
      out.clip = frame == 0 ? &who.land : &who.scramble;
      return true;
    }
    frame -= 2;
    if (frame < 3) {
      const int dx[] = {-3, -7, -10};
      const int dy[] = {6, 16, 26};
      out.x = n1x + dx[frame];
      out.y = n1y + dy[frame];
      out.flip = true;
      out.clip = &who.slip;
      return true;
    }
    frame -= 3;
    if (frame == 0) {
      out.x = l4x + 2;
      out.y = l4y;
      out.ground = l4y;
      out.clip = &who.land;
      return true;
    }
    frame -= 1;
    if (frame < 6) {
      out.x = l4x;
      out.y = l4y;
      out.ground = l4y;
      out.flip = (frame % 2) == 0;
      out.clip = &who.dazed;
      return true;
    }
    frame -= 6;
    if (frame < 4) {
      goatHop(who, frame, 4, 6, l4x, l4y, sx, sy, out);
      return true;
    }
    frame -= 4;
    if (frame < 3) {
      out.x = sx;
      out.y = sy;
      out.ground = sy;
      out.flip = true;
      out.clip = &who.okay;
      return true;
    }
    return false;
  }

  if (whoIndex == 0 && act == kActClimb) {
    if (frame < 5) {
      out.x = mix(sx, climbX(who, 0), frame, 4);
      out.y = sy - ((frame % 2) ? 3 : 0);
      out.ground = sy;
      out.clip = (frame % 2) ? &who.happyHop : &who.happy;
      return true;
    }
    frame -= 5;
    if (frame < 12) {
      float u = frame / 11.0f * 2.0f;
      int index = (int)u;
      if (index > 1) {
        index = 1;
      }
      float blend = u - index;
      int x0 = climbX(who, index);
      int y0 = climbY(who, index);
      int x1 = climbX(who, index + 1);
      int y1 = climbY(who, index + 1);
      out.x = x0 + (int)((x1 - x0) * blend);
      out.y = y0 + (int)((y1 - y0) * blend);
      const ArtClip *poses[] = {&who.cling, &who.clingReachR, &who.clingReachL, &who.clingJam};
      out.clip = (frame % 4 == 3) ? &who.clingReachR : poses[frame % 4];
      return true;
    }
    frame -= 12;
    if (frame == 0) {
      out.x = climbX(who, 3);
      out.y = climbY(who, 3);
      out.clip = &who.clingTop;
      return true;
    }
    if (frame == 1) {
      out.x = climbX(who, 3);
      out.y = climbY(who, 3) - 14;
      out.clip = &who.clingTop;
      return true;
    }
    frame -= 2;
    if (frame < 18) {
      float hop = fabsf(sinf(3.1415926f * frame / 6.0f)) * 5.0f;
      out.x = who.topX;
      out.y = who.topFeet - (int)hop;
      out.ground = who.topFeet;
      out.clip = &who.sendCheer;
      out.cheer = frame;
      return true;
    }
    return false;
  }

  if (whoIndex == 3 && act == kActClimb) {
    if (frame == 0) {
      out.x = sx;
      out.y = sy;
      out.ground = sy;
      out.clip = &who.happy;
      return true;
    }
    if (frame == 1) {
      out.x = sx;
      out.y = sy - 8;
      out.ground = sy;
      out.clip = &who.happyHop;
      return true;
    }
    frame -= 2;
    if (frame < 12) {
      float u = frame / 11.0f * 2.0f;
      int index = (int)u;
      if (index > 1) {
        index = 1;
      }
      float blend = u - index;
      int x0 = climbX(who, index);
      int y0 = climbY(who, index);
      int x1 = climbX(who, index + 1);
      int y1 = climbY(who, index + 1);
      out.x = x0 + (int)((x1 - x0) * blend) + (int)(2 * sinf(frame * 1.3f));
      out.y = y0 + (int)((y1 - y0) * blend);
      const ArtClip *poses[] = {&who.hang, &who.hangReachR, &who.hang, &who.hangReachL};
      out.hang = true;
      out.clip = poses[frame % 4];
      return true;
    }
    frame -= 12;
    if (frame == 0) {
      out.x = climbX(who, 3);
      out.y = climbY(who, 3);
      out.hang = true;
      out.clip = &who.hangTop;
      return true;
    }
    if (frame == 1) {
      out.x = climbX(who, 3);
      out.y = climbY(who, 3) - 4;
      out.hang = true;
      out.clip = &who.hangTop;
      return true;
    }
    frame -= 2;
    if (frame < 18) {
      float hop = fabsf(sinf(3.1415926f * frame / 6.0f)) * 4.0f;
      out.x = who.topX;
      out.y = who.topFeet - (int)hop;
      out.ground = who.topFeet;
      out.clip = &who.sendCheer;
      out.cheer = frame;
      return true;
    }
    return false;
  }

  if (whoIndex == 1 && act == kActClimb) {
    if (frame < 4) {
      out.x = mix(sx, climbX(who, 0), frame, 3);
      out.y = sy;
      out.ground = sy;
      out.flip = true;
      out.clip = (frame % 2) ? &who.okayAlt : &who.okay;
      return true;
    }
    frame -= 4;
    int segments = who.climbPoints - 1;
    if (frame < segments * 6) {
      int segment = frame / 6;
      int step = frame % 6;
      int ax = climbX(who, segment);
      int ay = climbY(who, segment);
      int bx = climbX(who, segment + 1);
      int by = climbY(who, segment + 1);
      if (step < 5) {
        goatHop(who, step, 5, 9, ax, ay, bx, by, out);
      } else {
        out.x = bx;
        out.y = by;
        out.ground = by;
        out.flip = bx < ax;
        out.clip = &who.happy;
      }
      return true;
    }
    frame -= segments * 6;
    if (frame < 18) {
      float hop = fabsf(sinf(3.1415926f * frame / 6.0f)) * 4.0f;
      out.x = who.topX;
      out.y = who.topFeet - (int)hop;
      out.ground = who.topFeet;
      out.clip = &who.cheer2;
      out.cheer = frame;
      return true;
    }
    return false;
  }

  if (whoIndex == 2 && act == kActClimb) {
    if (frame < 6) {
      out.x = mix(sx, climbX(who, 0), frame, 6);
      out.ground = mix(sy, climbY(who, 0), frame, 6);
      out.y = out.ground - ((frame % 2) ? 3 : 0);
      out.clip = (frame % 2) ? &who.happyHop : &who.happy;
      return true;
    }
    frame -= 6;
    if (frame < 14) {
      float u = frame / 13.0f * (who.climbPoints - 1);
      int index = (int)u;
      if (index > who.climbPoints - 2) {
        index = who.climbPoints - 2;
      }
      float blend = u - index;
      out.x = climbX(who, index) + (int)((climbX(who, index + 1) - climbX(who, index)) * blend);
      out.y = climbY(who, index) + (int)((climbY(who, index + 1) - climbY(who, index)) * blend);
      out.x += (int)(2 * sinf(frame * 1.7f));
      out.clip = &who.sendClimb;
      return true;
    }
    frame -= 14;
    if (frame < 18) {
      float hop = fabsf(sinf(3.1415926f * frame / 6.0f)) * 6.0f;
      out.x = who.topX;
      out.y = who.topFeet - (int)hop;
      out.ground = who.topFeet;
      out.clip = &who.sendCheer;
      out.cheer = frame;
      return true;
    }
    return false;
  }

  return false;
}

// Both steps stand on the same ground, give or take a slope.
bool sameGround(const Step &a, const Step &b) {
  return a.ground >= 0 && b.ground >= 0 && abs(a.ground - b.ground) <= 4;
}

// The latest step of the running script, at or before `frame`, whose feet
// came down on ground the step before was not on and stayed for the step
// after, so touching a ledge on the way past does not count. Returns how
// long ago it began, `part` ms into `frame`, or -1 if that is `withinMs` or
// more.
int lastLanding(const Character &who, int whoIndex, int frame, int part, int withinMs, Step &landing) {
  for (int back = 0; back * kTickMs + part < withinMs && frame - back >= 1; back++) {
    int f = frame - back;
    Step before;
    Step after;
    actionStep(who, whoIndex, gAct, f, landing);
    actionStep(who, whoIndex, gAct, f - 1, before);
    bool stays = actionStep(who, whoIndex, gAct, f + 1, after) && sameGround(landing, after);
    if (stays && !sameGround(before, landing)) {
      return back * kTickMs + part;
    }
  }
  return -1;
}

// Ends an attempt or send whose script ran out, a rest or boost after
// 1.2 s, and a pat after kPetMs. Idle then counts from `now`.
void settleAction(int whoIndex, uint32_t now) {
  Step step;
  int frame = (int)((now - gActStart) / kTickMs);
  bool scriptOver = (gAct == kActTry || gAct == kActClimb) && !actionStep(kCharacters[whoIndex], whoIndex, gAct, frame, step);
  bool restOver = (gAct == kActRest || gAct == kActBoost) && now - gActStart > 1200;
  bool petOver = gAct == kActPet && now - gActStart > kPetMs;
  if (scriptOver || restOver || petOver) {
    gAct = kActIdle;
    gActStart = now;
  }
}

void beginTry() {
  if (gAct != kActIdle) {
    return;
  }
  gAct = kActTry;
  gActStart = millis();
}

void beginBoost() {
  gAct = kActBoost;
  gActStart = millis();
}

void beginRest() {
  gAct = kActRest;
  gActStart = millis();
}

void beginPet() {
  gAct = kActPet;
  gActStart = millis();
}

void beginSend() {
  gAct = kActClimb;
  gActStart = millis();
}

void cancelAction() {
  gAct = kActIdle;
  gActStart = millis();
}
