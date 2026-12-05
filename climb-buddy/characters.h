#pragma once

// The four climbers. Picture data is generated into generated/*_art.h.
// Feet positions are in the 320x180 scene, under the 20px status bar.
// A feet value is where the bottom of the 80x80 sprite sits.

#include "anim.h"
#include "layout.h"
#include "ambience.h"
#include "generated/dusty_art.h"
#include "generated/kip_art.h"
#include "generated/craggy_art.h"
#include "generated/momo_art.h"

const int kMoodSad = 0;
const int kMoodOkay = 1;
const int kMoodHappy = 2;

struct Character {
  const char *name;
  const char *blurb;
  const uint16_t *backgrounds[3];
  ArtClip happy;
  ArtClip happyHop;
  ArtClip okay;
  ArtClip okayAlt;
  ArtClip sad;
  ArtClip sadAlt;
  ArtClip sendClimb;
  ArtClip sendCheer;
  // Extra poses. A character that does not use one has an empty clip.
  ArtClip cling;
  ArtClip clingReachR;
  ArtClip clingReachL;
  ArtClip clingJam;
  ArtClip clingSad;
  ArtClip clingSlip;
  ArtClip clingTop;
  ArtClip clingWave;
  ArtClip hang;
  ArtClip hangReachR;
  ArtClip hangReachL;
  ArtClip hangStrain;
  ArtClip hangSad;
  ArtClip hangOne;
  ArtClip hangHappy;
  ArtClip hangTop;
  ArtClip crouch;
  ArtClip leap;
  ArtClip scramble;
  ArtClip scrambleAlt;
  ArtClip land;
  ArtClip slip;
  ArtClip cheer2;
  ArtClip dazed;
  bool facesLeft;     // the drawing faces left, so a rightward walk is mirrored
  uint8_t hopTenths;  // 10 = full hop, 6 = a smaller bounce
  uint8_t heartLift;  // how far above the feet a heart pops
  uint8_t shadowHalf;
  int16_t homeX;
  int16_t homeFeet;
  int16_t paceA;
  int16_t paceB;
  bool paceInPlace;   // monkey and boulder bounce near home instead of crossing the scene
  bool canFlip;       // gecko and goat turn around when they walk left
  uint8_t okayStyle;  // 0 blink in place, 1 slow walk, 2 chalk up, 3 sit
  bool hangOnClimb;   // monkey's climb pose hangs from the branch
  const int16_t *climb; // x, feet (or branch) pairs
  uint8_t climbPoints;
  int16_t topX;
  int16_t topFeet;
  Ambience ambience;
};

inline ArtClip clipOf(const ArtFrame *frames, uint8_t count) {
  ArtClip clip;
  clip.frames = frames;
  clip.count = count;
  clip.frameMs = 125;
  return clip;
}

inline ArtClip noClip() {
  ArtClip clip;
  clip.frames = nullptr;
  clip.count = 0;
  clip.frameMs = 125;
  return clip;
}

const Character kCharacters[] = {
  {
    "Dusty", "Chalk-dusted gecko",
    { dusty_bg_sad, dusty_bg_okay, dusty_bg_happy },
    clipOf(dusty_fr_happy, dusty_n_happy),
    clipOf(dusty_fr_happy_hop, dusty_n_happy_hop),
    clipOf(dusty_fr_okay, dusty_n_okay),
    clipOf(dusty_fr_okay_alt, dusty_n_okay_alt),
    clipOf(dusty_fr_sad, dusty_n_sad),
    clipOf(dusty_fr_sad_alt, dusty_n_sad_alt),
    clipOf(dusty_fr_send_climb, dusty_n_send_climb),
    clipOf(dusty_fr_send_cheer, dusty_n_send_cheer),
    clipOf(dusty_fr_cling, dusty_n_cling),
    clipOf(dusty_fr_cling_reach_r, dusty_n_cling_reach_r),
    clipOf(dusty_fr_cling_reach_l, dusty_n_cling_reach_l),
    clipOf(dusty_fr_cling_jam, dusty_n_cling_jam),
    clipOf(dusty_fr_cling_sad, dusty_n_cling_sad),
    clipOf(dusty_fr_cling_slip, dusty_n_cling_slip),
    clipOf(dusty_fr_cling_topout, dusty_n_cling_topout),
    clipOf(dusty_fr_cling_wave, dusty_n_cling_wave),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    true, 10, 68, 18,
    kDustySpot.homeX, kDustySpot.homeFeet, kDustySpot.paceA, kDustySpot.paceB,
    false, true, 0, false,
    kDustyClimb, sizeof(kDustyClimb) / sizeof(kDustyClimb[0]) / 2,
    kDustySpot.topX, kDustySpot.topFeet,
    {kDustyLoopMs, 1, dustyHawk, false}
  },
  {
    "Kip", "Goat in a red helmet",
    { kip_bg_sad, kip_bg_okay, kip_bg_happy },
    clipOf(kip_fr_happy, kip_n_happy),
    clipOf(kip_fr_happy_hop, kip_n_happy_hop),
    clipOf(kip_fr_okay, kip_n_okay),
    clipOf(kip_fr_okay_alt, kip_n_okay_alt),
    clipOf(kip_fr_sad, kip_n_sad),
    clipOf(kip_fr_sad_alt, kip_n_sad_alt),
    clipOf(kip_fr_send_climb, kip_n_send_climb),
    clipOf(kip_fr_send_cheer, kip_n_send_cheer),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    clipOf(kip_fr_crouch, kip_n_crouch),
    clipOf(kip_fr_leap, kip_n_leap),
    clipOf(kip_fr_scramble, kip_n_scramble),
    clipOf(kip_fr_scramble_alt, kip_n_scramble_alt),
    clipOf(kip_fr_land, kip_n_land),
    clipOf(kip_fr_slip, kip_n_slip),
    clipOf(kip_fr_cheer2, kip_n_cheer2),
    clipOf(kip_fr_dazed, kip_n_dazed),
    false, 10, 44, 12,
    kKipSpot.homeX, kKipSpot.homeFeet, kKipSpot.paceA, kKipSpot.paceB,
    false, true, 1, false,
    kKipClimb, sizeof(kKipClimb) / sizeof(kKipClimb[0]) / 2,
    kKipSpot.topX, kKipSpot.topFeet,
    {kKipLoopMs, 2, kipBird, true}
  },
  {
    "Craggy", "Boulder with a chalk bag",
    { craggy_bg_sad, craggy_bg_okay, craggy_bg_happy },
    clipOf(craggy_fr_happy, craggy_n_happy),
    clipOf(craggy_fr_happy_hop, craggy_n_happy_hop),
    clipOf(craggy_fr_okay, craggy_n_okay),
    clipOf(craggy_fr_okay_alt, craggy_n_okay_alt),
    clipOf(craggy_fr_sad, craggy_n_sad),
    clipOf(craggy_fr_sad_alt, craggy_n_sad_alt),
    clipOf(craggy_fr_send_climb, craggy_n_send_climb),
    clipOf(craggy_fr_send_cheer, craggy_n_send_cheer),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    false, 10, 68, 20,
    kCraggySpot.homeX, kCraggySpot.homeFeet, kCraggySpot.paceA, kCraggySpot.paceB,
    true, false, 2, false,
    kCraggyClimb, sizeof(kCraggyClimb) / sizeof(kCraggyClimb[0]) / 2,
    kCraggySpot.topX, kCraggySpot.topFeet,
    {kCraggyLoopMs, kMotes, craggyMote, false}
  },
  {
    "Momo", "Monkey with an orange headband",
    { momo_bg_sad, momo_bg_okay, momo_bg_happy },
    clipOf(momo_fr_happy, momo_n_happy),
    clipOf(momo_fr_happy_hop, momo_n_happy_hop),
    clipOf(momo_fr_okay, momo_n_okay),
    clipOf(momo_fr_okay_alt, momo_n_okay_alt),
    clipOf(momo_fr_sad, momo_n_sad),
    clipOf(momo_fr_sad_alt, momo_n_sad_alt),
    clipOf(momo_fr_send_climb, momo_n_send_climb),
    clipOf(momo_fr_send_cheer, momo_n_send_cheer),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    clipOf(momo_fr_hang, momo_n_hang),
    clipOf(momo_fr_hang_reach_r, momo_n_hang_reach_r),
    clipOf(momo_fr_hang_reach_l, momo_n_hang_reach_l),
    clipOf(momo_fr_hang_strain, momo_n_hang_strain),
    clipOf(momo_fr_hang_sad, momo_n_hang_sad),
    clipOf(momo_fr_hang_one, momo_n_hang_one),
    clipOf(momo_fr_hang_happy, momo_n_hang_happy),
    clipOf(momo_fr_hang_topout, momo_n_hang_topout),
    noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(), noClip(),
    false, 6, 68, 16,
    kMomoSpot.homeX, kMomoSpot.homeFeet, kMomoSpot.paceA, kMomoSpot.paceB,
    true, false, 3, true,
    kMomoClimb, sizeof(kMomoClimb) / sizeof(kMomoClimb[0]) / 2,
    kMomoSpot.topX, kMomoSpot.topFeet,
    {kMomoLoopMs, 2, momoGull, false}
  },
};

const int kCharacterCount = sizeof(kCharacters) / sizeof(kCharacters[0]);

inline int moodFromHappiness(int happiness) {
  if (happiness > 60) {
    return kMoodHappy;
  }
  if (happiness > 30) {
    return kMoodOkay;
  }
  return kMoodSad;
}
