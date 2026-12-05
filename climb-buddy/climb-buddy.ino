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
const uint32_t kClockRepeatDelayMs = 380;
const uint32_t kClockRepeatMs = 80;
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

const uint32_t kUndoMs = 5000;
struct Snapshot {
  int happiness;
  Progress progress;
  Session session;
};
Snapshot undoTo = {};
bool undoSaved = false;
uint32_t undoSince = 0;

bool undoOpen(uint32_t now) {
  return undoSaved && now - undoSince < kUndoMs;
}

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

Pop popOver(const Actor &actor, int kind, int value, int scale) {
  Pop pop = {kind, value, scale, actor.x + kSpriteW / 2, actor.y + kSpriteH - kCharacters[characterIndex].heartLift - kGlyphPx * scale - 4};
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

void startPop(int kind, int value, int scale) {
  Scene staged = {};
  stageClimber(staged, characterIndex, happiness, millis());
  popStart = popOver(staged.actor, kind, value, scale);
  popAt = millis();
}

int popRise(uint32_t age) {
  float left = 1.0f - (float)age / kPopMs;
  return (int)(kPopRise * (1.0f - left * left * left));
}

void gain(int amount, int scale) {
  undoTo = {happiness, progress, session};
  undoSaved = true;
  undoSince = millis();
  int got = applyGain(happiness, progress, amount);
  startPop(got > 0 ? kPopPoints : kPopMax, got, scale);
}

void undo() {
  happiness = undoTo.happiness;
  progress = undoTo.progress;
  session = undoTo.session;
  undoSaved = false;
  cancelAction();
  remember();
  startPop(kPopUndone, 0, 1);
}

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

void logTile(LogTile tile) {
  if (tile == LogTile::WarmUp) {
    beginBoost();
    gain(kGainWarmup, 1);
    progress.warm += 1;
    session.warm += 1;
  } else if (tile == LogTile::Training) {
    beginBoost();
    gain(kGainTraining, 1);
    progress.train += 1;
    session.train += 1;
  } else if (tile == LogTile::Endurance) {
    beginBoost();
    gain(kGainEndurance, 1);
    progress.endure += 1;
    session.endure += 1;
  } else if (tile == LogTile::Rest) {
    beginRest();
    gain(kGainRest, 1);
    progress.rest += 1;
    session.rest += 1;
  } else if (tile == LogTile::Session) {
    overlay = kOverlaySummary;
    return;
  } else if (tile == LogTile::Climber) {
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

// Hour stays on the same side of noon: 12 steps to 1, AM/PM is its own field.
void stepClock(ClockField field, int dir) {
  if (field == ClockField::Hour) {
    bool pm = hourIsPm(clockHour);
    int hour = hourTo12(clockHour) + dir;
    if (hour > 12) hour = 1;
    if (hour < 1) hour = 12;
    clockHour = hourTo24(hour, pm);
  } else if (field == ClockField::Minute) {
    clockMinute += dir;
    if (clockMinute > 59) clockMinute = 0;
    if (clockMinute < 0) clockMinute = 59;
  } else if (field == ClockField::AmPm) {
    clockHour = (clockHour + 12) % 24;
  } else if (field == ClockField::Month) {
    clockMonth += dir;
    if (clockMonth > 12) clockMonth = 1;
    if (clockMonth < 1) clockMonth = 12;
    clampClockDay();
  } else if (field == ClockField::Day) {
    int last = daysInMonth(clockYear, clockMonth);
    clockDay += dir;
    if (clockDay > last) clockDay = 1;
    if (clockDay < 1) clockDay = last;
  } else {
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

void applyClock(ClockControl control) {
  if (control == ClockControl::Save) {
    saveClock();
    return;
  }
  if (control == ClockControl::Cancel) {
    cancelClock();
    return;
  }
  for (const ClockStepper &stepper : kClockSteppers) {
    if (control == stepper.minus || control == stepper.plus) {
      stepClock(stepper.field, control == stepper.plus ? 1 : -1);
    }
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

BarButton buttonAt(int x) {
  if (x < 107) return BarButton::Attempt;
  if (x < 214) return BarButton::Log;
  return BarButton::Send;
}

Held heldAt(int x, int y) {
  Held h = {};
  if (selectMode == kSelectInfo) {
    h.part = HeldPart::Cave;
    h.cave = noteButtonAt(x, y);
  } else if (selectMode == kSelectGrid) {
    h.part = HeldPart::Cave;
    h.cave = selectCanReturn && selectBackAt(x, y) ? CaveButton::GridBack : plateAt(x, y);
  } else if (overlay == kOverlaySummary) {
    h.part = HeldPart::Summary;
  } else if (overlay == kOverlayClock) {
    h.part = HeldPart::Clock;
    h.clock = clockControlAt(x, y);
  } else if (y >= kButtonY) {
    BarButton button = buttonAt(x);
    h.part = HeldPart::Bar;
    h.bar = overlay == kOverlayLog && button != BarButton::Log ? BarButton::None : button;
  } else if (overlay == kOverlayLog) {
    h.part = HeldPart::Log;
    h.tile = logTileAt(x, y);
  } else if (undoOpen(millis()) && inRect(kUndoRect, x, y)) {
    h.part = HeldPart::Undo;
  } else if (inRect(petRect(shown.actor), x, y)) {
    h.part = HeldPart::Pet;
  }
  return h;
}

void release(const Held &h) {
  if (h.part == HeldPart::Bar) {
    if (h.bar == BarButton::Attempt) {
      logAttempt();
    } else if (h.bar == BarButton::Log) {
      overlay = overlay == kOverlayLog ? kOverlayNone : kOverlayLog;
    } else {
      logSend();
    }
  } else if (h.part == HeldPart::Pet) {
    pet();
  } else if (h.part == HeldPart::Summary) {
    session = {};
    overlay = kOverlayNone;
  } else if (h.part == HeldPart::Clock) {
    applyClock(h.clock);
  } else if (h.part == HeldPart::Log) {
    logTile(h.tile);
  } else if (h.part == HeldPart::Undo) {
    if (undoOpen(millis())) {
      undo();
    }
  } else if (h.cave == CaveButton::NoteBack) {
    selectMode = kSelectGrid;
  } else if (h.cave == CaveButton::NoteConfirm) {
    confirmSelect();
  } else if (h.cave == CaveButton::GridBack) {
    leaveSelect();
  } else {
    pickIndex = plateClimber(h.cave);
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
    scene.caveDown = held.part == HeldPart::Cave ? held.cave : CaveButton::None;
    return scene;
  }
  scene.who = characterIndex;
  stageClimber(scene, characterIndex, happiness, now);
  if (held.part == HeldPart::Pet) {
    scene.pop = popOver(scene.actor, kPopHearts, 0, 1);
  } else if (popStart.kind != kPopNone && now - popAt < kPopMs) {
    scene.pop = popStart;
    scene.pop.y -= popRise(now - popAt);
  }
  if (undoOpen(now)) {
    uint32_t left = kUndoMs - (now - undoSince);
    scene.undo = {true, (int)((kUndoLineW * left + kUndoMs - 1) / kUndoMs), held.part == HeldPart::Undo};
  }
  scene.status = {happiness, clockMonth, clockDay, clockHour, clockMinute};
  scene.buttons = {overlay == kOverlayLog, held.part == HeldPart::Bar ? held.bar : BarButton::None};
  scene.overlay.kind = overlay;
  scene.overlay.tileDown = held.part == HeldPart::Log ? held.tile : LogTile::None;
  scene.overlay.summaryDown = held.part == HeldPart::Summary;
  scene.overlay.clockDown = held.part == HeldPart::Clock ? held.clock : ClockControl::None;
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
  if (overlay != kOverlayNone || selectMode != kSelectOff || now - undoSince >= kUndoMs) {
    undoSaved = false;
  }
  // Static: a Damage is 2 KB, and the ESP32 Arduino loop task has an 8 KB stack.
  static Damage damage;
  Scene next = buildScene(now);
  sceneDamage(shown, next, damage);
  showScene(canvas, next, damage);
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
bool handleTouch(uint32_t now) {
  auto t = M5.Touch.getDetail();
  Held before = held;
  bool acted = false;

  if (t.wasPressed()) {
    held = heldAt(t.x, t.y);
    clockRepeatAt = now + kClockRepeatDelayMs;
  } else if (t.isPressed() && holding(held)) {
    if (!sameHeld(heldAt(t.x, t.y), held)) {
      held = {};
    }
  }
  if (t.wasHold() && selectMode == kSelectOff && overlay == kOverlayNone) {
    held = {};
    openCave();
    acted = true;
  }
  if (t.isPressed() && held.part == HeldPart::Clock && isStepper(held.clock) && (int32_t)(now - clockRepeatAt) >= 0) {
    applyClock(held.clock);
    held.repeating = true;
    clockRepeatAt = now + kClockRepeatMs;
    acted = true;
  }
  if (t.wasReleased() && holding(held)) {
    Held was = held;
    held = {};
    if (!was.repeating) {
      release(was);
      acted = true;
    }
  }

  return acted || !sameHeld(held, before);
}

void loop() {
  M5.update();
  bool changed = handleTouch(millis());
  uint32_t now = millis();
  if (!changed && now < nextFrameAt) {
    return;
  }
  nextFrameAt = now + 33;
  paint(now);
}
