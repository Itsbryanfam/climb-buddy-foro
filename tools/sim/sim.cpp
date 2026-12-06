//   tools/sim/build.sh
//   tools/sim/build/sim --out /tmp/run              all scenarios
//   tools/sim/build/sim --out /tmp/run play-kip     one scenario
//   tools/sim/build/sim --list
//   tools/sim/build/sim --fixed-step ...         no SPI time charged, so two builds sample the same instants
//   tools/sim/build/sim --all ...                also run the preview scenarios this layout supports
//   tools/sim/build/sim --tick-per-read ...      every millis() call advances the clock 1 ms, so code that
//                                                stamps time after it read `now` shows its bug
//   tools/sim/build/sim --layout                 print the sketch's boxes, labels, and touch areas as JSON
//                                                for tools/check_text_layout.py (built with -DSIM_LAYOUT)
//   tools/sim/build/sim --capture TIMES OUT x    append the screen at each device time listed in TIMES to OUT,
//                                                for tools/eval/record.py
//   tools/sim/qa.py                              build with -DSIM_QA and run the acceptance cases in qa_cases.h,
//                                                which replace the scenarios in that build
//   SIM_DEFS=-DSIM_LIFE tools/sim/build.sh       the days in life.h replace the scenarios, for tools/eval/ab.py
//   tools/sim/build/sim fuzz-17                  random touches from seed 17 with invariant checks (see fuzz.h)
//
// Output, per scenario, in --out:
//   frames.csv   one row per frame pushed to the panel, with a hash of the whole screen after it
//   taps.csv     one row per tap: ms from touch-down until the touched control changed on screen
//   segments.csv how long each labeled phase of a scenario lasted
//   events.csv   what the board did off the screen and what the script did to it: backlight, tones,
//                the vibration motor, light sleep and waking, touches, clock writes
//   shots/*.ppm  named screenshots, and with --video FPS a steady frame sequence
//
// Time model: every loop() costs 1 ms, or what it spent in delay() if it
// called delay(). A loop that pushes pixels also blocks for the SPI transfer
// at the Core2's 40 MHz write clock. CPU time spent composing is not
// charged, so frame times are a lower bound. M5.Power.lightSleep() stops the
// board, mid-loop, until its timer runs out or a finger lands.

// The days in life.h jump the clock, tilt and restart the board like the
// acceptance cases, and find labels on screen, but keep the sketch's own
// partial redraws.
#ifdef SIM_LIFE
#define SIM_QA
#define SIM_LAYOUT
#endif

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>
#include <valgrind/callgrind.h>

#define M5UNIFIED_IMPLEMENTATION
#include <M5Unified.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <utility/Touch_Class.inl>

namespace sim
{
  uint32_t clockMs = 0;
  uint32_t delayedMs = 0;
  bool tickPerRead = false;
  uint64_t nvsWrites = 0;
  int nvsWritesBeforeCut = -1;
  bool nvsCut = false;
  bool cutAfterClockWrite = false;
  void (*nvsWrote)(void) = nullptr;
  uint32_t wakeCauses = 1u << ESP_SLEEP_WAKEUP_UNDEFINED;
  std::map<std::string, Namespace> &nvs(void)
  {
    static std::map<std::string, Namespace> store;
    return store;
  }
}

uint32_t millis(void)
{
  if (sim::tickPerRead) { sim::clockMs += 1; }
  return sim::clockMs;
}
void delay(uint32_t ms)
{
  sim::clockMs += ms;
  sim::delayedMs += ms;
}
SimM5 M5;

#ifdef SIM_LAYOUT
#include "generated/press_start_2p.h"

namespace sim
{
  struct Printed
  {
    std::string text;
    int x, y, scale, end;
    uint16_t color;
  };
  std::vector<Printed> *printed = nullptr;

  void notePrinted(int x, int y, int scale, char c, int advance, uint16_t color)
  {
    if (!printed->empty())
    {
      Printed &run = printed->back();
      if (run.y == y && run.scale == scale && run.end == x && run.color == color)
      {
        run.text += c;
        run.end += advance;
        return;
      }
    }
    printed->push_back({std::string(1, c), x, y, scale, x + advance, color});
  }

  // The sketch prints every label in Press Start 2P. Standing in for that font
  // lets --layout record where each label lands, at the cursor the sketch set.
  // Drawing goes through unchanged.
  struct LayoutFont : lgfx::GFXfont
  {
    explicit LayoutFont(const lgfx::GFXfont &font) : lgfx::GFXfont(font) {}
    size_t drawChar(lgfx::LGFXBase *gfx, int32_t x, int32_t y, uint16_t c, const lgfx::TextStyle *style,
                    lgfx::FontMetrics *metrics, int32_t &filledX) const override
    {
      size_t advance = lgfx::GFXfont::drawChar(gfx, x, y, c, style, metrics, filledX);
      uint32_t rgb = style->fore_rgb888;
      uint16_t color = (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
      if (printed) { notePrinted(gfx->getCursorX(), gfx->getCursorY(), (int)style->size_x, (char)c, (int)advance, color); }
      return advance;
    }
  };
  const LayoutFont layoutFont(PressStart2P);
}

#define PressStart2P sim::layoutFont
#include "sketch.cpp"
#undef PressStart2P
#else
#include "sketch.cpp"
#endif

#define CLIMB_BUDDY_UI_LOG_LIST 1
#define CLIMB_BUDDY_UI_LOG_TILES 2
#ifndef CLIMB_BUDDY_UI
#define CLIMB_BUDDY_UI CLIMB_BUDDY_UI_LOG_LIST
#endif

namespace sim
{
  constexpr double kSpiHz = 40e6;
  // CASET + RASET with 4 bytes each, then RAMWR.
  constexpr int kWindowBytes = 11;

  struct Rect
  {
    int x, y, w, h;
  };

  struct Target
  {
    const char *name;
    int x, y;
    Rect area;
  };

  const Rect kUntimed = {0, 0, 0, 0};

#if CLIMB_BUDDY_UI == CLIMB_BUDDY_UI_LOG_LIST
  const Target kTargets[] = {
    {"attempt", 52, 220, {4, 204, 100, 32}},
    {"log", 160, 220, {110, 204, 100, 32}},
    {"send", 266, 220, {216, 204, 100, 32}},
    {"scene-left", 60, 110, kUntimed},
    {"scene-right", 260, 110, kUntimed},
    {"log.warmup", 100, 59, {16, 51, 288, 17}},
    {"log.training", 100, 76, {16, 68, 288, 17}},
    {"log.endurance", 100, 93, {16, 85, 288, 17}},
    {"log.rest", 100, 110, {16, 102, 288, 17}},
    {"log.end", 100, 127, {16, 119, 288, 17}},
    {"log.change", 100, 144, {16, 136, 288, 17}},
    {"log.clock", 100, 161, {16, 153, 288, 17}},
    {"log.done", 100, 178, {16, 170, 288, 17}},
    {"summary.close", 160, 120, {16, 20, 288, 180}},
    {"select.dusty", 40, 150, {0, 100, 80, 115}},
    {"select.kip", 120, 150, {80, 100, 80, 115}},
    {"select.craggy", 200, 150, {160, 100, 80, 115}},
    {"select.momo", 280, 150, {240, 100, 80, 115}},
    {"select.back", 34, 17, {4, 6, 60, 23}},
    {"info.back", 96, 193, {44, 181, 104, 24}},
    {"info.confirm", 224, 193, {172, 181, 104, 24}},
    {"clock.hour+", 270, 50, {254, 30, 40, 40}},
    {"clock.min+", 270, 90, {254, 70, 40, 40}},
    {"clock.ampm+", 270, 130, {254, 110, 40, 40}},
    {"clock.save", 229, 170, {164, 150, 130, 40}},
    {"clock.cancel", 91, 170, {26, 150, 130, 40}},
  };
#elif CLIMB_BUDDY_UI == CLIMB_BUDDY_UI_LOG_TILES
  // Each tool tile is as wide as its label, so these targets come from the
  // sketch's own boxes.
  Target centerOf(const char *name, const ::Rect &r) { return {name, r.x + r.w / 2, r.y + r.h / 2, {r.x, r.y, r.w, r.h}}; }

  const Target kTargets[] = {
    {"attempt", 52, 220, {4, 204, 100, 32}},
    {"log", 160, 220, {110, 204, 100, 32}},
    {"send", 266, 220, {216, 204, 100, 32}},
    {"scene-left", 20, 60, kUntimed},
    {"scene-right", 260, 110, kUntimed},
    centerOf("log.warmup", logTileRect(LogTile::WarmUp)),
    centerOf("log.training", logTileRect(LogTile::Training)),
    centerOf("log.endurance", logTileRect(LogTile::Endurance)),
    centerOf("log.rest", logTileRect(LogTile::Rest)),
    centerOf("log.end", logTileRect(LogTile::Session)),
    centerOf("log.change", logTileRect(LogTile::Climber)),
    centerOf("log.clock", logTileRect(LogTile::Clock)),
    centerOf("log.stats", logTileRect(LogTile::Stats)),
    centerOf("log.play", logTileRect(LogTile::Play)),
    centerOf("sheet.back", backChipRect()),
    centerOf("sheet.again", againChipRect()),
    {"log.done", 160, 220, {110, 204, 100, 32}},
    {"summary.close", 160, 120, {16, 20, 288, 180}},
    {"select.dusty", 40, 150, {0, 100, 80, 115}},
    {"select.kip", 120, 150, {80, 100, 80, 115}},
    {"select.craggy", 200, 150, {160, 100, 80, 115}},
    {"select.momo", 280, 150, {240, 100, 80, 115}},
    {"select.back", 34, 17, {4, 6, 60, 23}},
    {"info.back", 96, 193, {44, 181, 104, 24}},
    {"info.confirm", 224, 193, {172, 181, 104, 24}},
    {"clock.hour+", 270, 50, {254, 30, 40, 40}},
    {"clock.min+", 270, 90, {254, 70, 40, 40}},
    {"clock.ampm+", 270, 130, {254, 110, 40, 40}},
    {"clock.save", 229, 170, {164, 150, 130, 40}},
    {"clock.cancel", 91, 170, {26, 150, 130, 40}},
    {"clock.hour-", 184, 50, {164, 30, 40, 40}},
    {"clock.min-", 184, 90, {164, 70, 40, 40}},
    {"clock.ampm-", 184, 130, {164, 110, 40, 40}},
    {"clock.month-", 46, 50, {26, 30, 40, 40}},
    {"clock.month+", 136, 50, {116, 30, 40, 40}},
    {"clock.day-", 46, 90, {26, 70, 40, 40}},
    {"clock.day+", 136, 90, {116, 70, 40, 40}},
    {"clock.year-", 46, 130, {26, 110, 40, 40}},
    {"clock.year+", 136, 130, {116, 110, 40, 40}},
    {"undo", 284, 42, {252, 24, 64, 36}},
    {"pet", 196, 120, {142, 60, 110, 95}},
    {"pet.dusty", 120, 160, kUntimed},
    {"log.gap", 160, 74, kUntimed},
    {"bezel.left", 53, 260, kUntimed},
    {"bezel.middle", 160, 260, kUntimed},
    {"bezel.right", 267, 260, kUntimed},
  };
#endif

  const Target &target(const char *name)
  {
    for (const Target &t : kTargets)
    {
      if (strcmp(t.name, name) == 0) { return t; }
    }
    fprintf(stderr, "unknown target %s\n", name);
    exit(2);
  }

  enum class Op { Wait, Tap, Hold, Slide, Rest, Lift, Nudge, Label, Shot, ExpectText, ExpectNoText, ExpectDimmedText, ExpectNvs, ExpectStored, ExpectPixel, ExpectColorIn, ExpectNoColorIn, Reboot, SetRtc, DrainClockBattery, StallAcrossWrap, StallBeforeLastNote, RtcTurnsAtSleepIn, WaitForSleepTimer, Store, EraseStored, CutPower, CutPowerAfterClockWrite, Tilt, ImuReads, ExpectTone, ExpectToneCut, ExpectBuzz, ExpectBacklight, ExpectAsleep, TapLabel };

  struct Action
  {
    Op op;
    int ms;
    const char *arg;
    const char *to = nullptr;
    int n[7] = {};
  };

  const int kFirstBoot = -1;

  struct Seed
  {
    int character;
    int happy;
    bool rtcSet;
    int gained = 0;
    uint32_t bootMs = 0;
    // With rtcSet, the year, month, day, hour and minute the RTC starts at,
    // which is also the day the seeded progress was saved.
    int clock[5] = {2026, 12, 4, 15, 5};
    // A blob for the "state" key, such as the one older firmware saved.
    std::vector<uint8_t> state = {};
  };

  struct Scenario
  {
    std::string name;
    Seed seed;
    std::vector<Action> steps;
    bool measuredByBench = true;
    int firstLayoutWithEveryTarget = CLIMB_BUDDY_UI_LOG_LIST;
    uint32_t fuzzSeed = 0;
    bool newerFingerFirst = false;
    int timerPpm = 0;
  };

  Action wait(int ms) { return {Op::Wait, ms, nullptr}; }
  Action tap(const char *what) { return {Op::Tap, 90, what}; }
  Action hold(const char *what, int ms) { return {Op::Hold, ms, what}; }
  Action slide(const char *from, const char *to) { return {Op::Slide, 300, from, to}; }
  Action rest(const char *what) { return {Op::Rest, 0, what}; }
  Action lift(const char *what) { return {Op::Lift, 0, what}; }
  // Moves the finger resting on a target to dx, dy from where it landed.
  Action nudge(const char *what, int dx, int dy) { return {Op::Nudge, 0, what, nullptr, {dx, dy}}; }
  Action label(const char *what) { return {Op::Label, 0, what}; }
  Action shot(const char *what) { return {Op::Shot, 0, what}; }
  Action expectText(const char *text) { return {Op::ExpectText, 0, text}; }
  Action expectNoText(const char *text) { return {Op::ExpectNoText, 0, text}; }
  // Drawn but faded, like a button that does nothing right now.
  Action expectDimmedText(const char *text) { return {Op::ExpectDimmedText, 0, text}; }
  Action expectNvs(const char *key, int value) { return {Op::ExpectNvs, 0, key, nullptr, {value}}; }
  // Raw NVS keys, for what the firmware writes and for a board saved by older firmware.
  Action expectStored(const char *key, bool present) { return {Op::ExpectStored, 0, key, nullptr, {present}}; }
  Action storeInt(const char *key, int value) { return {Op::Store, 0, key, nullptr, {value, 4}}; }
  Action storeUChar(const char *key, int value) { return {Op::Store, 0, key, nullptr, {value, 1}}; }
  Action eraseStored(const char *key) { return {Op::EraseStored, 0, key}; }
  // The power fails just before the next flash write; the next reboot() boots
  // from what flash and the RTC kept.
  Action cutPowerBeforeNextWrite(void) { return {Op::CutPower, 0, nullptr}; }
  // The power fails just after the sketch's next RTC write, before any flash
  // write that follows it.
  Action cutPowerAfterClockWrite(void) { return {Op::CutPowerAfterClockWrite, 0, nullptr}; }
  Action expectPixel(int x, int y, int r, int g, int b) { return {Op::ExpectPixel, 0, nullptr, nullptr, {x, y, r, g, b}}; }
  // Some pixel in the box has the color. Moving things are checked this way,
  // because the last paint before the check lands anywhere in a 33 ms frame.
  Action expectColorIn(int x, int y, int w, int h, int r, int g, int b) { return {Op::ExpectColorIn, 0, nullptr, nullptr, {x, y, w, h, r, g, b}}; }
  // No pixel in the box has the color.
  Action expectNoColorIn(int x, int y, int w, int h, int r, int g, int b) { return {Op::ExpectNoColorIn, 0, nullptr, nullptr, {x, y, w, h, r, g, b}}; }
  Action reboot(void) { return {Op::Reboot, 0, nullptr}; }
  Action setRtc(int year, int month, int day, int hour, int minute) { return {Op::SetRtc, 0, nullptr, nullptr, {year, month, day, hour, minute}}; }
  // The RTC's backup supply dropped, so it raises its voltage-low flag until the time is written.
  Action drainClockBattery(void) { return {Op::DrainClockBattery, 0, nullptr}; }
  // Runs until a frame is due in the last 33 ms before millis() wraps, then
  // stalls the board past the wrap, as a slow flash write can. Needs a seed
  // that boots within a minute of the wrap.
  Action stallAcrossWrap(void) { return {Op::StallAcrossWrap, 0, nullptr}; }
  // Runs the board until the call's last note is due in 1 ms, then stalls it
  // for ms, as a paint can. Needs a call under way.
  Action stallBeforeLastNote(int ms) { return {Op::StallBeforeLastNote, ms, nullptr}; }
  // The RTC's next second starts at the panel's next sleep-in, after the
  // sketch's last look for a due call and before its sleep timer. On the board
  // the backlight's I2C write and the sleep-in command take time, and the
  // second can turn in it; a loop here takes no time between the two.
  Action rtcTurnsAtSleepIn(void) { return {Op::RtcTurnsAtSleepIn, 0, nullptr}; }
  // Waits for the sleeping board's timer to run out, so the next action comes
  // in that ms, before the board wakes.
  Action waitForSleepTimer(void) { return {Op::WaitForSleepTimer, 0, nullptr}; }
  // The board tips. It leans x, y and z in thousandths of g, as M5.Imu.lean
  // takes them: x below 0 toward its left edge, y below 0 toward its top,
  // and 0, 0, 1000 lying face up, 0, 0, -1000 face down.
  Action tilt(int x, int y, int z) { return {Op::Tilt, 0, nullptr, nullptr, {x, y, z}}; }
  // What the Core2's MPU6886 reads, in thousandths of g, as M5Unified hands it over.
  Action imuReads(int x, int y, int z) { return {Op::ImuReads, 0, nullptr, nullptr, {x, y, z}}; }
  // A tone loud enough to hear started since the last expectTone(), or none did.
  Action expectTone(bool sounded) { return {Op::ExpectTone, 0, nullptr, nullptr, {sounded}}; }
  // The speaker went off before a tone on it had been heard to its end, since
  // the last expectToneCut(), or it never did.
  Action expectToneCut(bool cut) { return {Op::ExpectToneCut, 0, nullptr, nullptr, {cut}}; }
  // The vibration motor started since the last expectBuzz(), or it did not.
  Action expectBuzz(bool buzzed) { return {Op::ExpectBuzz, 0, nullptr, nullptr, {buzzed}}; }
  // The backlight's level now, 0 to 255. It reads 0 while the panel sleeps.
  Action expectBacklight(int level) { return {Op::ExpectBacklight, 0, nullptr, nullptr, {level}}; }
  Action expectAsleep(bool asleep) { return {Op::ExpectAsleep, 0, nullptr, nullptr, {asleep}}; }
  // Taps the middle of the words text wherever they show on screen. Where
  // they do not, it only waits as long as the tap would have taken.
  Action tapLabel(const char *text) { return {Op::TapLabel, 90, text}; }

  const char *kNames[] = {"dusty", "kip", "craggy", "momo"};
  const char *kSelectTargets[] = {"select.dusty", "select.kip", "select.craggy", "select.momo"};

  std::vector<uint8_t> bytesOf(const void *data, size_t size)
  {
    const uint8_t *bytes = (const uint8_t *)data;
    return {bytes, bytes + size};
  }

  std::vector<uint8_t> v2Save(const Pet &p, const World &w)
  {
    Saved blob;
    memset(&blob, 0, sizeof(blob));
    blob.version = 2;
    storePet(blob.pet, p);
    blob.world.lastCallYmd = w.lastCallYmd;
    return bytesOf(&blob, sizeof(blob));
  }

  // A climber born on Nov 1, saved on Dec 4 at 3:05 PM.
  Seed grown(int who, int loggedDays, int stage, const Stats &stats = {}, int energy = kNewPet.energy.level)
  {
    Pet p = kNewPet;
    p.progress.ymd = 20261204;
    p.growth = {20261101, loggedDays, stage};
    p.stats = stats;
    p.energy.level = energy;
    return Seed{who, 50, true, 0, 0, {2026, 12, 4, 15, 5}, v2Save(p, {})};
  }

  std::vector<Scenario> scenarios(void)
  {
    std::vector<Scenario> all;
    all.push_back({"first-boot", {kFirstBoot, 50, false}, {
      label("select"), wait(2500), shot("select"),
      tap("select.kip"), label("select-info"), wait(1500), shot("select-info"),
      tap("info.confirm"), label("clock"), wait(800), shot("clock"),
      tap("clock.hour+"), wait(300), tap("clock.hour+"), wait(300),
      hold("clock.min+", 1500), wait(300), tap("clock.ampm+"), wait(300),
      tap("clock.save"), label("idle-okay"), wait(4000), shot("play"),
    }});
    for (int c = 0; c < 4; ++c)
    {
      std::string n = kNames[c];
      all.push_back({"play-" + n, {c, 50, true}, {
        label("idle-okay"), wait(6000), shot("okay"),
        tap("attempt"), label("attempt"), wait(5000),
        tap("send"), label("send"), wait(1500), shot("send"), wait(4500),
        label("idle-happy"), wait(6000), shot("happy"),
        tap("attempt"), label("attempt"), wait(4000),
        tap("log"), label("log"), wait(800), shot("log"),
        tap("log.warmup"), label("boost"), wait(2000),
        tap("log"), label("log"), wait(500),
        tap("log.rest"), label("rest"), wait(2000),
        tap("log"), label("log"), wait(500),
        tap("log.end"), label("summary"), wait(1500), shot("summary"),
        tap("summary.close"), label("idle-happy"), wait(1000),
        hold("scene-right", 700), label("select"), wait(1500),
        tap("select.back"), label("idle-happy"), wait(1500),
      }});
    }
    for (int c = 0; c < 4; ++c)
    {
      std::string n = kNames[c];
      all.push_back({"sad-" + n, {c, 20, true}, {
        label("idle-sad"), wait(6000), shot("sad"),
        tap("send"), label("send"), wait(6000),
        label("idle-sad"), wait(3000),
      }});
    }
    for (int c = 0; c < 4; ++c)
    {
      std::string n = kNames[c];
      all.push_back({"preview-" + n, {c, 50, true}, {
        label("okay"), wait(4000), shot("okay"),
        tap("attempt"), label("attempt"), wait(4500),
        tap("send"), label("send"), wait(1500), shot("send"), wait(4500),
        label("happy"), wait(4000), shot("happy"),
        tap("log"), label("log"), wait(600), shot("log"),
        tap("log.end"), label("summary"), wait(600), shot("summary"),
        tap("summary.close"), label("idle"), wait(400),
        tap("log"), wait(400), tap("log.clock"), label("clock"), wait(600), shot("clock"),
        tap("clock.cancel"), label("idle"), wait(400),
        hold("scene-right", 700), label("select"), wait(1200), shot("select"),
        tap(kSelectTargets[c]), label("select-info"), wait(1200), shot("select-info"),
      }, false});
    }
    all.push_back({"ux-kip", {1, 50, true}, {
      label("idle"), wait(3000),
      tap("send"), label("send"), wait(300), shot("send"), wait(1500), shot("undo-chip"),
      tap("undo"), label("undo"), wait(300), shot("undone"), wait(1500),
      tap("pet"), label("pet"), wait(250), shot("pet"), wait(1500),
      tap("log"), label("log"), wait(600),
      hold("log.training", 400), shot("log-held"),
      label("boost"), wait(1500), shot("boost"),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    all.push_back({"cap-kip", {1, 70, true, kDailyCap - 2}, {
      label("idle"), wait(1500),
      tap("send"), label("send"), wait(400), shot("last-points"), wait(2600),
      tap("attempt"), label("attempt"), wait(400), shot("max"), wait(2600),
      tap("log"), label("log"), wait(600), shot("log-at-cap"),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    all.push_back({"slide-kip", {1, 50, true}, {
      label("idle"), wait(1500),
      tap("log"), label("log"), wait(500),
      slide("log.training", "log.rest"), label("slid-off-tile"), wait(400), shot("slid-off-tile"),
      tap("log.gap"), label("gap"), wait(400), shot("gap"),
      tap("log.done"), label("idle"), wait(500),
      slide("attempt", "send"), label("slid-off-button"), wait(600), shot("slid-off-button"),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    all.push_back({"sheets-kip", {1, 50, true}, {
      label("idle"), wait(1500),
      tap("log"), label("log"), wait(500),
      tap("log.stats"), label("stats"), wait(600), shot("stats"),
      hold("sheet.back", 300), shot("back-held"), label("log"), wait(500),
      tap("log.play"), label("play"), wait(600), shot("play"),
      tap("sheet.back"), label("log"), wait(500), shot("log"),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    all.push_back({"tired-kip", {1, 50, true}, {
      label("idle"), wait(1500),
      tap("log"), label("log"), wait(500), tap("log.endurance"), label("boost"), wait(2000),
      tap("log"), label("log"), wait(500), tap("log.endurance"), label("boost"), wait(2000),
      tap("log"), label("log"), wait(500), tap("log.training"), label("boost"), wait(2000),
      label("tired"), wait(5500), shot("tired"),
      tap("log"), label("log"), wait(500), tap("log.rest"), label("rest"), wait(2500), shot("rested"),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    // A whole round of Catch, opened with the day scripts' tilts, then AGAIN.
    for (int c = 0; c < 4; ++c)
    {
      std::string n = kNames[c];
      all.push_back({"game-" + n, {c, 50, true}, {
        label("idle"), wait(1000),
        tap("log"), label("log"), wait(500),
        tap("log.play"), label("game"), wait(1200),
        tilt(-700, 0, 714), wait(800), tilt(700, 0, 714), wait(800), tilt(0, 0, 1000), wait(1200), shot("caught"),
        tilt(-450, 0, 893), wait(2600), tilt(600, 0, 800), wait(3400), tilt(-850, 0, 527), wait(1800),
        tilt(300, 0, 954), wait(5000), tilt(0, 0, 1000), wait(8400),
        label("game-over"), wait(3000), shot("over"),
        tap("sheet.again"), label("game"), wait(2500), shot("again"),
        tap("sheet.back"), label("log"), wait(500),
      }, true, CLIMB_BUDDY_UI_LOG_TILES});
    }
    // Grown climbers wear their gear on the scene and in Catch, Kip at full
    // size and Momo at half. Tired Kip levels up on a warm-up, so the banner
    // hides the gauge and the tired look, and Momo levels up on a send. The
    // bench does not time these, and the parity check runs them.
    all.push_back({"grown-kip", grown(1, 2, 0, {}, 30), {
      label("idle"), wait(1500),
      tap("log"), label("log"), wait(500),
      tap("log.warmup"), label("level-up"), wait(4500), shot("leveled-up"),
      tap("log"), label("log"), wait(500),
      tap("log.play"), label("game"), wait(1200),
      tilt(-700, 0, 714), wait(800), tilt(700, 0, 714), wait(1600), tilt(0, 0, 1000), wait(600), shot("game"),
      tap("sheet.back"), label("log"), wait(500),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    all.push_back({"grown-momo", grown(3, 2, 0), {
      label("idle"), wait(1500),
      tap("send"), label("level-up"), wait(7000), shot("leveled-up"),
      tap("log"), label("log"), wait(500),
      tap("log.play"), label("game"), wait(1200),
      tilt(-700, 0, 714), wait(800), tilt(700, 0, 714), wait(1600), tilt(0, 0, 1000), wait(600), shot("game"),
      tap("sheet.back"), label("log"), wait(500),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    // Tired Momo at 11 pm sleeps with the Zzz beside its feathers, stays awake
    // under the banner when a warm-up levels it up, sleeps again in its crown,
    // and tries a climb with the headlamp under the crown. Tired Kip calls at
    // 8:30 pm with the bubble beside its flag, and once answered asks for a
    // rest beside it. The bench does not time these either.
    auto at = [](Seed s, int hour, int minute) { s.clock[3] = hour; s.clock[4] = minute; return s; };
    all.push_back({"night-momo", at(grown(3, kStages[4].days - 1, 3, {}, 30), 23, 0), {
      label("asleep"), wait(2500), shot("asleep"),
      tap("log"), label("log"), wait(500),
      tap("log.warmup"), label("level-up"), wait(2000), shot("level-up"),
      label("asleep"), wait(2000), shot("asleep-crowned"),
      tap("attempt"), label("attempt"), wait(400), shot("headlamp"), wait(2000),
      label("asleep"), wait(1500),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    all.push_back({"call-kip", at(grown(1, kStages[3].days, 3, {}, 30), 20, 30), {
      label("call"), wait(4500), shot("call"),
      tap("pet"), label("tired"), wait(5500), shot("tired"),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    // A LEGEND pet opens the cave, where every climber hops in its own LEGEND
    // gear, and then each climber's note. The bench does not time it.
    all.push_back({"cave-grown", grown(1, kStages[4].days, 4), {
      label("idle"), wait(1000),
      hold("scene-right", 700), label("select"), wait(1500), shot("select"),
      tap("select.dusty"), label("select-info"), wait(1000), shot("dusty"),
      tap("info.back"), label("select"), wait(500),
      tap("select.kip"), label("select-info"), wait(1000), shot("kip"),
      tap("info.back"), label("select"), wait(500),
      tap("select.craggy"), label("select-info"), wait(1000), shot("craggy"),
      tap("info.back"), label("select"), wait(500),
      tap("select.momo"), label("select-info"), wait(1000), shot("momo"),
      tap("info.confirm"), label("idle"), wait(1000),
    }, false});
    // Kip's attempt script is 35 ticks, 4375 ms from the release that starts it, so
    // this second release lands 1 ms after the first attempt ends, before a paint settles it.
    all.push_back({"race-kip", {1, 50, true}, {
      label("idle"), wait(1500),
      tap("attempt"), label("attempt"), wait(4286),
      tap("attempt"), label("second-attempt"), wait(1000), shot("second-attempt"),
    }, false, CLIMB_BUDDY_UI_LOG_TILES});
    for (uint32_t seed = 1; seed <= 8; ++seed)
    {
      all.push_back({"fuzz-" + std::to_string(seed), {}, {}, false, CLIMB_BUDDY_UI, seed});
    }
    return all;
  }

#ifdef SIM_QA
#include "qa_cases.h"
#endif
#ifdef SIM_LIFE
#include "life.h"
#endif

  struct Recorder
  {
    std::string dir;
    std::string scenario;
    FILE *frames = nullptr;
    FILE *taps = nullptr;
    FILE *segments = nullptr;
    FILE *events = nullptr;
    std::string labelNow = "boot";
    uint32_t labelSince = 0;
    uint8_t previous[Panel::kW * Panel::kH * 2] = {};
    int videoFps = 0;
    bool fixedStep = false;
    uint32_t nextVideoMs = 0;
    int videoIndex = 0;
    void (*afterLoop)(uint32_t startMs) = nullptr;
    // As lightSleep() stops the board mid-loop, before the script can act.
    void (*beforeSleep)(void) = nullptr;
    // Device time before the last reboot, so frames and segments stay in order across it.
    uint32_t earlierBootsMs = 0;

    struct PendingTap
    {
      std::string name;
      uint32_t downMs;
      Rect area;
      bool open;
    };
    std::vector<PendingTap> pending;

    void writeRgb(FILE *f)
    {
      for (int y = 0; y < Panel::kH; ++y)
      {
        uint8_t row[Panel::kW * 3];
        for (int x = 0; x < Panel::kW; ++x)
        {
          uint16_t c = M5.Display.panel.rgb565At(x, y);
          row[x * 3] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
          row[x * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
          row[x * 3 + 2] = (uint8_t)((c & 31) * 255 / 31);
        }
        fwrite(row, 1, sizeof(row), f);
      }
    }

    void writePpm(const std::string &path)
    {
      FILE *f = fopen(path.c_str(), "wb");
      if (!f) { perror(path.c_str()); exit(1); }
      fprintf(f, "P6\n%d %d\n255\n", Panel::kW, Panel::kH);
      writeRgb(f);
      fclose(f);
    }

    void shot(const char *name) { writePpm(dir + "/shots/" + scenario + "-" + name + ".ppm"); }

    // --capture: the screen at each of these device times, appended to capture
    // as the time in ms (4 bytes, little-endian) and then 320x240 RGB.
    std::vector<uint32_t> captureAt;
    size_t captured = 0;
    FILE *capture = nullptr;
    std::string captureTimes, captureOut;

    void captureThrough(uint32_t deviceMs)
    {
      for (; captured < captureAt.size() && captureAt[captured] <= deviceMs; ++captured)
      {
        fwrite(&captureAt[captured], 4, 1, capture);
        writeRgb(capture);
      }
    }

    void video(void)
    {
      // record.py lights a capture with the backlight as it stands after its
      // millisecond, so a time waits until the clock has passed it.
      if (earlierBootsMs + clockMs > 0) { captureThrough(earlierBootsMs + clockMs - 1); }
      if (videoFps <= 0) { return; }
      while (clockMs >= nextVideoMs)
      {
        char name[64];
        snprintf(name, sizeof(name), "/video/%s-%05d.ppm", scenario.c_str(), videoIndex++);
        writePpm(dir + name);
        nextVideoMs += 1000 / videoFps;
      }
    }

    bool changedIn(const Rect &r) const
    {
      for (int y = r.y; y < r.y + r.h; ++y)
      {
        const uint8_t *a = &M5.Display.panel.pixels[(y * Panel::kW + r.x) * 2];
        const uint8_t *b = &previous[(y * Panel::kW + r.x) * 2];
        if (memcmp(a, b, r.w * 2) != 0) { return true; }
      }
      return false;
    }

    void pushed(uint64_t pixels, uint64_t windows)
    {
      uint64_t bytes = pixels * 2 + windows * kWindowBytes;
      double spiUs = bytes * 8.0 / kSpiHz * 1e6;
      if (!fixedStep) { clockMs += (uint32_t)std::ceil(spiUs / 1000.0); }
      uint64_t hash = 1469598103934665603ull;
      for (uint8_t b : M5.Display.panel.pixels) { hash = (hash ^ b) * 1099511628211ull; }
      int changed = 0;
      const uint8_t *now = M5.Display.panel.pixels;
      for (int p = 0; p < Panel::kW * Panel::kH; ++p)
      {
        changed += (now[p * 2] != previous[p * 2]) || (now[p * 2 + 1] != previous[p * 2 + 1]);
      }
      for (PendingTap &t : pending)
      {
        if (t.open && changedIn(t.area))
        {
          fprintf(taps, "%s,%s,%u,%u\n", scenario.c_str(), t.name.c_str(), t.downMs, clockMs - t.downMs);
          t.open = false;
        }
      }
      fprintf(frames, "%s,%s,%u,%llu,%llu,%llu,%.1f,%d,%016llx\n", scenario.c_str(), labelNow.c_str(), earlierBootsMs + clockMs,
              (unsigned long long)pixels, (unsigned long long)windows, (unsigned long long)bytes, spiUs, changed,
              (unsigned long long)hash);
      memcpy(previous, now, sizeof(previous));
    }

#ifdef SIM_QA
    std::vector<Printed> screen;
    std::vector<Printed> painting;
    // Every run printed since boot, less those a later run printed over. A
    // sketch that redraws only what changed leaves earlier labels on screen,
    // so tapLabel() looks here and keeps the runs whose ink still shows.
    std::vector<Printed> seen;
    void watchPaint(void)
    {
      painting.clear();
      printed = &painting;
    }
    void keepPaint(void)
    {
      printed = nullptr;
      if (painting.empty()) { return; }
      for (const Printed &run : painting)
      {
        seen.erase(std::remove_if(seen.begin(), seen.end(), [&](const Printed &old) {
          return old.x < run.end && run.x < old.end && old.y < run.y + 8 * run.scale && run.y < old.y + 8 * old.scale;
        }), seen.end());
      }
      seen.insert(seen.end(), painting.begin(), painting.end());
      screen.swap(painting);
    }
#else
    void watchPaint(void) {}
    void keepPaint(void) {}
#endif

    // The panel's counters when the last frame was accounted.
    PanelCounters accounted;

    void flushPushed(void)
    {
      PanelCounters now = M5.Display.panel.count;
      if (now.pixels != accounted.pixels) { pushed(now.pixels - accounted.pixels, now.windows - accounted.windows); }
      accounted = now;
    }

    void bootOnBoard(void)
    {
      event("boot", "%lld", (long long)M5.Rtc.now());
      accounted = M5.Display.panel.count;
      watchPaint();
      CALLGRIND_TOGGLE_COLLECT;
      setup();
      CALLGRIND_TOGGLE_COLLECT;
      keepPaint();
      flushPushed();
    }

    void stepOnBoard(void)
    {
      uint32_t startMs = clockMs;
      uint32_t delayedBefore = delayedMs;
      watchPaint();
      CALLGRIND_TOGGLE_COLLECT;
      loop();
      CALLGRIND_TOGGLE_COLLECT;
      keepPaint();
      if (afterLoop) { afterLoop(startMs); }
      if (delayedMs == delayedBefore) { clockMs += 1; }
      flushPushed();
      video();
    }

    // The sketch runs on a thread of its own, so lightSleep() can stop it in the
    // middle of loop() while the script lands the finger that wakes it. The two
    // threads take turns under one lock, and exactly one of them runs at a time.
    enum class Ask { Boot, Step, Until };
    struct Turns
    {
      std::mutex lock;
      std::condition_variable bell;
      bool boards = false;
      Ask ask = Ask::Boot;
      uint32_t until = 0;
      int steps = 0;
    };
    // Never destroyed: exit() can come on either thread while the other waits.
    Turns &turns = *new Turns;
    bool boardStarted = false;
    std::thread::id boardId;

    void hand(Ask ask, uint32_t until = 0)
    {
      if (!boardStarted)
      {
        boardStarted = true;
        std::thread board([this] { boardMain(); });
        boardId = board.get_id();
        board.detach();
      }
      std::unique_lock<std::mutex> hold(turns.lock);
      turns.ask = ask;
      turns.until = until;
      turns.steps = 0;
      turns.boards = true;
      turns.bell.notify_all();
      turns.bell.wait(hold, [this] { return !turns.boards; });
    }

    void boot(void) { hand(Ask::Boot); }
    void step(void) { hand(Ask::Step); }
    void run(uint32_t ms) { hand(Ask::Until, clockMs + ms); }

    // On the board's thread: gives the turn back, and returns at the next one.
    void handBack(void)
    {
      std::unique_lock<std::mutex> hold(turns.lock);
      turns.boards = false;
      turns.bell.notify_all();
      turns.bell.wait(hold, [this] { return turns.boards; });
    }

    bool askMet(void) const
    {
      switch (turns.ask)
      {
      case Ask::Boot: return true;
      case Ask::Step: return turns.steps > 0;
      case Ask::Until: return (int32_t)(clockMs - turns.until) >= 0;
      }
      return true;
    }

    void boardMain(void)
    {
      {
        std::unique_lock<std::mutex> hold(turns.lock);
        turns.bell.wait(hold, [this] { return turns.boards; });
      }
      bootOnBoard();
      for (;;)
      {
        while (askMet()) { handBack(); }
        stepOnBoard();
        turns.steps += 1;
      }
    }

    bool asleep = false;
    // Until the sleep timer runs out; kNoTimer when only a touch or a reboot ends the sleep.
    static constexpr uint64_t kNoTimer = UINT64_MAX;
    uint64_t sleepLeftMs = kNoTimer;
    // How fast the sleep timer runs, in parts per million. The ESP32 counts it
    // on its RTC slow clock, an RC oscillator a few percent off: above 0 it wakes early.
    int timerPpm = 0;

    static bool fingerDown(void) { return !M5.Display.touch.slots.empty(); }

    // The board does nothing for ms.
    void idle(uint64_t ms)
    {
      clockMs += (uint32_t)ms;
      delayedMs += (uint32_t)ms;
      video();
    }

    // How far the clock can run before the script must act: to the end of a
    // run(), or for step() and boot(), to the end of the timer.
    uint64_t room(uint64_t wanted) const
    {
      if (turns.ask == Ask::Until) { return std::min<uint64_t>(wanted, (int32_t)(turns.until - clockMs) > 0 ? turns.until - clockMs : 0); }
      return wanted == kNoTimer ? 0 : std::min<uint64_t>(wanted, INT32_MAX);
    }

    // M5.Power.lightSleep() on the board's thread, as M5Unified does it on a Core2.
    void lightSleep(uint64_t us, bool touchWakeup)
    {
      if (us == 0) { return; }
      if (beforeSleep) { beforeSleep(); }
      CALLGRIND_TOGGLE_COLLECT;
      flushPushed();
      keepPaint();
      // With touch wakeup it first waits, awake and polling every 10 ms, for a
      // finger already down to lift, since the touch interrupt would wake it at once.
      while (touchWakeup && fingerDown())
      {
        if (turns.ask == Ask::Until && room(10) > 0) { idle(10); }
        else { handBack(); }
      }
      sleepLeftMs = us == Power::sleep_no_timer ? kNoTimer : (us * 1000000 / (uint64_t)(1000000 + timerPpm) + 999) / 1000;
      asleep = true;
      event("sleep", "%lld %d", sleepLeftMs == kNoTimer ? -1ll : (long long)sleepLeftMs, touchWakeup ? 1 : 0);
      bool touch = false, timer = false;
      for (;;)
      {
        touch = touchWakeup && fingerDown();
        timer = sleepLeftMs == 0;
        if (touch || timer) { break; }
        if (uint64_t ms = room(sleepLeftMs))
        {
          idle(ms);
          if (sleepLeftMs != kNoTimer) { sleepLeftMs -= ms; }
          // The script acts in the ms its wait ends before the board reads
          // what woke it, so a finger landing as the timer runs out wakes it too.
          if (turns.ask == Ask::Until && askMet()) { handBack(); }
        }
        else { handBack(); }
      }
      asleep = false;
      wakeCauses = (touch ? 1u << ESP_SLEEP_WAKEUP_EXT0 : 0) | (timer ? 1u << ESP_SLEEP_WAKEUP_TIMER : 0);
      event("wake", "%s", touch && timer ? "touch timer" : touch ? "touch" : "timer");
      watchPaint();
      CALLGRIND_TOGGLE_COLLECT;
    }

    // The script's clock jumped ahead while the board slept. It slept through
    // the jump too, so a jump past the end of its timer wakes it on the next turn.
    void sleptThrough(long long seconds)
    {
      if (!asleep || sleepLeftMs == kNoTimer || seconds <= 0) { return; }
      sleepLeftMs -= std::min<uint64_t>(sleepLeftMs, (uint64_t)seconds * 1000);
    }

    void setLabel(const char *next)
    {
      CALLGRIND_DUMP_STATS_AT(labelNow.c_str());
      if (clockMs > labelSince) { fprintf(segments, "%s,%s,%u,%u\n", scenario.c_str(), labelNow.c_str(), earlierBootsMs + labelSince, earlierBootsMs + clockMs); }
      labelNow = next;
      labelSince = clockMs;
    }

    void closeTaps(void)
    {
      for (PendingTap &t : pending)
      {
        if (t.open && clockMs - t.downMs > 1000)
        {
          fprintf(taps, "%s,%s,%u,-1\n", scenario.c_str(), t.name.c_str(), t.downMs);
          t.open = false;
        }
      }
    }

    uint16_t land(const Target &t)
    {
      if (M5.Display.touch.slots.size() == Touch::kFingers)
      {
        fprintf(stderr, "%s: a finger on %s would be a third, and the FT6336U tracks two\n", scenario.c_str(), t.name);
        exit(2);
      }
      return M5.Display.touch.land(t.x, t.y);
    }

    void slide(const Target &from, const Target &to, int ms)
    {
      uint16_t finger = land(from);
      run(ms / 2);
      M5.Display.touch.move(finger, to.x, to.y);
      run(ms - ms / 2);
      M5.Display.touch.lift(finger);
    }

    void press(const Target &t, int ms)
    {
      uint16_t finger = land(t);
      if (t.area.w > 0) { pending.push_back({t.name, clockMs, t.area, true}); }
      run(ms);
      M5.Display.touch.lift(finger);
    }

    std::map<std::string, uint16_t> resting;

    void rest(const Target &t)
    {
      if (resting.count(t.name))
      {
        fprintf(stderr, "%s: a finger already rests on %s\n", scenario.c_str(), t.name);
        exit(2);
      }
      resting[t.name] = land(t);
    }

    uint16_t restingOn(const Target &t)
    {
      auto finger = resting.find(t.name);
      if (finger == resting.end())
      {
        fprintf(stderr, "%s: no finger rests on %s\n", scenario.c_str(), t.name);
        exit(2);
      }
      return finger->second;
    }

    void lift(const Target &t)
    {
      M5.Display.touch.lift(restingOn(t));
      resting.erase(t.name);
    }

    void nudge(const Target &t, int dx, int dy) { M5.Display.touch.move(restingOn(t), t.x + dx, t.y + dy); }
  };

  Recorder *active = nullptr;

  void event(const char *kind, const char *format, ...)
  {
    if (!active || !active->events) { return; }
    char args[160];
    va_list ap;
    va_start(ap, format);
    vsnprintf(args, sizeof(args), format, ap);
    va_end(ap);
    fprintf(active->events, "%s,%u,%s,%s\n", active->scenario.c_str(), active->earlierBootsMs + clockMs, kind, args);
  }

  void lightSleep(std::uint64_t micro_seconds, bool touch_wakeup)
  {
    if (active && active->boardStarted && std::this_thread::get_id() == active->boardId) { active->lightSleep(micro_seconds, touch_wakeup); }
  }

  bool turnRtcAtSleepIn = false;
  void sleptIn(void)
  {
    if (!turnRtcAtSleepIn) { return; }
    turnRtcAtSleepIn = false;
    M5.Rtc.turnSecond();
  }

  void seed(const Seed &s)
  {
    nvs().clear();
    if (s.character != kFirstBoot)
    {
      Preferences prefs;
      prefs.begin("climb-buddy", false);
      prefs.putInt("character", s.character);
      prefs.putInt("happy", s.happy);
      prefs.putInt("ymd", s.clock[0] * 10000 + s.clock[1] * 100 + s.clock[2]);
      prefs.putInt("gained", s.gained);
      if (!s.state.empty()) { prefs.putBytes("state", s.state.data(), s.state.size()); }
      prefs.end();
    }
    if (s.rtcSet)
    {
      m5::rtc_date_t date(s.clock[0], s.clock[1], s.clock[2], -1);
      m5::rtc_time_t time(s.clock[3], s.clock[4], 0);
      M5.Rtc.setDateTime(&date, &time);
    }
  }

  // What survives a reboot: the RTC, still running, and NVS.
  void saveState(const std::string &path)
  {
    FILE *f = fopen(path.c_str(), "w");
    if (!f) { perror(path.c_str()); exit(1); }
    fprintf(f, "rtc %lld %d\n", (long long)M5.Rtc.now(), M5.Rtc.voltLow ? 1 : 0);
    for (const auto &ns : nvs())
    {
      for (const auto &entry : ns.second)
      {
        fprintf(f, "%s %s ", ns.first.c_str(), entry.first.c_str());
        for (uint8_t b : entry.second) { fprintf(f, "%02x", b); }
        fprintf(f, "\n");
      }
    }
    fclose(f);
  }

  void loadState(const std::string &path)
  {
    FILE *f = fopen(path.c_str(), "r");
    long long rtc = 0;
    int voltLow = 0;
    if (!f || fscanf(f, "rtc %lld %d", &rtc, &voltLow) != 2) { fprintf(stderr, "cannot read %s\n", path.c_str()); exit(2); }
    M5.Rtc.base = (time_t)rtc;
    M5.Rtc.baseMs = millis();
    M5.Rtc.voltLow = voltLow != 0;
    char ns[64], key[64], hex[2048];
    while (fscanf(f, "%63s %63s %2047s", ns, key, hex) == 3)
    {
      std::vector<uint8_t> bytes;
      for (size_t i = 0; hex[i] && hex[i + 1]; i += 2)
      {
        unsigned b = 0;
        sscanf(hex + i, "%2x", &b);
        bytes.push_back((uint8_t)b);
      }
      nvs()[ns][key] = bytes;
    }
    fclose(f);
  }
}

#include "fuzz.h"
#include "anchors.h"
#include "frames.h"
#include "facing.h"
#include "headgear.h"
#include "notegear.h"

#ifdef SIM_LAYOUT
// --layout prints no geometry of its own. Every box and position comes from the
// sketch's functions, constants, and tables, or from where its draw code put a label.
namespace layout
{
  using sim::Printed;

  // drawPx prints each label twice: its shadow kShadowPx down and right, then the label.
  std::vector<Printed> withoutShadows(const std::vector<Printed> &runs)
  {
    std::vector<Printed> labels;
    for (size_t i = 0; i < runs.size(); ++i)
    {
      const Printed &run = runs[i];
      bool shadow = i + 1 < runs.size() && runs[i + 1].text == run.text && runs[i + 1].x == run.x - kShadowPx &&
                    runs[i + 1].y == run.y - kShadowPx;
      if (!shadow) { labels.push_back(run); }
    }
    return labels;
  }

  template <typename Draw>
  std::vector<Printed> printedBy(Draw draw)
  {
    static M5Canvas canvas(&M5.Display);
    if (canvas.width() == 0) { canvas.createSprite(kScreenW, kScreenH); }
    std::vector<Printed> runs;
    sim::printed = &runs;
    draw(canvas);
    sim::printed = nullptr;
    return withoutShadows(runs);
  }

  std::string touchAreaName(const Held &h)
  {
    switch (h.part)
    {
    case HeldPart::Bar: return h.bar == BarButton::Attempt ? "bar ATTEMPT" : h.bar == BarButton::Log ? "bar LOG" : "bar SEND";
    case HeldPart::Log:
      for (const LogTileFace &face : kLogTiles)
      {
        if (face.tile == h.tile) { return std::string("log ") + face.label; }
      }
      break;
    case HeldPart::Clock:
      if (h.clock == ClockControl::Save) { return "clock SAVE"; }
      if (h.clock == ClockControl::Cancel) { return "clock CANCEL"; }
      for (const ClockStepper &stepper : kClockSteppers)
      {
        if (h.clock == stepper.minus) { return std::string("clock ") + stepper.label + " -"; }
        if (h.clock == stepper.plus) { return std::string("clock ") + stepper.label + " +"; }
      }
      break;
    case HeldPart::Cave:
      if (h.cave == CaveButton::GridBack) { return "cave BACK"; }
      if (h.cave == CaveButton::NoteBack) { return "note BACK"; }
      if (h.cave == CaveButton::NoteConfirm) { return "note CONFIRM"; }
      return std::string("cave ") + kSelectNames[plateClimber(h.cave)];
    case HeldPart::Summary: return "summary";
    case HeldPart::Pet: return std::string("pet ") + kCharacters[characterIndex].name;
    case HeldPart::Undo: return "UNDO chip";
    case HeldPart::Back: return overlay == kOverlayStats ? "stats BACK" : "play BACK";
    case HeldPart::Again: return "play AGAIN";
    case HeldPart::None: break;
    }
    return "unnamed";
  }

  void probeTouch(std::map<std::string, Rect> &areas)
  {
    for (int y = 0; y < kScreenH; ++y)
    {
      for (int x = 0; x < kScreenW; ++x)
      {
        Held h = heldAt(x, y);
        if (!holding(h)) { continue; }
        Rect &area = areas[touchAreaName(h)];
        area = unionRect(area, {x, y, 1, 1});
      }
    }
  }

  std::map<std::string, Rect> touchAreas(void)
  {
    std::map<std::string, Rect> areas;
    screen = Screen::Play;
    for (int c = 0; c < kCharacterCount; ++c)
    {
      characterIndex = c;
      overlay = kOverlayNone;
      undoSaved = true;
      undoSince = millis();
      shown = buildScene(millis());
      probeTouch(areas);
    }
    for (int sheet : {kOverlayLog, kOverlaySummary, kOverlayClock, kOverlayStats, kOverlayGame})
    {
      overlay = sheet;
      // A finished round shows AGAIN too.
      game.over = sheet == kOverlayGame;
      probeTouch(areas);
    }
    selectCanReturn = true;
    screen = Screen::CaveGrid;
    probeTouch(areas);
    screen = Screen::CaveNote;
    probeTouch(areas);
    return areas;
  }

  void putRect(const Rect &r) { printf("[%d, %d, %d, %d]", r.x, r.y, r.w, r.h); }

  void putTexts(const std::vector<Printed> &labels)
  {
    printf("[");
    for (size_t i = 0; i < labels.size(); ++i)
    {
      const Printed &l = labels[i];
      printf("%s{\"text\": \"%s\", \"x\": %d, \"y\": %d, \"scale\": %d}", i ? ", " : "", l.text.c_str(), l.x, l.y, l.scale);
    }
    printf("]");
  }

  // The widest STATS board a stage shows: a day short of the next stage, and
  // counts no climber is likely to pass. A week holds at most seven capped days.
  StatsBoard widestStats(int stage)
  {
    int days = stage + 1 < kStageCount ? kStages[stage + 1].days - 1 : 9999;
    return {stage, days, 9999, 99999, 99999, 9999, 9999, 7 * kDailyCap, 7 * kDailyCap};
  }

  void putStats(void)
  {
    printf(",\n  \"stats\": {\"content\": ");
    putRect(statsContentRect());
    printf(", \"growth\": ");
    putRect(statsGrowthRect());
    printf(", \"badge\": ");
    putRect(statsBadgeRect());
    printf(", \"text\": ");
    putRect(statsGrowthTextRect());
    printf(", \"bar\": ");
    putRect(statsBarRect());
    printf(", \"rows\": [");
    for (int row = 0; row < kStatsRows; ++row)
    {
      printf("%s[", row ? ", " : "");
      putRect(statsRowRect(row));
      for (int col = 0; col < 2; ++col)
      {
        printf(", ");
        putRect(statsCellRect(row, col));
      }
      printf("]");
    }
    printf("], \"samples\": [");
    for (int stage = 0; stage < kStageCount; ++stage)
    {
      StatsBoard board = widestStats(stage);
      printf("%s\n    {\"stage\": \"%s\", \"texts\": ", stage ? "," : "", kStages[stage].name);
      putTexts(printedBy([&](M5Canvas &canvas) { drawStatsBoard(canvas, 0, board); }));
      printf("}");
    }
    printf("\n  ]}");
  }

  void print(void)
  {
    // The widest values each screen can show.
    const When widest = {2099, 9, 30, 12, 59};
    const int widestHappiness = 100;
    const int widestCount = 999;
    const Summary counts = {widestCount, widestCount, widestCount, widestCount, widestCount, widestCount};

    printf("{\n  \"slices\": {\"button\": %d, \"panel\": %d, \"lime\": %d},\n", kBtnSlice, kPanelSlice, kLimeSlice);
    printf("  \"scene\": ");
    putRect(kSceneRect);
    printf(",\n  \"panel\": ");
    putRect(kPanelRect);

    printf(",\n  \"status\": [");
    for (int c = 0; c < kCharacterCount; ++c)
    {
      const Character &who = kCharacters[c];
      char when[24];
      formatWhen(when, sizeof(when), widest.month, widest.day, widest.hour, widest.minute);
      printf("%s\n    {\"name\": \"%s\", \"when\": \"%s\", \"rect\": ", c ? "," : "", who.name, when);
      putRect(kStatusRect);
      printf(", \"track\": ");
      putRect(kHappyTrack);
      printf(", \"texts\": ");
      putTexts(printedBy([&](M5Canvas &canvas) {
        drawStatus(canvas, who, widestHappiness, widest.month, widest.day, widest.hour, widest.minute);
      }));
      printf("}");
    }

    printf("\n  ],\n  \"bar\": {\"buttons\": [");
    const BarButton bar[] = {BarButton::Attempt, BarButton::Log, BarButton::Send};
    for (const BarButton &button : bar)
    {
      printf("%s", &button == bar ? "" : ", ");
      putRect(buttonRect(button));
    }
    printf("], \"texts\": ");
    putTexts(printedBy([](M5Canvas &canvas) { drawButtons(canvas, 0, kOverlayNone, BarButton::None); }));
    printf(", \"open_texts\": ");
    putTexts(printedBy([](M5Canvas &canvas) { drawButtons(canvas, 0, kOverlayLog, BarButton::None); }));

    printf("},\n  \"log\": {\"tiles\": [");
    for (const LogTileFace &face : kLogTiles)
    {
      printf("%s{\"label\": \"%s\", \"rect\": ", &face == kLogTiles ? "" : ", ", face.label);
      putRect(logTileRect(face.tile));
      printf("}");
    }
    printf("], \"texts\": ");
    putTexts(printedBy([](M5Canvas &canvas) { drawLogMenu(canvas, 0, {kDailyCap, LogTile::None}); }));

    printf("},\n  \"undo\": {\"chip\": ");
    putRect(kUndoRect);
    printf(", \"line\": ");
    putRect(undoLineRect(0, kUndoLineW));
    printf(", \"texts\": ");
    putTexts(printedBy([](M5Canvas &canvas) { drawChip(canvas, 0, {true, kUndoLineW, false}); }));

    const Bubble bubble = {true, kScreenW / 2, kButtonY / 2, true};
    printf("},\n  \"energy\": {\"plate\": ");
    putRect(kEnergyRect);
    printf(", \"track\": ");
    putRect(kEnergyTrack);
    printf(", \"texts\": ");
    putTexts(printedBy([](M5Canvas &canvas) { drawEnergyGauge(canvas, {true, kEnergyFull}); }));
    printf(", \"bubble\": ");
    putRect({bubble.x, bubble.y, kBubbleW, kBubbleH});
    printf(", \"bubble_texts\": ");
    putTexts(printedBy([&](M5Canvas &canvas) { drawBubble(canvas, bubble); }));

    printf("},\n  \"summary\": {\"date\": ");
    putRect(summaryDateRect());
    printf(", \"foot\": ");
    putRect(summaryFootRect());
    printf(", \"texts\": ");
    putTexts(printedBy([&](M5Canvas &canvas) { drawSummary(canvas, 0, {counts, kDailyCap, widest, false}); }));

    printf("},\n  \"clock\": {\"fields\": [");
    for (const ClockStepper &stepper : kClockSteppers)
    {
      printf("%s{\"label\": \"%s\", \"minus\": ", &stepper == kClockSteppers ? "" : ", ", stepper.label);
      putRect(stepperRect(stepper.field, false));
      printf(", \"plus\": ");
      putRect(stepperRect(stepper.field, true));
      printf("}");
    }
    printf("], \"buttons\": [");
    putRect(clockControlRect(ClockControl::Cancel));
    printf(", ");
    putRect(clockControlRect(ClockControl::Save));
    printf("], \"texts\": ");
    putTexts(printedBy([&](M5Canvas &canvas) { drawClock(canvas, 0, {widest, ClockControl::None}); }));

    printf("},\n  \"cave\": {\"title\": ");
    putRect({kSelectTitleX, kSelectTitleY, kSelectTitleW, kSelectTitleH});
    printf(", \"back\": ");
    putRect(caveButtonRect(CaveButton::GridBack));
    printf(", \"plates\": [");
    for (int i = 0; i < kCharacterCount; ++i)
    {
      printf("%s{\"label\": \"%s\", \"rect\": ", i ? ", " : "", kSelectNames[i]);
      putRect(caveButtonRect(plateOf(i)));
      printf("}");
    }
    printf("], \"texts\": ");
    putTexts(printedBy([](M5Canvas &canvas) { drawSelect(canvas, {0, false, true, CaveButton::None}, false); }));

    printf("},\n  \"note\": [");
    for (int i = 0; i < kCharacterCount; ++i)
    {
      printf("%s\n    {\"name\": \"%s\", \"kind\": \"%s\", \"blurb\": [\"%s\", \"%s\"], \"climber\": ", i ? "," : "",
             kSelectNames[i], kSelectKinds[i], kSelectBlurbs[i][0], kSelectBlurbs[i][1]);
      putRect(infoClimberRect(false));
      printf(", \"panel\": ");
      putRect(kNoteRect);
      printf(", \"buttons\": [");
      putRect(caveButtonRect(CaveButton::NoteBack));
      printf(", ");
      putRect(caveButtonRect(CaveButton::NoteConfirm));
      printf("], \"texts\": ");
      putTexts(printedBy([&](M5Canvas &canvas) { drawSelectInfo(canvas, {i, false, true, CaveButton::None}); }));
      printf("}");
    }

    printf("\n  ],\n  \"sheets\": [");
    printf("\n    {\"title\": \"STATS\", \"back\": ");
    putRect(backChipRect());
    printf(", \"content\": ");
    putRect(statsContentRect());
    printf(", \"texts\": ");
    putTexts(printedBy([](M5Canvas &canvas) { drawStats(canvas, 0, {false, widestStats(1)}); }));
    printf("}");
    // A round under way with the widest score and the hint up, and two
    // ended rounds, one with a new best.
    GameSheet playing = {};
    playing.on = true;
    playing.score = 999;
    playing.hint = true;
    playing.barW = kFieldW;
    playing.confettiMs = -1;
    GameSheet over = playing;
    over.over = true;
    over.hint = false;
    over.best = 999;
    GameSheet best = over;
    best.newBest = true;
    printf(",\n    {\"title\": \"PLAY\", \"back\": ");
    putRect(backChipRect());
    printf(", \"texts\": ");
    putTexts(printedBy([](M5Canvas &canvas) { drawGame(canvas, 0, {}); }));
    printf(", \"game\": {\"playing_texts\": ");
    putTexts(printedBy([&](M5Canvas &canvas) { drawGame(canvas, 0, playing); }));
    printf(", \"field\": ");
    putRect(kFieldRect);
    printf(", \"bar\": ");
    putRect(kRoundBarRect);
    printf(", \"hint\": ");
    putRect(kHintRect);
    printf(", \"results\": ");
    putRect(kResultsRect);
    printf(", \"again\": ");
    putRect(againChipRect());
    printf(", \"over_texts\": ");
    putTexts(printedBy([&](M5Canvas &canvas) { drawGame(canvas, 0, over); }));
    printf(", \"best_texts\": ");
    putTexts(printedBy([&](M5Canvas &canvas) { drawGame(canvas, 0, best); }));
    printf("}}");

    printf("\n  ]");
    putStats();
    printf(",\n  \"touch\": [");
    bool first = true;
    for (const auto &area : touchAreas())
    {
      printf("%s\n    {\"name\": \"%s\", \"rect\": ", first ? "" : ",", area.first.c_str());
      putRect(area.second);
      printf("}");
      first = false;
    }
    printf("\n  ]\n}\n");
  }
}
#endif

#ifdef SIM_QA
namespace qa
{
  using sim::Action;
  using sim::Op;
  using sim::Printed;

  bool inkShows(const Printed &run)
  {
    const lgfx::GFXfont &font = sim::layoutFont;
    int cursor = run.x;
    int ink = 0;
    int shown = 0;
    for (char c : run.text)
    {
      const lgfx::GFXglyph &g = font.glyph[(uint8_t)c - font.first];
      for (int bit = 0; bit < g.width * g.height; ++bit)
      {
        if (!(font.bitmap[g.bitmapOffset + bit / 8] & (0x80 >> (bit % 8)))) { continue; }
        int x = cursor + (g.xOffset + bit % g.width) * run.scale;
        int y = run.y + (8 + g.yOffset + bit / g.width) * run.scale;
        ink += 1;
        shown += x >= 0 && y >= 0 && x < sim::Panel::kW && y < sim::Panel::kH && M5.Display.panel.rgb565At(x, y) == run.color;
      }
      cursor += g.xAdvance * run.scale;
    }
    return shown * 2 > ink;
  }

  // Drawn in the last paint, not in its own color, yet still readable: most of
  // its ink differs from the commonest other pixel in its cell, so the label is
  // faded rather than covered or gone.
  bool inkDimmed(const Printed &run)
  {
    if (inkShows(run)) { return false; }
    const lgfx::GFXfont &font = sim::layoutFont;
    int top = run.y;
    int bottom = run.y + 8 * run.scale;
    std::set<std::pair<int, int>> inked;
    int cursor = run.x;
    for (char c : run.text)
    {
      const lgfx::GFXglyph &g = font.glyph[(uint8_t)c - font.first];
      for (int bit = 0; bit < g.width * g.height; ++bit)
      {
        if (!(font.bitmap[g.bitmapOffset + bit / 8] & (0x80 >> (bit % 8)))) { continue; }
        inked.insert({cursor + (g.xOffset + bit % g.width) * run.scale, run.y + (8 + g.yOffset + bit / g.width) * run.scale});
      }
      cursor += g.xAdvance * run.scale;
    }
    std::map<uint16_t, int> others;
    for (int y = std::max(top, 0); y < std::min(bottom, sim::Panel::kH); ++y)
    {
      for (int x = std::max(run.x, 0); x < std::min(run.end, sim::Panel::kW); ++x)
      {
        if (!inked.count({x, y})) { others[M5.Display.panel.rgb565At(x, y)] += 1; }
      }
    }
    if (others.empty() || inked.empty()) { return false; }
    uint16_t background = std::max_element(others.begin(), others.end(), [](const auto &a, const auto &b) { return a.second < b.second; })->first;
    int differs = 0;
    for (const auto &p : inked)
    {
      bool on = p.first >= 0 && p.second >= 0 && p.first < sim::Panel::kW && p.second < sim::Panel::kH;
      differs += on && M5.Display.panel.rgb565At(p.first, p.second) != background;
    }
    return differs * 2 > (int)inked.size();
  }

  std::vector<std::string> rows(const std::vector<Printed> &runs, bool (*kept)(const Printed &) = inkShows)
  {
    std::vector<Printed> labels;
    for (const Printed &run : layout::withoutShadows(runs))
    {
      if (kept(run)) { labels.push_back(run); }
    }
    std::stable_sort(labels.begin(), labels.end(), [](const Printed &a, const Printed &b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    std::vector<std::string> out;
    for (size_t i = 0; i < labels.size(); ++i)
    {
      if (i > 0 && labels[i].y == labels[i - 1].y) { out.back() += " " + labels[i].text; }
      else { out.push_back(labels[i].text); }
    }
    return out;
  }

  bool shows(const std::vector<Printed> &screen, const std::string &text, bool (*kept)(const Printed &) = inkShows)
  {
    for (const std::string &row : rows(screen, kept))
    {
      for (size_t at = row.find(text); at != std::string::npos; at = row.find(text, at + 1))
      {
        size_t end = at + text.size();
        if ((at == 0 || row[at - 1] == ' ') && (end == row.size() || row[end] == ' ')) { return true; }
      }
    }
    return false;
  }

  // Saves keep the pet and the world in one blob, read back the way the next
  // boot reads them. The pet's fields go by the names of the separate keys
  // older firmware wrote.
  std::vector<std::pair<std::string, int>> savedFields(void)
  {
    Preferences prefs;
    prefs.begin("climb-buddy", true);
    uint8_t blob[sizeof(Saved)] = {};
    size_t blobLen = prefs.getBytes("state", blob, sizeof(blob));
    prefs.end();
    Pet loaded;
    World w;
    loadPet(loaded, w);
    const Progress &p = loaded.progress;
    const Session &s = loaded.session;
    const Growth &g = loaded.growth;
    const Stats &t = loaded.stats;
    return {
      {"happy", loaded.happiness}, {"ymd", p.ymd}, {"gained", p.gained}, {"prot", p.protectedDay ? 1 : 0},
      {"dA", p.attempts}, {"dS", p.sends}, {"dW", p.warm}, {"dT", p.train}, {"dE", p.endure}, {"dR", p.rest},
      {"sA", s.attempts}, {"sS", s.sends}, {"sW", s.warm}, {"sT", s.train}, {"sE", s.endure}, {"sR", s.rest},
      {"born", g.bornYmd}, {"loggedDays", g.loggedDays}, {"stage", g.stage},
      {"streak", t.streak}, {"bestStreak", t.bestStreak}, {"totalAttempts", t.totalAttempts}, {"totalSends", t.totalSends},
      {"totalLogs", t.totalLogs}, {"weekStart", t.weekStartYmd}, {"weekGain", t.weekGain}, {"bestWeek", t.bestWeek},
      {"energy", loaded.energy.level}, {"lastCall", w.lastCallYmd}, {"version", blobLen ? blob[0] : 0},
    };
  }

  std::string storedValue(const char *key)
  {
    auto ns = sim::nvs().find("climb-buddy");
    if (ns == sim::nvs().end() || !ns->second.count(key)) { return "no value"; }
    const std::vector<uint8_t> &bytes = ns->second.at(key);
    int32_t value = 0;
    if (bytes.size() == 1) { value = bytes[0]; }
    else if (bytes.size() == 4) { memcpy(&value, bytes.data(), 4); }
    else { return std::to_string(bytes.size()) + " bytes"; }
    return std::to_string(value);
  }

  std::string nvsValue(const char *key)
  {
    for (const auto &field : savedFields())
    {
      if (field.first == key) { return std::to_string(field.second); }
    }
    return storedValue(key);
  }

  // The tones, cut tones and buzzes counted at the last expectTone(),
  // expectToneCut() and expectBuzz().
  uint32_t tonesChecked = 0;
  uint32_t cutsChecked = 0;
  uint32_t buzzesChecked = 0;

  void expect(sim::Recorder &rec, const Action &a, size_t step)
  {
    char want[160];
    std::string saw;
    bool ok = false;
    if (a.op == Op::ExpectText || a.op == Op::ExpectNoText)
    {
      snprintf(want, sizeof(want), "%s(\"%s\")", a.op == Op::ExpectText ? "expectText" : "expectNoText", a.arg);
      ok = shows(rec.screen, a.arg) == (a.op == Op::ExpectText);
    }
    else if (a.op == Op::ExpectDimmedText)
    {
      snprintf(want, sizeof(want), "expectDimmedText(\"%s\")", a.arg);
      ok = shows(rec.screen, a.arg, inkDimmed);
    }
    else if (a.op == Op::ExpectNvs)
    {
      snprintf(want, sizeof(want), "expectNvs(\"%s\", %d)", a.arg, a.n[0]);
      saw = nvsValue(a.arg);
      ok = saw == std::to_string(a.n[0]);
    }
    else if (a.op == Op::ExpectStored)
    {
      snprintf(want, sizeof(want), "expectStored(\"%s\", %s)", a.arg, a.n[0] ? "true" : "false");
      ok = (storedValue(a.arg) != "no value") == (a.n[0] != 0);
    }
    else if (a.op == Op::ExpectPixel)
    {
      snprintf(want, sizeof(want), "expectPixel(%d, %d, %d, %d, %d)", a.n[0], a.n[1], a.n[2], a.n[3], a.n[4]);
      uint16_t got = M5.Display.panel.rgb565At(a.n[0], a.n[1]);
      uint16_t wanted = (uint16_t)(((a.n[2] & 0xF8) << 8) | ((a.n[3] & 0xFC) << 3) | (a.n[4] >> 3));
      char rgb[32];
      snprintf(rgb, sizeof(rgb), "(%d, %d, %d)", (got >> 11) << 3, ((got >> 5) & 63) << 2, (got & 31) << 3);
      saw = rgb;
      ok = got == wanted;
    }
    else if (a.op == Op::ExpectColorIn || a.op == Op::ExpectNoColorIn)
    {
      bool present = a.op == Op::ExpectColorIn;
      snprintf(want, sizeof(want), "%s(%d, %d, %d, %d, %d, %d, %d)", present ? "expectColorIn" : "expectNoColorIn", a.n[0], a.n[1], a.n[2], a.n[3], a.n[4], a.n[5], a.n[6]);
      uint16_t wanted = (uint16_t)(((a.n[4] & 0xF8) << 8) | ((a.n[5] & 0xFC) << 3) | (a.n[6] >> 3));
      bool found = false;
      for (int y = a.n[1]; y < a.n[1] + a.n[3] && !found; ++y)
      {
        for (int x = a.n[0]; x < a.n[0] + a.n[2] && !found; ++x) { found = M5.Display.panel.rgb565At(x, y) == wanted; }
      }
      ok = found == present;
    }
    else if (a.op == Op::ExpectTone || a.op == Op::ExpectToneCut || a.op == Op::ExpectBuzz)
    {
      bool tone = a.op == Op::ExpectTone;
      bool cut = a.op == Op::ExpectToneCut;
      snprintf(want, sizeof(want), "%s(%s)", tone ? "expectTone" : cut ? "expectToneCut" : "expectBuzz", a.n[0] ? "true" : "false");
      uint32_t &checked = tone ? tonesChecked : cut ? cutsChecked : buzzesChecked;
      uint32_t now = tone ? M5.Speaker.tones : cut ? M5.Speaker.cuts : M5.Power.buzzes;
      saw = std::to_string(now - checked) + (tone ? " tones" : cut ? " cut tones" : " buzzes") + " since the last check";
      ok = (now != checked) == (a.n[0] != 0);
      checked = now;
    }
    else if (a.op == Op::ExpectBacklight)
    {
      snprintf(want, sizeof(want), "expectBacklight(%d)", a.n[0]);
      saw = "backlight " + std::to_string(M5.Display.panel.brightness);
      ok = M5.Display.panel.brightness == a.n[0];
    }
    else if (a.op == Op::ExpectAsleep)
    {
      snprintf(want, sizeof(want), "expectAsleep(%s)", a.n[0] ? "true" : "false");
      saw = rec.asleep ? "asleep" : "awake";
      ok = rec.asleep == (a.n[0] != 0);
    }
    if (ok) { return; }
    rec.shot("fail");
    printf("%s step %zu: %s\n", rec.scenario.c_str(), step + 1, want);
    if (!saw.empty()) { printf("  saw %s\n", saw.c_str()); }
    if (M5.Display.panel.asleep) { printf("  the display is asleep at %u ms, so nothing shows; its memory holds:\n", sim::clockMs); }
    else { printf("  on screen at %u ms:\n", sim::clockMs); }
    for (const std::string &row : rows(rec.screen)) { printf("    %s\n", row.c_str()); }
    printf("  dimmed:\n");
    for (const std::string &row : rows(rec.screen, inkDimmed)) { printf("    %s\n", row.c_str()); }
    printf("  nvs");
    for (const auto &entry : sim::nvs()["climb-buddy"]) { printf(" %s=%s", entry.first.c_str(), storedValue(entry.first.c_str()).c_str()); }
    printf("\n  saved");
    for (const auto &field : savedFields()) { printf(" %s=%d", field.first.c_str(), field.second); }
    printf("\n  screenshot %s/shots/%s-fail.ppm\n", rec.dir.c_str(), rec.scenario.c_str());
    exit(1);
  }

  void stallAcrossWrap(sim::Recorder &rec)
  {
    if (sim::clockMs < 0u - 60000u)
    {
      fprintf(stderr, "stallAcrossWrap at %u ms: the seed must boot within a minute of the millis() wrap\n", sim::clockMs);
      exit(2);
    }
    while (!(nextFrameAt >= 0u - 33u && (int32_t)(nextFrameAt - sim::clockMs) > 0))
    {
      rec.step();
      if (sim::clockMs < 0u - 60000u)
      {
        fprintf(stderr, "stallAcrossWrap: millis() wrapped before a frame came due just ahead of it\n");
        exit(2);
      }
    }
    sim::clockMs = 1;
  }

  void stallBeforeLastNote(sim::Recorder &rec, const Action &a)
  {
    const Note &last = kCallTune[kCallNotes - 1];
    while (!(callNote == kCallNotes - 1 && sim::clockMs - callAt + 1 >= last.at))
    {
      if (presence != Presence::Calling || callNote == kCallNotes)
      {
        fprintf(stderr, "stallBeforeLastNote at %u ms: no call is under way with its last note to come\n", sim::clockMs);
        exit(2);
      }
      rec.step();
    }
    rec.idle(a.ms);
  }

  void waitForSleepTimer(sim::Recorder &rec)
  {
    if (!rec.asleep || rec.sleepLeftMs == sim::Recorder::kNoTimer)
    {
      fprintf(stderr, "waitForSleepTimer at %u ms: the board is not asleep on a timer\n", sim::clockMs);
      exit(2);
    }
    rec.run((uint32_t)rec.sleepLeftMs);
  }

  void setRtc(sim::Recorder &rec, const Action &a)
  {
    time_t was = M5.Rtc.now();
    m5::rtc_date_t date(a.n[0], a.n[1], a.n[2], -1);
    m5::rtc_time_t time(a.n[3], a.n[4], 0);
    M5.Rtc.setDateTime(&date, &time);
    long long jumped = (long long)(M5.Rtc.now() - was);
    sim::event("jump", "%lld", jumped);
    rec.sleptThrough(jumped);
  }

  void tilt(const Action &a)
  {
    M5.Imu.lean(a.n[0], a.n[1], a.n[2]);
    sim::event("tilt", "%d %d %d", a.n[0], a.n[1], a.n[2]);
  }

  void tapLabel(sim::Recorder &rec, const Action &a)
  {
    const std::string text = a.arg;
    const std::vector<Printed> runs = layout::withoutShadows(rec.seen);
    for (auto run = runs.rbegin(); run != runs.rend(); ++run)
    {
      for (size_t at = run->text.find(text); at != std::string::npos; at = run->text.find(text, at + 1))
      {
        size_t end = at + text.size();
        bool word = (at == 0 || run->text[at - 1] == ' ') && (end == run->text.size() || run->text[end] == ' ');
        if (!word || !inkShows(*run)) { continue; }
        int advance = (run->end - run->x) / (int)run->text.size();
        sim::Target where = {a.arg, run->x + (int)((at + text.size() / 2.0) * advance), run->y + 4 * run->scale, sim::kUntimed};
        rec.press(where, a.ms);
        return;
      }
    }
    sim::event("label-missing", "%s", a.arg);
    rec.run(a.ms);
  }

  void reboot(sim::Recorder &rec, const std::string &out, size_t next, bool fixedStep)
  {
    std::string state = out + "/" + rec.scenario + ".state";
    sim::saveState(state);
    rec.setLabel("reboot");
    fclose(rec.frames);
    fclose(rec.taps);
    fclose(rec.segments);
    fclose(rec.events);
    if (rec.capture) { fclose(rec.capture); }
    fflush(stdout);
    std::string from = std::to_string(next);
    std::string earlier = std::to_string(rec.earlierBootsMs + sim::clockMs);
    std::vector<const char *> args = {"sim", "--out", out.c_str(), "--resume", state.c_str(), from.c_str(), "--earlier-ms", earlier.c_str()};
    if (fixedStep) { args.push_back("--fixed-step"); }
    if (rec.capture)
    {
      args.push_back("--capture");
      args.push_back(rec.captureTimes.c_str());
      args.push_back(rec.captureOut.c_str());
    }
    args.push_back(rec.scenario.c_str());
    args.push_back(nullptr);
    execv("/proc/self/exe", (char *const *)args.data());
    perror("reboot");
    exit(1);
  }
}
#endif

int main(int argc, char **argv)
{
  using sim::Scenario;
  using sim::Recorder;
  using sim::Op;
#if defined(SIM_LIFE)
  const std::vector<Scenario> list = sim::lifeScenarios();
#elif defined(SIM_QA)
  const std::vector<Scenario> list = sim::qaCases();
#else
  const std::vector<Scenario> list = sim::scenarios();
#endif
  std::string out = "sim-out";
  std::vector<std::string> only;
  int videoFps = 0;
  bool fixedStep = false;
  bool everything = false;
  std::string resume;
  size_t from = 0;
  uint32_t earlierBootsMs = 0;
  std::string captureTimes, captureOut;
  for (int i = 1; i < argc; ++i)
  {
    std::string a = argv[i];
    if (a == "--out" && i + 1 < argc) { out = argv[++i]; }
    else if (a == "--earlier-ms" && i + 1 < argc) { earlierBootsMs = (uint32_t)strtoul(argv[++i], nullptr, 10); }
    else if (a == "--capture" && i + 2 < argc)
    {
      captureTimes = argv[++i];
      captureOut = argv[++i];
    }
    else if (a == "--resume" && i + 2 < argc)
    {
      resume = argv[++i];
      from = (size_t)atoi(argv[++i]);
    }
    else if (a == "--video" && i + 1 < argc) { videoFps = atoi(argv[++i]); }
    else if (a == "--fixed-step") { fixedStep = true; }
    else if (a == "--all") { everything = true; }
    else if (a == "--tick-per-read") { sim::tickPerRead = true; }
    else if (fuzz::flag(argc, argv, i)) {}
    else if (a == "--check-anchors") { return anchors::check(); }
    else if (a == "--check-frames") { return frames::check(); }
    else if (a == "--check-facing") { return facing::check(); }
    else if (a == "--check-headgear") { return headgear::check(); }
    else if (a == "--check-note-gear") { return notegear::check(); }
#ifdef SIM_LAYOUT
    else if (a == "--layout")
    {
      layout::print();
      return 0;
    }
#endif
    else if (a == "--list")
    {
      for (auto &s : list) { printf("%s%s\n", s.name.c_str(), s.measuredByBench ? "" : " (preview)"); }
      return 0;
    }
    else { only.push_back(a); }
  }
  if (only.size() > 1)
  {
    fprintf(stderr, "run one scenario per process, so every boot starts clean\n");
    return 2;
  }
  mkdir(out.c_str(), 0755);
  mkdir((out + "/shots").c_str(), 0755);
  if (videoFps > 0) { mkdir((out + "/video").c_str(), 0755); }

  if (only.empty())
  {
    std::string frames = out + "/frames.csv";
    std::string taps = out + "/taps.csv";
    FILE *f = fopen(frames.c_str(), "w");
    fprintf(f, "scenario,label,t_ms,pixels,windows,spi_bytes,spi_us,changed,hash\n");
    fclose(f);
    f = fopen(taps.c_str(), "w");
    fprintf(f, "scenario,target,down_ms,response_ms\n");
    fclose(f);
    f = fopen((out + "/segments.csv").c_str(), "w");
    fprintf(f, "scenario,label,start_ms,end_ms\n");
    fclose(f);
    f = fopen((out + "/events.csv").c_str(), "w");
    fprintf(f, "scenario,t_ms,event,args\n");
    fclose(f);
    for (auto &s : list)
    {
      if ((!s.measuredByBench && !everything) || s.firstLayoutWithEveryTarget > CLIMB_BUDDY_UI) { continue; }
      std::string cmd = std::string(argv[0]) + " --out " + out + (videoFps ? " --video " + std::to_string(videoFps) : "") + (fixedStep ? " --fixed-step" : "") + (sim::tickPerRead ? " --tick-per-read" : "") + " " + s.name;
      if (system(cmd.c_str()) != 0) { return 1; }
    }
    return 0;
  }

  const Scenario *pick = nullptr;
  for (auto &s : list)
  {
    if (s.name == only[0]) { pick = &s; }
  }
  if (!pick) { pick = fuzz::scenario(only[0]); }
  if (!pick)
  {
    fprintf(stderr, "no scenario %s (try --list)\n", only[0].c_str());
    return 2;
  }

  static Recorder rec;
  rec.dir = out;
  rec.scenario = pick->name;
  rec.videoFps = videoFps;
  rec.fixedStep = fixedStep;
  rec.earlierBootsMs = earlierBootsMs;
  rec.frames = fopen((out + "/frames.csv").c_str(), "a");
  rec.taps = fopen((out + "/taps.csv").c_str(), "a");
  rec.segments = fopen((out + "/segments.csv").c_str(), "a");
  rec.events = fopen((out + "/events.csv").c_str(), "a");
  if (!rec.frames || !rec.taps || !rec.segments || !rec.events) { perror("open csv"); return 1; }
  // Line by line, so a reboot that replaces this process loses no event.
  setvbuf(rec.events, nullptr, _IOLBF, 0);
  if (!captureTimes.empty())
  {
    FILE *f = fopen(captureTimes.c_str(), "r");
    if (!f) { perror(captureTimes.c_str()); return 1; }
    unsigned long t = 0;
    while (fscanf(f, "%lu", &t) == 1)
    {
      // Before a reboot the last boot captured these already.
      if (t >= earlierBootsMs) { rec.captureAt.push_back((uint32_t)t); }
    }
    fclose(f);
    std::sort(rec.captureAt.begin(), rec.captureAt.end());
    rec.capture = fopen(captureOut.c_str(), "ab");
    if (!rec.capture) { perror(captureOut.c_str()); return 1; }
    rec.captureTimes = captureTimes;
    rec.captureOut = captureOut;
  }
  sim::active = &rec;
  if (pick->fuzzSeed) { return fuzz::run(rec, pick->fuzzSeed, resume, from); }

  if (resume.empty())
  {
    sim::clockMs = pick->seed.bootMs;
    sim::seed(pick->seed);
  }
  else { sim::loadState(resume); }
  M5.Display.touch.newerFirst = pick->newerFingerFirst;
  rec.timerPpm = pick->timerPpm;
  M5.begin();
  rec.boot();
  for (size_t i = from; i < pick->steps.size(); ++i)
  {
    const sim::Action &s = pick->steps[i];
    switch (s.op)
    {
    case Op::Wait: rec.run(s.ms); break;
    case Op::Tap:
    case Op::Hold: rec.press(sim::target(s.arg), s.ms); break;
    case Op::Slide: rec.slide(sim::target(s.arg), sim::target(s.to), s.ms); break;
    case Op::Rest: rec.rest(sim::target(s.arg)); break;
    case Op::Lift: rec.lift(sim::target(s.arg)); break;
    case Op::Nudge: rec.nudge(sim::target(s.arg), s.n[0], s.n[1]); break;
    case Op::Label: rec.setLabel(s.arg); break;
    case Op::Shot: rec.shot(s.arg); break;
#ifdef SIM_QA
    case Op::SetRtc: qa::setRtc(rec, s); break;
    case Op::Tilt: qa::tilt(s); break;
    case Op::ImuReads:
      for (int axis = 0; axis < 3; ++axis) { M5.Imu.accel[axis] = s.n[axis] / 1000.0f; }
      break;
    case Op::TapLabel: qa::tapLabel(rec, s); break;
    case Op::DrainClockBattery: M5.Rtc.voltLow = true; break;
    case Op::StallAcrossWrap: qa::stallAcrossWrap(rec); break;
    case Op::StallBeforeLastNote: qa::stallBeforeLastNote(rec, s); break;
    case Op::RtcTurnsAtSleepIn: sim::turnRtcAtSleepIn = true; break;
    case Op::WaitForSleepTimer: qa::waitForSleepTimer(rec); break;
    case Op::Store:
    {
      std::vector<uint8_t> bytes(s.n[1]);
      memcpy(bytes.data(), &s.n[0], bytes.size());
      sim::nvs()["climb-buddy"][s.arg] = bytes;
      break;
    }
    case Op::EraseStored: sim::nvs()["climb-buddy"].erase(s.arg); break;
    case Op::CutPower: sim::nvsWritesBeforeCut = 0; break;
    case Op::CutPowerAfterClockWrite: sim::cutAfterClockWrite = true; break;
    case Op::Reboot: qa::reboot(rec, out, i + 1, fixedStep); break;
    default: qa::expect(rec, s, i); break;
#else
    // The bench and the redraw check steer the PLAY game too.
    case Op::Tilt: M5.Imu.lean(s.n[0], s.n[1], s.n[2]); break;
    default: break;
#endif
    }
    rec.closeTaps();
  }
  for (auto &t : rec.pending)
  {
    if (t.open) { fprintf(rec.taps, "%s,%s,%u,-1\n", rec.scenario.c_str(), t.name.c_str(), t.downMs); }
  }
  rec.setLabel("end");
  sim::event("end", "%lld", (long long)M5.Rtc.now());
  fclose(rec.frames);
  fclose(rec.taps);
  fclose(rec.segments);
  fclose(rec.events);
  if (rec.capture)
  {
    rec.captureThrough(rec.earlierBootsMs + sim::clockMs);
    fclose(rec.capture);
  }
  return 0;
}
