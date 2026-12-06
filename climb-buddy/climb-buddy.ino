/*
  climb-buddy

  A climbing pet for the M5Stack Core2.
  Tap Attempt or Send to log one.
  Tap the climber to pet it.
  Tap Log for warm-up, training, endurance, rest, the session, climber, clock,
  stats, and play.
  Tap UNDO, top right, within 5 seconds to take back the last log.
  Hold for half a second to choose a different climber.

  Point values live in rewards.h. Where they stand is in layout.h.
*/

// Uncomment for a serial trace at 115200 baud. The README says how to read it.
// #define CLIMB_BUDDY_TRACE 1

#include <M5Unified.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include "play.h"
#include "day.h"
#include "trace.h"

int pickIndex = 0;
Screen screen = Screen::Play;
bool selectCanReturn = false;
int overlay = kOverlayNone;
Held held = {};
const int kNoOwner = -1;
int ownerId = kNoOwner;

int clockYear = 2026;
int clockMonth = 12;
int clockDay = 4;
int clockHour = 12;
int clockMinute = 0;
bool needClock = false;
uint32_t clockRepeatAt = 0;
const uint32_t kClockRepeatDelayMs = 380;
const uint32_t kClockRepeatMs = 80;
uint32_t lastRtcAt = 0;
bool rtcPulled = false;
int clockSnapYear = 2026;
int clockSnapMonth = 12;
int clockSnapDay = 4;
int clockSnapHour = 12;
int clockSnapMinute = 0;

M5Canvas canvas(&M5.Display);
Scene shown = {};
// The PLAY sheet's round. It lives in memory only, so the best score lasts
// until the board restarts.
Game game = {};

const uint16_t kHoldMs = 500;

uint32_t nextFrameAt = 0;

const uint32_t kPopMs = 900;
const int kPopRise = 28;
Pop popStart = {};
uint32_t popAt = 0;

const uint32_t kUndoMs = 5000;
Pet undoTo = {};
bool undoSaved = false;
uint32_t undoSince = 0;

bool undoOpen(uint32_t now) {
  return undoSaved && now - undoSince < kUndoMs;
}

// A finger still on the chip when it closes holds nothing.
void closeUndo() {
  undoSaved = false;
  if (held.part == HeldPart::Undo) {
    held = {};
  }
}

#ifdef CLIMB_BUDDY_TRACE
const char *heldName(const Held &h) {
  static char name[24];
  switch (h.part) {
    case HeldPart::Bar:
      return h.bar == BarButton::Attempt ? "ATTEMPT" : h.bar == BarButton::Log ? "LOG" : h.bar == BarButton::Send ? "SEND" : "none";
    case HeldPart::Log:
      snprintf(name, sizeof(name), "log:%s", logTileLabel(h.tile));
      return name;
    case HeldPart::Clock: {
      const char *what = h.clock == ClockControl::Save ? "SAVE" : h.clock == ClockControl::Cancel ? "CANCEL" : "none";
      const char *sign = "";
      for (const ClockStepper &stepper : kClockSteppers) {
        if (h.clock == stepper.minus || h.clock == stepper.plus) {
          what = stepper.label;
          sign = h.clock == stepper.plus ? "+" : "-";
        }
      }
      snprintf(name, sizeof(name), "clock:%s%s", what, sign);
      return name;
    }
    case HeldPart::Cave:
      if (h.cave == CaveButton::None) return "cave:none";
      if (h.cave == CaveButton::GridBack) return "cave:BACK";
      if (h.cave == CaveButton::NoteBack) return "note:BACK";
      if (h.cave == CaveButton::NoteConfirm) return "note:CONFIRM";
      snprintf(name, sizeof(name), "cave:%s", kSelectNames[plateClimber(h.cave)]);
      return name;
    case HeldPart::Summary:
      return "summary";
    case HeldPart::Pet:
      return "pet";
    case HeldPart::Undo:
      return "undo";
    case HeldPart::Back:
      return "back";
    case HeldPart::Again:
      return "again";
    case HeldPart::None:
      break;
  }
  return "none";
}

// M5Unified moves base_msec to the release on a tap, so the press time is kept here.
uint32_t traceDownAt = 0;

void traceTouchDown(const m5::Touch_Class::touch_detail_t &t, const Held &h) {
  traceDownAt = millis();
  traceTouched();
  traceLine("touch down x=%d y=%d on=%s", t.x, t.y, heldName(h));
}

void traceTouchUp(const Held &h) {
  traceTouched();
  traceLine("touch up on=%s ms=%u", heldName(h), (unsigned)(millis() - traceDownAt));
}

void traceLog(const char *what) {
  traceLine("log %s points=%d happy=%d", what, pet.progress.gained - undoTo.progress.gained, pet.happiness);
}
#else
#define traceTouchDown(...)
#define traceTouchUp(...)
#define traceLog(...)
#endif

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
  TracedPreferences prefs;
  if (!prefs.begin("climb-buddy", false)) {
    return;
  }
  prefs.putInt("character", index);
  prefs.end();
}

Summary currentSummary() {
  const Session &session = pet.session;
  Summary summary;
  summary.attempts = session.attempts;
  summary.sends = session.sends;
  summary.warm = session.warm;
  summary.train = session.train;
  summary.endure = session.endure;
  summary.rest = session.rest;
  return summary;
}

StatsBoard currentStatsBoard() {
  const Pet &p = pet;
  // The birth date is day 1, and a clock set back before it still shows day 1.
  int together = p.growth.bornYmd != 0 && p.progress.ymd != 0 ? daysBetween(p.growth.bornYmd, p.progress.ymd) + 1 : 1;
  const Stats &s = p.stats;
  return {p.growth.stage, p.growth.loggedDays, together < 1 ? 1 : together, s.totalAttempts + s.totalSends, s.totalSends,
          s.streak, s.bestStreak, s.weekGain, s.bestWeek};
}

void remember() {
  savePet(pet, world);
}

Pop popOver(const Actor &actor, int kind, int points, int scale) {
  Pop pop = {kind, points, scale, actor.x + kSpriteW / 2, actor.y + kSpriteH - kCharacters[characterIndex].heartLift - kGlyphPx * scale - 4};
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

void startPop(int kind, int points, int scale) {
  PlayScene staged = {};
  stageClimber(staged, characterIndex, pet.happiness, millis(), tired(pet.energy));
  stagePresence(staged, millis());
  popStart = popOver(staged.actor, kind, points, scale);
  popAt = millis();
}

int popRise(uint32_t age) {
  float left = 1.0f - (float)age / kPopMs;
  return (int)(kPopRise * (1.0f - left * left * left));
}

void logAct(LogKind kind, int act, int scale) {
  // The date may have turned since the last pull, and a log counts toward the new day.
  int today = readRtc();
  beginAct(characterIndex, act);
  undoTo = pet;
  undoSaved = true;
  undoSince = millis();
  int got = applyLog(pet, kind, today);
  startPop(got > 0 ? kPopPoints : kPopMax, got, scale);
  startLevelUp(undoTo.growth.stage, pet.growth.stage, millis(), characterIndex, act);
}

void undo() {
  pet = undoTo;
  undoLevelUp(pet.growth.stage);
  undoSaved = false;
  cancelAction();
  traceLine("undo happy=%d", pet.happiness);
  remember();
  startPop(kPopUndone, 0, 1);
}

void petClimber() {
  beginAct(characterIndex, kActPet);
  startPop(kPopHearts, 0, 1);
  traceLine("pet");
}

void logAttempt() {
  logAct(LogKind::Attempt, kActTry, 1);
  traceLog("ATTEMPT");
  remember();
}

void logSend() {
  logAct(LogKind::Send, kActClimb, 2);
  traceLog("SEND");
  remember();
}

void logTile(LogTile tile) {
  if (tile == LogTile::WarmUp) {
    logAct(LogKind::WarmUp, kActBoost, 1);
  } else if (tile == LogTile::Training) {
    logAct(LogKind::Training, kActBoost, 1);
  } else if (tile == LogTile::Endurance) {
    logAct(LogKind::Endurance, kActBoost, 1);
  } else if (tile == LogTile::Rest) {
    logAct(LogKind::Rest, kActRest, 1);
  } else if (tile == LogTile::Session) {
    overlay = kOverlaySummary;
    return;
  } else if (tile == LogTile::Climber) {
    openCave();
    return;
  } else if (tile == LogTile::Clock) {
    openClock();
    return;
  } else if (tile == LogTile::Stats) {
    overlay = kOverlayStats;
    return;
  } else if (tile == LogTile::Play) {
    overlay = kOverlayGame;
    startGame(game, millis());
    return;
  } else {
    return;
  }
  traceLog(logTileLabel(tile));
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
  if (rtcTrusted(dt)) {
    clockYear = dt.date.year;
    clockMonth = dt.date.month;
    clockDay = dt.date.date;
    clockHour = dt.time.hours;
    clockMinute = dt.time.minutes;
  } else if (pet.progress.ymd != 0) {
    // An untrusted clock starts from the last day the board saved, at noon.
    unpackYmd(pet.progress.ymd, clockYear, clockMonth, clockDay);
    clockHour = 12;
    clockMinute = 0;
  }
}

void openClock() {
  readRtcIntoClock();
  snapshotClock();
  overlay = kOverlayClock;
}

void saveClock() {
  clampClockDay();
  // Setting the clock relabels the current day. Only real days passing decay.
  // A power cut between the RTC write and the save must not leave the saved
  // day behind the RTC, or the next boot decays days that never passed, so the
  // write that moves the day back goes first. Either way the boot relabels.
  // The open sheet holds off the RTC's reads, so the saved day can lag the
  // RTC's. It catches up first, so a cut after the RTC write never leaves it
  // behind a day between the two.
  int day = packYmd(clockYear, clockMonth, clockDay);
  int today = todayYmd();
  if (pet.progress.ymd != 0 && pet.progress.ymd < today) {
    relabel(pet, today);
    remember();
  }
  bool forward = day >= today;
  if (forward) {
    relabel(pet, day);
    remember();
  }
  m5::rtc_date_t date(clockYear, clockMonth, clockDay, -1);
  m5::rtc_time_t time(clockHour, clockMinute, 0);
  M5.Rtc.setDateTime(&date, &time);
  traceLine("clock set=%04d-%02d-%02dT%02d:%02d", clockYear, clockMonth, clockDay, clockHour, clockMinute);
  if (!forward) {
    relabel(pet, day);
    remember();
  }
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

// Returns today, or 0 when the RTC cannot be trusted.
int readRtc() {
  m5::rtc_datetime_t dt = M5.Rtc.getDateTime();
  if (!rtcTrusted(dt)) {
    return 0;
  }
  clockYear = dt.date.year;
  clockMonth = dt.date.month;
  clockDay = dt.date.date;
  clockHour = dt.time.hours;
  clockMinute = dt.time.minutes;
  int today = packYmd(clockYear, clockMonth, clockDay);
  if (today != pet.progress.ymd) {
    // The undo snapshot belongs to the old day.
    closeUndo();
    rollToToday(pet, today);
    remember();
  }
  return today;
}

// Elapsed time, not a deadline: the cave and the clock sheet skip pulls for as
// long as they stay open, and a deadline that old reads as the future.
void pullRtc(uint32_t now) {
  if (rtcPulled && now - lastRtcAt < 500) {
    return;
  }
  rtcPulled = true;
  lastRtcAt = now;
  readRtc();
}

BarButton buttonAt(int x) {
  if (x < 107) return BarButton::Attempt;
  if (x < 214) return BarButton::Log;
  return BarButton::Send;
}

Held heldAt(int x, int y) {
  Held h = {};
  if (screen == Screen::CaveNote) {
    h.part = HeldPart::Cave;
    h.cave = noteButtonAt(x, y);
  } else if (screen == Screen::CaveGrid) {
    h.part = HeldPart::Cave;
    h.cave = selectCanReturn && selectBackAt(x, y) ? CaveButton::GridBack : plateAt(x, y);
  } else if (overlay == kOverlaySummary) {
    h.part = HeldPart::Summary;
  } else if (overlay == kOverlayClock) {
    h.part = HeldPart::Clock;
    h.clock = clockControlAt(x, y);
    // A clock that was never set cannot be skipped, or a made-up date stays on the status bar.
    if (needClock && h.clock == ClockControl::Cancel) {
      h.clock = ClockControl::None;
    }
  } else if (overlay == kOverlayStats || overlay == kOverlayGame) {
    if (inRect(chipTouchRect(backChipRect()), x, y)) {
      h.part = HeldPart::Back;
    } else if (overlay == kOverlayGame && game.over && inRect(chipTouchRect(againChipRect()), x, y)) {
      h.part = HeldPart::Again;
    }
  } else if (y >= kButtonY) {
    BarButton button = buttonAt(x);
    h.part = HeldPart::Bar;
    h.bar = overlay == kOverlayLog && button != BarButton::Log ? BarButton::None : button;
  } else if (overlay == kOverlayLog) {
    h.part = HeldPart::Log;
    h.tile = logTileAt(x, y);
  } else if (undoOpen(millis()) && inRect(kUndoRect, x, y)) {
    h.part = HeldPart::Undo;
  } else if (inRect(petRect(shown.play.actor), x, y)) {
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
    petClimber();
  } else if (h.part == HeldPart::Summary) {
    pet.session = {};
    remember();
    overlay = kOverlayNone;
  } else if (h.part == HeldPart::Clock) {
    applyClock(h.clock);
  } else if (h.part == HeldPart::Log) {
    logTile(h.tile);
  } else if (h.part == HeldPart::Back) {
    overlay = kOverlayLog;
  } else if (h.part == HeldPart::Again) {
    startGame(game, millis());
  } else if (h.part == HeldPart::Undo) {
    // A date that turned since the last pull closes the undo first.
    readRtc();
    if (undoOpen(millis())) {
      undo();
    }
  } else if (h.cave == CaveButton::NoteBack) {
    screen = Screen::CaveGrid;
  } else if (h.cave == CaveButton::NoteConfirm) {
    confirmSelect();
  } else if (h.cave == CaveButton::GridBack) {
    leaveSelect();
  } else {
    pickIndex = plateClimber(h.cave);
    screen = Screen::CaveNote;
  }
}

void openCave() {
  pickIndex = characterIndex;
  selectCanReturn = true;
  screen = Screen::CaveGrid;
  overlay = kOverlayNone;
  cancelAction();
  endLevelUp();
}

void confirmSelect() {
  characterIndex = pickIndex;
  saveCharacter(characterIndex);
  screen = Screen::Play;
  cancelAction();
  // First boot still asks for the time. Changing climber goes straight back
  // to play.
  if (!selectCanReturn && needClock) {
    openClock();
  } else {
    overlay = kOverlayNone;
  }
}

void leaveSelect() {
  screen = Screen::Play;
  overlay = kOverlayNone;
}

Scene buildScene(uint32_t now) {
  Scene scene = {};
  scene.screen = screen;
  if (screen != Screen::Play) {
    // The first boot's cave comes before any climber, so before the pet.
    int stage = selectCanReturn ? pet.growth.stage : 0;
    scene.cave = {pickIndex, ((now / 420) % 2) == 1, selectCanReturn, held.part == HeldPart::Cave ? held.cave : CaveButton::None, stage};
    return scene;
  }
  PlayScene &play = scene.play;
  play.who = characterIndex;
  // Staged first, so what sits by the head can make room for it.
  play.gear = gearFor(characterIndex, shownStage(pet.growth.stage, now));
  stageClimber(play, characterIndex, pet.happiness, now, tired(pet.energy));
  stagePresence(play, now);
  play.levelUp = levelUpAt(now);
  // The level-up banner covers the gauge's corner, and a tired climber's
  // bubble can reach it, so both wait for the banner to go.
  if (overlay == kOverlayNone && !play.levelUp.on) {
    play.energy = {true, pet.energy.level};
    if (tired(pet.energy)) {
      stageTired(play, now);
    }
  }
  if (held.part == HeldPart::Pet) {
    play.pop = popOver(play.actor, kPopHearts, 0, 1);
  } else if (popStart.kind != kPopNone && now - popAt < kPopMs) {
    play.pop = popStart;
    play.pop.y -= popRise(now - popAt);
  }
  if (undoOpen(now)) {
    uint32_t left = kUndoMs - (now - undoSince);
    play.undo = {true, (int)((kUndoLineW * left + kUndoMs - 1) / kUndoMs), held.part == HeldPart::Undo};
  }
  play.status = {pet.happiness, clockMonth, clockDay, clockHour, clockMinute};
  play.buttons = {overlay, held.part == HeldPart::Bar ? held.bar : BarButton::None};
  play.overlay.kind = overlay;
  When when = {clockYear, clockMonth, clockDay, clockHour, clockMinute};
  if (overlay == kOverlayLog) {
    play.overlay.log = {pet.progress.gained, held.part == HeldPart::Log ? held.tile : LogTile::None};
  } else if (overlay == kOverlaySummary) {
    play.overlay.summary = {currentSummary(), pet.progress.gained, when, held.part == HeldPart::Summary};
  } else if (overlay == kOverlayClock) {
    play.overlay.clock = {when, held.part == HeldPart::Clock ? held.clock : ClockControl::None, needClock};
  } else if (overlay == kOverlayStats) {
    play.overlay.stats = {held.part == HeldPart::Back, currentStatsBoard()};
  } else if (overlay == kOverlayGame) {
    play.overlay.game = gameSheet(game, characterIndex, now, play.gear);
    play.overlay.game.backDown = held.part == HeldPart::Back;
    play.overlay.game.againDown = held.part == HeldPart::Again;
  }
  return scene;
}

// How far the board leans toward its left edge (below 0) or its right edge,
// in thousandths of g.
int tiltMg() {
  float x = 0;
  float y = 0;
  float z = 0;
  // getAccel reports false when no new sample came in, yet still gives the last one.
  M5.Imu.getAccel(&x, &y, &z);
  // The MPU6886 reads the push that holds the board up, and M5Unified keeps its
  // axes on a Core2, so leaning toward the left edge reads x above 0.
  return (int)lroundf(-x * 1000.0f);
}

void paint(uint32_t now) {
  tracePaintStart();
  if (screen == Screen::Play && overlay != kOverlayClock) {
    pullRtc(now);
  }
  if (overlay != kOverlayNone || screen != Screen::Play || now - undoSince >= kUndoMs) {
    closeUndo();
  }
  if (now - popAt >= kPopMs) {
    popStart = {};
  }
  expireLevelUp(now);
  if (screen == Screen::Play && overlay == kOverlayGame) {
    stepGame(game, now, tiltMg());
  }
  // Static: a Damage is 2 KB, and the ESP32 Arduino loop task has an 8 KB stack.
  static Damage damage;
  Scene next = buildScene(now);
  sceneDamage(shown, next, damage);
  showScene(canvas, next, damage);
  shown = next;
  tracePaintEnd();
}

Presence presence = Presence::Awake;
// The last time a finger other than a resting thumb was down or a round of
// Catch was in play, or the board woke. A round is played by tilting, so it
// counts as a touch.
uint32_t touchedAt = 0;
// The touch interrupt ended the last light sleep. The finger may have lifted
// before the first read of the touch chip after the wake.
bool wokeByTouch = false;
// A finger in use has stayed down since the touch that woke the board. A
// finger that lands before then is part of that touch, so it presses nothing.
bool wakeTouchDown = false;
// The backlight level last set.
uint8_t light = kLightDay;
// When the call started, the next note of its tune, the motor's level, and
// the speaker volume to put back after the tune.
uint32_t callAt = 0;
int callNote = kCallNotes;
uint8_t buzz = 0;
uint8_t volumeBefore = 0;
// Reading the RTC is an I2C transfer, so an awake board looks for a due call
// twice a second.
uint32_t callCheckedAt = 0;
const uint32_t kCallCheckMs = 500;

bool fingerLanded() {
  for (int i = 0; i < M5.Touch.getCount(); ++i) {
    if (M5.Touch.getDetail(i).wasPressed()) {
      return true;
    }
  }
  return false;
}

bool fingerDown() {
  for (int i = 0; i < M5.Touch.getCount(); ++i) {
    if (M5.Touch.getDetail(i).isPressed()) {
      return true;
    }
  }
  return false;
}

// A thumb holding the board rests on the bezel below the glass. Once it has
// been down a hold it presses nothing, and it is not using the board. Timed
// from touch-down, because a thumb that shifts more than 8 px turns into a
// flick, which never reports a hold.
bool restingThumb(const m5::Touch_Class::touch_detail_t &t, uint32_t now) {
  return t.base_y >= kScreenH && now - t.base_msec >= kHoldMs;
}

bool fingerInUse(uint32_t now) {
  for (int i = 0; i < M5.Touch.getCount(); ++i) {
    const auto &t = M5.Touch.getDetail(i);
    if (t.isPressed() && !restingThumb(t, now)) {
      return true;
    }
  }
  return false;
}

bool roundInPlay() {
  return screen == Screen::Play && overlay == kOverlayGame && !game.over;
}

// The hour the scene shows. While the clock sheet is open its hour is being
// edited, so the scene keeps the hour from before it opened.
int sceneHour() {
  return overlay == kOverlayClock ? clockSnapHour : clockHour;
}

bool nightScene() {
  return nightHour(sceneHour());
}

void sleepAtHome(PlayScene &scene, uint32_t now) {
  const Character &who = kCharacters[scene.who];
  const ArtFrame &frame = clipFrame(kSleeping[scene.who], now);
  int breath = (int)((now / kBreathMs) % 2);
  scene.actor = placeActor(frame, who.homeX, who.homeFeet - breath, false, false);
  scene.shadow = shadowAt(who.homeX, kSceneTop + who.homeFeet - kSpriteH + frame.opaqueBottom, breath, 0);
  scene.heart = {};
  // The Zzz rises beside the head, clear of any gear the climber wears.
  int zzzX = scene.actor.x + frame.headX + 6;
  Rect gear = gearRect(scene.actor, scene.gear);
  if (!rectEmpty(gear)) {
    zzzX = std::max(zzzX, gear.x + gear.w + 1);
  }
  scene.zzz = {true, zzzX, scene.actor.y + frame.headY - 2, (int)((now / 120) % 6)};
}

// The climber stands at home and waves in bursts under a bubble with a mark.
// The bubble keeps to the resting pose's head, so it bobs with the hop
// instead of jumping between the poses' heads, and it steps past any gear
// that would reach it, hopping or not.
void callAtHome(PlayScene &scene, uint32_t now) {
  const Character &who = kCharacters[scene.who];
  uint32_t into = now - callAt;
  bool waving = into % kWaveEveryMs < kWaveMs;
  bool up = waving && (into / kWaveStepMs) % 2 == 1;
  const ArtFrame &frame = clipFrame(!waving ? who.happy : up ? who.sendCheer : who.happyHop, now);
  int lift = up ? kWaveHop : 0;
  scene.actor = placeActor(frame, who.homeX, who.homeFeet - lift, false, false);
  scene.shadow = shadowAt(who.homeX, kSceneTop + who.homeFeet - kSpriteH + frame.opaqueBottom, lift, 0);
  scene.heart = {};
  scene.rain = {};
  scene.zzz = {};
  const ArtFrame &rest = clipFrame(who.happy, 0);
  int headX = who.homeX - kSpriteW / 2 + rest.headX;
  int headY = kSceneTop + who.homeFeet - kSpriteH + rest.headY;
  int x = headX + 10 - kCallBubbleTipX;
  int y = headY - 6 - kCallBubbleTipY;
  Rect gear = gearRect(placeActor(rest, who.homeX, who.homeFeet, false, false), scene.gear);
  Rect reach = {x, y - kCallBubbleBob, kCallBubbleW, kCallBubbleH + kCallBubbleBob};
  if (!rectEmpty(clipRect(reach, {gear.x, gear.y - kWaveHop, gear.w, gear.h + kWaveHop}))) {
    x = gear.x + gear.w + 1;
  }
  scene.call = {true, x, y - (up ? kCallBubbleBob : 0)};
}

// Night, the headlamp and the call change the climber stageClimber placed,
// so this runs right after it wherever the climber is staged.
void stagePresence(PlayScene &scene, uint32_t now) {
  if (nightScene()) {
    scene.backdrop = kNightPlaces[scene.who];
    scene.ambience = {};
    // A climber that levels up stays awake under the banner.
    if ((gAct == kActIdle || gAct == kActRest) && !levelingUp(now)) {
      sleepAtHome(scene, now);
    }
  }
  if (nightHour(sceneHour()) && (gAct == kActTry || gAct == kActClimb)) {
    scene.lamp = {true};
  }
  if (presence == Presence::Calling) {
    callAtHome(scene, now);
  }
}

// Today and the second of the day by the RTC, or false when it cannot be
// trusted. The clock fields can hold the clock sheet's edits, so this reads
// the RTC itself.
bool rtcClock(int &today, long &second) {
  m5::rtc_datetime_t dt = M5.Rtc.getDateTime();
  if (!rtcTrusted(dt)) {
    return false;
  }
  today = packYmd(dt.date.year, dt.date.month, dt.date.date);
  second = dt.time.hours * 3600L + dt.time.minutes * 60L + dt.time.seconds;
  return true;
}

// Rest counts as a log. The pet's day can be older than today, or later, and
// the next clock read moves a later day onto today with its log.
bool callOwed(int today) {
  bool logged = pet.progress.ymd >= today && pet.progress.protectedDay;
  return !logged && world.lastCallYmd != today;
}

// A sheet touched in the last minute holds the call until it closes. The
// minute is the dimming's.
bool callDue(uint32_t now) {
  if (screen != Screen::Play || presence == Presence::Calling) {
    return false;
  }
  if (overlay != kOverlayNone && now - touchedAt < kDimAfterMs) {
    return false;
  }
  int today;
  long second;
  return rtcClock(today, second) && callHour((int)(second / 3600)) && callOwed(today);
}

// The ESP32's sleep timer runs on an RC clock that can drift several percent,
// so a long wait stops a sixteenth short, which covers 6% slow, and the board
// wakes at most an hour on to read the RTC again.
const long kTimerCapS = 3600;

// Until the next 19:00 that could bring a call: today's if the call is still
// owed, else tomorrow's. The RTC can reach 19:00 after callDue() read it, so a
// call owed now wakes the board in a second.
uint64_t callTimerUs() {
  int today;
  long second;
  if (screen != Screen::Play || !rtcClock(today, second)) {
    return M5.Power.sleep_no_timer;
  }
  bool owed = callOwed(today);
  long left = kCallFrom * 3600L - second;
  if (owed && callHour((int)(second / 3600))) {
    left = 1;
  } else if (left <= 0 || !owed) {
    left += 86400L;
  }
  long wait = left <= 10 ? left : left - left / 16 - 1;
  return (uint64_t)(wait < kTimerCapS ? wait : kTimerCapS) * 1000000ULL;
}

void setBuzz(uint8_t level) {
  if (level != buzz) {
    buzz = level;
    M5.Power.setVibration(level);
  }
}

void endTune() {
  callNote = kCallNotes;
  M5.Speaker.end();
  M5.Speaker.setVolume(volumeBefore);
}

void stepCall(uint32_t now) {
  uint32_t into = now - callAt;
  while (callNote < kCallNotes && into >= kCallTune[callNote].at) {
    M5.Speaker.tone(kCallTune[callNote].hz, kCallTune[callNote].ms, 0, true);
    callNote++;
  }
  if (callNote == kCallNotes && into >= kTuneMs && M5.Speaker.isRunning()) {
    endTune();
  }
  setBuzz(buzzAt(into));
}

// A call closes whatever sheet was left open and lights the screen. Its
// start and its end change the scene, so each makes a frame due at once.
void startCall(uint32_t now) {
  if (overlay == kOverlayClock) {
    cancelClock();
  } else {
    overlay = kOverlayNone;
  }
  cancelAction();
  world.lastCallYmd = readRtc();
  remember();
  // Only a sleeping display has its backlight off.
  bool dark = light == 0;
  presence = Presence::Calling;
  callAt = now;
  touchedAt = now;
  callNote = 0;
  volumeBefore = M5.Speaker.getVolume();
  M5.Speaker.setVolume(kCallVolume);
  stepCall(now);
  if (dark) {
    wakeScreen(now);
  } else {
    nextFrameAt = now;
    setLight(lightFor(presence, nightScene()));
  }
  traceLine("call");
}

void endCall(uint32_t now) {
  if (callNote < kCallNotes || M5.Speaker.isRunning()) {
    endTune();
  }
  setBuzz(0);
  presence = Presence::Awake;
  nextFrameAt = now;
}

void setLight(uint8_t level) {
  if (level != light) {
    light = level;
    M5.Display.setBrightness(level);
  }
}

// The panel wakes dark and lights only once a fresh frame is on it, so the
// frame from before the sleep never flashes.
void wakeScreen(uint32_t now) {
  M5.Display.setBrightness(0);
  light = 0;
  M5.Display.wakeup();
  // The ILI9342C takes commands only 5 ms after sleep-out, while the backlight is still off.
  delay(5);
  shown = {};
  paint(now);
  nextFrameAt = now + 33;
  setLight(lightFor(presence, nightScene()));
}

void sleepNow() {
  M5.Display.sleep();
  light = 0;
  M5.Power.lightSleep(callTimerUs(), true);
  // M5Unified wakes on the touch interrupt by ext0, as the Core2's GPIO39 is
  // an RTC pin, or by GPIO wakeup on a pin that is not. The single cause
  // reads as the timer when the touch and the timer wake the board together.
  uint32_t causes = esp_sleep_get_wakeup_causes();
  wokeByTouch = causes & ((1u << ESP_SLEEP_WAKEUP_EXT0) | (1u << ESP_SLEEP_WAKEUP_GPIO));
  // M5.update() skips the touch chip within TOUCH_MIN_UPDATE_MSEC of its last
  // read, which came before the sleep, and would miss the touch that woke it.
  delay(m5::Touch_Class::TOUCH_MIN_UPDATE_MSEC + 1);
}

// Every change of presence happens here. Returns false when the touch woke
// the board, since that touch presses nothing, not even when held. The touch
// that ends a call presses as usual, since the call lit the screen.
bool stepPresence(uint32_t now) {
  bool landed = fingerLanded();
  bool touching = landed || fingerInUse(now);
  if (touching || roundInPlay()) {
    touchedAt = now;
  }
  wakeTouchDown = wakeTouchDown && touching;
  if (presence == Presence::Asleep) {
    // The date may have turned while the board slept.
    if (screen == Screen::Play && overlay != kOverlayClock) {
      readRtc();
    }
    if (landed || wokeByTouch) {
      wokeByTouch = false;
      wakeTouchDown = touching;
      presence = Presence::Awake;
      touchedAt = now;
      ownerId = kNoOwner;
      held = {};
      wakeScreen(now);
      return false;
    }
    if (callDue(now)) {
      startCall(now);
      return false;
    }
    return true;
  }
  if (presence == Presence::Calling) {
    if (!landed && now - callAt < kCallMs) {
      stepCall(now);
      return true;
    }
    endCall(now);
  }
  uint32_t idle = now - touchedAt;
  // Light sleep first waits for every finger to lift, and a tap in that wait
  // could not wake the board, so the board stays dim under a resting thumb.
  bool sleepy = idle >= kSleepAfterMs && !fingerDown();
  presence = sleepy ? Presence::Asleep : idle >= kDimAfterMs ? Presence::Dim : Presence::Awake;
  // A due call comes before sleep, and never under a finger in use or before
  // the release of the press it made.
  if (!touching && !holding(held) && (presence == Presence::Asleep || now - callCheckedAt >= kCallCheckMs)) {
    callCheckedAt = now;
    if (callDue(now)) {
      startCall(now);
      return true;
    }
  }
  if (presence == Presence::Asleep) {
    return true;
  }
  setLight(lightFor(presence, nightScene()));
  return true;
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
    if (!canvas.createSprite(kScreenW, kScreenH)) {
      M5.Display.setFont(&PressStart2P);
      M5.Display.setTextColor(kPaper);
      M5.Display.drawString("Not enough RAM for the screen.", 8, 104);
      M5.Display.drawString("Set Tools > PSRAM to Enabled.", 8, 124);
      traceBoot(nullptr);
      return;
    }
  }
  canvas.setTextWrap(false);
  traceBoot(canvas.getBuffer());

  int saved = loadCharacter();
  bool chosen = saved >= 0 && saved < kCharacterCount;
  if (chosen) {
    characterIndex = saved;
    pickIndex = saved;
  } else {
    screen = Screen::CaveGrid;
    pickIndex = 0;
  }
  loadPet(pet, world);
  // The first boot shows no climber yet, so the pet waits for one.
  if (!clockOk()) {
    needClock = true;
  } else if (chosen) {
    rollToToday(pet, todayYmd());
    remember();
  }
  // First boot: choose a climber, then set the clock if it is not set.
  // A saved climber skips the cave. A valid clock skips the time screen.
  // Holding later opens the cave again and returns straight to play.
  if (screen == Screen::Play && needClock) {
    openClock();
  }
  paint(millis());
  nextFrameAt = millis() + 33;
  touchedAt = millis();
}

// loop() runs over and over for as long as the board is on.
bool handleTouch(uint32_t now) {
  if (wakeTouchDown) {
    return false;
  }
  const m5::Touch_Class::touch_detail_t *pressed = nullptr;
  const m5::Touch_Class::touch_detail_t *owner = nullptr;
  for (int i = 0; i < M5.Touch.getCount(); ++i) {
    const auto &t = M5.Touch.getDetail(i);
    if (t.wasPressed()) {
      pressed = &t;
    } else if (t.isPressed() && t.id == ownerId) {
      owner = &t;
    }
  }
  // The newest press owns the touch. A finger that was already down does nothing more, even when it lifts.
  if (pressed) {
    Held was = held;
    ownerId = pressed->id;
    held = heldAt(pressed->x, pressed->y);
    traceTouchDown(*pressed, held);
    clockRepeatAt = now + kClockRepeatDelayMs;
    return !sameHeld(held, was);
  }
  // getDetail(i) can repeat a finger still down in place of one that just lifted, so a missing owner has lifted.
  if (!owner) {
    if (ownerId == kNoOwner) {
      return false;
    }
    ownerId = kNoOwner;
    traceTouchUp(held);
    if (!holding(held)) {
      return false;
    }
    Held was = held;
    held = {};
    if (!was.repeating) {
      release(was);
    }
    return true;
  }
  bool acted = false;
  if (holding(held) && !sameHeld(heldAt(owner->x, owner->y), held)) {
    held = {};
    acted = true;
  }
  bool onBezel = owner->base_y >= kScreenH;
  if (holding(held) && restingThumb(*owner, now)) {
    held = {};
    acted = true;
  } else if (!onBezel && owner->wasHold() && screen == Screen::Play && overlay == kOverlayNone) {
    held = {};
    openCave();
    acted = true;
  }
  if (held.part == HeldPart::Clock && (int32_t)(now - clockRepeatAt) >= 0 && isStepper(held.clock)) {
    applyClock(held.clock);
    held.repeating = true;
    clockRepeatAt = now + kClockRepeatMs;
    acted = true;
  }
  return acted;
}

void loop() {
  traceLoop();
  if (!canvas.getBuffer()) {
    delay(1000);
    return;
  }
  M5.update();
  bool changed = stepPresence(millis()) && handleTouch(millis());
  if (presence == Presence::Asleep) {
    sleepNow();
    return;
  }
  uint32_t now = millis();
  if (!changed && (int32_t)(now - nextFrameAt) < 0) {
    delay(1);
    return;
  }
  nextFrameAt = now + 33;
  paint(now);
}
