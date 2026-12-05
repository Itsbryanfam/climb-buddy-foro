/*
  climb-buddy

  A climbing pet for the M5Stack Core2.
  Tap Attempt or the left side to log an attempt.
  Tap Send or the right side to log a send.
  Tap Log for warm-up, training, endurance, rest, Change climber, and Set clock.
  Hold for half a second to choose a different climber.

  Point values live in rewards.h. Where they stand is in layout.h.
*/

#include <M5Unified.h>
#include <Preferences.h>
#include "play.h"
#include "day.h"

int happiness = 50;
int characterIndex = 0;
int pickIndex = 0;
int selectMode = kSelectOff;
bool selectCanReturn = false;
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
int clockDown = 0;
uint32_t clockRepeatAt = 0;
uint32_t nextRtcAt = 0;
int clockSnapYear = 2026;
int clockSnapMonth = 12;
int clockSnapDay = 4;
int clockSnapHour = 12;
int clockSnapMinute = 0;

M5Canvas canvas(&M5.Display);
Scene shown = {kScreenNone};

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
  } else if (row == 5) {
    pickIndex = characterIndex;
    selectCanReturn = true;
    selectMode = kSelectGrid;
    overlay = kOverlayNone;
    cancelAction();
    return;
  } else if (row == 6) {
    openClock();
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

void clampClockDay() {
  int last = daysInMonth(clockYear, clockMonth);
  if (clockDay > last) {
    clockDay = last;
  }
  if (clockDay < 1) {
    clockDay = 1;
  }
}

// field 0 hour, 1 minute, 2 AM/PM, 3 month, 4 day, 5 year.
// Hour stays on the same side of noon: 12 steps to 1, AM/PM is its own field.
void stepClock(int field, int dir) {
  if (field == 0) {
    bool pm = hourIsPm(clockHour);
    int hour = hourTo12(clockHour) + dir;
    if (hour > 12) hour = 1;
    if (hour < 1) hour = 12;
    clockHour = hourTo24(hour, pm);
  } else if (field == 1) {
    clockMinute += dir;
    if (clockMinute > 59) clockMinute = 0;
    if (clockMinute < 0) clockMinute = 59;
  } else if (field == 2) {
    clockHour = (clockHour + 12) % 24;
  } else if (field == 3) {
    clockMonth += dir;
    if (clockMonth > 12) clockMonth = 1;
    if (clockMonth < 1) clockMonth = 12;
    clampClockDay();
  } else if (field == 4) {
    int last = daysInMonth(clockYear, clockMonth);
    clockDay += dir;
    if (clockDay > last) clockDay = 1;
    if (clockDay < 1) clockDay = last;
  } else if (field == 5) {
    clockYear += dir;
    if (clockYear > 2099) clockYear = 2024;
    if (clockYear < 2024) clockYear = 2099;
    clampClockDay();
  }
}

void snapshotClock() {
  clockSnapYear = clockYear;
  clockSnapMonth = clockMonth;
  clockSnapDay = clockDay;
  clockSnapHour = clockHour;
  clockSnapMinute = clockMinute;
}

void restoreClock() {
  clockYear = clockSnapYear;
  clockMonth = clockSnapMonth;
  clockDay = clockSnapDay;
  clockHour = clockSnapHour;
  clockMinute = clockSnapMinute;
}

void readRtcIntoClock() {
  m5::rtc_datetime_t dt = M5.Rtc.getDateTime();
  if (!dt.date.isValid() || !dt.time.isValid() || dt.date.year < 2024) {
    return;
  }
  clockYear = dt.date.year;
  clockMonth = dt.date.month;
  clockDay = dt.date.date;
  clockHour = dt.time.hours;
  clockMinute = dt.time.minutes;
}

void openClock() {
  readRtcIntoClock();
  snapshotClock();
  clockDown = 0;
  overlay = kOverlayClock;
}

void saveClock() {
  clampClockDay();
  m5::rtc_date_t date(clockYear, clockMonth, clockDay, -1);
  m5::rtc_time_t time(clockHour, clockMinute, 0);
  M5.Rtc.setDateTime(&date, &time);
  int today = todayYmd();
  rollToToday(happiness, progress, today);
  remember();
  needClock = false;
  clockDown = 0;
  overlay = kOverlayNone;
}

void cancelClock() {
  restoreClock();
  clockDown = 0;
  overlay = kOverlayNone;
}

void applyClock(int control) {
  if (control == kClockSave) {
    saveClock();
    return;
  }
  if (control == kClockCancel) {
    cancelClock();
    return;
  }
  if (control >= 1 && control <= 6) {
    stepClock(control - 1, -1);
  } else if (control >= 7 && control <= 12) {
    stepClock(control - 7, 1);
  }
}

void onClockTouch(uint32_t now) {
  auto t = M5.Touch.getDetail();
  if (!t.isPressed()) {
    clockDown = 0;
    return;
  }
  int control = clockControlAt(t.x, t.y);
  if (t.wasPressed()) {
    clockDown = control;
    if (control) {
      applyClock(control);
    }
    clockRepeatAt = now + 380;
    return;
  }
  if (control != clockDown) {
    clockDown = control;
    clockRepeatAt = now + 380;
    if (control && control != kClockSave && control != kClockCancel) {
      applyClock(control);
    }
    return;
  }
  // Hold a + or - and it keeps stepping. SAVE and CANCEL do not repeat.
  if (control && control != kClockSave && control != kClockCancel && (int32_t)(now - clockRepeatAt) >= 0) {
    applyClock(control);
    clockRepeatAt = now + 80;
  }
}

void pullRtc(uint32_t now) {
  if ((int32_t)(now - nextRtcAt) < 0) {
    return;
  }
  nextRtcAt = now + 500;
  m5::rtc_datetime_t dt = M5.Rtc.getDateTime();
  if (!dt.date.isValid() || !dt.time.isValid() || dt.date.year < 2024) {
    return;
  }
  clockYear = dt.date.year;
  clockMonth = dt.date.month;
  clockDay = dt.date.date;
  clockHour = dt.time.hours;
  clockMinute = dt.time.minutes;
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

void confirmSelect() {
  characterIndex = pickIndex;
  saveCharacter(characterIndex);
  selectMode = kSelectOff;
  cancelAction();
  // First boot still asks for the time. Changing climber keeps happiness
  // and goes straight back to play.
  if (!selectCanReturn && needClock) {
    openClock();
  } else {
    overlay = kOverlayNone;
  }
}

void leaveSelect() {
  selectMode = kSelectOff;
  overlay = kOverlayNone;
}

Scene buildScene(uint32_t now) {
  Scene scene = {};
  scene.screen = selectMode;
  if (selectMode != kSelectOff) {
    scene.infoIndex = selectMode == kSelectInfo ? pickIndex : -1;
    scene.hop = ((now / 420) % 2) == 1;
    scene.canReturn = selectCanReturn;
    return scene;
  }
  scene.who = characterIndex;
  stageClimber(scene, characterIndex, happiness, now);
  scene.status = {happiness, clockMonth, clockDay, clockHour, clockMinute};
  scene.buttons = {kPlayLabels, pressed};
  scene.overlay.kind = overlay;
  if (overlay == kOverlaySummary) {
    scene.overlay.summary = currentSummary();
  }
  if (overlay == kOverlaySummary || overlay == kOverlayClock) {
    scene.overlay.year = clockYear;
    scene.overlay.month = clockMonth;
    scene.overlay.day = clockDay;
    scene.overlay.hour = clockHour;
    scene.overlay.minute = clockMinute;
  }
  if (overlay == kOverlayClock) {
    scene.overlay.down = clockDown;
  }
  return scene;
}

void paint(uint32_t now) {
  if (selectMode == kSelectOff) {
    if (overlay != kOverlayClock) {
      pullRtc(now);
    }
    settleAction(characterIndex, now);
  }
  Scene next = buildScene(now);
  showScene(canvas, next, sceneDamage(shown, next));
  shown = next;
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
  // Art is native RGB565. Without this, pushImage reads it as swap565.
  useNativeRgb565(canvas);

  int saved = loadCharacter();
  if (saved >= 0 && saved < kCharacterCount) {
    characterIndex = saved;
    pickIndex = saved;
  } else {
    selectMode = kSelectGrid;
    pickIndex = 0;
  }
  loadProgress(happiness, progress);
  if (!clockOk()) {
    needClock = true;
  } else {
    rollToToday(happiness, progress, todayYmd());
    remember();
  }
  // First boot: choose a climber, then set the clock if it is not set.
  // A saved climber skips the cave. A valid clock skips the time screen.
  // Holding later opens the cave again and returns straight to play.
  if (selectMode == kSelectOff && needClock) {
    openClock();
  }
  paint(millis());
}

// loop() runs over and over for as long as the board is on.
void loop() {
  M5.update();
  auto t = M5.Touch.getDetail();

  if (selectMode == kSelectInfo) {
    if (t.wasPressed()) {
      int hit = selectInfoAt(t.x, t.y);
      if (hit == 1) {
        selectMode = kSelectGrid;
      } else if (hit == 2) {
        confirmSelect();
      }
    }
  } else if (selectMode == kSelectGrid) {
    if (t.wasPressed()) {
      if (selectCanReturn && selectBackAt(t.x, t.y)) {
        leaveSelect();
      } else {
        int who = selectAt(t.x, t.y);
        if (who >= 0) {
          pickIndex = who;
          selectMode = kSelectInfo;
        }
      }
    }
  } else if (overlay == kOverlaySummary) {
    if (t.wasPressed()) {
      session = {};
      overlay = kOverlayNone;
    }
  } else if (overlay == kOverlayClock) {
    onClockTouch(millis());
  } else if (overlay == kOverlayLog) {
    if (t.wasPressed()) {
      int row = logRowAt(t.y);
      if (row >= 0) {
        logMenuItem(row);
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
      selectCanReturn = true;
      selectMode = kSelectGrid;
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
