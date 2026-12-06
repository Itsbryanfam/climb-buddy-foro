#pragma once

// What is saved across restarts.

#include <M5Unified.h>
#include <Preferences.h>
#include "pet.h"
#include "trace.h"

// One blob, one commit: a power cut keeps either the whole old save or the
// whole new one. Firmware before the blob saved each field under its own key.
const uint8_t kSaveVersion = 2;

struct Saved {
  uint8_t version;
  Pet pet;
  World world;
};
// The bytes on flash. A change of layout needs a new kSaveVersion.
static_assert(sizeof(Saved) == 120, "Saved changed size");

// Version 1 kept one pet: the climber's happiness, day, and session.
struct SavedV1 {
  uint8_t version;
  int happiness;
  Progress progress;
  Session session;
};
static_assert(sizeof(SavedV1) == 68, "SavedV1 changed size");

// Field by field, so the padding stays the 0 it was set to and not whatever a
// copied struct carried. NVS compares the bytes to skip unchanged saves.
inline void storePet(Pet &to, const Pet &from) {
  to.happiness = from.happiness;
  to.progress.ymd = from.progress.ymd;
  to.progress.gained = from.progress.gained;
  to.progress.protectedDay = from.progress.protectedDay;
  to.progress.attempts = from.progress.attempts;
  to.progress.sends = from.progress.sends;
  to.progress.warm = from.progress.warm;
  to.progress.train = from.progress.train;
  to.progress.endure = from.progress.endure;
  to.progress.rest = from.progress.rest;
  to.session.attempts = from.session.attempts;
  to.session.sends = from.session.sends;
  to.session.warm = from.session.warm;
  to.session.train = from.session.train;
  to.session.endure = from.session.endure;
  to.session.rest = from.session.rest;
  to.growth.bornYmd = from.growth.bornYmd;
  to.growth.loggedDays = from.growth.loggedDays;
  to.growth.stage = from.growth.stage;
  to.stats.streak = from.stats.streak;
  to.stats.bestStreak = from.stats.bestStreak;
  to.stats.totalAttempts = from.stats.totalAttempts;
  to.stats.totalSends = from.stats.totalSends;
  to.stats.totalLogs = from.stats.totalLogs;
  to.stats.weekStartYmd = from.stats.weekStartYmd;
  to.stats.weekGain = from.stats.weekGain;
  to.stats.bestWeek = from.stats.bestWeek;
  to.energy.level = from.energy.level;
}

inline void savePet(const Pet &p, const World &w) {
  TracedPreferences prefs;
  if (!prefs.begin("climb-buddy", false)) {
    return;
  }
  Saved saved;
  memset(&saved, 0, sizeof(saved));
  saved.version = kSaveVersion;
  storePet(saved.pet, p);
  saved.world.lastCallYmd = w.lastCallYmd;
  prefs.putBytes("state", &saved, sizeof(saved));
  prefs.end();
}

// Older saves kept only the day, so a logged day counts as this firmware
// counts a day's logs: one logged day, a streak of 1, the day's points this
// week, and its counts in the totals. An unlogged day counts nothing.
inline void countSavedDay(Pet &p) {
  const Progress &day = p.progress;
  if (!day.protectedDay) {
    return;
  }
  if (day.ymd != 0) {
    relabel(p, day.ymd);
  }
  growOnLog(p.growth, true);
  p.stats.streak = 1;
  p.stats.bestStreak = 1;
  p.stats.weekGain = day.gained;
  p.stats.bestWeek = day.gained;
  p.stats.totalAttempts = day.attempts;
  p.stats.totalSends = day.sends;
  p.stats.totalLogs = day.attempts + day.sends + day.warm + day.train + day.endure + day.rest;
}

// The pet starts new, and a save fills in what it kept: version 2 the pet and
// the world, and older saves the happiness, the day, and the session.
inline void loadPet(Pet &p, World &w) {
  p = kNewPet;
  w = {};
  Preferences prefs;
  if (!prefs.begin("climb-buddy", true)) {
    return;
  }
  Saved saved;
  size_t got = prefs.getBytes("state", &saved, sizeof(saved));
  SavedV1 v1 = {};
  if (got == sizeof(SavedV1)) {
    memcpy(&v1, &saved, sizeof(v1));
  }
  if (got == sizeof(Saved) && saved.version == kSaveVersion) {
    p = saved.pet;
    w = saved.world;
  } else if (got == sizeof(SavedV1) && v1.version == 1) {
    p.happiness = v1.happiness;
    p.progress = v1.progress;
    p.session = v1.session;
    countSavedDay(p);
  } else {
    p.happiness = prefs.getInt("happy", p.happiness);
    p.progress.ymd = prefs.getInt("ymd", 0);
    p.progress.gained = prefs.getInt("gained", 0);
    p.progress.protectedDay = prefs.getUChar("prot", 0) != 0;
    p.progress.attempts = prefs.getInt("dA", 0);
    p.progress.sends = prefs.getInt("dS", 0);
    p.progress.warm = prefs.getInt("dW", 0);
    p.progress.train = prefs.getInt("dT", 0);
    p.progress.endure = prefs.getInt("dE", 0);
    p.progress.rest = prefs.getInt("dR", 0);
    countSavedDay(p);
  }
  prefs.end();
}
