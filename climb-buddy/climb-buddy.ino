/*
  climb-buddy

  A climbing pet for the M5Stack Core2.
  Tap Attempt or Send to log one.
  Tap the climber to pet it.
  Tap Log for warm-up, training, endurance, rest, the session, climber, and clock.
  Tap UNDO, top right, within 5 seconds to take back the last log.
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
Held held = {};

Progress progress = {};
Session session = {};

int clockYear = 2026;
int clockMonth = 12;
int clockDay = 4;
int clockHour = 12;
int clockMinute = 0;
bool needClock = false;
uint32_t clockRepeatAt = 0;
uint32_t nextRtcAt = 0;
int clockSnapYear = 2026;
int clockSnapMonth = 12;
int clockSnapDay = 4;
int clockSnapHour = 12;
int clockSnapMinute = 0;

M5Canvas canvas(&M5.Display);
Scene shown = {kScreenNone};

const uint16_t kHoldMs = 500;

uint32_t nextFrameAt = 0;

const uint32_t kPopMs = 900;
const int kPopRise = 28;
Pop popStart = {};
uint32_t popAt = 0;

// One level of undo: the numbers just before the last log, for kUndoMs.
const uint32_t kUndoMs = 5000;
struct Snapshot {
  int happiness;
  Progress progress;
  Session session;
};
Snapshot undoTo = {};
bool canUndo = false;
uint32_t undoSince = 0;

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
  return summary;
}

void remember() {
  saveProgress(happiness, progress);
}

// A pop just above the climber's head, moved in so it stays on the screen
// and its whole rise stays in the scene.
Pop popOver(const Actor &actor, int kind, int value, int scale) {
  Pop pop = {kind, value, scale, actor.x + kSpriteW / 2, actor.y + kSpriteH - kCharacters[characterIndex].heartLift - 8 * scale - 4};
  Rect r = popRect(pop);
  if (r.x < 2) {
    pop.x += 2 - r.x;
  }
  if (r.x + r.w > kScreenW - 2) {
    pop.x -= r.x + r.w - (kScreenW - 2);
  }
  if (pop.y < kSceneTop + 2 + kPopRise) {
    pop.y = kSceneTop + 2 + kPopRise;
  }
  return pop;
}

// Starts a pop over the climber where the action that just began puts it.
void startPop(int kind, int value, int scale) {
  Scene staged = {};
  stageClimber(staged, characterIndex, happiness, millis());
  popStart = popOver(staged.actor, kind, value, scale);
  popAt = millis();
}

// Eases out: quick at first, then settling by kPopMs.
int popRise(uint32_t age) {
  float left = 1.0f - (float)age / kPopMs;
  return (int)(kPopRise * (1.0f - left * left * left));
}

// Every log earns its points here, after its motion has begun, so every
// log shows what it earned above the climber and can be undone.
void gain(int amount, int scale) {
  undoTo = {happiness, progress, session};
  canUndo = true;
  undoSince = millis();
  int got = applyGain(happiness, progress, amount);
  startPop(got > 0 ? kPopPoints : kPopMax, got, scale);
}

// Puts back the numbers from just before the last log and stops its motion.
void undo() {
  happiness = undoTo.happiness;
  progress = undoTo.progress;
  session = undoTo.session;
  canUndo = false;
  cancelAction();
  remember();
  startPop(kPopUndone, 0, 1);
}

// A pat: the climber hops in place, unless it is busy, and two hearts float
// up. No numbers change, and the scene keeps its mood.
void pet() {
  if (gAct == kActIdle) {
    beginPet();
  }
  startPop(kPopHearts, 0, 1);
}

void logAttempt() {
  beginTry();
  gain(kGainAttempt, 1);
  progress.attempts += 1;
  session.attempts += 1;
  remember();
}

void logSend() {
  beginSend();
  gain(kGainSend, 2);
  progress.sends += 1;
  session.sends += 1;
  remember();
}

// A tile on the log sheet, numbered as logTileRect.
void logTile(int tile) {
  if (tile == 1) {
    beginBoost();
    gain(kGainWarmup, 1);
    progress.warm += 1;
    session.warm += 1;
  } else if (tile == 2) {
    beginBoost();
    gain(kGainTraining, 1);
    progress.train += 1;
    session.train += 1;
  } else if (tile == 3) {
    beginBoost();
    gain(kGainEndurance, 1);
    progress.endure += 1;
    session.endure += 1;
  } else if (tile == 4) {
    beginRest();
    gain(kGainRest, 1);
    progress.rest += 1;
    session.rest += 1;
  } else if (tile == 5) {
    overlay = kOverlaySummary;
    return;
  } else if (tile == 6) {
    openCave();
    return;
  } else {
    openClock();
    return;
  }
  remember();
  overlay = kOverlayNone;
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
  overlay = kOverlayNone;
}

void cancelClock() {
  restoreClock();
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

int buttonAt(int x, int y) {
  if (y < kButtonY) {
    return 0;
  }
  if (x < 107) return 1;
  if (x < 214) return 2;
  return 3;
}

// The control under (x, y) on the screen showing now.
Held heldAt(int x, int y) {
  if (selectMode == kSelectInfo) {
    return {kHeldCave, selectInfoAt(x, y)};
  }
  if (selectMode == kSelectGrid) {
    if (selectCanReturn && selectBackAt(x, y)) {
      return {kHeldCave, kCaveBack};
    }
    return {kHeldCave, selectAt(x, y) + 1};
  }
  if (overlay == kOverlaySummary) {
    return {kHeldPanel, 1};
  }
  if (overlay == kOverlayClock) {
    return {kHeldPanel, clockControlAt(x, y)};
  }
  if (y >= kButtonY) {
    int button = buttonAt(x, y);
    // While the log sheet is open only CLOSE, in the middle, works.
    if (overlay == kOverlayLog && button != 2) {
      button = 0;
    }
    return {kHeldBar, button};
  }
  if (overlay == kOverlayLog) {
    return {kHeldPanel, logTileAt(x, y)};
  }
  if (canUndo && inRect(kUndoRect, x, y)) {
    return {kHeldUndo, 1};
  }
  if (inRect(petRect(shown.actor), x, y)) {
    return {kHeldPet, 1};
  }
  return {};
}

bool isStepper(const Held &h) {
  return h.part == kHeldPanel && overlay == kOverlayClock && h.index >= 1 && h.index <= 12;
}

// A tap that ended on the control it started on.
void release(const Held &h) {
  if (h.part == kHeldBar) {
    if (h.index == 1) {
      logAttempt();
    } else if (h.index == 2) {
      overlay = overlay == kOverlayLog ? kOverlayNone : kOverlayLog;
    } else {
      logSend();
    }
  } else if (h.part == kHeldPet) {
    pet();
  } else if (h.part == kHeldPanel) {
    if (overlay == kOverlaySummary) {
      session = {};
      overlay = kOverlayNone;
    } else if (overlay == kOverlayClock) {
      applyClock(h.index);
    } else {
      logTile(h.index);
    }
  } else if (h.part == kHeldUndo) {
    // The chip can run out between the last paint and the release.
    if (canUndo) {
      undo();
    }
  } else if (selectMode == kSelectInfo) {
    if (h.index == 1) {
      selectMode = kSelectGrid;
    } else {
      confirmSelect();
    }
  } else if (h.index == kCaveBack) {
    leaveSelect();
  } else {
    pickIndex = h.index - 1;
    selectMode = kSelectInfo;
  }
}

void openCave() {
  pickIndex = characterIndex;
  selectCanReturn = true;
  selectMode = kSelectGrid;
  overlay = kOverlayNone;
  cancelAction();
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
    scene.caveDown = held.part == kHeldCave ? held.index : 0;
    return scene;
  }
  scene.who = characterIndex;
  stageClimber(scene, characterIndex, happiness, now);
  if (held.part == kHeldPet) {
    scene.pop = popOver(scene.actor, kPopHearts, 0, 1);
  } else if (popStart.kind != kPopNone && now - popAt < kPopMs) {
    scene.pop = popStart;
    scene.pop.y -= popRise(now - popAt);
  }
  if (canUndo) {
    uint32_t left = kUndoMs - (now - undoSince);
    scene.undo = {true, (int)((kUndoLineW * left + kUndoMs - 1) / kUndoMs), held.part == kHeldUndo};
  }
  scene.status = {happiness, clockMonth, clockDay, clockHour, clockMinute};
  scene.buttons = {overlay == kOverlayLog, held.part == kHeldBar ? held.index : 0};
  scene.overlay.kind = overlay;
  scene.overlay.down = held.part == kHeldPanel ? held.index : 0;
  if (overlay == kOverlaySummary) {
    scene.overlay.summary = currentSummary();
  }
  if (overlay == kOverlayLog || overlay == kOverlaySummary) {
    scene.overlay.gained = progress.gained;
  }
  if (overlay == kOverlaySummary || overlay == kOverlayClock) {
    scene.overlay.year = clockYear;
    scene.overlay.month = clockMonth;
    scene.overlay.day = clockDay;
    scene.overlay.hour = clockHour;
    scene.overlay.minute = clockMinute;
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
  // A panel or the cave can change what the snapshot would put back, so
  // opening one drops it, as running out of time does.
  if (overlay != kOverlayNone || selectMode != kSelectOff || now - undoSince >= kUndoMs) {
    canUndo = false;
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
  uint32_t now = millis();
  Held before = held;
  bool acted = false;

  if (t.wasPressed()) {
    held = heldAt(t.x, t.y);
    clockRepeatAt = now + 380;
  } else if (t.isPressed() && held.index) {
    Held under = heldAt(t.x, t.y);
    if (under.part != held.part || under.index != held.index) {
      held = {};
    }
  }
  // A hold on the play screen opens the cave and does not also press the
  // control under the finger.
  if (t.wasHold() && selectMode == kSelectOff && overlay == kOverlayNone) {
    held = {};
    openCave();
    acted = true;
  }
  // A + or - held past 380 ms steps every 80 ms, and its release adds no step.
  if (t.isPressed() && isStepper(held) && (int32_t)(now - clockRepeatAt) >= 0) {
    applyClock(held.index);
    held.repeating = true;
    clockRepeatAt = now + 80;
    acted = true;
  }
  if (t.wasReleased() && held.index) {
    Held was = held;
    held = {};
    if (!was.repeating) {
      release(was);
      acted = true;
    }
  }

  // A press, a slide off, or an action paints now instead of on the next frame.
  bool changed = acted || held.part != before.part || held.index != before.index;
  if (!changed && now < nextFrameAt) {
    return;
  }
  nextFrameAt = now + 33;
  paint(now);
}
