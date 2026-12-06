//   tools/sim/build/sim --out /tmp/f fuzz-17                 seed 17: about 60 s of random touches, with the
//                                                            sketch's invariants checked after every loop()
//   tools/sim/build/sim --fuzz-seconds 600 fuzz-17           a longer run
//   tools/sim/build/sim --fuzz-replay /tmp/f/fuzz-17.steps fuzz-17
//                                                            run a saved or shrunk step list instead of the seed's
//   SIM_FUZZ_IGNORE=log-counts-today,nvs-matches-memory ...  skip invariants, also in bench.py and fuzz.py runs
//   python3 tools/sim/fuzz.py --seeds 1-500                  many seeds in parallel, then shrink each violation
//   cut N K, in a step list                                  power fails after N more NVS writes and the board reboots
//                                                            from what NVS kept; with K >= 0 that boot arms the next
//                                                            cut, K writes on, so a cut can land inside setup()
//   rest X Y, then lift, in a step list                      a thumb rests at X Y, on the bezel below the glass, until
//                                                            the lift, and the touches between are a second finger
//
// fuzz-1 .. fuzz-8 are preview scenarios, so bench.py --parity compares every frame of them too.
// A run that plans its own steps writes them to fuzz-<seed>.steps in --out, so a violation or
// a crash leaves its repro. A replay writes none, since its step list is its input. A violation prints the seed, step, time, invariant, and both values,
// writes shots/fuzz-<seed>-violation.ppm, and exits 3. A clean run appends what it
// exercised to fuzz.txt.

#include <algorithm>
#include <cstdarg>
#include <ctime>
#include <fstream>
#include <sstream>

namespace fuzz
{
  uint32_t seconds = 60;
  std::string replayPath;

  enum class Kind { Wait, Touch, Slide, Rtc, Cut, Tilt, Rest, Lift };
  // What a planned touch can aim at by name, for the clock episode.
  enum class Place { None, LogButton, ClockTile, DayMinus, DayPlus, ClockSave };

  struct Step
  {
    Kind kind;
    int ms;
    int x = 0, y = 0, x2 = 0, y2 = 0;
    long seconds = 0;
    uint32_t aim = 0, aim2 = 0;
    Place place = Place::None;
    bool again = false;
    int writes = 0, bootWrites = -1;
    // A tilt's lean x, y and z in thousandths of g, as M5.Imu.lean takes them.
    // A planned tilt may hold for ms, which it keeps only if the PLAY sheet is
    // open, so rounds of the game get played to the end.
    int mg[3] = {0, 0, 1000};
    bool holdInGame = false;
    // For Rtc, a second of the day to jump ahead to, resolved into seconds.
    long dayAt = -1;
  };

  struct Count
  {
    const char *name;
    const char *key;
    int Progress::*day;
    int Session::*run;
    int gain;
  };

  const Count kCounts[] = {
    {"attempts", "dA", &Progress::attempts, &Session::attempts, kGainAttempt},
    {"sends", "dS", &Progress::sends, &Session::sends, kGainSend},
    {"warm-ups", "dW", &Progress::warm, &Session::warm, kGainWarmup},
    {"trainings", "dT", &Progress::train, &Session::train, kGainTraining},
    {"endurances", "dE", &Progress::endure, &Session::endure, kGainEndurance},
    {"rests", "dR", &Progress::rest, &Session::rest, kGainRest},
  };

  // What each kind of log does to energy, in kCounts order.
  const int kEnergyChanges[] = {-kSpendAttempt, -kSpendSend, -kSpendWarmup, -kSpendTraining, -kSpendEndurance, kEnergyRest};
  static_assert(std::size(kEnergyChanges) == std::size(kCounts), "one energy change per kind of log");

  // The Pet fields beyond the day's. born's rule is in relabeled(), growth's
  // and stats' are in logged(), rolledTo(), and relabeled(), and energy's in
  // logged() and rolledTo(). A feature that changes another adds its rule to
  // logged() or rolledTo(), and every check sees it.
  struct Extra
  {
    const char *name;
    int &(*field)(Pet &);
  };

  const Extra kExtras[] = {
    {"born", [](Pet &p) -> int & { return p.growth.bornYmd; }},
    {"logged-days", [](Pet &p) -> int & { return p.growth.loggedDays; }},
    {"stage", [](Pet &p) -> int & { return p.growth.stage; }},
    {"streak", [](Pet &p) -> int & { return p.stats.streak; }},
    {"best-streak", [](Pet &p) -> int & { return p.stats.bestStreak; }},
    {"total-attempts", [](Pet &p) -> int & { return p.stats.totalAttempts; }},
    {"total-sends", [](Pet &p) -> int & { return p.stats.totalSends; }},
    {"total-logs", [](Pet &p) -> int & { return p.stats.totalLogs; }},
    {"week-start", [](Pet &p) -> int & { return p.stats.weekStartYmd; }},
    {"week-gain", [](Pet &p) -> int & { return p.stats.weekGain; }},
    {"best-week", [](Pet &p) -> int & { return p.stats.bestWeek; }},
    {"energy", [](Pet &p) -> int & { return p.energy.level; }},
  };

  int extra(const Pet &p, const Extra &e) { return e.field(const_cast<Pet &>(p)); }

  std::string str(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
  std::string str(const char *fmt, ...)
  {
    char buf[4096];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    return buf;
  }

  bool same(const Pet &a, const Pet &b)
  {
    if (a.happiness != b.happiness || a.progress.ymd != b.progress.ymd || a.progress.gained != b.progress.gained ||
        a.progress.protectedDay != b.progress.protectedDay)
    {
      return false;
    }
    for (const Count &c : kCounts)
    {
      if (a.progress.*c.day != b.progress.*c.day || a.session.*c.run != b.session.*c.run) { return false; }
    }
    for (const Extra &e : kExtras)
    {
      if (extra(a, e) != extra(b, e)) { return false; }
    }
    return true;
  }

  std::string describe(const Pet &m)
  {
    std::string s = str("happiness %d, day %d gained %d%s, day/session", m.happiness, m.progress.ymd, m.progress.gained,
                        m.progress.protectedDay ? " protected" : "");
    for (const Count &c : kCounts) { s += str(" %s %d/%d", c.name, m.progress.*c.day, m.session.*c.run); }
    for (const Extra &e : kExtras) { s += str(", %s %d", e.name, extra(m, e)); }
    return s;
  }

  // The pet, the world, and the climber shown: what memory holds, and what
  // NVS gives the next boot.
  struct Board
  {
    Pet pet;
    World world;
    int climber = sim::kFirstBoot;
  };

  Board freshBoard(void)
  {
    Board b;
    b.pet = kNewPet;
    b.world = {};
    return b;
  }

  // The first boot's cave shows no climber until one is confirmed.
  Board memory(void)
  {
    Board b;
    b.pet = pet;
    b.world = world;
    b.climber = screen != Screen::Play && !selectCanReturn ? sim::kFirstBoot : characterIndex;
    return b;
  }

  // No climber yet matches any: the first boot's confirm saves the climber while the cave is still up.
  bool sameClimber(int a, int b) { return a == b || a == sim::kFirstBoot || b == sim::kFirstBoot; }

  bool same(const Board &a, const Board &b)
  {
    return same(a.pet, b.pet) && a.world.lastCallYmd == b.world.lastCallYmd && sameClimber(a.climber, b.climber);
  }

  // Only the parts that differ from other, so a message stays readable.
  std::string describe(const Board &m, const Board &other)
  {
    std::string s;
    if (!same(m.pet, other.pet)) { s += "the pet: " + describe(m.pet); }
    if (m.world.lastCallYmd != other.world.lastCallYmd) { s += str("%sworld: last call %d", s.empty() ? "" : "; ", m.world.lastCallYmd); }
    if (!sameClimber(m.climber, other.climber)) { s += str("%sclimber %s", s.empty() ? "" : "; ", kCharacters[m.climber].name); }
    return s.empty() ? "the same" : s;
  }

  int dayNumber(int ymd)
  {
    struct tm v = {};
    v.tm_year = ymd / 10000 - 1900;
    v.tm_mon = (ymd / 100) % 100 - 1;
    v.tm_mday = ymd % 100;
    v.tm_hour = 12;
    return (int)(timegm(&v) / 86400);
  }

  int addDays(int ymd, int days)
  {
    time_t t = (time_t)(dayNumber(ymd) + days) * 86400;
    struct tm v;
    gmtime_r(&t, &v);
    return packYmd(v.tm_year + 1900, v.tm_mon + 1, v.tm_mday);
  }

  // The logged days each life stage needs, as the README gives them.
  const int kStageDays[] = {0, 3, 7, 30, 100};

  int stageAt(int loggedDays)
  {
    int stage = 0;
    while (stage + 1 < (int)std::size(kStageDays) && loggedDays >= kStageDays[stage + 1]) { ++stage; }
    return stage;
  }

  // Day 0 of the epoch, 1970-01-01, was a Thursday.
  int weekStart(int ymd) { return addDays(ymd, -((dayNumber(ymd) + 3) % 7)); }

  // A foreign blob has the size of a version 1 or 2 save and a version this firmware doesn't know.
  enum class Save { None, OldKeys, V1Blob, V1BlobOverOldKeys, ForeignV1BlobOverOldKeys, V2, V2OverOldKeys, ForeignV2BlobOverOldKeys };
  const char *kSaveNames[] = {"nothing", "old-keys", "v1-blob", "v1-blob-over-old-keys", "foreign-v1-blob-over-old-keys",
                              "v2", "v2-over-old-keys", "foreign-v2-blob-over-old-keys"};
  const int kRtcDay = 20261204;

  struct Start
  {
    int character = sim::kFirstBoot;
    bool rtcSet = false;
    bool voltLow = false;
    Save save = Save::None;
    // A v2 save holds all of it. Older saves hold some of the pet.
    Board saved = {};
    // How fast the board's sleep timer runs, in parts per million.
    int timerPpm = 0;
  };

  struct Plan
  {
    Start start;
    std::vector<Step> steps;
  };

  struct Rng
  {
    uint64_t state;
    uint32_t next(void)
    {
      uint64_t z = (state += 0x9e3779b97f4a7c15ull);
      z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
      z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
      return (uint32_t)((z ^ (z >> 31)) >> 32);
    }
    int in(int lo, int hi) { return lo + (int)(next() % (uint32_t)(hi - lo + 1)); }
  };

  Pet savedState(Rng &rng)
  {
    Pet m = {};
    int day = rng.in(-4, 4);
    m.progress.ymd = day == -4 ? 0 : addDays(kRtcDay, day == 4 ? 0 : day);
    int points = 0;
    bool anyLogs = rng.in(0, 1) == 1;
    for (const Count &c : kCounts)
    {
      m.progress.*c.day = anyLogs ? rng.in(0, 2) : 0;
      m.session.*c.run = rng.in(0, 1) ? rng.in(0, 4) : 0;
      points += c.gain * m.progress.*c.day;
      m.progress.protectedDay = m.progress.protectedDay || m.progress.*c.day > 0;
    }
    m.progress.gained = std::min(kDailyCap, points);
    if (rng.in(0, 3) == 0)
    {
      m.happiness = 100;
      m.progress.gained = rng.in(0, m.progress.gained);
    }
    else { m.happiness = rng.in(m.progress.gained, 100); }
    if (rng.in(0, 3) > 0)
    {
      // Half the pets sit a day short of a stage, so the day's first log levels them up.
      int loggedDays = rng.in(0, 1) ? kStageDays[rng.in(1, (int)std::size(kStageDays) - 1)] - 1 : rng.in(0, 300);
      m.growth = {addDays(kRtcDay, -rng.in(0, 400)), loggedDays, stageAt(loggedDays)};
      m.stats.streak = rng.in(0, 30);
      m.stats.bestStreak = m.stats.streak + rng.in(0, 30);
      m.stats.totalAttempts = rng.in(0, 999);
      m.stats.totalSends = rng.in(0, 999);
      m.stats.totalLogs = m.stats.totalAttempts + m.stats.totalSends + rng.in(0, 999);
      m.stats.weekStartYmd = m.progress.ymd == 0 ? 0 : weekStart(m.progress.ymd);
      m.stats.weekGain = rng.in(0, 7 * kDailyCap);
      m.stats.bestWeek = m.stats.weekGain + rng.in(0, 100);
      m.energy.level = rng.in(0, 100);
    }
    else { m.energy = kNewPet.energy; }
    return m;
  }

  Board savedBoard(Rng &rng)
  {
    Board b;
    b.pet = savedState(rng);
    // Three more pets are drawn and dropped, so each seed keeps the steps it had.
    for (int i = 1; i < kCharacterCount; ++i) { savedState(rng); }
    b.world.lastCallYmd = rng.in(0, 1) ? addDays(kRtcDay, -rng.in(0, 3)) : 0;
    return b;
  }

  // Presence episodes, drawn from a stream of their own so the touches stay as
  // they were: the board left alone long enough to dim and sleep, an evening
  // left alone across 19:00, and the clock set to the edges of the evening call
  // and the night. None counts against the touch time.
  void presenceSteps(Rng &rng, std::vector<Step> &steps)
  {
    int roll = rng.in(0, 999);
    Step jump = {Kind::Rtc, 0};
    if (roll < 6) { steps.push_back({Kind::Wait, rng.in(61000, 200000)}); }
    else if (roll < 12)
    {
      long at = rng.in(18 * 3600 + 50 * 60, 19 * 3600 - 1);
      jump.dayAt = 86400 + at;
      steps.push_back(jump);
      steps.push_back({Kind::Wait, (int)(19 * 3600 - at) * 1000 + rng.in(5000, 200000)});
    }
    else if (roll < 27)
    {
      const long kEdges[] = {19 * 3600, 21 * 3600, 7 * 3600, 8 * 3600};
      int pick = rng.in(0, 5);
      if (pick < 4) { jump.dayAt = kEdges[pick] + rng.in(-90, 90); }
      else if (pick == 4) { jump.dayAt = rng.in(19 * 3600, 21 * 3600 - 1); }
      else { jump.dayAt = rng.in(21 * 3600, 31 * 3600 - 1) % 86400; }
      steps.push_back(jump);
    }
  }

  // A jump ahead to a second of the day, by the RTC as it reads now, and a day
  // further for each 86400 past it.
  long secondsUntil(long dayAt) { return (dayAt % 86400 - (long)(M5.Rtc.now() % 86400) + 86400) % 86400 + dayAt / 86400 * 86400; }

  // The clock sheet opened from play, the RTC one to three days on while the
  // sheet holds off its reads, the day stepped, and the save, mostly under a
  // cut. A save of a day between the pet's and the RTC's, cut after the RTC
  // write, is the case it is drawn toward.
  std::vector<Step> clockEpisode(Rng &rng)
  {
    auto at = [](Place place) {
      Step s = {Kind::Touch, 90};
      s.place = place;
      return s;
    };
    const Step settle = {Kind::Wait, 300};
    std::vector<Step> e = {at(Place::LogButton), settle, at(Place::ClockTile), settle};
    Step jump = {Kind::Rtc, 0};
    jump.seconds = rng.in(1, 3) * 86400L;
    e.push_back(jump);
    Place day = rng.in(0, 3) ? Place::DayPlus : Place::DayMinus;
    for (int n = rng.in(1, 3); n > 0; --n)
    {
      e.push_back(at(day));
      e.push_back(settle);
    }
    if (rng.in(0, 3))
    {
      Step cut = {Kind::Cut, 0};
      cut.writes = rng.in(0, 1);
      e.push_back(cut);
    }
    e.push_back(at(Place::ClockSave));
    e.push_back(settle);
    return e;
  }

  // The Core2's touch panel reaches this far below the screen, over the bezel.
  const int kBezelH = 40;

  // Thumbs and brief taps, drawn from a stream of their own after a step. A
  // thumb holding the board rests on the bezel, at times past the dim and the
  // sleep or across 19:00, while another finger taps beside it. A tap of 1 to
  // 5 ms can land and lift between two reads of the touch chip, and some come
  // to a sleeping board. None counts against the touch time.
  void thumbSteps(Rng &rng, std::vector<Step> &steps)
  {
    int roll = rng.in(0, 9999);
    if (roll >= 170) { return; }
    auto tap = [&](int lo, int hi) {
      Step s = {Kind::Touch, rng.in(lo, hi)};
      s.aim = rng.next() | 1u;
      return s;
    };
    if (roll < 100)
    {
      steps.push_back(tap(1, 5));
      return;
    }
    if (roll < 110)
    {
      steps.push_back({Kind::Wait, rng.in(91000, 200000)});
      steps.push_back(tap(1, 5));
      return;
    }
    bool evening = roll < 120;
    long ms = rng.in(100, 5000);
    if (evening)
    {
      long at = 19 * 3600 - rng.in(5, 120);
      Step jump = {Kind::Rtc, 0};
      jump.dayAt = 86400 + at;
      steps.push_back(jump);
      ms = (19 * 3600 - at) * 1000 + rng.in(5000, 90000);
    }
    else if (roll < 135) { ms = rng.in(61000, 200000); }
    Step rest = {Kind::Rest, 0};
    rest.x = rng.in(0, kScreenW - 1);
    rest.y = rng.in(kScreenH, kScreenH + kBezelH - 1);
    steps.push_back(rest);
    for (int n = rng.in(roll < 135 ? 0 : 1, 2); n > 0; --n)
    {
      int wait = rng.in(0, (int)ms / 2);
      ms -= wait;
      steps.push_back({Kind::Wait, wait});
      steps.push_back(rng.in(0, 3) ? tap(30, 160) : tap(1, 5));
    }
    steps.push_back({Kind::Wait, (int)ms});
    steps.push_back({Kind::Lift, 0});
  }

  Plan plan(uint32_t seed)
  {
    Rng rng{seed};
    Rng episodes{~(uint64_t)seed};
    Plan p;
    int who = rng.in(0, kCharacterCount);
    p.start.rtcSet = rng.in(0, 3) > 0;
    p.start.voltLow = rng.in(0, 7) == 0;
    if (who < kCharacterCount)
    {
      p.start.character = who;
      p.start.save = (Save)rng.in((int)Save::OldKeys, (int)Save::ForeignV2BlobOverOldKeys);
      p.start.saved = savedBoard(rng);
    }
    auto aim = [&] { return rng.next() | 1u; };
    auto anywhere = [&](int &x, int &y) {
      x = rng.in(0, kScreenW - 1);
      y = rng.in(0, kScreenH - 1);
    };
    long total = 0;
    auto add = [&](Step s) {
      p.steps.push_back(s);
      total += s.ms;
    };
    while (total < (long)seconds * 1000)
    {
      int roll = rng.in(0, 99);
      Step s = {Kind::Touch, 0};
      if (roll < 22)
      {
        s.aim = aim();
        s.ms = rng.in(30, 160);
        add(s);
      }
      else if (roll < 30)
      {
        s.aim = aim();
        s.ms = rng.in(40, 100);
        add(s);
        add({Kind::Wait, rng.in(10, 160)});
        Step again = {Kind::Touch, rng.in(40, 100), rng.in(-3, 3), rng.in(-3, 3)};
        again.again = true;
        add(again);
      }
      else if (roll < 38)
      {
        s.aim = aim();
        s.ms = rng.in(200, 499);
        add(s);
      }
      else if (roll < 46)
      {
        rng.in(0, 3) == 0 ? anywhere(s.x, s.y) : (void)(s.aim = aim());
        s.ms = rng.in(501, 4000);
        add(s);
      }
      else if (roll < 56)
      {
        s.kind = Kind::Slide;
        s.aim = aim();
        rng.in(0, 3) == 0 ? anywhere(s.x2, s.y2) : (void)(s.aim2 = aim());
        s.ms = rng.in(60, 900);
        add(s);
      }
      else if (roll < 70)
      {
        anywhere(s.x, s.y);
        s.ms = rng.in(30, 300);
        add(s);
      }
      else if (roll < 72)
      {
        s = {Kind::Cut, 0};
        s.writes = rng.in(0, 3) ? rng.in(0, 2) : rng.in(3, 12);
        s.bootWrites = rng.in(0, 1) ? -1 : rng.in(0, 10);
        add(s);
      }
      else if (roll < 88)
      {
        add({Kind::Wait, rng.in(20, 1200)});
      }
      else if (roll < 96)
      {
        add({Kind::Wait, rng.in(2000, 9000)});
      }
      else
      {
        s = {Kind::Rtc, 0};
        s.seconds = rng.in(0, 1) ? rng.in(1, 23) * 3600L + rng.in(0, 59) * 60L : rng.in(1, 3) * 86400L;
        s.seconds *= rng.in(0, 3) == 0 ? -1 : 1;
        add(s);
      }
      add({Kind::Wait, rng.in(1, 400)});
      presenceSteps(episodes, p.steps);
    }
    // Tilts, for the PLAY sheet's game, come from their own stream, so they
    // move no other step. The board stays face up.
    Rng tilts{seed ^ 0x7117u};
    std::vector<Step> steps;
    for (const Step &s : p.steps)
    {
      steps.push_back(s);
      if (tilts.in(0, 99) >= 15) { continue; }
      Step tilt = {Kind::Tilt, 0};
      if (tilts.in(0, 3) > 0)
      {
        tilt.mg[0] = tilts.in(-1500, 1500);
        tilt.mg[1] = tilts.in(-500, 500);
        tilt.mg[2] = tilts.in(200, 1000);
      }
      if (tilts.in(0, 1) == 0)
      {
        tilt.ms = tilts.in(3000, 30000);
        tilt.holdInGame = true;
      }
      steps.push_back(tilt);
    }
    // One seed in five gets a clock episode, from its own stream, so the
    // other seeds keep their steps.
    Rng clocks{seed ^ 0xc10cu};
    std::vector<Step> episode;
    size_t clockAt = steps.size() + 1;
    if (clocks.in(0, 4) == 0)
    {
      episode = clockEpisode(clocks);
      clockAt = clocks.in(0, (int)steps.size());
    }
    // Thumbs and brief taps go after the steps, and never into the clock episode.
    Rng thumbs{seed ^ 0x7b0bu};
    p.steps.clear();
    for (size_t i = 0; i <= steps.size(); ++i)
    {
      if (i == clockAt) { p.steps.insert(p.steps.end(), episode.begin(), episode.end()); }
      if (i == steps.size()) { break; }
      p.steps.push_back(steps[i]);
      thumbSteps(thumbs, p.steps);
    }
    // Each board's sleep timer runs up to 5% fast or slow, from its own stream.
    Rng drift{seed ^ 0xd41fu};
    p.start.timerPpm = drift.in(-50000, 50000);
    return p;
  }

  std::vector<Rect> controlsNow(void)
  {
    std::vector<Rect> all;
    if (screen == Screen::CaveGrid)
    {
      for (int i = 0; i < kCharacterCount; ++i)
      {
        all.push_back(caveClimberRect(i, false));
        all.push_back(caveButtonRect(plateOf(i)));
      }
      if (selectCanReturn) { all.push_back(caveButtonRect(CaveButton::GridBack)); }
    }
    else if (screen == Screen::CaveNote) { all = {caveButtonRect(CaveButton::NoteBack), caveButtonRect(CaveButton::NoteConfirm)}; }
    else if (overlay == kOverlayLog)
    {
      for (const LogTileFace &face : kLogTiles) { all.push_back(logTileRect(face.tile)); }
      all.push_back(buttonRect(BarButton::Log));
    }
    else if (overlay == kOverlaySummary) { all.push_back(kPanelRect); }
    else if (overlay == kOverlayStats || overlay == kOverlayGame)
    {
      all.push_back(backChipRect());
      if (overlay == kOverlayGame && game.over) { all.push_back(againChipRect()); }
    }
    else if (overlay == kOverlayClock)
    {
      for (int c = (int)ClockControl::HourMinus; c <= (int)ClockControl::Cancel; ++c) { all.push_back(clockControlRect((ClockControl)c)); }
    }
    else
    {
      for (BarButton b : {BarButton::Attempt, BarButton::Log, BarButton::Send}) { all.push_back(buttonRect(b)); }
      Rect pet = petRect(shown.play.actor);
      if (!rectEmpty(pet)) { all.push_back(pet); }
      if (shown.play.undo.on) { all.push_back(kUndoRect); }
    }
    return all;
  }

  void aimAt(uint32_t aim, int &x, int &y)
  {
    std::vector<Rect> all = controlsNow();
    Rng pick{aim};
    const Rect &r = all[pick.in(0, (int)all.size() - 1)];
    x = pick.in(r.x, r.x + r.w - 1);
    y = pick.in(r.y, r.y + r.h - 1);
  }

  Rect placeRect(Place place)
  {
    switch (place)
    {
    case Place::LogButton: return buttonRect(BarButton::Log);
    case Place::ClockTile: return logTileRect(LogTile::Clock);
    case Place::DayMinus: return clockControlRect(ClockControl::DayMinus);
    case Place::DayPlus: return clockControlRect(ClockControl::DayPlus);
    case Place::ClockSave: return clockControlRect(ClockControl::Save);
    case Place::None: break;
    }
    return kNoRect;
  }

  Step resolve(const Step &planned, int &lastX, int &lastY)
  {
    Step s = planned;
    if (s.holdInGame && (screen != Screen::Play || overlay != kOverlayGame)) { s.ms = 0; }
    s.holdInGame = false;
    if (s.kind == Kind::Rtc && s.dayAt >= 0)
    {
      s.seconds = secondsUntil(s.dayAt);
      s.dayAt = -1;
    }
    if (s.kind != Kind::Touch && s.kind != Kind::Slide) { return s; }
    if (s.aim) { aimAt(s.aim, s.x, s.y); }
    if (s.aim2) { aimAt(s.aim2, s.x2, s.y2); }
    if (s.place != Place::None)
    {
      Rect r = placeRect(s.place);
      s.x = r.x + r.w / 2;
      s.y = r.y + r.h / 2;
      s.place = Place::None;
    }
    if (s.again)
    {
      s.x += lastX;
      s.y += lastY;
    }
    s.aim = s.aim2 = 0;
    s.again = false;
    s.x = std::min(std::max(s.x, 0), kScreenW - 1);
    s.y = std::min(std::max(s.y, 0), kScreenH - 1);
    lastX = s.x;
    lastY = s.y;
    return s;
  }

  std::string text(const Step &s)
  {
    char buf[96];
    switch (s.kind)
    {
    case Kind::Wait: snprintf(buf, sizeof(buf), "wait %d", s.ms); break;
    case Kind::Touch: snprintf(buf, sizeof(buf), "touch %d %d %d", s.x, s.y, s.ms); break;
    case Kind::Slide: snprintf(buf, sizeof(buf), "slide %d %d %d %d %d", s.x, s.y, s.x2, s.y2, s.ms); break;
    case Kind::Rtc: snprintf(buf, sizeof(buf), "rtc %ld", s.seconds); break;
    case Kind::Cut: snprintf(buf, sizeof(buf), "cut %d %d", s.writes, s.bootWrites); break;
    case Kind::Tilt: snprintf(buf, sizeof(buf), "tilt %d %d %d %d", s.mg[0], s.mg[1], s.mg[2], s.ms); break;
    case Kind::Rest: snprintf(buf, sizeof(buf), "rest %d %d", s.x, s.y); break;
    case Kind::Lift: snprintf(buf, sizeof(buf), "lift"); break;
    }
    return buf;
  }

  const size_t kPetNumbers = 4 + 2 * std::size(kCounts) + std::size(kExtras);

  std::string text(const Start &s)
  {
    const Pet &m = s.saved.pet;
    std::string line = str("start %d %d %d %d %d", s.character, s.rtcSet, s.voltLow, (int)s.save, s.saved.world.lastCallYmd);
    line += str(" %d %d %d %d", m.happiness, m.progress.ymd, m.progress.gained, m.progress.protectedDay);
    for (const Count &c : kCounts) { line += str(" %d", m.progress.*c.day); }
    for (const Count &c : kCounts) { line += str(" %d", m.session.*c.run); }
    for (const Extra &e : kExtras) { line += str(" %d", extra(m, e)); }
    line += str(" %d", s.timerPpm);
    return line;
  }

  // Reads one pet's numbers in text()'s order, or only the first 4 + 12 when an older line has no more.
  Pet parsePet(const std::vector<int> &n, size_t at, bool extras)
  {
    Pet m = {n[at], {n[at + 1], n[at + 2], n[at + 3] != 0}};
    at += 4;
    for (const Count &c : kCounts) { m.progress.*c.day = n[at++]; }
    for (const Count &c : kCounts) { m.session.*c.run = n[at++]; }
    for (const Extra &e : kExtras) { e.field(m) = extras ? n[at++] : extra(kNewPet, e); }
    return m;
  }

  Start parseStart(const std::string &line)
  {
    std::istringstream words(line.substr(line.compare(0, 6, "start ") == 0 ? 6 : line.size()));
    std::vector<int> n;
    for (int v; words >> v;) { n.push_back(v); }
    Start s;
    if (n.size() == 3)
    {
      s.character = n[0];
      s.rtcSet = n[2] != 0;
      s.save = n[0] == sim::kFirstBoot ? Save::None : Save::OldKeys;
      s.saved.pet = {n[1], {kRtcDay}};
      return s;
    }
    size_t day = 4 + 2 * std::size(kCounts);
    bool v1 = n.size() == 4 + day && n[3] >= 0 && n[3] <= (int)Save::ForeignV1BlobOverOldKeys;
    bool v2 = (n.size() == 5 + kPetNumbers || n.size() == 6 + kPetNumbers) && n[3] >= 0 && n[3] <= (int)Save::ForeignV2BlobOverOldKeys;
    if (!v1 && !v2)
    {
      fprintf(stderr, "the first line must be: start <climber or -1> <rtc set> <volt low> <save 0-7> <last call>, then the pet's "
                      "<happiness> <day> <gained> <protected> <6 day counts> <6 session counts> <%zu growth, stats, and energy numbers>, "
                      "and maybe the sleep timer's <ppm fast>; "
                      "or the older start <climber or -1> <rtc set> <volt low> <save 0-4> <one pet without the last %zu>; "
                      "or the oldest start <climber or -1> <happiness> <rtc set>\n",
              std::size(kExtras), std::size(kExtras));
      exit(2);
    }
    s.character = n[0];
    s.rtcSet = n[1] != 0;
    s.voltLow = n[2] != 0;
    s.save = (Save)n[3];
    if (v1)
    {
      s.saved.pet = parsePet(n, 4, false);
      return s;
    }
    s.saved.world.lastCallYmd = n[4];
    s.saved.pet = parsePet(n, 5, true);
    if (n.size() == 6 + kPetNumbers) { s.timerPpm = n.back(); }
    return s;
  }

  Plan load(const std::string &path)
  {
    std::ifstream in(path);
    std::string line;
    Plan p;
    if (!std::getline(in, line))
    {
      fprintf(stderr, "%s is empty\n", path.c_str());
      exit(2);
    }
    p.start = parseStart(line);
    while (std::getline(in, line))
    {
      std::istringstream words(line);
      std::string op;
      if (!(words >> op)) { continue; }
      Step s = {Kind::Wait, 0};
      if (op == "wait") { words >> s.ms; }
      else if (op == "touch") { s.kind = Kind::Touch; words >> s.x >> s.y >> s.ms; }
      else if (op == "slide") { s.kind = Kind::Slide; words >> s.x >> s.y >> s.x2 >> s.y2 >> s.ms; }
      else if (op == "rtc") { s.kind = Kind::Rtc; words >> s.seconds; }
      else if (op == "cut") { s.kind = Kind::Cut; words >> s.writes >> s.bootWrites; }
      else if (op == "tilt") { s.kind = Kind::Tilt; words >> s.mg[0] >> s.mg[1] >> s.mg[2] >> s.ms; }
      else if (op == "rest") { s.kind = Kind::Rest; words >> s.x >> s.y; }
      else if (op == "lift") { s.kind = Kind::Lift; }
      else
      {
        fprintf(stderr, "%s: unknown step: %s\n", path.c_str(), line.c_str());
        exit(2);
      }
      p.steps.push_back(s);
    }
    return p;
  }

  int dayOf(time_t base, uint32_t baseMs, uint32_t ms)
  {
    time_t t = base + std::max<int32_t>(0, (int32_t)(ms - baseMs)) / 1000;
    struct tm v;
    gmtime_r(&t, &v);
    return v.tm_year + 1900 < 2024 ? 0 : packYmd(v.tm_year + 1900, v.tm_mon + 1, v.tm_mday);
  }

  int rtcDay(uint32_t ms) { return dayOf(M5.Rtc.base, M5.Rtc.baseMs, ms); }

  int earned(const Pet &b, const Count &c) { return std::max(0, std::min({c.gain, kDailyCap - b.progress.gained, 100 - b.happiness})); }

  // The day's first log makes it a logged day: the climber grows a day older
  // and the streak a day longer.
  Pet logged(const Pet &b, const Count &c)
  {
    Pet m = b;
    int got = earned(b, c);
    m.happiness += got;
    m.progress.gained += got;
    m.progress.protectedDay = true;
    m.progress.*c.day += 1;
    m.session.*c.run += 1;
    m.energy.level = std::clamp(b.energy.level + kEnergyChanges[&c - kCounts], 0, kEnergyFull);
    bool first = !b.progress.protectedDay;
    if (first)
    {
      m.growth.loggedDays += 1;
      m.growth.stage = std::max(b.growth.stage, stageAt(m.growth.loggedDays));
    }
    m.stats.totalAttempts += c.day == &Progress::attempts ? 1 : 0;
    m.stats.totalSends += c.day == &Progress::sends ? 1 : 0;
    m.stats.totalLogs += 1;
    m.stats.streak += first ? 1 : 0;
    m.stats.bestStreak = std::max(b.stats.bestStreak, m.stats.streak);
    m.stats.weekGain += got;
    m.stats.bestWeek = std::max(b.stats.bestWeek, m.stats.weekGain);
    return m;
  }

  Pet closedSummary(const Pet &b)
  {
    Pet m = b;
    m.session = {};
    return m;
  }

  // A pet is born on the first date it gets. This week moves with the day.
  Pet relabeled(const Pet &b, int day)
  {
    Pet m = b;
    if (m.growth.bornYmd == 0) { m.growth.bornYmd = day; }
    m.progress.ymd = day;
    m.stats.weekStartYmd = weekStart(day);
    return m;
  }

  bool relabels(const Pet &b, int today) { return b.progress.ymd == 0 || today <= b.progress.ymd; }

  // A day without a log ends the streak, and a new week starts at zero.
  Pet rolledTo(const Pet &b, int today)
  {
    if (today == 0) { return b; }
    if (relabels(b, today)) { return relabeled(b, today); }
    Pet m = b;
    int idle = dayNumber(today) - dayNumber(b.progress.ymd) - (b.progress.protectedDay ? 1 : 0);
    m.happiness = std::max(0, b.happiness - std::max(0, idle) * kDailyDecay);
    m.energy.level = std::clamp(b.energy.level + (dayNumber(today) - dayNumber(b.progress.ymd)) * kEnergyPerDay, 0, kEnergyFull);
    bool yesterdayLogged = b.progress.protectedDay && dayNumber(today) - dayNumber(b.progress.ymd) == 1;
    if (!yesterdayLogged) { m.stats.streak = 0; }
    if (weekStart(today) != b.stats.weekStartYmd) { m.stats.weekGain = 0; }
    m.progress = {};
    return relabeled(m, today);
  }

  // A pull rolls the pet only when the date moved.
  Pet pulled(const Pet &b, int today) { return today == b.progress.ymd ? b : rolledTo(b, today); }

  struct Run
  {
    uint32_t seed = 0;
    sim::Recorder *rec = nullptr;
    FILE *trace = nullptr;
    std::string step = "boot";
    std::vector<std::string> ignored;
    Board before = {};
    Pet undoBefore = {};
    bool undoSavedBefore = false;
    uint32_t undoSinceBefore = 0;
    time_t rtcBase = 0;
    uint32_t rtcBaseMs = 0;
    // The day as this loop went to sleep, before a jump of the clock while it
    // slept could move it; 0 when the loop has not slept.
    int sleepDay = 0;
    bool behind = false;
    uint32_t behindSince = 0;
    const char *view = "";
    std::map<std::string, int> tally;
    size_t next = 0;
    std::string armedAt;
    int bootWrites = -1;
    uint64_t writesAtArm = 0;
    uint64_t writesAtLoop = 0;
    // While a cut is armed: the last state NVS read back exactly as memory held it.
    Board whole = {};
    bool gameOver = false;
    // When the resting thumb landed.
    uint32_t thumbAt = 0;
  };
  Run current;

  const char *const kThumb = "thumb";

  bool thumbDown(void) { return current.rec && current.rec->resting.count(kThumb) > 0; }

  void restThumb(const Step &s)
  {
    current.rec->rest({kThumb, s.x, s.y, sim::kUntimed});
    current.thumbAt = sim::clockMs;
  }

  // The thumb resting after steps before from, as perform() leaves it.
  const Step *thumbBefore(const std::vector<Step> &steps, size_t from)
  {
    const Step *thumb = nullptr;
    for (size_t i = 0; i < from && i < steps.size(); ++i)
    {
      if (steps[i].kind == Kind::Rest && !thumb) { thumb = &steps[i]; }
      if (steps[i].kind == Kind::Lift) { thumb = nullptr; }
    }
    return thumb;
  }

  [[noreturn]] void fail(const char *invariant, const std::string &detail)
  {
    const Run &r = current;
    fprintf(stderr, "fuzz-%u violates %s at %s, %u ms: %s\n", r.seed, invariant, r.step.c_str(), r.rec->earlierBootsMs + sim::clockMs,
            detail.c_str());
    r.rec->shot("violation");
    exit(3);
  }

  template <typename Detail>
  void check(const char *invariant, bool ok, Detail detail)
  {
    if (ok || std::find(current.ignored.begin(), current.ignored.end(), invariant) != current.ignored.end()) { return; }
    fail(invariant, detail());
  }

  uint32_t paintedAt(void) { return nextFrameAt - 33; }

  bool heldExists(const Held &h)
  {
    if (!holding(h)) { return true; }
    bool play = screen == Screen::Play;
    switch (h.part)
    {
    case HeldPart::Bar: return play && (overlay == kOverlayNone || (overlay == kOverlayLog && h.bar == BarButton::Log));
    case HeldPart::Log: return play && overlay == kOverlayLog;
    case HeldPart::Summary: return play && overlay == kOverlaySummary;
    case HeldPart::Clock: return play && overlay == kOverlayClock;
    case HeldPart::Pet: return play && overlay == kOverlayNone;
    case HeldPart::Undo: return play && overlay == kOverlayNone && undoOpen(paintedAt());
    case HeldPart::Back: return play && (overlay == kOverlayStats || overlay == kOverlayGame);
    case HeldPart::Again: return play && overlay == kOverlayGame && game.over;
    case HeldPart::Cave:
      if (screen == Screen::CaveNote) { return h.cave == CaveButton::NoteBack || h.cave == CaveButton::NoteConfirm; }
      return screen == Screen::CaveGrid && (h.cave <= CaveButton::MomoPlate || (h.cave == CaveButton::GridBack && selectCanReturn));
    case HeldPart::None: break;
    }
    return false;
  }

  bool inside(const Rect &r, const Rect &bounds)
  {
    return rectEmpty(r) || (r.x >= bounds.x && r.y >= bounds.y && r.x + r.w <= bounds.x + bounds.w && r.y + r.h <= bounds.y + bounds.h);
  }

  std::string rectText(const Rect &r) { return str("{%d, %d, %d, %d}", r.x, r.y, r.w, r.h); }

  int savedCharacter(void)
  {
    Preferences prefs;
    prefs.begin("climb-buddy", true);
    int saved = prefs.getInt("character", sim::kFirstBoot);
    prefs.end();
    return saved >= 0 && saved < kCharacterCount ? saved : sim::kFirstBoot;
  }

  // What the next boot loads, through the sketch's own load path.
  Board readback(void)
  {
    Board saved;
    saved.climber = savedCharacter();
    loadPet(saved.pet, saved.world);
    return saved;
  }

  void checkNvs(void)
  {
    if (sim::nvsCut) { return; }
    Preferences prefs;
    prefs.begin("climb-buddy", true);
    if (prefs.isKey("character"))
    {
      int saved = prefs.getInt("character", -1);
      check("nvs-matches-memory", saved == characterIndex, [&] { return str("NVS character %d, memory %d", saved, characterIndex); });
    }
    prefs.end();
    Board now = memory();
    Board saved = readback();
    check("nvs-matches-memory", same(saved, now),
          [&] { return str("the next boot loads %s, memory holds %s", describe(saved, now).c_str(), describe(now, saved).c_str()); });
  }

  void checkSaved(const Pet &now, const char *whose)
  {
    check("happiness-range", now.happiness >= 0 && now.happiness <= 100, [&] { return str("%s happiness %d, want 0..100", whose, now.happiness); });
    check("energy-range", now.energy.level >= 0 && now.energy.level <= kEnergyFull,
          [&] { return str("%s energy %d, want 0..%d", whose, now.energy.level, kEnergyFull); });
    check("gained-range", now.progress.gained >= 0 && now.progress.gained <= kDailyCap,
          [&] { return str("%s gained %d, want 0..%d", whose, now.progress.gained, kDailyCap); });
    int points = 0;
    bool any = false;
    for (const Count &c : kCounts)
    {
      int day = now.progress.*c.day;
      int run = now.session.*c.run;
      check("count-range", day >= 0 && run >= 0, [&] { return str("%s %s day %d session %d, want >= 0", whose, c.name, day, run); });
      points += c.gain * day;
      any = any || day > 0;
    }
    int capped = std::min(kDailyCap, points);
    check("gained-matches-counts", now.progress.gained == capped || (now.happiness == 100 && now.progress.gained < capped), [&] {
      return str("%s gained %d, want the %d the day's counts earn, or less only at happiness 100 (%s)", whose, now.progress.gained, capped,
                 describe(now).c_str());
    });
    check("happiness-covers-gained", now.happiness >= now.progress.gained,
          [&] { return str("%s happiness %d below the %d gained today", whose, now.happiness, now.progress.gained); });
    check("protected-matches-counts", now.progress.protectedDay == any,
          [&] { return str("%s protected %d, want %d from the day's counts (%s)", whose, now.progress.protectedDay, any, describe(now).c_str()); });
    const Growth &g = now.growth;
    check("stage-follows-logged-days", g.stage == stageAt(g.loggedDays),
          [&] { return str("%s stage %d after %d logged days, want %d", whose, g.stage, g.loggedDays, stageAt(g.loggedDays)); });
    const Stats &s = now.stats;
    check("streak-within-best", s.streak >= 0 && s.streak <= s.bestStreak,
          [&] { return str("%s streak %d, best %d", whose, s.streak, s.bestStreak); });
    check("week-within-best", s.weekGain >= 0 && s.weekGain <= s.bestWeek,
          [&] { return str("%s this week +%d, best week +%d", whose, s.weekGain, s.bestWeek); });
    check("totals-cover-kinds", s.totalAttempts >= 0 && s.totalSends >= 0 && s.totalAttempts + s.totalSends <= s.totalLogs,
          [&] { return str("%s %d attempts and %d sends in %d logs", whose, s.totalAttempts, s.totalSends, s.totalLogs); });
  }

  // The play screen pulls the RTC, so its day follows the RTC's.
  bool dayBehind(const Pet &p, int today) { return screen == Screen::Play && overlay != kOverlayClock && today != 0 && p.progress.ymd != today; }

  void checkState(const Board &board)
  {
    checkSaved(board.pet, "memory, the pet,");
    const Pet &now = board.pet;
    checkNvs();

    check("held-exists", heldExists(held), [&] {
      return str("held part %d bar %d tile %d clock %d cave %d on screen %d overlay %d, undo open %d at the paint", (int)held.part,
                 (int)held.bar, (int)held.tile, (int)held.clock, (int)held.cave, (int)screen, overlay, undoOpen(paintedAt()));
    });
    check("overlay-on-play", (screen == Screen::Play || overlay == kOverlayNone) && overlay >= kOverlayNone && overlay <= kOverlayGame,
          [&] { return str("overlay %d on screen %d", overlay, (int)screen); });
    check("climber-index", characterIndex >= 0 && characterIndex < kCharacterCount && pickIndex >= 0 && pickIndex < kCharacterCount,
          [&] { return str("character %d pick %d, want 0..%d", characterIndex, pickIndex, kCharacterCount - 1); });
    bool clockOkNow = clockMonth >= 1 && clockMonth <= 12 && clockDay >= 1 && clockDay <= daysInMonth(clockYear, clockMonth) &&
                      clockHour >= 0 && clockHour <= 23 && clockMinute >= 0 && clockMinute <= 59;
    check("clock-valid", clockOkNow, [&] { return str("clock %04d-%02d-%02d %02d:%02d", clockYear, clockMonth, clockDay, clockHour, clockMinute); });
    check("clock-required", !needClock || screen != Screen::Play || overlay == kOverlayClock,
          [&] { return str("the clock was never set, yet play shows overlay %d", overlay); });

    int today = rtcDay(millis());
    bool behind = dayBehind(now, today);
    if (behind && !current.behind) { current.behindSince = millis(); }
    current.behind = behind;
    check("day-follows-rtc", !behind || millis() - current.behindSince <= 600, [&] {
      return str("day %d, the RTC says %d since %u ms, and the play screen pulls every 500 ms", now.progress.ymd, today, current.behindSince);
    });

    // A pop left set would show again when millis() wraps back to within kPopMs of popAt.
    check("pop-expires", paintedAt() - popAt < kPopMs || popStart.kind == kPopNone, [&] {
      return str("pop kind %d from %u ms still set at the frame painted at %u ms", popStart.kind, popAt, paintedAt());
    });
    check("level-up-expires", !gLevelUp.on || !levelUpOver(paintedAt()), [&] {
      return str("a level-up to stage %d from %u ms still set at the frame painted at %u ms", gLevelUp.to, gLevelUp.at, paintedAt());
    });
    // Undo takes a level-up back with the stage, and leaving the climber ends it.
    check("level-up-matches-stage", !gLevelUp.on || (gLevelUp.from < gLevelUp.to && gLevelUp.to == now.growth.stage), [&] {
      return str("a level-up from stage %d to %d is set while the climber is at stage %d", gLevelUp.from, gLevelUp.to, now.growth.stage);
    });

    if (shown.screen != Screen::Play) { return; }
    check("cancel-dimmed", shown.play.overlay.kind != kOverlayClock || shown.play.overlay.clock.neverSet == needClock,
          [&] { return str("the clock sheet shows CANCEL %s while the clock %s", shown.play.overlay.clock.neverSet ? "dimmed" : "live",
                           needClock ? "must be set" : "is set"); });
    bool open = undoOpen(paintedAt());
    check("undo-chip", shown.play.undo.on == open, [&] {
      return str("chip %s on screen, undo %s at the frame painted at %u ms (saved %d since %u)", shown.play.undo.on ? "shown" : "hidden",
                 open ? "open" : "closed", paintedAt(), undoSaved, undoSince);
    });
    Rect actor = actorRect(shown.play.actor);
    check("actor-on-screen", inside(actor, kWholeScreen), [&] { return str("actor %s, screen %s", rectText(actor).c_str(), rectText(kWholeScreen).c_str()); });
    Rect pop = popRect(shown.play.pop);
    check("pop-in-scene", inside(pop, kSceneRect), [&] {
      return str("pop kind %d %s, scene %s", shown.play.pop.kind, rectText(pop).c_str(), rectText(kSceneRect).c_str());
    });
    // The old gear stays on until the banner pops up.
    int wearing = levelUpWaiting(paintedAt()) ? gLevelUp.from : now.growth.stage;
    check("gear-matches-stage", shown.play.gear == gearFor(characterIndex, wearing), [&] {
      return str("%s at stage %d wears gear %p, want stage %d's", kCharacters[characterIndex].name, now.growth.stage, (const void *)shown.play.gear, wearing);
    });
    const LevelUp &banner = shown.play.levelUp;
    bool showing = gLevelUp.on && !levelUpWaiting(paintedAt()) && !levelUpOver(paintedAt());
    check("level-up-shown", banner.on == showing && (!banner.on || banner.stage == now.growth.stage), [&] {
      return str("banner %s for stage %d at the frame painted at %u ms, level-up %d from %u ms to stage %d, climber at stage %d",
                 banner.on ? "shown" : "hidden", banner.stage, paintedAt(), gLevelUp.on, gLevelUp.at, gLevelUp.to, now.growth.stage);
    });
  }

  // How often a run reaches growth's and stats' rules.
  void tallyProgress(const Pet &b, const Pet &a)
  {
    if (a.growth.stage > b.growth.stage) { current.tally["level-ups"] += 1; }
    if (b.stats.streak > 0 && a.stats.streak == 0) { current.tally["streaks-ended"] += 1; }
    if (b.stats.weekStartYmd != 0 && a.stats.weekStartYmd != b.stats.weekStartYmd) { current.tally["weeks-turned"] += 1; }
  }

  // Only a call sets the world, by checkCall.
  const char *checkChange(const Pet &b, const Pet &a, uint32_t startMs)
  {
    tallyProgress(b, a);
    int endDay = rtcDay(millis());
    if (M5.Rtc.base != current.rtcBase || M5.Rtc.baseMs != current.rtcBaseMs)
    {
      Pet want = relabeled(b, endDay);
      check("clock-save-relabels", same(a, want),
            [&] { return str("saving the clock to %d turned %s into %s, want %s", endDay, describe(b).c_str(), describe(a).c_str(), describe(want).c_str()); });
      return same(a, b) ? nullptr : "clock-relabels";
    }
    if (same(a, b)) { return nullptr; }
    int touchDay = rtcDay(startMs);
    bool pulls = screen == Screen::Play && overlay != kOverlayClock;
    int sleepDay = current.sleepDay;
    auto thenPull = [&](const Pet &x) {
      return same(a, x) ||
             (pulls && (same(a, pulled(x, touchDay)) || same(a, pulled(x, endDay)) || (sleepDay != 0 && same(a, pulled(x, sleepDay)))));
    };
    for (const Count &c : kCounts)
    {
      if (a.session.*c.run != b.session.*c.run + 1) { continue; }
      Pet rolled = pulled(b, touchDay);
      check("log-counts-today", touchDay == 0 || a.progress.ymd == touchDay || a.progress.ymd == endDay,
            [&] { return str("logged %s on day %d, the clock says %d", c.name, a.progress.ymd, touchDay); });
      check("undo-snapshot", undoSaved && same(undoTo, rolled),
            [&] { return str("undo saved %d holds %s, want %s", undoSaved, describe(undoTo).c_str(), describe(rolled).c_str()); });
      Pet want = logged(rolled, c);
      check("documented-change", thenPull(want),
            [&] { return str("a log of %s from %s left %s, want %s", c.name, describe(b).c_str(), describe(a).c_str(), describe(want).c_str()); });
      int got = earned(rolled, c);
      const Pop &pop = shown.play.pop;
      check("log-pop", pop.kind == (got > 0 ? kPopPoints : kPopMax) && pop.points == got,
            [&] { return str("a log that earned %d floats pop kind %d with %d points", got, pop.kind, pop.points); });
      bool raises = want.growth.stage > rolled.growth.stage;
      check("level-up-starts", !raises || (gLevelUp.on && gLevelUp.from == rolled.growth.stage && gLevelUp.to == want.growth.stage), [&] {
        return str("a log that took stage %d to %d left level-up %d from %d to %d", rolled.growth.stage, want.growth.stage, gLevelUp.on,
                   gLevelUp.from, gLevelUp.to);
      });
      if (!same(rolled, b)) { current.tally["logs-that-roll"] += 1; }
      if (got == 0) { current.tally["maxes"] += 1; }
      else if (got < std::min(c.gain, kDailyCap - rolled.progress.gained)) { current.tally["gains-held-at-100"] += 1; }
      return c.name;
    }
    if (thenPull(b)) { return relabels(b, a.progress.ymd) ? "relabels" : "rollovers"; }
    bool undoWasOpen = current.undoSavedBefore && startMs - current.undoSinceBefore < kUndoMs;
    if (undoWasOpen && thenPull(current.undoBefore))
    {
      check("undo-same-day", touchDay == 0 || current.undoBefore.progress.ymd == touchDay,
            [&] { return str("an undo on day %d brought back day %d", touchDay, current.undoBefore.progress.ymd); });
      return "undos";
    }
    if (thenPull(closedSummary(b))) { return "summary-closes"; }
    check("documented-change", false, [&] {
      return str("%s -> %s matches no log, undo (window %s), or summary close, with %s", describe(b).c_str(), describe(a).c_str(),
                 undoWasOpen ? "open" : "closed", pulls ? str("a pull to %d after it", endDay).c_str() : "no pull on this screen");
    });
    return "ignored-changes";
  }

  // Presence: sleep, night, the headlamp and the evening call, checked after
  // every loop, the sleep timer, checked before every step while the board
  // sleeps, and the wake on a touch, checked as the board goes to sleep. What
  // the checks carry from one loop to the next:
  struct Watch
  {
    Presence before = Presence::Awake;
    // The board dims and sleeps on the idle time since the later of these.
    uint32_t fingerAt = 0;
    uint32_t calledAt = 0;
    uint32_t tones = 0;
    uint8_t volume = 0;
    uint8_t volumeBefore = 0;
    bool lamp = false;
    // Since when a call has been owed with nothing to hold it.
    bool owed = false;
    uint32_t owedSince = 0;
    // A touch that began while the board slept, and the logs before it.
    bool waking = false;
    int wakeLogs = 0;
    // A touch landed on the board in light sleep, at this time, and the loop
    // after the wake has not ended yet.
    bool woken = false;
    uint32_t wokenAt = 0;
    // The RTC went back while the board slept, which only the fuzzer can do.
    bool jumpedBack = false;
    // A round of Catch was in play as the loop began, which counts as a finger.
    bool round = false;
  };
  Watch watch;

  // How far past the moment a rule names its check may come: a few loops. A
  // brief buzz stops within a second. A sleeping board's last wait for the
  // call, 10 s or less, is timed from the RTC's whole second, up to 1 s gone,
  // and runs up to 5% slow, so it can end 1.5 s after the call is owed.
  const uint32_t kLateMs = 100;
  const uint32_t kBriefMs = 1000;
  const uint64_t kCallWakeLateMs = 2000;

  bool callHours(int hour) { return hour >= kCallFrom && hour < kQuietFrom && hour >= kQuietUntil; }
  // A logged day later than day is day's log, since the next clock read moves it onto day.
  bool loggedOn(const Pet &p, int day) { return p.progress.ymd >= day && p.progress.protectedDay; }

  int sessionLogs(const Pet &p)
  {
    int n = 0;
    for (const Count &c : kCounts) { n += p.session.*c.run; }
    return n;
  }

  long rtcSecond(uint32_t ms) { return (long)((M5.Rtc.base + std::max<int32_t>(0, (int32_t)(ms - M5.Rtc.baseMs)) / 1000) % 86400); }

  // The fingers as M5Unified reports them, a few ms after they land, so a loop
  // that slept ends without the finger that woke it. A thumb that landed on
  // the bezel and has rested there a hold is down but not using the board.
  struct Fingers
  {
    bool any = false;
    bool inUse = false;
  };
  Fingers fingers(uint32_t now)
  {
    Fingers f;
    for (int i = 0; i < M5.Touch.getCount(); ++i)
    {
      const auto &t = M5.Touch.getDetail(i);
      if (!t.isPressed()) { continue; }
      f.any = true;
      f.inUse = f.inUse || t.base_y < kScreenH || now - t.base_msec < kHoldMs;
    }
    return f;
  }

  // Seconds until a call is owed: none while today has neither a log nor a
  // call and it is 19:00 to 21:00, else until today's 19:00 or tomorrow's.
  // -1 when no call can come: calls off, the RTC unset, or no climber in play.
  long secondsToCall(uint32_t ms)
  {
    int today = rtcDay(ms);
    if (screen != Screen::Play || today == 0 || M5.Rtc.voltLow) { return -1; }
    long second = rtcSecond(ms);
    bool owed = !loggedOn(pet, today) && world.lastCallYmd != today;
    long from = kCallFrom * 3600L;
    if (owed && callHours((int)(second / 3600))) { return 0; }
    if (owed && second < from) { return from - second; }
    return 86400 - second + from;
  }

  // Only a call moves the world. It marks today as it starts, so it comes at
  // most once a day, and only from 19:00 to 21:00 on a day with no log. It
  // lights the play screen, sounds and buzzes, and never starts under a finger
  // in use.
  void checkCall(const Board &b, const Board &a, uint32_t startMs)
  {
    bool started = presence == Presence::Calling && watch.before != Presence::Calling;
    bool marked = a.world.lastCallYmd != b.world.lastCallYmd;
    check("call-marks-the-day", started == marked, [&] {
      return str("a call %s while the last call went from %d to %d", started ? "started" : "did not start", b.world.lastCallYmd,
                 a.world.lastCallYmd);
    });
    if (!started) { return; }
    watch.calledAt = startMs;
    watch.volumeBefore = watch.volume;
    current.tally[watch.before == Presence::Asleep ? "calls-from-sleep" : "calls-while-awake"] += 1;
    if (thumbDown()) { current.tally["calls-under-a-resting-thumb"] += 1; }
    int today = rtcDay(startMs);
    long second = rtcSecond(startMs);
    const Pet &was = b.pet;
    check("call-rule", today != 0 && a.world.lastCallYmd == today && callHours((int)(second / 3600)) && !loggedOn(was, today), [&] {
      return str("a call marked day %d at %02ld:%02ld on day %d, from %s", a.world.lastCallYmd, second / 3600, second / 60 % 60, today,
                 describe(was).c_str());
    });
    bool finger = fingers(startMs).inUse;
    check("call-rule", screen == Screen::Play && overlay == kOverlayNone && !finger && !holding(held),
          [&] { return str("a call started on screen %d overlay %d, a finger %s, holding part %d", (int)screen, overlay, finger ? "in use" : "up", (int)held.part); });
    check("call-sounds", M5.Speaker.tones > watch.tones && M5.Speaker.isRunning() && M5.Power.vibration > 0, [&] {
      return str("a call started with %u new tones, the amp %s, the motor at %d", M5.Speaker.tones - watch.tones, M5.Speaker.isRunning() ? "on" : "off",
                 M5.Power.vibration);
    });
    check("call-sounds", !M5.Display.panel.asleep && M5.Display.panel.brightness == kLightDay,
          [&] { return str("a call started with the panel %s at backlight %d", M5.Display.panel.asleep ? "asleep" : "awake", M5.Display.panel.brightness); });
  }

  // The sketch reads the touch and the time as a loop starts, and a repaint on
  // waking takes a few ms, so the checks go by the loop's start.
  void checkPresence(const Board &b, const Board &a, uint32_t startMs)
  {
    checkCall(b, a, startMs);
    uint32_t now = startMs;
    Fingers touch = fingers(now);
    bool finger = touch.inUse;
    if (finger || watch.round) { watch.fingerAt = now; }
    // The loop after a touch wake counts the wake as a touch, even when the
    // finger lifted before the sketch read the chip.
    if (watch.woken && now > watch.wokenAt)
    {
      watch.woken = false;
      watch.fingerAt = now;
    }
    uint32_t idle = now - std::max(watch.fingerAt, watch.calledAt);
    bool calling = presence == Presence::Calling;
    check("rounds-hold-presence", !watch.round || presence == Presence::Awake,
          [&] { return str("presence %d after a loop that began with a round of Catch in play", (int)presence); });
    if (presence != watch.before)
    {
      if (presence == Presence::Dim) { current.tally["dims"] += 1; }
      if (presence == Presence::Asleep) { current.tally["sleeps"] += 1; }
      if (watch.before == Presence::Asleep && presence == Presence::Awake) { current.tally["wakes"] += 1; }
    }

    // The board sleeps only once every finger is up, so a resting thumb keeps it dim.
    uint32_t into = now - watch.calledAt;
    bool idleOk = presence == Presence::Awake    ? idle < kDimAfterMs + kLateMs
                  : presence == Presence::Dim    ? idle >= kDimAfterMs && (idle < kSleepAfterMs + kLateMs || touch.any)
                  : presence == Presence::Asleep ? idle >= kSleepAfterMs && !touch.any
                                                 : into < kCallMs + kLateMs;
    check("presence-follows-idle", idleOk, [&] {
      return str("presence %d after %u ms without a touch or a call (the last call started at %u), a finger %s", (int)presence, idle,
                 watch.calledAt, touch.any ? "down" : "up");
    });

    uint8_t level = M5.Display.panel.brightness;
    bool lightOk = presence == Presence::Asleep
                       ? M5.Display.panel.asleep && level == 0 && light == 0
                       : !M5.Display.panel.asleep && level == light && (level == lightFor(presence, false) || level == lightFor(presence, true));
    check("light-follows-presence", lightOk, [&] {
      return str("presence %d with the panel %s at backlight %d, the sketch's light %d", (int)presence, M5.Display.panel.asleep ? "asleep" : "awake", level,
                 light);
    });

    if (calling)
    {
      check("call-goes-quiet", (into < kTuneMs + kLateMs || !M5.Speaker.isRunning()) && (into < kBriefMs || M5.Power.vibration == 0),
            [&] { return str("%u ms into a call the amp is %s and the motor at %d", into, M5.Speaker.isRunning() ? "on" : "off", M5.Power.vibration); });
      check("call-ends-on-log", !loggedOn(a.pet, rtcDay(now)), [&] { return str("a call runs on after a log: %s", describe(a.pet).c_str()); });
    }
    else if (watch.before == Presence::Calling)
    {
      current.tally[finger ? "calls-answered" : "calls-unanswered"] += 1;
      check("call-goes-quiet", !M5.Speaker.isRunning() && M5.Power.vibration == 0 && M5.Speaker.getVolume() == watch.volumeBefore, [&] {
        return str("a call ended with the amp %s, the motor at %d, and volume %d, was %d", M5.Speaker.isRunning() ? "on" : "off", M5.Power.vibration,
                   M5.Speaker.getVolume(), watch.volumeBefore);
      });
    }

    bool mayCall = !finger && (presence == Presence::Awake || presence == Presence::Dim) && (overlay == kOverlayNone || idle >= kDimAfterMs) &&
                   secondsToCall(now) == 0;
    if (!mayCall) { watch.owed = false; }
    else if (!watch.owed)
    {
      watch.owed = true;
      watch.owedSince = now;
    }
    check("call-comes", !watch.owed || now - watch.owedSince <= kCallCheckMs + kLateMs, [&] {
      return str("a call owed since %u ms has not come, on overlay %d with presence %d", watch.owedSince, overlay, (int)presence);
    });

    if (watch.waking)
    {
      check("wake-touch-presses-nothing", ownerId == kNoOwner && !holding(held) && sessionLogs(pet) <= watch.wakeLogs, [&] {
        return str("the touch that woke the board %s and holds part %d, and the session went from %d to %d logs", ownerId == kNoOwner ? "owns nothing" : "owns the touch",
                   (int)held.part, watch.wakeLogs, sessionLogs(pet));
      });
      if (presence != Presence::Asleep && !finger) { watch.waking = false; }
    }

    if (presence != Presence::Asleep && shown.screen == Screen::Play)
    {
      check("bubble-while-calling", shown.play.call.on == calling,
            [&] { return str("the call's bubble %s on screen with presence %d", shown.play.call.on ? "shows" : "is gone", (int)presence); });
      bool lamp = nightHour(sceneHour()) && (gAct == kActTry || gAct == kActClimb);
      check("lamp-on-night-climbs", shown.play.lamp.on == lamp, [&] {
        return str("the headlamp %s at hour %d with act %d", shown.play.lamp.on ? "shows" : "is off", sceneHour(), (int)gAct);
      });
      if (lamp && !watch.lamp) { current.tally["night-climbs"] += 1; }
      watch.lamp = lamp;
      bool night = shown.play.backdrop == kNightPlaces[shown.play.who];
      bool dozing = night && !calling && !levelingUp(paintedAt()) && (gAct == kActIdle || gAct == kActRest);
      check("night-follows-the-clock", night == nightScene() && (!dozing || shown.play.zzz.on), [&] {
        return str("the %s scene shows at hour %d with act %d, Zzz %s", night ? "night" : "day", sceneHour(), (int)gAct, shown.play.zzz.on ? "on" : "off");
      });
    }
    watch.before = presence;
    watch.tones = M5.Speaker.tones;
    watch.volume = M5.Speaker.getVolume();
    watch.round = roundInPlay();
  }

  // On the script's thread, while the board waits for the step.
  void beforeStep(sim::Recorder &rec, const Step &s)
  {
    if (!rec.asleep) { watch.jumpedBack = false; }
    long due = rec.asleep && !watch.jumpedBack ? secondsToCall(millis()) : -1;
    check("sleep-wakes-for-the-call", due < 0 || (rec.sleepLeftMs != sim::Recorder::kNoTimer && rec.sleepLeftMs <= (uint64_t)due * 1000 + kCallWakeLateMs), [&] {
      return str("the board sleeps %lld ms more, and a call is owed in %ld s",
                 rec.sleepLeftMs == sim::Recorder::kNoTimer ? -1ll : (long long)rec.sleepLeftMs, due);
    });
    if (s.kind == Kind::Rtc)
    {
      rec.sleptThrough(s.seconds);
      watch.jumpedBack = watch.jumpedBack || (rec.asleep && s.seconds < 0);
    }
    bool lands = s.kind == Kind::Touch || s.kind == Kind::Slide || (s.kind == Kind::Rest && !thumbDown());
    if (lands && (rec.asleep || presence == Presence::Asleep))
    {
      watch.waking = true;
      watch.wakeLogs = sessionLogs(pet);
      current.tally["wake-touches"] += 1;
    }
    if (lands && rec.asleep)
    {
      watch.woken = true;
      watch.wokenAt = sim::clockMs;
    }
  }


  const char *view(void)
  {
    const char *screens[] = {"none", "play", "cave", "note"};
    const char *overlays[] = {"play", "log", "summary", "clock", "stats", "game"};
    return screen == Screen::Play && overlay >= kOverlayNone && overlay <= kOverlayGame ? overlays[overlay] : screens[(int)screen];
  }

  void arm(int writes, int bootWrites)
  {
    sim::nvsWritesBeforeCut = writes;
    current.armedAt = current.step;
    current.bootWrites = bootWrites;
    current.writesAtArm = sim::nvsWrites;
    current.whole = readback();
    current.tally["cuts-armed"] += 1;
  }

  void wrote(void)
  {
    if (sim::nvsWritesBeforeCut < 0) { return; }
    Board now = memory();
    if (same(readback(), now)) { current.whole = now; }
  }

  [[noreturn]] void reboot(int bootWrites)
  {
    sim::Recorder &rec = *current.rec;
    std::string at = rec.dir + "/" + rec.scenario;
    std::string state = at + ".state";
    sim::saveState(state);
    current.tally["reboots"] += 1;
    FILE *f = fopen((at + ".resume").c_str(), "w");
    if (!f) { perror("resume"); exit(1); }
    fprintf(f, "%u %d\n", rec.earlierBootsMs + sim::clockMs + 1, bootWrites);
    for (const auto &kv : current.tally) { fprintf(f, "%s %d\n", kv.first.c_str(), kv.second); }
    fclose(f);
    rec.setLabel("power-cut");
    fclose(rec.frames);
    fclose(rec.taps);
    fclose(rec.segments);
    if (current.trace) { fclose(current.trace); }
    fflush(stdout);
    std::string secs = std::to_string(seconds);
    std::string next = std::to_string(current.next);
    std::vector<const char *> args = {"sim", "--out", rec.dir.c_str(), "--fuzz-seconds", secs.c_str(), "--resume", state.c_str(), next.c_str()};
    if (!replayPath.empty()) { args.insert(args.end(), {"--fuzz-replay", replayPath.c_str()}); }
    if (rec.fixedStep) { args.push_back("--fixed-step"); }
    if (sim::tickPerRead) { args.push_back("--tick-per-read"); }
    args.push_back(rec.scenario.c_str());
    args.push_back(nullptr);
    execv("/proc/self/exe", (char *const *)args.data());
    perror("reboot");
    exit(1);
  }

  // A clock save only relabels the day, so the boot after a cut inside one
  // loads the pet as the whole save leaves it or as no save would, each up to
  // the day it is labeled with.
  void checkClockCut(const Pet &left)
  {
    const Pet &b = current.before.pet;
    uint32_t now = millis();
    int rtcWas = dayOf(current.rtcBase, current.rtcBaseMs, now);
    current.tally[b.progress.ymd != 0 && b.progress.ymd < rtcWas ? "cuts-mid-clock-save-behind-the-rtc" : "cuts-mid-clock-save"] += 1;
    Pet none = rolledTo(b, rtcWas);
    Pet whole = relabeled(b, rtcDay(now));
    Pet booted = rolledTo(left, rtcDay(now));
    auto keeps = [&](const Pet &want) { return same(relabeled(booted, want.progress.ymd), want); };
    check("cut-keeps-a-whole-clock-save", keeps(none) || keeps(whole), [&] {
      return str("power failed saving the clock from day %d to %d with the pet on day %d, and the next boot loads %s, want %s or %s",
                 rtcWas, rtcDay(now), b.progress.ymd, describe(booted).c_str(), describe(whole).c_str(), describe(none).c_str());
    });
  }

  [[noreturn]] void powerCut(bool booting)
  {
    int landed = (int)(sim::nvsWrites - current.writesAtArm);
    Board left = readback();
    current.tally["cuts"] += 1;
    current.tally[str("cuts-after-%d-writes", landed)] += 1;
    if (sim::nvsWrites > current.writesAtLoop) { current.tally[booting ? "cuts-mid-boot" : "cuts-mid-loop"] += 1; }
    else if (booting) { current.tally["cuts-in-boot"] += 1; }
    check("cut-keeps-a-whole-save", same(left, current.whole), [&] {
      return str("power failed after %d writes since %s, and the next boot loads %s, but the last save NVS held whole was %s", landed,
                 current.armedAt.c_str(), describe(left, current.whole).c_str(), describe(current.whole, left).c_str());
    });
    checkSaved(left.pet, "after the power cut, NVS holds the pet with");
    if (!booting && (M5.Rtc.base != current.rtcBase || M5.Rtc.baseMs != current.rtcBaseMs)) { checkClockCut(left.pet); }
    reboot(booting ? -1 : current.bootWrites);
  }

  // The PLAY sheet's game saves nothing: a loop that starts and ends on the
  // sheet writes NVS only when a documented rule, such as the sheet's pull
  // rolling the day, changed the board. The round keeps the climber in the
  // field, its time within the round, and its scores whole.
  void checkGame(const Board &before, const Board &now)
  {
    if (screen != Screen::Play || overlay != kOverlayGame) { return; }
    if (strcmp(current.view, "game") == 0 && !sim::nvsCut)
    {
      uint64_t writes = sim::nvsWrites - current.writesAtLoop;
      check("game-saves-nothing", writes == 0 || !same(before, now),
            [&] { return str("%llu NVS writes while the game played, and the board did not change", (unsigned long long)writes); });
    }
    int x = climberX(game);
    check("game-in-field", x >= kClimberHalf && x <= kFieldW - kClimberHalf,
          [&] { return str("climber at %d, want %d..%d", x, kClimberHalf, kFieldW - kClimberHalf); });
    check("game-round", game.ms <= kRoundMs && game.over == (game.ms >= kRoundMs),
          [&] { return str("round at %u ms of %u, over %d", game.ms, kRoundMs, game.over); });
    check("game-score", game.score >= 0 && (!game.over || game.best >= game.score),
          [&] { return str("score %d, best %d, over %d", game.score, game.best, game.over); });
    const GameSheet &drawn = shown.play.overlay.game;
    if (shown.screen == Screen::Play && shown.play.overlay.kind == kOverlayGame && drawn.on)
    {
      Rect climber = gameClimberRect(drawn);
      check("game-in-field", inside(climber, kFieldRect),
            [&] { return str("climber drawn at %s, field %s", rectText(climber).c_str(), rectText(kFieldRect).c_str()); });
      Rect gear = gameGearRect(drawn);
      check("game-in-field", rectEmpty(gear) || inside(gear, kFieldRect),
            [&] { return str("gear drawn at %s, field %s", rectText(gear).c_str(), rectText(kFieldRect).c_str()); });
      for (const GameHold &h : drawn.holds)
      {
        check("game-in-field", !h.on || (h.x >= kFieldRect.x && h.x + kHoldSize <= kFieldRect.x + kFieldRect.w),
              [&] { return str("hold drawn at x %d, field %s", h.x, rectText(kFieldRect).c_str()); });
      }
    }
    if (game.over && !current.gameOver) { current.tally["rounds-played"] += 1; }
    current.gameOver = game.over;
  }

  void afterLoop(uint32_t startMs)
  {
    Board now = memory();
    checkState(now);
    // The board stops at a power cut, so what this loop did after it never happened;
    // cut-keeps-a-whole-save and the boot check judge what flash kept.
    if (!sim::nvsCut)
    {
      if (const char *change = checkChange(current.before.pet, now.pet, startMs)) { current.tally[change] += 1; }
      checkPresence(current.before, now, startMs);
    }
    checkGame(current.before, now);
    const char *seen = view();
    if (strcmp(seen, current.view) != 0) { current.tally[std::string("views-") + seen] += 1; }
    // checkClockCut needs the pet and the RTC as this loop found them.
    if (sim::nvsCut) { powerCut(false); }
    current.view = seen;
    current.before = now;
    current.undoBefore = undoTo;
    current.undoSavedBefore = undoSaved;
    current.undoSinceBefore = undoSince;
    current.rtcBase = M5.Rtc.base;
    current.rtcBaseMs = M5.Rtc.baseMs;
    current.sleepDay = 0;
    current.writesAtLoop = sim::nvsWrites;
  }

  // On the board's thread, as lightSleep() stops it mid-loop. That loop ends
  // only after the wake, so a day it caught up to before sleeping counts now.
  // A touch that landed in the last sleep woke the board, so the loop after
  // the wake ends awake, before the board sleeps again.
  void beforeSleep(void)
  {
    current.sleepDay = rtcDay(sim::clockMs);
    if (!dayBehind(pet, current.sleepDay)) { current.behind = false; }
    check("touch-wakes", !watch.woken, [&] {
      return str("the board sleeps again at %u ms, in the loop after a touch landed on it at %u ms, with a finger %s", sim::clockMs, watch.wokenAt,
                 fingers(sim::clockMs).any ? "down" : "up");
    });
  }

  void perform(sim::Recorder &rec, const Step &s)
  {
    if ((s.kind == Kind::Touch || s.kind == Kind::Slide) && thumbDown()) { current.tally["taps-beside-a-resting-thumb"] += 1; }
    if (s.kind == Kind::Touch && s.ms <= 5) { current.tally[rec.asleep ? "taps-of-1-to-5-ms-while-asleep" : "taps-of-1-to-5-ms"] += 1; }
    switch (s.kind)
    {
    case Kind::Wait: rec.run(s.ms); break;
    case Kind::Touch: rec.press({"fuzz", s.x, s.y, sim::kUntimed}, s.ms); break;
    case Kind::Slide: rec.slide({"fuzz", s.x, s.y, sim::kUntimed}, {"fuzz", s.x2, s.y2, sim::kUntimed}, s.ms); break;
    case Kind::Rtc:
      M5.Rtc.base += s.seconds;
      current.rtcBase = M5.Rtc.base;
      current.tally[s.seconds < 0 ? "rtc-jumps-back" : "rtc-jumps"] += 1;
      break;
    case Kind::Cut: arm(s.writes, s.bootWrites); break;
    case Kind::Tilt:
      M5.Imu.lean(s.mg[0], s.mg[1], s.mg[2]);
      current.tally[s.ms > 0 ? "tilts-held-in-the-game" : "tilts"] += 1;
      if (s.ms > 0) { rec.run(s.ms); }
      break;
    // A step list cut short may rest a thumb that already rests, or lift none.
    case Kind::Rest:
      if (thumbDown()) { break; }
      restThumb(s);
      current.tally["thumb-rests"] += 1;
      break;
    case Kind::Lift:
    {
      if (!thumbDown()) { break; }
      uint32_t held = sim::clockMs - current.thumbAt;
      if (held >= kSleepAfterMs) { current.tally["thumb-rests-past-the-sleep-time"] += 1; }
      else if (held >= kDimAfterMs) { current.tally["thumb-rests-past-the-dim-time"] += 1; }
      rec.lift({kThumb, 0, 0, sim::kUntimed});
      break;
    }
    }
  }

  const sim::Scenario *scenario(const std::string &name)
  {
    static sim::Scenario adhoc;
    unsigned seed = 0;
    char tail;
    if (sscanf(name.c_str(), "fuzz-%u%c", &seed, &tail) != 1 || seed == 0) { return nullptr; }
    adhoc = {name, {}, {}, false, CLIMB_BUDDY_UI, seed};
    return &adhoc;
  }

  bool flag(int argc, char **argv, int &i)
  {
    std::string a = argv[i];
    if (a == "--fuzz-seconds" && i + 1 < argc) { seconds = (uint32_t)atoi(argv[++i]); }
    else if (a == "--fuzz-replay" && i + 1 < argc) { replayPath = argv[++i]; }
    else { return false; }
    return true;
  }

  Pet stale(const Pet &m)
  {
    Pet s = {(m.happiness + 50) % 101, {addDays(kRtcDay, -9)}};
    for (const Count &c : kCounts) { s.progress.*c.day = 7; }
    return s;
  }

  void putOldKeys(Preferences &prefs, const Pet &m)
  {
    prefs.putInt("happy", m.happiness);
    prefs.putInt("ymd", m.progress.ymd);
    prefs.putInt("gained", m.progress.gained);
    prefs.putUChar("prot", m.progress.protectedDay);
    for (const Count &c : kCounts) { prefs.putInt(c.key, m.progress.*c.day); }
  }

  void putV1Blob(Preferences &prefs, const Pet &m, uint8_t version)
  {
    SavedV1 blob;
    memset(&blob, 0, sizeof(blob));
    blob.version = version;
    blob.happiness = m.happiness;
    blob.progress = m.progress;
    blob.session = m.session;
    prefs.putBytes("state", &blob, sizeof(blob));
  }

  void putV2Blob(Preferences &prefs, const Board &b, uint8_t version)
  {
    Saved blob;
    memset(&blob, 0, sizeof(blob));
    blob.version = version;
    storePet(blob.pet, b.pet);
    blob.world.lastCallYmd = b.world.lastCallYmd;
    prefs.putBytes("state", &blob, sizeof(blob));
  }

  void seedStart(const Start &s)
  {
    sim::seed({sim::kFirstBoot, 0, s.rtcSet});
    M5.Rtc.voltLow = s.voltLow;
    if (s.character == sim::kFirstBoot && s.save == Save::None) { return; }
    Preferences prefs;
    prefs.begin("climb-buddy", false);
    if (s.character != sim::kFirstBoot) { prefs.putInt("character", s.character); }
    const Pet &old = s.saved.pet;
    Board foreign = {};
    foreign.pet = stale(old);
    switch (s.save)
    {
    case Save::None: break;
    case Save::OldKeys: putOldKeys(prefs, old); break;
    case Save::V1Blob: putV1Blob(prefs, old, 1); break;
    case Save::V1BlobOverOldKeys:
      putOldKeys(prefs, stale(old));
      putV1Blob(prefs, old, 1);
      break;
    case Save::ForeignV1BlobOverOldKeys:
      putOldKeys(prefs, old);
      putV1Blob(prefs, stale(old), kSaveVersion + 1);
      break;
    case Save::V2: putV2Blob(prefs, s.saved, kSaveVersion); break;
    case Save::V2OverOldKeys:
      putOldKeys(prefs, stale(old));
      putV2Blob(prefs, s.saved, kSaveVersion);
      break;
    case Save::ForeignV2BlobOverOldKeys:
      putOldKeys(prefs, old);
      putV2Blob(prefs, foreign, kSaveVersion + 1);
      break;
    }
    prefs.end();
  }

  // The pet starts new. A version 2 save fills in the pet and the world, and
  // an older save some of the pet. An older save's logged day counts as if
  // this firmware had logged it: the pet had that day, and it is one logged
  // day, a streak of 1, the day's points this week, and its counts in the totals.
  Board loads(const Start &s)
  {
    Board b = s.save == Save::V2 || s.save == Save::V2OverOldKeys ? s.saved : freshBoard();
    b.climber = s.character;
    if (s.save == Save::None || s.save == Save::V2 || s.save == Save::V2OverOldKeys) { return b; }
    Pet &p = b.pet;
    const Pet &old = s.saved.pet;
    p.happiness = old.happiness;
    p.progress = old.progress;
    if (s.save == Save::V1Blob || s.save == Save::V1BlobOverOldKeys) { p.session = old.session; }
    if (!p.progress.protectedDay) { return b; }
    if (p.progress.ymd != 0) { p = relabeled(p, p.progress.ymd); }
    p.growth.loggedDays = 1;
    p.growth.stage = stageAt(1);
    p.stats.streak = p.stats.bestStreak = 1;
    p.stats.weekGain = p.stats.bestWeek = p.progress.gained;
    p.stats.totalAttempts = p.progress.attempts;
    p.stats.totalSends = p.progress.sends;
    for (const Count &c : kCounts) { p.stats.totalLogs += p.progress.*c.day; }
    return b;
  }

  struct Boot
  {
    std::string from;
    Board loaded;
    int character;
    bool clockOk;
  };

  Boot seededBoot(const Start &s)
  {
    current.tally[std::string("starts-") + kSaveNames[(int)s.save]] += 1;
    std::string from = str("%s%s%s", kSaveNames[(int)s.save], s.rtcSet ? "" : ", RTC never set", s.voltLow ? ", RTC voltage low" : "");
    return {from, loads(s), s.character, s.rtcSet && !s.voltLow};
  }

  Boot resumedBoot(const std::string &resume)
  {
    sim::loadState(resume);
    std::string carried = current.rec->dir + "/" + current.rec->scenario + ".resume";
    FILE *f = fopen(carried.c_str(), "r");
    int bootWrites = -1;
    if (!f || fscanf(f, "%u %d", &current.rec->earlierBootsMs, &bootWrites) != 2) { fprintf(stderr, "cannot read %s\n", carried.c_str()); exit(2); }
    char name[96];
    for (int n; fscanf(f, "%95s %d", name, &n) == 2;) { current.tally[name] = n; }
    fclose(f);
    current.step = "the boot after a power cut";
    if (bootWrites >= 0) { arm(bootWrites, -1); }
    return {"what NVS kept at the power cut", readback(), savedCharacter(), rtcDay(millis()) != 0 && !M5.Rtc.voltLow};
  }

  // The first boot shows no climber until one is confirmed, so the pet waits for one.
  void checkBoot(const Boot &b)
  {
    const Pet &loaded = b.loaded.pet;
    Board want = b.loaded;
    if (b.clockOk && b.character != sim::kFirstBoot) { want.pet = rolledTo(loaded, rtcDay(millis())); }
    if (!same(want, b.loaded)) { current.tally[relabels(loaded, want.pet.progress.ymd) ? "boots-that-relabel" : "boots-that-roll"] += 1; }
    Board now = memory();
    bool climber = b.character == sim::kFirstBoot ? screen == Screen::CaveGrid : characterIndex == b.character;
    check("boot-restores-save", same(now, want) && climber, [&] {
      return str("booting from %s left %s with climber %d on screen %d, want %s with climber %d", b.from.c_str(), describe(now, want).c_str(),
                 characterIndex, (int)screen, describe(want, now).c_str(), b.character);
    });
    check("need-clock-at-boot", needClock == !b.clockOk,
          [&] { return str("needClock %d booting from %s with the RTC %s", needClock, b.from.c_str(), b.clockOk ? "set" : "unset or voltage-low"); });
    if (!b.clockOk) { current.tally["boots-needing-the-clock"] += 1; }
  }

  int run(sim::Recorder &rec, uint32_t seed, const std::string &resume, size_t from)
  {
    Plan p = replayPath.empty() ? plan(seed) : load(replayPath);
    rec.timerPpm = p.start.timerPpm;
    current.seed = seed;
    current.rec = &rec;
    current.next = from;
    // A replay's step list is its input, and --out may be the folder it came from.
    if (replayPath.empty())
    {
      current.trace = fopen((rec.dir + "/" + rec.scenario + ".steps").c_str(), resume.empty() ? "w" : "a");
      if (!current.trace) { perror("steps"); return 1; }
      if (resume.empty()) { fprintf(current.trace, "%s\n", text(p.start).c_str()); }
    }
    if (const char *skip = getenv("SIM_FUZZ_IGNORE"))
    {
      std::stringstream names(skip);
      std::string name;
      while (std::getline(names, name, ',')) { current.ignored.push_back(name); }
    }
    if (resume.empty()) { seedStart(p.start); }
    Boot b = resume.empty() ? seededBoot(p.start) : resumedBoot(resume);
    sim::nvsWrote = wrote;
    current.writesAtLoop = sim::nvsWrites;
    M5.begin();
    // A thumb resting on the bezel stays there through a power cut.
    if (const Step *thumb = resume.empty() ? nullptr : thumbBefore(p.steps, from)) { restThumb(*thumb); }
    rec.boot();
    current.before = memory();
    current.view = view();
    checkBoot(b);
    checkState(current.before);
    if (sim::nvsCut) { powerCut(true); }
    current.writesAtLoop = sim::nvsWrites;
    current.undoBefore = undoTo;
    current.rtcBase = M5.Rtc.base;
    current.rtcBaseMs = M5.Rtc.baseMs;
    rec.afterLoop = afterLoop;
    rec.beforeSleep = beforeSleep;
    int lastX = 0, lastY = 0;
    for (size_t i = from; i < p.steps.size(); ++i)
    {
      Step s = resolve(p.steps[i], lastX, lastY);
      current.next = i + 1;
      current.step = str("step %zu (%s)", i, text(s).c_str());
      if (current.trace)
      {
        fprintf(current.trace, "%s\n", text(s).c_str());
        fflush(current.trace);
      }
      rec.setLabel(("step-" + std::to_string(i)).c_str());
      if (s.kind == Kind::Touch && needClock && overlay == kOverlayClock && inRect(clockControlRect(ClockControl::Cancel), s.x, s.y))
      {
        current.tally["cancels-while-the-clock-is-required"] += 1;
      }
      beforeStep(rec, s);
      perform(rec, s);
    }
    rec.setLabel("end");
    if (current.trace) { fclose(current.trace); }
    FILE *f = fopen((rec.dir + "/fuzz.txt").c_str(), "a");
    if (!f) { perror("fuzz.txt"); return 1; }
    fprintf(f, "%s device_ms=%u steps=%zu", rec.scenario.c_str(), rec.earlierBootsMs + sim::clockMs, p.steps.size());
    for (const auto &kv : current.tally) { fprintf(f, " %s=%d", kv.first.c_str(), kv.second); }
    fprintf(f, "\n");
    fclose(f);
    return 0;
  }
}
