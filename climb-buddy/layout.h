#pragma once

#include <stdint.h>

const int kSceneTop = 20;

// Where each climber stands, walks, and climbs.
//
// Numbers are in the 320x180 background, not the full screen.
// Add 20 to y to get a screen coordinate (the status bar is 20 pixels).
// home is the idle spot. paceA/paceB are the left and right of a walk.
// climb points are in order from the ground upward.
// top is where the cheer pose lands.
//
// Dusty and Momo climb a vertical line. Kip hops Half Dome ledge to ledge.
// Craggy's path crosses the lavender pad and up the boulder.
// When a new background moves a foothold, edit this file only.

struct Spot {
  int16_t homeX;
  int16_t homeFeet;
  int16_t paceA;
  int16_t paceB;
  int16_t topX;
  int16_t topFeet;
};

// Dusty: base, mid, top of the crack, then the lip under the rim.
const int16_t kDustyClimb[] = {160, 176, 160, 150, 160, 130, 160, 112};
const Spot kDustySpot = {120, 172, 100, 150, 157, 69};

// Kip: low ledge, then each foothold up to the highest ledge.
const int16_t kKipClimb[] = {
  188, 133, 152, 119, 179, 104, 156, 90, 180, 77, 156, 64, 177, 53, 156, 42
};
const Spot kKipSpot = {196, 133, 182, 212, 156, 42};

// Craggy: ground, pad, two steps, then the top of the boulder.
const int16_t kCraggyClimb[] = {150, 152, 172, 141, 194, 124, 204, 100, 214, 74};
const Spot kCraggySpot = {86, 160, 66, 112, 216, 63};

// Momo: hand-height on the tufas (base, mid, top), then the lip. Cheer uses topFeet.
const int16_t kMomoClimb[] = {160, 108, 160, 84, 160, 62, 160, 50};
const Spot kMomoSpot = {158, 124, 150, 168, 156, 57};
