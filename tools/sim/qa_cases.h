// The acceptance cases tools/sim/qa.py runs, one per behavior the README's "How to use this version" documents.

std::vector<Action> join(std::initializer_list<std::vector<Action>> parts)
{
  std::vector<Action> all;
  for (const std::vector<Action> &part : parts) { all.insert(all.end(), part.begin(), part.end()); }
  return all;
}

std::vector<Scenario> qaCases(void)
{
  const Seed newBoard = {kFirstBoot, 50, false};
  const Seed clockOnly = {kFirstBoot, 50, true};
  const Seed kip = {1, 50, true};
  const Seed dusty = {0, 50, true};
  const Seed kipAt20 = {1, 20, true};
  const Seed kipBeforeWrap = {1, 50, true, 0, 0u - 10000u};

  const std::vector<Action> toNote = {wait(500), tap("select.kip"), wait(500)};
  const std::vector<Action> toClock = join({toNote, {tap("info.confirm"), wait(500)}});
  const std::vector<Action> firstBoot = join({toClock, {tap("clock.save"), wait(500)}});
  const std::vector<Action> openLog = {tap("log"), wait(300)};
  const std::vector<Action> openSummary = {tap("log"), wait(300), tap("log.end"), wait(300)};
  const std::vector<Action> openClock = {tap("log"), wait(300), tap("log.clock"), wait(300)};
  const std::vector<Action> openCave = {hold("scene-right", 700), wait(300)};
  const std::vector<Action> sendFourTimes = {
    wait(500), tap("send"), wait(300), tap("send"), wait(300), tap("send"), wait(300), tap("send"), wait(300),
  };
  const std::vector<Action> reach38 = {
    wait(500), tap("send"), wait(300), tap("send"), wait(300), tap("send"), wait(300),
    tap("attempt"), wait(300), tap("attempt"), wait(300), tap("attempt"), wait(300), tap("attempt"), wait(300),
  };
  const std::vector<Action> sessionLogs = {
    wait(500), tap("attempt"), wait(300), tap("attempt"), wait(300), tap("send"), wait(300),
    tap("log"), wait(300), tap("log.warmup"), wait(300), tap("log"), wait(300), tap("log.rest"), wait(1000),
  };
  const std::vector<Action> nextDay = {setRtc(2026, 12, 5, 9, 0), reboot(), wait(500)};
  const std::vector<Action> undoDoesNothing = {
    expectNoText("UNDO"), tap("undo"), wait(300), expectText("HAPPY 60"), expectNvs("happy", 60),
  };

  return {
    {"first-boot-opens-the-cave", newBoard, {
      wait(500), expectText("CHOOSE CLIMBER"), expectText("DUSTY KIP CRAGGY MOMO"), expectNoText("BACK"), expectNoText("HAPPY"),
    }},
    {"tapping-a-climber-opens-its-note", newBoard, join({toNote, {
      expectText("KIP"), expectText("THE GOAT"), expectText("BACK CONFIRM"),
    }})},
    {"note-back-returns-to-the-cave", newBoard, join({toNote, {
      tap("info.back"), wait(500), expectText("CHOOSE CLIMBER"), expectText("DUSTY KIP CRAGGY MOMO"), expectNoText("CONFIRM"),
    }})},
    {"confirm-asks-for-the-clock-when-it-was-never-set", newBoard, join({toClock, {
      expectText("MONTH HOUR"), expectText("CANCEL SAVE"), expectNoText("CHOOSE CLIMBER"), expectNvs("character", 1),
    }})},
    {"saving-the-first-clock-starts-play", newBoard, join({toClock, {
      tap("clock.hour+"), wait(300), expectText("DEC 1"),
      tap("clock.save"), wait(500), expectText("HAPPY 50 DEC 4 1:00 PM Kip"), expectText("ATTEMPT LOG SEND"), expectNoText("SAVE"),
    }})},
    {"a-later-boot-skips-the-cave-and-the-clock", newBoard, join({firstBoot, {
      reboot(), wait(500), expectText("HAPPY 50 DEC 4 12:00 PM Kip"), expectNoText("CHOOSE CLIMBER"), expectNoText("SAVE"),
    }})},
    {"a-later-boot-asks-only-for-the-clock", newBoard, join({toClock, {
      reboot(), wait(500), expectText("CANCEL SAVE"), expectNoText("CHOOSE CLIMBER"),
      tap("clock.save"), wait(500), expectText("HAPPY 50 DEC 4 12:00 PM Kip"),
    }})},
    {"a-later-boot-asks-only-for-the-climber", clockOnly, {
      wait(500), expectText("CHOOSE CLIMBER"), tap("select.kip"), wait(500), tap("info.confirm"), wait(500),
      expectText("HAPPY 50 DEC 4 3:05 PM Kip"), expectNoText("SAVE"),
    }},
  };
}
