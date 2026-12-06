#pragma once

// Streaks, totals, and the week. The streak counts logged days in a row: a
// day's first log extends it, and a day that ends without a log ends it, so a
// streak still waits on today until today is over. A climber who is not shown
// is paused, and its days away, from the day it was left to the day it is
// shown again, neither end nor extend its streak. Weeks start on Monday, and
// setting the clock moves this week with today. pet.h includes this after the
// structs it uses.

#include "calendar.h"
#include "switches.h"

// ymd's own Monday, at most six days back.
inline int mondayOf(int ymd) {
  int y, m, d;
  unpackYmd(ymd, y, m, d);
  d -= (daysFromCivil(y, m, d) + 3) % 7;
  if (d < 1) {
    m -= 1;
    if (m < 1) {
      m = 12;
      y -= 1;
    }
    d += daysInMonth(y, m);
  }
  return packYmd(y, m, d);
}

inline void statsOnLog(Stats &s, LogKind kind, int got, bool firstToday) {
  if (!kStats) {
    return;
  }
  if (kind == LogKind::Attempt) {
    s.totalAttempts += 1;
  } else if (kind == LogKind::Send) {
    s.totalSends += 1;
  }
  s.totalLogs += 1;
  if (firstToday) {
    s.streak += 1;
    if (s.streak > s.bestStreak) {
      s.bestStreak = s.streak;
    }
  }
  s.weekGain += got;
  if (s.weekGain > s.bestWeek) {
    s.bestWeek = s.weekGain;
  }
}

// ended is the day that is over, today the one starting.
inline void statsOnRoll(Stats &s, const Progress &ended, int today, bool lived) {
  if (!kStats) {
    return;
  }
  bool nextDay = ended.protectedDay && daysBetween(ended.ymd, today) == 1;
  if (lived && !nextDay) {
    s.streak = 0;
  }
  if (mondayOf(today) != s.weekStartYmd) {
    s.weekGain = 0;
  }
}

inline void statsOnRelabel(Stats &s, int ymd) {
  if (!kStats) {
    return;
  }
  s.weekStartYmd = mondayOf(ymd);
}
