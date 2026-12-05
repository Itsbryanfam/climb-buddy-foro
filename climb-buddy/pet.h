#pragma once

// Everything kept for one climber, and the two paths that change it: a log
// and a new day. A feature's rule for either is a function in that feature's
// header, called from applyLog or rollToToday, so each change has one path.

#include "calendar.h"
#include "characters.h"
#include "rewards.h"
#include "switches.h"
#include "trace.h"

struct Progress {
  int ymd;
  int gained;
  bool protectedDay;
  int attempts;
  int sends;
  int warm;
  int train;
  int endure;
  int rest;
};

// Cleared only when the summary is closed.
struct Session {
  int attempts;
  int sends;
  int warm;
  int train;
  int endure;
  int rest;
};

struct Growth {
  int bornYmd;
  int loggedDays;
  int stage;
};

struct Stats {
  int streak;
  int bestStreak;
  int totalAttempts;
  int totalSends;
  int totalLogs;
  int weekStartYmd;
  int weekGain;
  int bestWeek;
};

struct Energy {
  int level;
};

struct Pet {
  int happiness;
  Progress progress;
  Session session;
  Growth growth;
  Stats stats;
  Energy energy;
};

// Board-wide state that survives a reboot.
struct World {
  int lastCallYmd;
};

const Pet kNewPet = {50, {}, {}, {}, {}, {100}};

Pet pets[kCharacterCount];
World world = {};
int characterIndex = 0;

inline int petSlot(int climber) {
  return kPetPerClimber ? climber : 0;
}

inline Pet &pet() {
  return pets[petSlot(characterIndex)];
}

enum class LogKind { Attempt, Send, WarmUp, Training, Endurance, Rest };

#include "growth.h"
#include "stats.h"

inline int logGain(LogKind kind) {
  switch (kind) {
    case LogKind::Attempt:
      return kGainAttempt;
    case LogKind::Send:
      return kGainSend;
    case LogKind::WarmUp:
      return kGainWarmup;
    case LogKind::Training:
      return kGainTraining;
    case LogKind::Endurance:
      return kGainEndurance;
    case LogKind::Rest:
      return kGainRest;
  }
  return 0;
}

inline void countLog(Pet &p, LogKind kind) {
  Progress &day = p.progress;
  Session &run = p.session;
  switch (kind) {
    case LogKind::Attempt:
      day.attempts += 1;
      run.attempts += 1;
      break;
    case LogKind::Send:
      day.sends += 1;
      run.sends += 1;
      break;
    case LogKind::WarmUp:
      day.warm += 1;
      run.warm += 1;
      break;
    case LogKind::Training:
      day.train += 1;
      run.train += 1;
      break;
    case LogKind::Endurance:
      day.endure += 1;
      run.endure += 1;
      break;
    case LogKind::Rest:
      day.rest += 1;
      run.rest += 1;
      break;
  }
}

// A log earns what fits under both the daily cap and 100, and only that
// counts toward TODAY. Returns the points earned.
inline int applyLog(Pet &p, LogKind kind, int today) {
  int room = kDailyCap - p.progress.gained;
  if (room > 100 - p.happiness) {
    room = 100 - p.happiness;
  }
  if (room < 0) {
    room = 0;
  }
  int got = logGain(kind);
  if (got > room) {
    got = room;
  }
  bool firstToday = !p.progress.protectedDay;
  p.happiness += got;
  p.progress.gained += got;
  p.progress.protectedDay = true;
  countLog(p, kind);
  growOnLog(p.growth, firstToday);
  statsOnLog(p.stats, kind, got, firstToday);
  return got;
}

// Moves the pet's day to another date without a day passing. A pet is born
// on the first date it gets.
inline void relabel(Pet &p, int ymd) {
  if (p.growth.bornYmd == 0) {
    p.growth.bornYmd = ymd;
  }
  p.progress.ymd = ymd;
  statsOnRelabel(p.stats, ymd);
}

// How the days since a pet's saved day went. The pet of a climber who is
// not shown is paused, so its days away pass without decay.
enum class Gap { Lived, Paused };

// Drop happiness for each day that passed with nothing logged.
// A protected day (any log, including rest) does not decay.
// With no saved day, or one not before today, no real day has passed, so
// today keeps the saved progress.
inline void rollToToday(Pet &p, int today, Gap gap = Gap::Lived) {
  Progress &day = p.progress;
  if (today == 0) {
    return;
  }
  if (day.ymd == 0 || today <= day.ymd) {
    relabel(p, today);
    return;
  }
  int decayDays = gap == Gap::Lived ? daysBetween(day.ymd, today) : 0;
  if (day.protectedDay && decayDays > 0) {
    decayDays -= 1;
  }
  if (decayDays > 0) {
    p.happiness -= decayDays * kDailyDecay;
    if (p.happiness < 0) {
      p.happiness = 0;
    }
  }
  traceLine("day from=%d to=%d decay_days=%d happy=%d", day.ymd, today, decayDays, p.happiness);
  statsOnRoll(p.stats, day, today, gap == Gap::Lived);
  day = {};
  relabel(p, today);
}
