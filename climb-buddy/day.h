#pragma once

// The date, the daily cap, and what is saved across restarts.
// Session counts are saved too, and cleared only when the summary is closed.

#include <M5Unified.h>
#include <Preferences.h>
#include "rewards.h"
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

struct Session {
  int attempts;
  int sends;
  int warm;
  int train;
  int endure;
  int rest;
};

inline int daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int)doe - 719468;
}

inline bool isLeapYear(int year) {
  return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

inline int daysInMonth(int year, int month) {
  static const int days[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2) {
    return isLeapYear(year) ? 29 : 28;
  }
  if (month < 1 || month > 12) {
    return 31;
  }
  return days[month];
}

// 12-hour face. 12 AM is 0 on the RTC, 12 PM is 12.
inline int hourTo12(int hour24) {
  int hour = hour24 % 12;
  if (hour < 0) {
    hour += 12;
  }
  return hour == 0 ? 12 : hour;
}

inline bool hourIsPm(int hour24) {
  return hour24 >= 12;
}

inline int hourTo24(int hour12, bool pm) {
  if (hour12 < 1) {
    hour12 = 1;
  }
  if (hour12 > 12) {
    hour12 = 12;
  }
  if (hour12 == 12) {
    return pm ? 12 : 0;
  }
  return pm ? hour12 + 12 : hour12;
}

inline int packYmd(int y, int m, int d) {
  return y * 10000 + m * 100 + d;
}

inline void unpackYmd(int ymd, int &y, int &m, int &d) {
  y = ymd / 10000;
  m = (ymd / 100) % 100;
  d = ymd % 100;
}

// A reading counts only as a real calendar date. isValid() allows days up to
// 31 in every month, and after a voltage drop on its backup supply the RTC
// flags its date as garbage.
inline bool rtcTrusted(const m5::rtc_datetime_t &dt) {
  return dt.date.isValid() && dt.time.isValid() && dt.date.year >= 2024 &&
         dt.date.date <= daysInMonth(dt.date.year, dt.date.month) && !M5.Rtc.getVoltLow();
}

inline bool clockOk() {
  return rtcTrusted(M5.Rtc.getDateTime());
}

inline int todayYmd() {
  m5::rtc_datetime_t dt = M5.Rtc.getDateTime();
  if (!rtcTrusted(dt)) {
    return 0;
  }
  return packYmd(dt.date.year, dt.date.month, dt.date.date);
}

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

inline void saveProgress(int happiness, const Progress &progress, const Session &session) {
  TracedPreferences prefs;
  if (!prefs.begin("climb-buddy", false)) {
    return;
  }
  // Field by field over zeros, so the padding written is 0 and not whatever a
  // copied struct carried. NVS compares the bytes to skip unchanged saves.
  Saved saved;
  memset(&saved, 0, sizeof(saved));
  saved.version = kSaveVersion;
  saved.happiness = happiness;
  saved.progress.ymd = progress.ymd;
  saved.progress.gained = progress.gained;
  saved.progress.protectedDay = progress.protectedDay;
  saved.progress.attempts = progress.attempts;
  saved.progress.sends = progress.sends;
  saved.progress.warm = progress.warm;
  saved.progress.train = progress.train;
  saved.progress.endure = progress.endure;
  saved.progress.rest = progress.rest;
  saved.session.attempts = session.attempts;
  saved.session.sends = session.sends;
  saved.session.warm = session.warm;
  saved.session.train = session.train;
  saved.session.endure = session.endure;
  saved.session.rest = session.rest;
  prefs.putBytes("state", &saved, sizeof(saved));
  prefs.end();
}

inline void loadProgress(int &happiness, Progress &progress, Session &session) {
  Preferences prefs;
  progress = {};
  session = {};
  if (!prefs.begin("climb-buddy", true)) {
    return;
  }
  Saved saved = {};
  if (prefs.getBytes("state", &saved, sizeof(saved)) == sizeof(saved) && saved.version == kSaveVersion) {
    happiness = saved.happiness;
    progress = saved.progress;
    session = saved.session;
  } else {
    happiness = prefs.getInt("happy", happiness);
    progress.ymd = prefs.getInt("ymd", 0);
    progress.gained = prefs.getInt("gained", 0);
    progress.protectedDay = prefs.getUChar("prot", 0) != 0;
    progress.attempts = prefs.getInt("dA", 0);
    progress.sends = prefs.getInt("dS", 0);
    progress.warm = prefs.getInt("dW", 0);
    progress.train = prefs.getInt("dT", 0);
    progress.endure = prefs.getInt("dE", 0);
    progress.rest = prefs.getInt("dR", 0);
  }
  prefs.end();
}

// Drop happiness for each day that passed with nothing logged.
// A protected day (any log, including rest) does not decay.
// With no saved day, or one later than today, no real day has passed, so
// today keeps the saved progress.
inline void rollToToday(int &happiness, Progress &progress, int today) {
  if (today == 0 || today == progress.ymd) {
    return;
  }
  if (progress.ymd == 0 || today < progress.ymd) {
    progress.ymd = today;
    return;
  }
  int y0, m0, d0, y1, m1, d1;
  unpackYmd(progress.ymd, y0, m0, d0);
  unpackYmd(today, y1, m1, d1);
  int gap = daysFromCivil(y1, m1, d1) - daysFromCivil(y0, m0, d0);
  int decayDays = gap;
  if (progress.protectedDay && decayDays > 0) {
    decayDays -= 1;
  }
  if (decayDays > 0) {
    happiness -= decayDays * kDailyDecay;
    if (happiness < 0) {
      happiness = 0;
    }
  }
  traceLine("day from=%d to=%d decay_days=%d happy=%d", progress.ymd, today, decayDays, happiness);
  progress.ymd = today;
  progress.gained = 0;
  progress.protectedDay = false;
  progress.attempts = 0;
  progress.sends = 0;
  progress.warm = 0;
  progress.train = 0;
  progress.endure = 0;
  progress.rest = 0;
}

// A log earns what fits under both the daily cap and 100, and only that
// counts toward TODAY.
inline int applyGain(int &happiness, Progress &progress, int want) {
  int room = kDailyCap - progress.gained;
  if (room > 100 - happiness) {
    room = 100 - happiness;
  }
  if (room < 0) {
    room = 0;
  }
  if (want > room) {
    want = room;
  }
  happiness += want;
  progress.gained += want;
  progress.protectedDay = true;
  return want;
}
