/*
  climb-buddy

  A climbing pet for the M5Stack Core2.
  Tap Attempt or the left side to log an attempt.
  Tap Send or the right side to log a send.
  Tap Log for warm-up, training, endurance, and rest.
  Hold for half a second to change climber.

  Point values live in rewards.h. Where they stand is in layout.h.
*/

#include <M5Unified.h>
#include <Preferences.h>
#include "play.h"
#include "day.h"

int happiness = 50;
int characterIndex = 0;
int pickIndex = 0;
bool picking = false;
int overlay = kOverlayNone;
int pressed = 0;

Progress progress = {};
Session session = {};

int clockYear = 2026;
int clockMonth = 12;
int clockDay = 4;
int clockHour = 12;
int clockMinute = 0;
bool needClock = false;

M5Canvas canvas(&M5.Display);

const int kMidX = 160;
const uint16_t kHoldMs = 500;

bool pressArmed = false;
int pressX = 0;
int pressY = 0;
uint32_t nextFrameAt = 0;

int loadCharacter() {
  Preferences prefs;
  if (!prefs.begin("climb-buddy", true)) {
    return -1;
  }
  int index = prefs.getInt("character", -1);
  prefs.end();
  return index;
}

void saveCharacter(int index) {
  Preferences prefs;
  if (!prefs.begin("climb-buddy", false)) {
    return;
  }
  prefs.putInt("character", index);
  prefs.end();
}

Summary currentSummary() {
  Summary summary;
  summary.attempts = session.attempts;
  summary.sends = session.sends;
  summary.warm = session.warm;
  summary.train = session.train;
  summary.endure = session.endure;
  summary.rest = session.rest;
  summary.gained = progress.gained;
  return summary;
}

void remember() {
  saveProgress(happiness, progress);
}

void gain(int amount) {
  applyGain(happiness, progress, amount);
}

void logAttempt() {
  gain(kGainAttempt);
  progress.attempts += 1;
  session.attempts += 1;
  remember();
  beginTry();
}

void logSend() {
  gain(kGainSend);
  progress.sends += 1;
  session.sends += 1;
  remember();
  beginSend();
}

void logMenuItem(int row) {
  if (row == 0) {
    gain(kGainWarmup);
    progress.warm += 1;
    session.warm += 1;
    beginBoost();
  } else if (row == 1) {
    gain(kGainTraining);
    progress.train += 1;
    session.train += 1;
    beginBoost();
  } else if (row == 2) {
    gain(kGainEndurance);
    progress.endure += 1;
    session.endure += 1;
    beginBoost();
  } else if (row == 3) {
    gain(kGainRest);
    progress.rest += 1;
    session.rest += 1;
    beginRest();
  } else if (row == 4) {
    overlay = kOverlaySummary;
    return;
  } else {
    overlay = kOverlayNone;
    return;
  }
  remember();
  overlay = kOverlayNone;
}

int logRowAt(int y) {
  int top = kPanelY + kPanelSlice + kLogTitleH;
  if (y < top || y >= top + kLogRows * kLogRowH) {
    return -1;
  }
  return (y - top) / kLogRowH;
}

void nudgeClock(int y, int x) {
  int dir = x < kMidX ? -1 : 1;
  int top = kPanelY + kPanelSlice + kClockTitleH;
  int saveTop = top + kClockFields * kClockRowH;
  if (y >= saveTop) {
    m5::rtc_date_t date(clockYear, clockMonth, clockDay, -1);
    m5::rtc_time_t time(clockHour, clockMinute, 0);
    M5.Rtc.setDateTime(&date, &time);
    int today = todayYmd();
    rollToToday(happiness, progress, today);
    remember();
    needClock = false;
    overlay = kOverlayNone;
    return;
  }
  if (y < top) {
    return;
  }
  int row = (y - top) / kClockRowH;
  if (row == 0) {
    clockYear += dir;
    if (clockYear < 2024) clockYear = 2024;
    if (clockYear > 2099) clockYear = 2099;
  } else if (row == 1) {
    clockMonth += dir;
    if (clockMonth < 1) clockMonth = 12;
    if (clockMonth > 12) clockMonth = 1;
  } else if (row == 2) {
    clockDay += dir;
    if (clockDay < 1) clockDay = 31;
    if (clockDay > 31) clockDay = 1;
  } else if (row == 3) {
    clockHour += dir;
    if (clockHour < 0) clockHour = 23;
    if (clockHour > 23) clockHour = 0;
  } else if (row == 4) {
    clockMinute += dir;
    if (clockMinute < 0) clockMinute = 59;
    if (clockMinute > 59) clockMinute = 0;
  }
}

void onPlayTap(int x, int y) {
  if (y >= kButtonY) {
    if (x < 107) {
      logAttempt();
    } else if (x < 214) {
      overlay = kOverlayLog;
    } else {
      logSend();
    }
    return;
  }
  if (x < kMidX) {
    logAttempt();
  } else {
    logSend();
  }
}

int buttonAt(int x, int y) {
  if (y < kButtonY) {
    return 0;
  }
  if (x < 107) return 1;
  if (x < 214) return 2;
  return 3;
}

void paint(uint32_t now) {
  int shown = picking ? pickIndex : characterIndex;
  drawWorld(canvas, shown, happiness, picking, now, overlay, pressed, currentSummary(),
            clockYear, clockMonth, clockDay, clockHour, clockMinute);
}

// setup() runs once, when the Core2 powers on or resets.
void setup() {
  M5.begin();
  M5.Display.setTextWrap(false);
  M5.Touch.setHoldThresh(kHoldMs);

  canvas.setColorDepth(16);
  canvas.setPsram(true);
  if (!canvas.createSprite(kScreenW, kScreenH)) {
    canvas.setPsram(false);
    canvas.createSprite(kScreenW, kScreenH);
  }
  canvas.setTextWrap(false);

  int saved = loadCharacter();
  if (saved >= 0 && saved < kCharacterCount) {
    characterIndex = saved;
    pickIndex = saved;
  } else {
    picking = true;
    pickIndex = 0;
  }
  loadProgress(happiness, progress);
  if (!clockOk()) {
    needClock = true;
    overlay = kOverlayClock;
  } else {
    rollToToday(happiness, progress, todayYmd());
    remember();
  }
  paint(millis());
}

// loop() runs over and over for as long as the board is on.
void loop() {
  M5.update();
  auto t = M5.Touch.getDetail();

  if (overlay == kOverlaySummary) {
    if (t.wasPressed()) {
      session = {};
      overlay = kOverlayNone;
    }
  } else if (overlay == kOverlayClock) {
    if (t.wasPressed()) {
      nudgeClock(t.y, t.x);
    }
  } else if (overlay == kOverlayLog) {
    if (t.wasPressed()) {
      int row = logRowAt(t.y);
      if (row >= 0) {
        logMenuItem(row);
      }
    }
  } else if (picking) {
    if (t.wasPressed() && t.y >= kButtonY) {
      if (t.x < 107) {
        pickIndex = (pickIndex + kCharacterCount - 1) % kCharacterCount;
      } else if (t.x < 214) {
        characterIndex = pickIndex;
        saveCharacter(characterIndex);
        picking = false;
        cancelAction();
      } else {
        pickIndex = (pickIndex + 1) % kCharacterCount;
      }
    }
  } else {
    // A hold opens the picker and does not also fire the button under the finger.
    if (t.wasPressed()) {
      pressArmed = true;
      pressX = t.x;
      pressY = t.y;
      pressed = buttonAt(t.x, t.y);
    }
    if (t.wasHold() && pressArmed) {
      pressArmed = false;
      pressed = 0;
      pickIndex = characterIndex;
      picking = true;
      cancelAction();
    }
    if (t.wasReleased() && pressArmed) {
      pressArmed = false;
      pressed = 0;
      onPlayTap(pressX, pressY);
    }
  }

  uint32_t now = millis();
  if (now < nextFrameAt) {
    return;
  }
  nextFrameAt = now + 33;
  paint(now);
}
