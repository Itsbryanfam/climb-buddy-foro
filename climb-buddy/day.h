#pragma once

// What is saved across restarts.

#include <M5Unified.h>
#include <Preferences.h>
#include "pet.h"
#include "trace.h"

// One blob, one commit: a power cut keeps either the whole old save or the
// whole new one. Firmware before the blob saved each field under its own key.
const uint8_t kSaveVersion = 1;

struct Saved {
  uint8_t version;
  int happiness;
  Progress progress;
  Session session;
};
// The bytes on flash. A change of layout needs a new kSaveVersion.
static_assert(sizeof(Saved) == 68, "Saved changed size");

inline void savePets(const Pet (&all)[kCharacterCount], const World &w) {
  TracedPreferences prefs;
  if (!prefs.begin("climb-buddy", false)) {
    return;
  }
  const Pet &p = all[petSlot(characterIndex)];
  // Field by field over zeros, so the padding written is 0 and not whatever a
  // copied struct carried. NVS compares the bytes to skip unchanged saves.
  Saved saved;
  memset(&saved, 0, sizeof(saved));
  saved.version = kSaveVersion;
  saved.happiness = p.happiness;
  saved.progress.ymd = p.progress.ymd;
  saved.progress.gained = p.progress.gained;
  saved.progress.protectedDay = p.progress.protectedDay;
  saved.progress.attempts = p.progress.attempts;
  saved.progress.sends = p.progress.sends;
  saved.progress.warm = p.progress.warm;
  saved.progress.train = p.progress.train;
  saved.progress.endure = p.progress.endure;
  saved.progress.rest = p.progress.rest;
  saved.session.attempts = p.session.attempts;
  saved.session.sends = p.session.sends;
  saved.session.warm = p.session.warm;
  saved.session.train = p.session.train;
  saved.session.endure = p.session.endure;
  saved.session.rest = p.session.rest;
  prefs.putBytes("state", &saved, sizeof(saved));
  prefs.end();
}

// Every pet starts new, then the save fills in the one at slot.
inline void loadPets(Pet (&all)[kCharacterCount], World &w, int slot) {
  for (Pet &p : all) {
    p = kNewPet;
  }
  w = {};
  Pet &p = all[slot];
  Preferences prefs;
  if (!prefs.begin("climb-buddy", true)) {
    return;
  }
  Saved saved = {};
  if (prefs.getBytes("state", &saved, sizeof(saved)) == sizeof(saved) && saved.version == kSaveVersion) {
    p.happiness = saved.happiness;
    p.progress = saved.progress;
    p.session = saved.session;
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
  }
  prefs.end();
}
