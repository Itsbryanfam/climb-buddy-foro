// The acceptance cases tools/sim/qa.py runs, one per behavior the README's "How to use this version" documents.

std::vector<Action> join(std::initializer_list<std::vector<Action>> parts)
{
  std::vector<Action> all;
  for (const std::vector<Action> &part : parts) { all.insert(all.end(), part.begin(), part.end()); }
  return all;
}

// Which slot the FT6336U gives a second finger is not documented.
std::vector<Scenario> inEitherSlotOrder(std::initializer_list<Scenario> cases)
{
  std::vector<Scenario> all;
  for (Scenario c : cases)
  {
    all.push_back(c);
    c.name += "-newer-finger-first";
    c.newerFingerFirst = true;
    all.push_back(c);
  }
  return all;
}

// Version 1 saved one pet, the climber's.
std::vector<uint8_t> v1Save(const Pet &p)
{
  SavedV1 blob;
  memset(&blob, 0, sizeof(blob));
  blob.version = 1;
  blob.happiness = p.happiness;
  blob.progress = p.progress;
  blob.session = p.session;
  return bytesOf(&blob, sizeof(blob));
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

  std::vector<Scenario> cases = {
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
      expectText("MONTH HOUR"), expectText("SAVE"), expectDimmedText("CANCEL"), expectNoText("CHOOSE CLIMBER"), expectNvs("character", 1),
    }})},
    {"saving-the-first-clock-starts-play", newBoard, join({toClock, {
      tap("clock.hour+"), wait(300), expectText("DEC 1"),
      tap("clock.save"), wait(500), expectText("HAPPY 50 DEC 4 1:00 PM Kip"), expectText("ATTEMPT LOG SEND"), expectNoText("SAVE"),
    }})},
    {"a-later-boot-skips-the-cave-and-the-clock", newBoard, join({firstBoot, {
      reboot(), wait(500), expectText("HAPPY 50 DEC 4 12:00 PM Kip"), expectNoText("CHOOSE CLIMBER"), expectNoText("SAVE"),
    }})},
    {"a-later-boot-asks-only-for-the-clock", newBoard, join({toClock, {
      reboot(), wait(500), expectText("SAVE"), expectDimmedText("CANCEL"), expectNoText("CHOOSE CLIMBER"),
      tap("clock.save"), wait(500), expectText("HAPPY 50 DEC 4 12:00 PM Kip"),
    }})},
    {"a-later-boot-asks-only-for-the-climber", clockOnly, {
      wait(500), expectText("CHOOSE CLIMBER"), tap("select.kip"), wait(500), tap("info.confirm"), wait(500),
      expectText("HAPPY 50 DEC 4 3:05 PM Kip"), expectNoText("SAVE"),
    }},
    {"top-bar-shows-happiness-time-and-name", kip, {
      wait(500), expectText("HAPPY 50 DEC 4 3:05 PM Kip"),
    }},
    {"attempt-adds-2", kip, {
      wait(500), tap("attempt"), wait(300), expectText("+2"), expectText("HAPPY 52"), expectNvs("happy", 52), expectNvs("dA", 1),
    }},
    {"send-adds-10", kip, {
      wait(500), tap("send"), wait(300), expectText("+10"), expectText("HAPPY 60"), expectNvs("happy", 60), expectNvs("dS", 1),
    }},
    {"buttons-act-when-the-finger-lifts", kip, {
      wait(500), hold("attempt", 300), expectText("HAPPY 50"), wait(300), expectText("HAPPY 52"),
    }},
    {"sliding-off-before-lifting-cancels", kip, join({{
      wait(500), slide("attempt", "send"), wait(300), expectText("HAPPY 50"), expectNvs("happy", 50),
    }, openLog, {
      slide("log.training", "log.rest"), wait(300), expectText("CLOSE"), expectText("TODAY +0/40"), expectText("HAPPY 50"),
    }})},
    {"log-sheet-shows-four-tiles-with-their-points", kip, join({{wait(500)}, openLog, {
      expectText("LOG"), expectText("WARM-UP TRAINING"), expectText("+3 +5"), expectText("ENDURANCE REST"), expectText("+5 +4"),
      expectText("CLIMBER CLOCK"), expectText("TODAY +0/40 SESSION"),
    }})},
    {"log-tiles-add-their-points", kip, join({{wait(500)}, openLog, {
      tap("log.warmup"), wait(300), expectText("+3"), expectText("HAPPY 53"), expectNvs("dW", 1),
    }, openLog, {
      tap("log.training"), wait(300), expectText("+5"), expectText("HAPPY 58"), expectNvs("dT", 1),
    }, openLog, {
      tap("log.endurance"), wait(300), expectText("+5"), expectText("HAPPY 63"), expectNvs("dE", 1),
    }, openLog, {
      tap("log.rest"), wait(300), expectText("+4"), expectText("HAPPY 67"), expectNvs("dR", 1), wait(1000),
    }, openLog, {
      expectText("TODAY +17/40"),
    }})},
    {"log-sheet-dims-attempt-and-send-and-they-do-nothing", kip, join({{wait(500)}, openLog, {
      expectText("CLOSE"), expectDimmedText("ATTEMPT"), expectDimmedText("SEND"),
      tap("attempt"), wait(300), tap("send"), wait(300), expectText("TODAY +0/40"), expectText("HAPPY 50"), expectNvs("happy", 50),
      tap("log.done"), wait(300), expectText("ATTEMPT LOG SEND"),
    }})},
    {"session-shows-counts-and-todays-gain", kip, join({sessionLogs, openSummary, {
      expectText("Session"), expectText("Attempts 2"), expectText("Sends 1"), expectText("Warm-ups 1"), expectText("Training 0"),
      expectText("Endurance 0"), expectText("Rest 1"), expectText("Today +21"), expectText("DEC 4 2026  3:05 PM"),
    }})},
    {"closing-the-summary-resets-the-session-and-keeps-the-day", kip, join({sessionLogs, openSummary, {
      tap("summary.close"), wait(300), expectNoText("Session"),
    }, openSummary, {
      expectText("Attempts 0"), expectText("Sends 0"), expectText("Warm-ups 0"), expectText("Rest 0"), expectText("Today +21"), expectDimmedText("ATTEMPT LOG SEND"),
      tap("summary.close"), wait(300),
    }, openLog, {
      expectText("TODAY +21/40"), expectNvs("dA", 2), expectNvs("dS", 1), expectNvs("dW", 1), expectNvs("dR", 1), expectNvs("gained", 21),
    }})},
    {"climber-tile-opens-the-cave", kip, join({{wait(500)}, openLog, {
      tap("log.change"), wait(500), expectText("CHOOSE CLIMBER"), expectText("BACK"),
    }})},
    {"clock-tile-opens-with-the-current-time", kip, join({{
      wait(500), setRtc(2025, 3, 9, 7, 42), wait(700), expectText("HAPPY 50 MAR 9 7:42 AM Kip"),
    }, openClock, {
      expectText("MAR 7"), expectText("9 42"), expectText("2025 AM"), expectText("CANCEL SAVE"), expectDimmedText("ATTEMPT LOG SEND"),
      tap("attempt"), wait(300), expectText("MONTH HOUR"), expectNvs("dA", 0),
    }})},
    {"logging-adds-at-most-40-a-day-then-shows-max", kipAt20, join({sendFourTimes, {
      expectText("HAPPY 60"), wait(1000),
    }, openLog, {
      expectText("TODAY +40/40"), tap("log.done"), wait(300),
      tap("attempt"), wait(300), expectText("MAX"), expectText("HAPPY 60"), expectNvs("happy", 60), expectNvs("gained", 40),
    }})},
    {"a-log-floats-only-the-points-it-earned", kipAt20, join({reach38, {
      expectText("HAPPY 58"), tap("send"), wait(300), expectText("+2"), expectNoText("+10"), expectText("HAPPY 60"),
    }})},
    {"today-turns-gold-at-the-cap", kipAt20, join({reach38, {wait(1000)}, openLog, {
      expectText("TODAY +38/40"), expectPixel(200, 40, 236, 236, 226), tap("log.done"), wait(300),
      tap("attempt"), wait(1000),
    }, openLog, {
      expectText("TODAY +40/40"), expectPixel(200, 40, 255, 214, 120),
    }})},
    {"the-meter-never-goes-past-100", {1, 95, true}, {
      wait(500), tap("send"), wait(300), expectText("+5"), expectNoText("+10"), expectText("HAPPY 100"), expectNvs("happy", 100), expectNvs("gained", 5),
      wait(1000), tap("attempt"), wait(300), expectText("MAX"), expectText("HAPPY 100"), expectNvs("happy", 100), expectNvs("gained", 5),
    }},
    {"meter-is-blue-at-30", {1, 30, true}, {wait(500), expectText("HAPPY 30"), expectPixel(50, 10, 110, 140, 200)}},
    {"meter-is-amber-at-31", {1, 31, true}, {wait(500), expectText("HAPPY 31"), expectPixel(50, 10, 240, 180, 60)}},
    {"meter-is-amber-at-60", {1, 60, true}, {wait(500), expectText("HAPPY 60"), expectPixel(50, 10, 240, 180, 60)}},
    {"meter-is-red-at-61", {1, 61, true}, {wait(500), expectText("HAPPY 61"), expectPixel(50, 10, 232, 72, 96)}},
    {"a-day-with-nothing-logged-drops-10", kip, join({{wait(500)}, nextDay, {
      expectText("HAPPY 40 DEC 5 9:00 AM Kip"), expectNvs("happy", 40),
    }})},
    {"a-logged-rest-protects-the-day", kip, join({{wait(500)}, openLog, {
      tap("log.rest"), wait(300), expectText("HAPPY 54"),
    }, nextDay, {
      expectText("HAPPY 54 DEC 5 9:00 AM Kip"), expectNvs("happy", 54),
    }})},
    {"any-log-protects-the-day", kip, join({{wait(500), tap("attempt"), wait(300)}, nextDay, {
      expectText("HAPPY 52 DEC 5 9:00 AM Kip"), expectNvs("happy", 52),
    }})},
    {"a-new-day-starts-today-at-0", kip, join({{wait(500), tap("attempt"), wait(300)}, nextDay, openLog, {
      expectText("TODAY +0/40"), expectNvs("gained", 0), expectNvs("dA", 0),
    }})},
    {"every-empty-day-in-a-gap-drops-10", kip, {
      wait(500), setRtc(2026, 12, 7, 9, 0), reboot(), wait(500), expectText("HAPPY 20 DEC 7 9:00 AM Kip"), expectNvs("happy", 20),
    }},
    {"a-gap-after-a-logged-day-drops-10-per-empty-day", kip, {
      wait(500), tap("attempt"), wait(300), setRtc(2026, 12, 7, 9, 0), reboot(), wait(500),
      expectText("HAPPY 32 DEC 7 9:00 AM Kip"), expectNvs("happy", 32),
    }},
    {"happiness-stops-at-0", {1, 15, true}, {
      wait(500), setRtc(2026, 12, 6, 9, 0), reboot(), wait(500), expectText("HAPPY 0"), expectNvs("happy", 0),
    }},
    {"undo-takes-back-the-last-log", kip, join({{
      wait(500), tap("send"), wait(300), expectText("UNDO"), expectText("HAPPY 60"), wait(1000),
      tap("undo"), wait(300), expectText("UNDONE"), expectText("HAPPY 50"), expectNoText("UNDO"),
      expectNvs("happy", 50), expectNvs("dS", 0), expectNvs("gained", 0), wait(1000),
    }, openLog, {
      expectText("TODAY +0/40"), tap("log.end"), wait(300), expectText("Sends 0"),
    }})},
    {"undo-is-gone-after-5-seconds", kip, join({{
      wait(500), tap("send"), wait(4700), expectText("UNDO"), wait(500),
    }, undoDoesNothing})},
    {"only-the-last-log-can-be-undone", kip, {
      wait(500), tap("attempt"), wait(300), tap("send"), wait(300), tap("undo"), wait(300), expectText("HAPPY 52"), expectNoText("UNDO"),
      tap("undo"), wait(300), expectText("HAPPY 52"), expectNvs("happy", 52), expectNvs("dA", 1),
    }},
    {"opening-the-log-sheet-ends-undo", kip, join({{wait(500), tap("send"), wait(300)}, openLog, {
      tap("log.done"), wait(300),
    }, undoDoesNothing})},
    {"opening-the-summary-ends-undo", kip, join({{wait(500), tap("send"), wait(300)}, openSummary, {
      tap("summary.close"), wait(300),
    }, undoDoesNothing})},
    {"opening-the-clock-ends-undo", kip, join({{wait(500), tap("send"), wait(300)}, openClock, {
      tap("clock.cancel"), wait(300),
    }, undoDoesNothing})},
    {"opening-the-cave-ends-undo", kip, join({{wait(500), tap("send"), wait(300)}, openCave, {
      tap("select.back"), wait(300),
    }, undoDoesNothing})},
    {"petting-floats-two-hearts-and-changes-no-number", dusty, {
      wait(1000), tap("pet.dusty"), wait(100), expectColorIn(104, 96, 17, 22, 240, 80, 110), expectColorIn(121, 96, 17, 22, 240, 80, 110),
      expectText("HAPPY 50"), expectNoText("UNDO"), expectNvs("happy", 50), wait(1500), expectText("HAPPY 50"),
    }},
    {"taps-elsewhere-in-the-scene-do-nothing", dusty, {
      wait(1000), tap("scene-left"), wait(300), expectText("HAPPY 50"), expectNoText("UNDO"), expectNvs("happy", 50),
    }},
    {"holding-opens-the-cave", kip, join({{wait(500)}, openCave, {
      expectText("CHOOSE CLIMBER"), expectText("BACK"),
    }})},
    {"a-hold-does-not-press-the-button-under-it", kip, {
      wait(500), hold("attempt", 700), wait(300), expectText("CHOOSE CLIMBER"),
      tap("select.back"), wait(300), expectText("HAPPY 50"), expectNvs("happy", 50),
    }},
    {"cave-back-keeps-the-climber", kip, join({{wait(500)}, openCave, {
      tap("select.craggy"), wait(500), expectText("CRAGGY"), tap("info.back"), wait(500), tap("select.back"), wait(500),
      expectText("HAPPY 50 DEC 4 3:05 PM Kip"), expectNvs("character", 1),
    }})},
    {"clock-minute-wraps-from-59-to-0", kip, join({{wait(500), setRtc(2026, 12, 4, 15, 59), wait(700)}, openClock, {
      expectText("4 59"), tap("clock.min+"), wait(300), expectText("4 00"), expectText("DEC 3"),
      tap("clock.min-"), wait(300), expectText("4 59"),
    }})},
    {"clock-hour-wraps-from-12-to-1", kip, join({{wait(500), setRtc(2026, 12, 4, 12, 30), wait(700)}, openClock, {
      expectText("DEC 12"), expectText("2026 PM"), tap("clock.hour+"), wait(300), expectText("DEC 1"), expectText("2026 PM"),
      tap("clock.hour-"), wait(300), expectText("DEC 12"), expectText("2026 PM"),
    }})},
    {"clock-am-pm-flips", kip, join({{wait(500)}, openClock, {
      expectText("2026 PM"), tap("clock.ampm+"), wait(300), expectText("2026 AM"), expectText("DEC 3"),
      tap("clock.ampm-"), wait(300), expectText("2026 PM"),
    }})},
    {"clock-has-no-feb-29-in-a-non-leap-year", kip, join({{wait(500), setRtc(2028, 2, 29, 10, 0), wait(700)}, openClock, {
      expectText("FEB 10"), expectText("29 00"), tap("clock.year+"), wait(300), expectText("2029 AM"), expectText("28 00"),
      tap("clock.day+"), wait(300), expectText("1 00"), tap("clock.day-"), wait(300), expectText("28 00"),
    }})},
    {"holding-a-clock-button-keeps-stepping", kip, join({{wait(500)}, openClock, {
      expectText("4 05"), hold("clock.min+", 1500), wait(300), expectNoText("4 05"), expectNoText("4 06"), expectNoText("4 07"),
    }})},
    {"clock-cancel-leaves-the-old-time", kip, join({{wait(500)}, openClock, {
      tap("clock.min+"), wait(300), tap("clock.hour+"), wait(300), expectText("4 06"), expectText("DEC 4"),
      tap("clock.cancel"), wait(30), expectText("HAPPY 50 DEC 4 3:05 PM Kip"), wait(700), expectText("HAPPY 50 DEC 4 3:05 PM Kip"),
    }, openClock, {
      expectText("4 05"), expectText("DEC 3"),
    }})},
    {"cancel-does-nothing-on-a-clock-never-set", newBoard, join({toClock, {
      tap("clock.min+"), wait(300), tap("clock.hour+"), wait(300), expectText("4 01"), expectText("DEC 1"),
      tap("clock.cancel"), wait(1500), expectText("MONTH HOUR"), expectText("4 01"), expectText("DEC 1"), expectDimmedText("CANCEL"),
      reboot(), wait(500), expectText("SAVE"), expectDimmedText("CANCEL"), expectText("4 00"), expectText("DEC 12"),
    }})},
    {"a-long-press-on-a-bezel-circle-does-nothing", kip, {
      wait(500), hold("bezel.left", 700), wait(300), expectText("HAPPY 50"), expectNvs("dA", 0), expectNoText("CHOOSE CLIMBER"),
    }},
    {"a-long-press-on-the-bezel-under-the-log-sheet-does-nothing", kip, join({{wait(500)}, openLog, {
      hold("bezel.middle", 700), wait(300), expectText("CLOSE"), expectText("TODAY +0/40"),
    }})},
    {"a-drained-clock-battery-asks-for-the-clock-from-the-last-saved-day", kip, {
      wait(500), setRtc(2085, 7, 19, 14, 22), drainClockBattery(), reboot(), wait(500),
      expectText("MONTH HOUR"), expectText("DEC 12"), expectText("4 00"), expectText("2026 PM"),
      expectText("SAVE"), expectDimmedText("CANCEL"), expectNoText("CHOOSE CLIMBER"),
      tap("clock.save"), wait(700), expectText("HAPPY 50 DEC 4 12:00 PM Kip"),
      reboot(), wait(500), expectText("HAPPY 50 DEC 4 12:00 PM Kip"), expectNoText("SAVE"),
    }},
    {"a-clock-flagged-while-running-changes-nothing", kip, {
      wait(500), setRtc(2026, 12, 10, 9, 0), drainClockBattery(), wait(1500),
      expectText("HAPPY 50 DEC 4 3:05 PM Kip"), expectNvs("ymd", 20261204), expectNvs("happy", 50),
    }},
    {"undo-tapped-just-after-midnight-does-nothing", kip, {
      wait(500), tap("send"), wait(300), expectText("HAPPY 60"), expectText("UNDO"),
      setRtc(2026, 12, 5, 0, 0), tap("undo"), wait(1000),
      expectNoText("UNDONE"), expectText("HAPPY 60 DEC 5 12:00 AM Kip"), expectNvs("ymd", 20261205), expectNvs("happy", 60),
    }},
    {"undo-ends-at-midnight", kip, {
      wait(500), setRtc(2026, 12, 4, 23, 59), wait(57000), tap("send"), wait(4000),
      expectText("HAPPY 60 DEC 5 12:00 AM Kip"), expectNoText("UNDO"), tap("undo"), wait(300),
      expectNoText("UNDONE"), expectText("HAPPY 60"), expectNvs("ymd", 20261205), expectNvs("happy", 60),
    }},
    {"a-save-writes-one-blob-and-no-separate-keys", newBoard, join({firstBoot, {
      tap("attempt"), wait(300), expectText("HAPPY 52"), expectNvs("dA", 1),
      expectStored("state", true), expectStored("character", true), expectStored("happy", false), expectStored("ymd", false),
      expectStored("gained", false), expectStored("prot", false), expectStored("dA", false), expectStored("dR", false),
    }})},
    {"an-old-save-loads-every-field-and-moves-to-the-blob", kip, join({{
      wait(500), eraseStored("state"),
      storeInt("happy", 70), storeInt("ymd", 20261204), storeInt("gained", 9), storeUChar("prot", 1),
      storeInt("dA", 1), storeInt("dS", 0), storeInt("dW", 1), storeInt("dT", 0), storeInt("dE", 0), storeInt("dR", 1),
      reboot(), wait(500), expectText("HAPPY 70 DEC 4 3:05 PM Kip"), expectStored("state", true),
      eraseStored("happy"), eraseStored("ymd"), eraseStored("gained"), eraseStored("prot"), eraseStored("dA"),
      eraseStored("dS"), eraseStored("dW"), eraseStored("dT"), eraseStored("dE"), eraseStored("dR"),
      reboot(), wait(500), expectText("HAPPY 70 DEC 4 3:05 PM Kip"),
      expectNvs("gained", 9), expectNvs("prot", 1), expectNvs("dA", 1), expectNvs("dW", 1), expectNvs("dR", 1),
    }, openLog, {
      expectText("TODAY +9/40"), tap("log.done"), wait(300),
      setRtc(2026, 12, 5, 9, 0), wait(1000), expectText("HAPPY 70 DEC 5 9:00 AM Kip"),
    }})},
    {"saving-a-later-date-moves-today-there-without-decay", kip, join({{
      wait(500), tap("attempt"), wait(300), tap("send"), wait(300), expectText("HAPPY 62"),
    }, openClock, {
      tap("clock.day+"), wait(300), tap("clock.save"), wait(700), expectText("HAPPY 62 DEC 5 3:05 PM Kip"),
      expectNvs("ymd", 20261205), expectNvs("gained", 12), expectNvs("prot", 1), expectNvs("dA", 1), expectNvs("dS", 1),
    }, openLog, {
      expectText("TODAY +12/40"),
    }})},
    {"an-rtc-behind-the-saved-day-relabels-it-then-rolls-on", kip, {
      wait(500), tap("attempt"), wait(300), expectText("HAPPY 52"),
      setRtc(2026, 12, 2, 9, 0), wait(1000), expectText("HAPPY 52 DEC 2 9:00 AM Kip"),
      expectNvs("ymd", 20261202), expectNvs("gained", 2), expectNvs("prot", 1),
      setRtc(2026, 12, 3, 9, 0), wait(1000), expectText("HAPPY 52 DEC 3 9:00 AM Kip"),
      expectNvs("ymd", 20261203), expectNvs("gained", 0), expectNvs("dA", 0),
    }},
    {"a-power-cut-while-saving-a-later-clock-costs-nothing", kip, join({{wait(500)}, openClock, {
      tap("clock.day+"), wait(300), cutPowerBeforeNextWrite(), tap("clock.save"), wait(300), reboot(), wait(500),
      expectText("HAPPY 50"), expectNvs("happy", 50),
    }})},
    {"a-power-cut-while-saving-an-earlier-clock-costs-nothing", kip, join({{wait(500)}, openClock, {
      tap("clock.day-"), wait(300), cutPowerBeforeNextWrite(), tap("clock.save"), wait(300), reboot(), wait(500),
      expectText("HAPPY 50 DEC 3"), expectNvs("happy", 50), expectNvs("ymd", 20261203),
    }})},
    // The sheet holds off the RTC's reads, so two days pass on the RTC while
    // the pet stays on DEC 4, and the day saved lies between the two.
    {"a-power-cut-while-saving-a-day-the-rtc-has-passed-costs-nothing", kip, join({{wait(500)}, openClock, {
      setRtc(2026, 12, 6, 15, 5), wait(300), tap("clock.day+"), wait(300), cutPowerAfterClockWrite(), tap("clock.save"), wait(300),
      reboot(), wait(500), expectText("HAPPY 50 DEC 5"), expectNvs("happy", 50), expectNvs("ymd", 20261205),
    }})},
    {"clock-save-stores-the-time", kip, join({{wait(500)}, openClock, {
      tap("clock.hour+"), wait(300), tap("clock.save"), wait(700), expectText("HAPPY 50 DEC 4 4:05 PM Kip"),
      reboot(), wait(500), expectText("HAPPY 50 DEC 4 4:05 PM Kip"),
    }})},
    {"turning-off-keeps-climber-happiness-day-and-session-counts", kip, join({{
      wait(500), tap("attempt"), wait(300), tap("send"), wait(300),
    }, openLog, {
      tap("log.rest"), wait(1000), expectText("HAPPY 66"), reboot(), wait(500),
      expectText("HAPPY 66 DEC 4 3:05 PM Kip"), expectNvs("dA", 1), expectNvs("dS", 1), expectNvs("dR", 1), expectNvs("sA", 1),
    }, openLog, {
      expectText("TODAY +16/40"), tap("log.end"), wait(300),
      expectText("Attempts 1"), expectText("Sends 1"), expectText("Rest 1"), expectText("Today +16"),
    }})},
    {"bezel-circles-act-as-attempt-log-and-send", kip, {
      wait(500), tap("bezel.left"), wait(300), expectText("+2"), expectText("HAPPY 52"),
      tap("bezel.right"), wait(300), expectText("+10"), expectText("HAPPY 62"), wait(1000),
      tap("bezel.middle"), wait(300), expectText("CLOSE"), expectText("TODAY +12/40"),
      tap("bezel.left"), wait(300), expectText("HAPPY 62"), tap("bezel.middle"), wait(300), expectText("ATTEMPT LOG SEND"),
    }},
    {"a-boot-near-the-millis-wrap-paints-and-reads-the-clock", kipBeforeWrap, {
      wait(1000), expectText("HAPPY 50 DEC 4 3:05 PM Kip"),
    }},
    {"paints-keep-working-after-a-stall-across-the-millis-wrap", kipBeforeWrap, {
      wait(500), stallAcrossWrap(), wait(61000), expectText("HAPPY 50 DEC 4 3:06 PM Kip"),
    }},
    {"logs-keep-working-across-the-millis-wrap", kipBeforeWrap, {
      wait(9000), tap("send"), wait(300), expectText("HAPPY 60"), wait(1500),
      tap("attempt"), wait(300), expectText("+2"), expectText("HAPPY 62"), expectNvs("happy", 62),
    }},
    {"animations-keep-working-across-the-millis-wrap", kipBeforeWrap, {
      wait(9600), tap("send"), wait(500), expectText("+10"), wait(800), expectNoText("+10"),
    }},
    {"holding-opens-the-cave-across-the-millis-wrap", kipBeforeWrap, {
      wait(9700), hold("scene-right", 700), wait(300), expectText("CHOOSE CLIMBER"),
    }},
    {"undo-keeps-working-across-the-millis-wrap", kipBeforeWrap, {
      wait(8000), tap("send"), wait(1000), expectText("UNDO"), wait(2000), expectText("UNDO"), tap("undo"), wait(300),
      expectText("UNDONE"), expectText("HAPPY 50"), expectNvs("happy", 50),
    }},
    {"undo-leaves-on-time-across-the-millis-wrap", kipBeforeWrap, {
      wait(7000), tap("send"), wait(4700), expectText("UNDO"), wait(500), expectNoText("UNDO"),
    }},
    {"paints-keep-working-across-the-millis-wrap", kipBeforeWrap, {
      wait(9000), tap("log"), wait(300), expectText("CLOSE"), wait(1000), tap("log.done"), wait(300), expectText("ATTEMPT LOG SEND"),
      wait(60000), expectText("HAPPY 50 DEC 4 3:06 PM Kip"),
    }},
    {"a-pet-left-on-past-midnight-starts-a-new-day", kipAt20, join({sendFourTimes, {
      setRtc(2026, 12, 4, 23, 59), wait(61000), expectText("HAPPY 60 DEC 5 12:00 AM Kip"),
    }, openLog, {
      expectText("TODAY +0/40"), tap("log.done"), wait(300), tap("attempt"), wait(300), expectText("+2"), expectText("HAPPY 62"),
    }})},
    {"a-log-just-after-the-date-turns-counts-for-the-new-day", kip, {
      wait(700), setRtc(2026, 12, 5, 9, 0), tap("send"), wait(1000),
      expectText("HAPPY 50 DEC 5 9:00 AM Kip"), expectNvs("ymd", 20261205), expectNvs("gained", 10), expectNvs("dS", 1),
    }},
    {"a-pet-left-on-past-midnight-drops-10-for-an-empty-day", kip, {
      wait(500), setRtc(2026, 12, 4, 23, 59), wait(61000), expectText("HAPPY 40 DEC 5 12:00 AM Kip"), expectNvs("happy", 40),
    }},
    {"an-earlier-clock-does-not-freeze-day-handling", kipAt20, join({sendFourTimes, openClock, {
      tap("clock.day-"), wait(300), tap("clock.day-"), wait(300), tap("clock.day-"), wait(300), expectText("1 05"),
      tap("clock.save"), wait(700), expectText("DEC 1 3:05 PM Kip"),
      setRtc(2026, 12, 2, 9, 0), reboot(), wait(500), expectText("DEC 2 9:00 AM Kip"),
    }, openLog, {
      expectText("TODAY +0/40"),
    }})},
  };
  // The Core2's panel tells two fingers apart only on different rows. Side by side they read as one touch.
  std::vector<Scenario> twoFingers = inEitherSlotOrder({
    {"a-thumb-resting-on-a-bezel-circle-does-not-block-send", kip, {
      wait(500), rest("bezel.left"), wait(100), tap("send"), wait(300), expectText("+10"), expectText("HAPPY 60"),
      wait(500), expectNoText("CHOOSE CLIMBER"), lift("bezel.left"), wait(300),
      expectText("HAPPY 60"), expectNvs("happy", 60), expectNvs("dS", 1), expectNvs("dA", 0),
    }},
    {"a-finger-resting-on-the-scene-does-not-block-attempt", kip, {
      wait(500), rest("scene-right"), wait(100), tap("attempt"), wait(300), expectText("+2"), expectText("HAPPY 52"),
      wait(500), expectNoText("CHOOSE CLIMBER"), lift("scene-right"), wait(300),
      expectText("HAPPY 52"), expectNvs("happy", 52), expectNvs("dA", 1),
    }},
    {"a-second-finger-cancels-the-button-under-the-first", kip, {
      wait(500), rest("send"), wait(50), tap("scene-left"), wait(200), lift("send"), wait(300),
      expectText("HAPPY 50"), expectNoText("+10"), expectNvs("happy", 50), expectNvs("dS", 0),
    }},
    {"the-second-finger-keeps-the-touch-when-the-first-lifts", kip, {
      wait(500), rest("scene-left"), wait(100), rest("send"), wait(100), lift("scene-left"), wait(100), lift("send"), wait(300),
      expectText("+10"), expectText("HAPPY 60"), expectNvs("happy", 60), expectNvs("dS", 1),
    }},
    {"a-thumb-resting-on-the-bezel-presses-nothing", kip, {
      wait(500), rest("bezel.left"), wait(2000), expectNoText("CHOOSE CLIMBER"), expectText("HAPPY 50"),
      tap("send"), wait(300), expectText("+10"), expectText("HAPPY 60"),
      wait(500), lift("bezel.left"), wait(300), expectText("HAPPY 60"), expectNvs("dS", 1), expectNvs("dA", 0),
    }},
    {"a-resting-thumb-that-shifts-on-the-bezel-still-presses-nothing", kip, {
      wait(500), rest("bezel.left"), wait(200), nudge("bezel.left", 9, 0), wait(600), lift("bezel.left"), wait(300),
      expectText("HAPPY 50"), expectNvs("dA", 0), expectNoText("CHOOSE CLIMBER"),
    }},
    {"a-hold-opens-the-cave-only-for-the-second-finger", kip, {
      wait(500), rest("bezel.left"), wait(300), rest("scene-right"), wait(300), expectNoText("CHOOSE CLIMBER"),
      wait(300), expectText("CHOOSE CLIMBER"), lift("scene-right"), lift("bezel.left"), wait(300),
      expectText("CHOOSE CLIMBER"), expectNvs("dA", 0),
    }},
  });
  cases.insert(cases.end(), twoFingers.begin(), twoFingers.end());

  // The seeds' old keys hold happiness 30, so a pet at another number came from the blob.
  const Pet kipV1 = {70, {20261204, 9, true, 1, 0, 1, 0, 0, 1}, {1, 0, 1, 0, 0, 1}};
  const Pet dustyV2 = {64, {20261204, 4, true, 2}, {2}, {20261101, 12, 2}, {3, 9, 140, 31, 180, 20261130, 36, 120}, {70}};
  const Seed kipWithV1 = {1, 30, true, 0, 0, {2026, 12, 4, 15, 5}, v1Save(kipV1)};
  const Seed dustyWithV2 = {0, 30, true, 0, 0, {2026, 12, 4, 15, 5}, v2Save(dustyV2, {20261203})};
  std::vector<Scenario> pets = {
    {"a-version-1-save-loads-into-the-climbers-pet-and-saves-as-version-2", kipWithV1, {
      wait(500), expectText("HAPPY 70 DEC 4 3:05 PM Kip"), expectNvs("version", 2), expectNvs("happy", 70),
      expectNvs("gained", 9), expectNvs("prot", 1), expectNvs("dA", 1), expectNvs("dW", 1), expectNvs("dR", 1),
      expectNvs("sA", 1), expectNvs("sW", 1), expectNvs("sR", 1), expectNvs("born", 20261204),
      tap("attempt"), wait(300), expectText("HAPPY 72"), reboot(), wait(500), expectText("HAPPY 72 DEC 4 3:05 PM Kip"),
      expectNvs("dA", 2), expectNvs("sA", 2),
    }},
    {"a-version-2-save-keeps-every-field-of-the-pet-and-the-world", dustyWithV2, join({{
      wait(500), expectText("HAPPY 64 DEC 4 3:05 PM Dusty"),
    }, openClock, {
      tap("clock.day+"), wait(300), tap("clock.save"), wait(700), expectText("HAPPY 64 DEC 5 3:05 PM Dusty"),
      reboot(), wait(500), expectText("HAPPY 64 DEC 5 3:05 PM Dusty"), expectNvs("version", 2),
      expectNvs("happy", 64), expectNvs("ymd", 20261205), expectNvs("gained", 4), expectNvs("prot", 1),
      expectNvs("dA", 2), expectNvs("sA", 2), expectNvs("born", 20261101), expectNvs("loggedDays", 12), expectNvs("stage", 2),
      expectNvs("streak", 3), expectNvs("bestStreak", 9), expectNvs("totalAttempts", 140), expectNvs("totalSends", 31),
      expectNvs("totalLogs", 180), expectNvs("weekStart", 20261130), expectNvs("weekGain", 36), expectNvs("bestWeek", 120),
      expectNvs("energy", 70), expectNvs("lastCall", 20261203),
    }})},
    {"confirming-another-climber-keeps-happiness-and-day-counts", kip, join({{wait(500), tap("attempt"), wait(300)}, openCave, {
      tap("select.craggy"), wait(500), tap("info.confirm"), wait(500),
      expectText("HAPPY 52 DEC 4 3:05 PM Craggy"), expectNoText("SAVE"),
      expectNvs("character", 2), expectNvs("happy", 52), expectNvs("dA", 1),
    }, openLog, {
      expectText("TODAY +2/40"),
    }})},
  };
  cases.insert(cases.end(), pets.begin(), pets.end());

  std::vector<Scenario> tiles = {
    {"the-tool-row-reads-climber-clock-stats-play", kip, join({{wait(500)}, openLog, {
      expectText("CLIMBER CLOCK STATS PLAY"),
    }})},
  };
  std::vector<Scenario> stats = {
    {"stats-opens-a-sheet-whose-back-returns-to-the-log", kip, join({{wait(500)}, openLog, {
      tap("log.stats"), wait(300), expectText("STATS"), expectText("BACK"), expectNoText("CLIMBER"), expectDimmedText("ATTEMPT LOG SEND"),
      tap("attempt"), wait(300), tap("log"), wait(300), expectText("STATS"), expectNvs("happy", 50),
      rest("sheet.back"), wait(100), expectColorIn(248, 40, 32, 9, 255, 214, 120), lift("sheet.back"), wait(300),
      expectText("TODAY +0/40 SESSION"), expectText("CLOSE"), expectNoText("BACK"),
    }})},
  };
  std::vector<Scenario> game = {
    {"play-opens-a-sheet-whose-back-returns-to-the-log", kip, join({{wait(500)}, openLog, {
      tap("log.play"), wait(300), expectText("PLAY"), expectText("BACK"), expectNoText("CLIMBER"), expectDimmedText("ATTEMPT LOG SEND"),
      tap("send"), wait(300), tap("log"), wait(300), expectText("PLAY"), expectNvs("happy", 50),
      rest("sheet.back"), wait(100), expectColorIn(248, 40, 32, 9, 255, 214, 120), lift("sheet.back"), wait(300),
      expectText("TODAY +0/40 SESSION"), expectText("CLOSE"), expectNoText("BACK"),
    }})},
  };
  for (const std::vector<Scenario> *more : {&tiles, &stats, &game})
  {
    cases.insert(cases.end(), more->begin(), more->end());
  }

  // Kip with the pet saved today at the given energy, everything else new.
  auto kipWithEnergy = [](int level) {
    Pet p = kNewPet;
    p.progress.ymd = 20261204;
    p.energy.level = level;
    return Seed{1, 30, true, 0, 0, {2026, 12, 4, 15, 5}, v2Save(p, {})};
  };
  std::vector<Scenario> energy = {
    {"an-attempt-spends-10-energy-and-still-earns-2", kip, {
      wait(500), expectNvs("energy", 100), tap("attempt"), wait(300), expectNvs("energy", 90), expectText("HAPPY 52"), expectNvs("happy", 52),
    }},
    {"a-send-spends-20-energy-and-still-earns-10", kip, {
      wait(500), tap("send"), wait(300), expectNvs("energy", 80), expectText("HAPPY 60"), expectNvs("happy", 60),
    }},
    {"a-warm-up-spends-5-training-25-and-endurance-30", kip, join({{wait(500)}, openLog, {
      tap("log.warmup"), wait(1000), expectNvs("energy", 95),
    }, openLog, {
      tap("log.training"), wait(1000), expectNvs("energy", 70),
    }, openLog, {
      tap("log.endurance"), wait(1000), expectNvs("energy", 40), expectText("HAPPY 63"),
    }})},
    {"a-logged-rest-brings-back-60-energy-up-to-100", kipWithEnergy(20), join({{wait(500)}, openLog, {
      tap("log.rest"), wait(1000), expectNvs("energy", 80),
    }, openLog, {
      tap("log.rest"), wait(1000), expectNvs("energy", 100), expectText("HAPPY 58"),
    }})},
    {"energy-stops-at-0-and-logging-still-pays", kipWithEnergy(10), {
      wait(500), tap("send"), wait(300), expectNvs("energy", 0), expectText("HAPPY 60"),
      wait(1500), tap("attempt"), wait(300), expectNvs("energy", 0), expectText("HAPPY 62"), expectNvs("gained", 12),
    }},
    {"each-new-day-brings-back-10-energy", kipWithEnergy(40), join({{wait(500)}, nextDay, {
      expectNvs("energy", 50), setRtc(2026, 12, 8, 9, 0), wait(1000), expectNvs("energy", 80), expectText("DEC 8"),
    }})},
    {"a-new-day-brings-energy-back-to-100-at-most", kipWithEnergy(95), join({{wait(500)}, nextDay, {
      expectNvs("energy", 100),
    }})},
    {"setting-the-clock-to-a-later-day-brings-back-no-energy", kipWithEnergy(40), join({{wait(500)}, openClock, {
      tap("clock.day+"), wait(300), tap("clock.save"), wait(700), expectText("DEC 5"), expectNvs("energy", 40),
    }})},
    {"undo-gives-back-the-energy", kip, {
      wait(500), tap("send"), wait(300), expectNvs("energy", 80), tap("undo"), wait(300), expectText("UNDONE"), expectNvs("energy", 100),
    }},
    {"energy-survives-a-reboot", kip, {
      wait(500), tap("send"), wait(300), reboot(), wait(500), expectNvs("energy", 80),
    }},
    {"the-gauge-shows-the-energy-and-hides-under-a-sheet", kip, join({{
      wait(500), expectText("ENERGY 100"), expectColorIn(61, 28, 20, 6, 90, 200, 120), tap("send"), wait(300), expectText("ENERGY 80"),
    }, openLog, {
      expectNoText("ENERGY"), tap("log.done"), wait(300), expectText("ENERGY 80"),
    }})},
    {"the-gauge-turns-yellow-below-60-and-orange-below-35", kipWithEnergy(59), {
      wait(500), expectText("ENERGY 59"), expectColorIn(61, 28, 20, 6, 230, 210, 70), tap("attempt"), wait(300), tap("attempt"), wait(300),
      expectText("ENERGY 39"), tap("attempt"), wait(300), expectText("ENERGY 29"), expectColorIn(61, 28, 20, 6, 255, 120, 40),
    }},
    {"a-tired-climber-sweats-and-asks-for-a-rest-now-and-then", kipWithEnergy(30), {
      wait(500), expectText("REST?"), expectColorIn(0, 20, 320, 180, 130, 200, 255),
      wait(3000), expectNoText("REST?"), expectColorIn(0, 20, 320, 180, 130, 200, 255),
      wait(2000), expectText("REST?"),
    }},
    {"a-climber-at-35-energy-is-not-tired", kipWithEnergy(35), {
      wait(500), expectText("ENERGY 35"), expectNoText("REST?"),
    }},
    {"a-logged-rest-ends-the-tired-look", kipWithEnergy(30), join({{wait(500), expectText("REST?")}, openLog, {
      tap("log.rest"), wait(1000), expectNvs("energy", 90), wait(3500), expectText("ENERGY 90"), expectNoText("REST?"),
    }})},
  };
  cases.insert(cases.end(), energy.begin(), energy.end());

  // The PLAY sheet's Catch, tilted the way the day scripts tilt it: toward the
  // left edge 1.2 s after PLAY opens, toward the right 0.8 s later, then flat.
  const std::vector<Action> playWithDayTilts = {
    tap("log.play"), wait(1200), tilt(-700, 0, 714), wait(800), tilt(700, 0, 714), wait(800), tilt(0, 0, 1000),
  };
  std::vector<Scenario> catchGame = {
    {"play-starts-a-round-with-a-score-a-tilt-hint-and-a-full-bar", kip, join({{wait(500)}, openLog, {
      tap("log.play"), wait(300), expectText("PLAY"), expectText("SCORE 0"), expectText("< TILT TO RUN >"), expectNoText("AGAIN"),
      expectColorIn(270, 62, 10, 3, 255, 214, 120),
    }})},
    {"the-day-scripts-tilts-catch-four-holds-the-last-gold-for-6-points", kip, join({{wait(500)}, openLog, playWithDayTilts, {
      wait(500), expectText("+3"), expectText("SCORE 6"), expectNoText("< TILT TO RUN >"), wait(700), expectNoText("+3"),
    }})},
    // Kip's helmet red shows where Kip is.
    {"tilting-toward-an-edge-runs-the-climber-that-way", kip, join({{wait(500)}, openLog, {
      tap("log.play"), wait(1000), tilt(-700, 0, 714), wait(700), expectColorIn(30, 62, 80, 124, 238, 60, 41),
      tilt(700, 0, 714), wait(1600), expectColorIn(230, 62, 60, 124, 238, 60, 41),
    }})},
    // The MPU6886 reads the push that holds the board up, and M5Unified keeps
    // its axes on a Core2, so a Core2 leaning toward its left edge reads x above 0.
    {"a-core2-reading-x-above-0-leans-left-and-runs-the-climber-left", kip, join({{wait(500)}, openLog, {
      tap("log.play"), wait(1000), imuReads(500, 0, 866), wait(1200),
      expectColorIn(30, 62, 80, 124, 238, 60, 41), expectNoColorIn(170, 62, 120, 124, 238, 60, 41),
    }})},
    {"a-board-left-flat-catches-none-of-the-first-holds", kip, join({{wait(500)}, openLog, {
      tap("log.play"), wait(3800), expectText("SCORE 0"), expectText("< TILT TO RUN >"), wait(400), expectNoText("< TILT TO RUN >"),
    }})},
    {"the-round-ends-at-25-seconds-with-time-the-score-and-a-new-best", kip, join({{wait(500)}, openLog, playWithDayTilts, {
      wait(18200), expectColorIn(30, 62, 20, 3, 255, 120, 40), expectNoText("TIME!"),
      wait(4300), expectText("TIME!"), expectText("SCORE 12"), expectText("NEW BEST!"), expectText("AGAIN"), expectNoText("< TILT TO RUN >"),
      wait(1500), expectColorIn(30, 62, 260, 124, 255, 120, 140),
    }})},
    // Where the holds fall depends only on the round since the board started,
    // so these tilts score 12 in the first round, and a flat board 5 in the second.
    {"again-plays-another-round-and-keeps-the-best", kip, join({{wait(500)}, openLog, playWithDayTilts, {
      wait(22300), tap("sheet.again"), wait(300), expectText("SCORE 0"), expectText("< TILT TO RUN >"), expectNoText("TIME!"),
      expectNoText("AGAIN"), wait(25000), expectText("TIME!"), expectText("SCORE 5"), expectText("BEST 12"),
    }})},
    {"the-best-lasts-until-the-board-restarts", kip, join({{wait(500)}, openLog, playWithDayTilts, {
      wait(22300), expectText("NEW BEST!"), reboot(), wait(500),
    }, openLog, playWithDayTilts, {
      wait(22300), expectText("SCORE 12"), expectText("NEW BEST!"),
    }})},
    {"back-ends-a-round-and-play-starts-a-fresh-one", kip, join({{wait(500)}, openLog, playWithDayTilts, {
      wait(500), expectText("SCORE 6"), tap("sheet.back"), wait(300), expectText("TODAY +0/40 SESSION"),
      tap("log.play"), wait(300), expectText("SCORE 0"), expectText("< TILT TO RUN >"),
    }})},
    {"the-game-earns-no-happiness-and-spends-no-energy", kip, join({{wait(500)}, openLog, playWithDayTilts, {
      wait(22300), expectText("TIME!"), expectNvs("happy", 50), expectNvs("energy", 100), expectNvs("gained", 0),
      tap("sheet.back"), wait(300), tap("log.done"), wait(300), expectText("HAPPY 50"),
    }})},
  };
  cases.insert(cases.end(), catchGame.begin(), catchGame.end());

  // Life stages and stats. The README gives the stages' logged days and the week.
  auto kipAfter = [](int loggedDays, int stage) { return grown(1, loggedDays, stage); };
  std::vector<Scenario> growth = {
    {"a-logged-day-counts-once-however-many-logs-it-gets", kip, join({{
      wait(500), tap("attempt"), wait(300), tap("send"), wait(300),
    }, openLog, {
      tap("log.rest"), wait(1000), expectNvs("loggedDays", 1), expectNvs("stage", 0),
    }})},
    {"a-rest-day-is-a-logged-day", kip, join({{wait(500)}, openLog, {
      tap("log.rest"), wait(1000), expectNvs("loggedDays", 1),
    }})},
    {"the-third-logged-day-reaches-scrambler", kip, {
      wait(500), tap("attempt"), wait(300),
      setRtc(2026, 12, 5, 9, 0), wait(1000), tap("attempt"), wait(300), expectNvs("loggedDays", 2), expectNvs("stage", 0),
      setRtc(2026, 12, 6, 9, 0), reboot(), wait(500), tap("attempt"), wait(300), expectNvs("loggedDays", 3), expectNvs("stage", 1),
    }},
    {"a-day-without-a-log-adds-no-logged-day-and-takes-none-away", kip, {
      wait(500), tap("attempt"), wait(300),
      setRtc(2026, 12, 6, 9, 0), wait(1000), expectNvs("loggedDays", 1),
      tap("attempt"), wait(300), expectNvs("loggedDays", 2), expectNvs("stage", 0),
    }},
    {"the-seventh-logged-day-reaches-sender", kipAfter(6, 1), {
      wait(500), tap("attempt"), wait(300), expectNvs("loggedDays", 7), expectNvs("stage", 2),
    }},
    {"the-thirtieth-logged-day-reaches-crusher", kipAfter(29, 2), {
      wait(500), tap("attempt"), wait(300), expectNvs("loggedDays", 30), expectNvs("stage", 3),
    }},
    {"the-hundredth-logged-day-reaches-legend-the-last-stage", kipAfter(99, 3), {
      wait(500), tap("attempt"), wait(300), expectNvs("loggedDays", 100), expectNvs("stage", 4),
      setRtc(2026, 12, 5, 9, 0), wait(1000), tap("attempt"), wait(300), expectNvs("loggedDays", 101), expectNvs("stage", 4),
    }},
    {"undo-takes-the-logged-day-and-the-stage-back", kipAfter(2, 0), {
      wait(500), tap("attempt"), wait(300), expectNvs("loggedDays", 3), expectNvs("stage", 1),
      tap("undo"), wait(300), expectNvs("loggedDays", 2), expectNvs("stage", 0),
    }},
  };
  std::vector<Scenario> statRules = {
    {"each-log-counts-toward-the-climbs-sends-and-logs", kip, join({{
      wait(500), tap("attempt"), wait(300), tap("attempt"), wait(300), tap("send"), wait(300),
    }, openLog, {
      tap("log.warmup"), wait(1000), expectNvs("totalAttempts", 2), expectNvs("totalSends", 1), expectNvs("totalLogs", 4),
    }})},
    {"the-streak-grows-by-a-day-with-each-logged-day-in-a-row-and-waits-on-today", kip, {
      wait(500), tap("attempt"), wait(300), expectNvs("streak", 1),
      setRtc(2026, 12, 5, 9, 0), reboot(), wait(500), expectNvs("streak", 1),
      tap("attempt"), wait(300), tap("send"), wait(300), expectNvs("streak", 2),
      setRtc(2026, 12, 6, 9, 0), wait(1000), tap("attempt"), wait(300), expectNvs("streak", 3), expectNvs("bestStreak", 3),
    }},
    {"a-day-without-a-log-ends-the-streak-but-not-the-best", kip, {
      wait(500), tap("attempt"), wait(300),
      setRtc(2026, 12, 5, 9, 0), wait(1000), tap("attempt"), wait(300), expectNvs("streak", 2),
      setRtc(2026, 12, 7, 9, 0), wait(1000), expectNvs("streak", 0), expectNvs("bestStreak", 2),
      tap("attempt"), wait(300), expectNvs("streak", 1), expectNvs("bestStreak", 2),
    }},
    {"this-week-counts-the-happiness-gained-since-monday-against-the-best-week", kip, {
      wait(500), tap("attempt"), wait(300), tap("send"), wait(300),
      expectNvs("weekStart", 20261130), expectNvs("weekGain", 12), expectNvs("bestWeek", 12),
      setRtc(2026, 12, 6, 9, 0), wait(1000), tap("send"), wait(300), expectNvs("weekGain", 22), expectNvs("bestWeek", 22),
      setRtc(2026, 12, 7, 9, 0), wait(1000), expectNvs("weekStart", 20261207), expectNvs("weekGain", 0), expectNvs("bestWeek", 22),
      tap("attempt"), wait(300), expectNvs("weekGain", 2), expectNvs("bestWeek", 22),
    }},
    {"setting-the-clock-moves-this-week-with-today-and-keeps-the-streak", kip, join({{
      wait(500), tap("send"), wait(300),
    }, openClock, {
      tap("clock.day+"), wait(300), tap("clock.day+"), wait(300), tap("clock.day+"), wait(300), tap("clock.save"), wait(700),
      expectNvs("ymd", 20261207), expectNvs("weekStart", 20261207), expectNvs("weekGain", 10), expectNvs("streak", 1),
    }})},
    {"undo-takes-back-the-totals-the-streak-and-the-week", kip, {
      wait(500), tap("send"), wait(300), expectNvs("totalSends", 1), expectNvs("streak", 1), expectNvs("weekGain", 10),
      tap("undo"), wait(300), expectNvs("totalSends", 0), expectNvs("totalLogs", 0), expectNvs("streak", 0),
      expectNvs("bestStreak", 0), expectNvs("weekGain", 0), expectNvs("bestWeek", 0),
    }},
  };
  for (const std::vector<Scenario> *more : {&growth, &statRules})
  {
    cases.insert(cases.end(), more->begin(), more->end());
  }

  // What growth and stats show. The banner waits for the points pop to finish.
  const std::vector<Action> openStats = {tap("log"), wait(300), tap("log.stats"), wait(300)};
  // Each stage's gear has a color that its earlier stages' gear and the climber's scene lack.
  auto wears = [&](const char *name, int who, int stage, int r, int g, int b) {
    return Scenario{name, grown(who, kStages[stage].days, stage, {}), {wait(500), expectColorIn(0, 20, 320, 180, r, g, b)}};
  };
  std::vector<Scenario> levelUps = {
    {"reaching-a-stage-pops-a-level-up-banner-with-its-name", kipAfter(2, 0), {
      wait(500), tap("attempt"), wait(300), expectText("+2"), expectNoText("LEVEL UP!"),
      wait(900), expectText("LEVEL UP!"), expectText("SCRAMBLER"),
      wait(2500), expectNoText("LEVEL UP!"), expectNoText("SCRAMBLER"),
    }},
    // Momo's send takes 4250 ms, and its top-out is right under the banner.
    {"on-a-send-the-banner-waits-for-the-climber-to-come-home", grown(3, 2, 0, {}), {
      wait(500), tap("send"), wait(2000), expectNoText("LEVEL UP!"),
      wait(2600), expectText("LEVEL UP!"), expectText("SCRAMBLER"), wait(2500), expectNoText("LEVEL UP!"),
    }},
    {"a-log-that-reaches-no-new-stage-pops-no-banner", kipAfter(3, 1), {
      wait(500), tap("attempt"), wait(1200), expectNoText("LEVEL UP!"),
    }},
    {"undo-before-the-banner-takes-the-level-up-back", kipAfter(2, 0), {
      wait(500), tap("attempt"), wait(300), tap("undo"), wait(1200), expectNoText("LEVEL UP!"), expectNvs("stage", 0),
    }},
    {"undo-takes-the-banner-down", kipAfter(2, 0), {
      wait(500), tap("attempt"), wait(1200), expectText("LEVEL UP!"), tap("undo"), wait(300), expectNoText("LEVEL UP!"),
    }},
    {"each-stage-names-itself-on-its-banner", kipAfter(29, 2), {
      wait(500), tap("attempt"), wait(1200), expectText("LEVEL UP!"), expectText("CRUSHER"),
    }},
    {"leaving-the-climber-ends-the-level-up", kipAfter(2, 0), join({{
      wait(500), tap("attempt"), wait(1000), expectText("LEVEL UP!"),
    }, openCave, {
      tap("select.back"), wait(300), expectText("HAPPY 52"), expectNoText("LEVEL UP!"),
    }})},
    {"the-new-gear-goes-on-with-the-banner", kipAfter(6, 1), {
      wait(500), tap("attempt"), wait(1200), expectText("SENDER"), expectColorIn(0, 20, 320, 180, 56, 128, 222),
    }},
    wears("dusty-wears-red-shades-as-a-scrambler", 0, 1, 226, 56, 42),
    wears("dusty-wears-a-bucket-hat-as-a-sender", 0, 2, 220, 184, 124),
    wears("dusty-wears-a-cowboy-hat-as-a-crusher", 0, 3, 150, 90, 44),
    wears("dusty-wears-a-gold-hat-as-a-legend", 0, 4, 255, 210, 64),
    wears("kip-flies-a-gold-pennant-as-a-scrambler", 1, 1, 255, 210, 64),
    wears("kip-flies-a-star-flag-as-a-sender", 1, 2, 56, 128, 222),
    wears("kip-adds-a-red-pennant-as-a-crusher", 1, 3, 226, 56, 42),
    wears("craggy-wears-a-beanie-as-a-scrambler", 2, 1, 56, 128, 222),
    wears("craggy-adds-a-pompom-as-a-sender", 2, 2, 190, 194, 204),
    wears("craggy-adds-a-brush-as-a-crusher", 2, 3, 150, 90, 44),
    wears("craggy-wears-a-crown-as-a-legend", 2, 4, 255, 210, 64),
    wears("momo-wears-a-flower-as-a-scrambler", 3, 1, 248, 112, 152),
    wears("momo-adds-a-teal-feather-as-a-sender", 3, 2, 36, 178, 168),
    wears("momo-adds-a-red-feather-as-a-crusher", 3, 3, 226, 56, 42),
    wears("momo-wears-a-crown-as-a-legend", 3, 4, 206, 140, 28),
  };
  const Stats someStats = {3, 5, 10, 4, 20, 20261130, 25, 60};
  std::vector<Scenario> statsSheet = {
    {"stats-shows-days-together-climbs-sends-the-streak-and-the-week", grown(1, 5, 1, someStats), join({{wait(500)}, openStats, {
      expectText("DAYS TOGETHER 34"), expectText("CLIMBS 14 SENDS 4"), expectText("STREAK 3 DAYS BEST 5 DAYS"),
      expectText("THIS WEEK +25 BEST +60"),
    }})},
    {"a-log-shows-on-stats", kip, join({{wait(500), tap("send"), wait(300)}, openStats, {
      expectText("DAYS TOGETHER 1"), expectText("CLIMBS 1 SENDS 1"), expectText("STREAK 1 DAY BEST 1 DAY"),
      expectText("THIS WEEK +10 BEST +10"),
    }})},
    {"stats-turns-the-day-over-while-it-is-open", kip, join({{wait(500), tap("send"), wait(300)}, openStats, {
      expectText("DAYS TOGETHER 1"), setRtc(2026, 12, 5, 9, 0), wait(1000), expectText("STATS"), expectText("DAYS TOGETHER 2"),
      expectText("STREAK 1 DAY BEST 1 DAY"),
    }})},
    {"a-clock-set-back-before-the-first-day-shows-day-1-together", kipAfter(5, 1), join({{
      wait(500), setRtc(2026, 10, 20, 9, 0), wait(1000),
    }, openStats, {
      expectText("DAYS TOGETHER 1"),
    }})},
    // An older save kept only the day, and a logged day counts as if this firmware had logged it.
    {"a-day-logged-in-a-version-1-save-counts-once-on-stats", kipWithV1, join({{wait(500)}, openStats, {
      expectText("NEXT: SCRAMBLER 1/3 DAYS"), expectText("DAYS TOGETHER 1"), expectText("CLIMBS 1 SENDS 0"),
      expectText("STREAK 1 DAY BEST 1 DAY"), expectText("THIS WEEK +9 BEST +9"),
      tap("sheet.back"), wait(300), tap("log.done"), wait(300), tap("attempt"), wait(300), expectText("HAPPY 72"),
    }, openStats, {
      expectText("NEXT: SCRAMBLER 1/3 DAYS"), expectText("CLIMBS 2 SENDS 0"), expectText("STREAK 1 DAY BEST 1 DAY"),
      expectText("THIS WEEK +11 BEST +11"),
    }})},
    {"a-day-logged-in-the-old-keys-counts-once-on-stats", kip, join({{
      wait(500), eraseStored("state"),
      storeInt("happy", 70), storeInt("ymd", 20261204), storeInt("gained", 12), storeUChar("prot", 1),
      storeInt("dA", 1), storeInt("dS", 1), storeInt("dW", 0), storeInt("dT", 0), storeInt("dE", 0), storeInt("dR", 0),
      reboot(), wait(500), expectText("HAPPY 70"),
    }, openStats, {
      expectText("NEXT: SCRAMBLER 1/3 DAYS"), expectText("DAYS TOGETHER 1"), expectText("CLIMBS 2 SENDS 1"),
      expectText("STREAK 1 DAY BEST 1 DAY"), expectText("THIS WEEK +12 BEST +12"),
      tap("sheet.back"), wait(300), tap("log.done"), wait(300), tap("attempt"), wait(300), expectText("HAPPY 72"),
    }, openStats, {
      expectText("NEXT: SCRAMBLER 1/3 DAYS"), expectText("CLIMBS 3 SENDS 1"), expectText("STREAK 1 DAY BEST 1 DAY"),
      expectText("THIS WEEK +14 BEST +14"),
    }})},
  };
  std::vector<Scenario> stageOnStats = {
    {"stats-shows-the-stage-and-the-logged-days-to-the-next", kipAfter(5, 1), join({{wait(500)}, openStats, {
      expectText("SCRAMBLER"), expectText("NEXT: SENDER 5/7 DAYS"),
    }})},
    {"a-rookie-sees-what-it-grows-into", kipAfter(0, 0), join({{wait(500)}, openStats, {
      expectText("ROOKIE"), expectText("NEXT: SCRAMBLER 0/3 DAYS"),
    }})},
    {"a-legend-has-reached-the-top-stage", kipAfter(120, 4), join({{wait(500)}, openStats, {
      expectText("LEGEND"), expectText("THE TOP STAGE 120 DAYS"),
    }})},
  };
  // Kip one logged day short of SCRAMBLER and tired, so a warm-up levels up
  // and leaves the climber idling with the tired look 1.2 s later.
  std::vector<Scenario> levelUpWithEnergy = {
    {"the-gauge-and-the-tired-look-wait-for-the-level-up-banner", grown(1, 2, 0, {}, 30), join({{wait(500)}, openLog, {
      tap("log.warmup"), wait(1500), expectText("LEVEL UP!"), expectNoText("ENERGY"), expectNoText("REST?"),
      wait(2000), expectNoText("LEVEL UP!"), expectText("ENERGY 25"),
    }})},
  };
  // The gear's colors, which the field's wall, pads, and holds lack.
  const auto &field = kFieldRect;
  std::vector<Scenario> gearInCatch = {
    {"kip-flies-its-star-flag-in-catch", grown(1, 7, 2), join({{wait(500)}, openLog, {
      tap("log.play"), wait(300), expectColorIn(field.x, field.y, field.w, field.h, 56, 128, 222),
      wait(700), tilt(-700, 0, 714), wait(700), expectColorIn(30, 62, 80, 124, 56, 128, 222),
      tilt(700, 0, 714), wait(1600), expectColorIn(230, 62, 60, 124, 56, 128, 222),
    }})},
    {"momo-wears-its-flower-in-catch-at-half-size", grown(3, 3, 1), join({{wait(500)}, openLog, {
      tap("log.play"), wait(300), expectColorIn(field.x, field.y, field.w, field.h, 248, 112, 152),
      wait(700), tilt(-700, 0, 714), wait(700), expectColorIn(30, 62, 80, 124, 248, 112, 152),
      tilt(700, 0, 714), wait(1600), expectColorIn(230, 62, 60, 124, 248, 112, 152),
    }})},
  };
  for (const std::vector<Scenario> *more : {&levelUps, &statsSheet, &stageOnStats, &levelUpWithEnergy, &gearInCatch})
  {
    cases.insert(cases.end(), more->begin(), more->end());
  }

  // The cave dresses every climber in its own gear for the shared pet's stage.
  // Each climber's SCRAMBLER gear has a color the cave and the other climbers'
  // SCRAMBLER gear lack, and every gear has a dark outline the cave lacks.
  const int scramblerInk[4][3] = {{226, 56, 42}, {255, 210, 64}, {56, 128, 222}, {248, 112, 152}};
  auto inPlace = [&](int who) {
    const int *c = scramblerInk[who];
    return expectColorIn(who * 80, 30, 80, 160, c[0], c[1], c[2]);
  };
  // The note's top, above the climber's name.
  auto inNote = [&](int who) {
    const int *c = scramblerInk[who];
    return expectColorIn(kNoteRect.x, kNoteRect.y, kNoteRect.w, 90, c[0], c[1], c[2]);
  };
  const Action noGear = expectNoColorIn(0, 0, kScreenW, kScreenH, 24, 12, 8);
  const Action someGear = expectColorIn(0, 0, kScreenW, kScreenH, 24, 12, 8);
  // The top of each cave frame's head, read off the art by eye as
  // tools/sim/anchors.h reads it, at rest and hopping. Kip stands in the
  // cave in art of its own.
  const ::Rect caveHeads[4][2] = {
    {{42, 21, 13, 6}, {38, 21, 13, 6}},
    {{42, 27, 9, 6}, {44, 28, 9, 6}},
    {{34, 25, 13, 6}, {34, 26, 13, 6}},
    {{38, 21, 13, 6}, {33, 21, 13, 6}},
  };
  auto onHeads = [&](bool hop) {
    std::vector<Action> all;
    for (int who = 0; who < 4; ++who)
    {
      ::Rect at = caveClimberRect(who, hop);
      const ::Rect &head = caveHeads[who][hop];
      all.push_back(expectColorIn(at.x + head.x, at.y + head.y, head.w, head.h, 24, 12, 8));
    }
    return all;
  };
  std::vector<Scenario> gearInCave = {
    {"the-cave-dresses-each-climber-in-its-own-gear-for-the-pets-stage", kipAfter(2, 0), join({{
      wait(500), tap("attempt"), wait(1000), expectText("SCRAMBLER"),
    }, openCave, {
      expectText("CHOOSE CLIMBER"), inPlace(0), inPlace(1), inPlace(2), inPlace(3),
      tap("select.dusty"), wait(500), inNote(0), tap("info.back"), wait(500),
      tap("select.kip"), wait(500), inNote(1), tap("info.back"), wait(500),
      tap("select.craggy"), wait(500), inNote(2), tap("info.back"), wait(500),
      tap("select.momo"), wait(500), inNote(3),
    }})},
    {"a-rookie-pets-cave-shows-no-gear-until-it-grows", kipAfter(2, 0), join({{wait(500)}, openCave, {
      expectText("CHOOSE CLIMBER"), noGear, tap("select.kip"), wait(500), noGear,
      tap("info.back"), wait(300), tap("select.back"), wait(300), tap("attempt"), wait(1000), expectText("SCRAMBLER"),
    }, openCave, {
      someGear,
    }})},
    // A pet saved with no climber boots into the first boot's cave.
    {"a-first-boots-cave-shows-no-gear-until-a-climber-is-chosen", grown(1, kStages[1].days, 1), join({{
      eraseStored("character"), reboot(), wait(500), expectText("CHOOSE CLIMBER"), expectNoText("BACK"), noGear,
      tap("select.kip"), wait(500), noGear, tap("info.confirm"), wait(500), expectText("HAPPY"),
    }, openCave, {
      someGear,
    }})},
    // The climbers change pose every 420 ms. The checks land at 1890 ms and
    // 2310 ms, each in the middle of a pose.
    {"the-gear-sits-on-the-head-in-both-cave-poses", grown(1, kStages[4].days, 4), join({{wait(500)}, openCave, {
      wait(372), shot("rest"),
    }, onHeads(false), {
      wait(420), shot("hop"),
    }, onHeads(true)})},
  };
  cases.insert(cases.end(), gearInCave.begin(), gearInCave.end());

  // Presence. The seeds boot at 3:05 PM with nothing logged that day.
  const uint8_t day = 127;
  const uint8_t dayDim = 42;
  std::vector<Scenario> sleep = {
    {"the-screen-dims-a-minute-after-the-last-touch", kip, {
      wait(500), expectBacklight(day), wait(59000), expectBacklight(day), wait(1000), expectBacklight(dayDim), expectAsleep(false),
    }},
    {"the-screen-sleeps-90-seconds-after-the-last-touch", kip, {
      wait(500), tap("attempt"), wait(89000), expectAsleep(false), expectBacklight(dayDim), wait(1000), expectAsleep(true), expectBacklight(0),
    }},
    {"a-touch-on-a-dimmed-screen-lights-it-and-presses", kip, {
      wait(61000), expectBacklight(dayDim), tap("send"), wait(300), expectBacklight(day), expectText("+10"), expectText("HAPPY 60"),
    }},
    {"the-touch-that-wakes-the-board-presses-nothing", kip, {
      wait(91000), expectAsleep(true), tap("send"), wait(300), expectAsleep(false), expectBacklight(day), expectNoText("+10"),
      expectText("HAPPY 50"), expectNvs("dS", 0), tap("send"), wait(300), expectText("+10"), expectText("HAPPY 60"), expectNvs("dS", 1),
    }},
    // The board sleeps at 90,000 ms and the tap lands 1 ms later, inside the
    // touch driver's 4 ms between chip reads.
    {"a-touch-a-moment-after-the-board-sleeps-wakes-it", kip, {
      wait(90001), expectAsleep(true), tap("send"), wait(300), expectAsleep(false), expectBacklight(day), expectNoText("+10"),
    }},
    {"a-hold-that-wakes-the-board-opens-nothing", kip, {
      wait(91000), hold("scene-right", 900), wait(300), expectAsleep(false), expectNoText("CHOOSE CLIMBER"), expectText("HAPPY 50"),
    }},
    {"a-tap-on-the-bezel-that-wakes-the-board-logs-nothing", kip, {
      wait(91000), tap("bezel.left"), wait(300), expectAsleep(false), expectNoText("+2"), expectNvs("dA", 0),
    }},
    {"a-finger-resting-on-the-glass-keeps-the-screen-lit", kip, join({{wait(500)}, openLog, {
      rest("log.gap"), wait(100000), expectBacklight(day), expectAsleep(false), lift("log.gap"),
      wait(59000), expectBacklight(day), wait(1500), expectBacklight(dayDim), expectText("CLOSE"),
    }})},
    {"a-board-that-slept-past-midnight-wakes-on-the-new-day", kip, {
      wait(500), setRtc(2026, 12, 4, 23, 58), wait(150000), expectAsleep(true), expectNvs("ymd", 20261204),
      tap("scene-left"), wait(100), expectText("HAPPY 40 DEC 5 12:00 AM Kip"), expectNvs("ymd", 20261205), expectNvs("happy", 40),
    }},
  };
  // Night runs from 9 PM to 7 AM. A tap on the bezel keeps the screen awake
  // while a case waits for the hour to turn. The sky is checked in the top
  // left corner of Kip's place, the darkest blue by day and by night, and
  // the sleeping climber's Zzz reads as the letter Z.
  const Seed kipAt2059 = {1, 50, true, 0, 0, {2026, 12, 4, 20, 59}};
  const Seed kipAt2300 = {1, 50, true, 0, 0, {2026, 12, 4, 23, 0}};
  const Seed kipAt0659 = {1, 50, true, 0, 0, {2026, 12, 5, 6, 59}};
  const uint8_t night = 64;
  const uint8_t nightDim = 21;
  const Action daySky = expectColorIn(0, 21, 15, 10, 30, 146, 242);
  const Action nightSky = expectColorIn(0, 21, 15, 10, 10, 12, 34);
  std::vector<Scenario> nights = {
    {"at-9-pm-the-place-goes-dark-and-the-climber-falls-asleep", kipAt2059, {
      wait(500), expectBacklight(day), daySky, expectNoText("Z"), wait(30000), tap("bezel.left"), wait(31000),
      expectBacklight(night), nightSky, expectText("Z"), shot("night"),
    }},
    {"at-7-am-the-day-comes-back", kipAt0659, {
      wait(500), expectBacklight(night), nightSky, expectText("Z"), wait(30000), tap("bezel.left"), wait(31000),
      expectBacklight(day), daySky, expectNoText("Z"),
    }},
    {"a-pet-wakes-the-sleeping-climber-for-a-moment", kipAt2300, {
      wait(500), expectText("Z"), tap("pet"), wait(150), expectNoText("Z"), wait(1500), expectText("Z"),
    }},
    {"a-send-at-night-climbs-and-then-sleeps-again", kipAt2300, {
      wait(500), tap("send"), wait(300), expectText("+10"), expectNoText("Z"), wait(10000), expectText("Z"), expectNvs("dS", 1),
    }},
    {"a-workout-wakes-the-sleeping-climber-and-a-rest-lets-it-sleep-on", kipAt2300, {
      wait(500), expectText("Z"), tap("log"), wait(300), tap("log.warmup"), wait(300), expectText("+3"), expectNoText("Z"), wait(1500),
      expectText("Z"), tap("log"), wait(300), tap("log.rest"), wait(300), expectText("+4"), expectText("Z"),
    }},
    {"the-clock-sheet-keeps-the-scene-until-the-new-time-is-saved", kip, {
      wait(500), tap("log"), wait(300), tap("log.clock"), wait(300), tap("clock.ampm+"), wait(300), expectBacklight(day), daySky,
      tap("clock.save"), wait(800), expectBacklight(night), nightSky,
    }},
  };
  std::vector<Scenario> nightDims = {
    {"a-night-screen-dims-a-minute-after-the-last-touch", kipAt2300, {
      wait(500), expectBacklight(night), wait(60000), expectBacklight(nightDim),
    }},
  };
  // The lens of the headlamp, a color no art uses.
  const Action lens = expectColorIn(0, 20, 320, 180, 255, 236, 150);
  std::vector<Scenario> headlamp = {
    {"a-send-at-night-is-climbed-in-a-headlamp", kipAt2300, {
      wait(500), tap("send"), wait(800), lens, shot("headlamp-send"), wait(500), lens,
    }},
    {"an-attempt-at-night-wears-the-headlamp-too", kipAt2300, {
      wait(500), tap("attempt"), wait(300), lens, shot("headlamp-attempt"),
    }},
  };
  std::vector<Scenario> everyLamp;
  for (int c = 0; c < 4; ++c)
  {
    everyLamp.push_back({std::string("every-climber-climbs-at-night-in-a-headlamp-") + kNames[c], {c, 50, true, 0, 0, {2026, 12, 4, 23, 0}}, {
      wait(500), shot("asleep"), tap("send"), wait(800), lens, shot("send"), wait(12000), tap("attempt"), wait(400), lens, shot("attempt"),
    }});
  }
  // The evening call. Left alone from 6:58 PM, the board dims, sleeps at
  // 6:59:30, and its timer wakes it at 7 PM. The mark in the call's bubble is
  // a red no art uses.
  const Seed kipAt1858 = {1, 50, true, 0, 0, {2026, 12, 4, 18, 58}};
  const Action bubble = expectColorIn(0, 20, 320, 180, 232, 56, 64);
  std::vector<Scenario> calls = {
    {"a-tap-answers-the-call-and-presses-what-it-lands-on", kipAt1858, {
      wait(121000), expectTone(true), tap("send"), wait(300), expectText("+10"), expectNvs("dS", 1),
    }},
    {"a-climber-with-a-log-today-does-not-call", kipAt1858, {
      wait(500), tap("attempt"), wait(130000), expectTone(false), expectBuzz(false), expectNvs("lastCall", 0),
    }},
    {"a-rest-day-counts-as-a-log-and-brings-no-call", kipAt1858, {
      wait(500), tap("log"), wait(300), tap("log.rest"), wait(130000), expectTone(false), expectNvs("lastCall", 0),
    }},
    {"the-board-calls-once-a-day-even-after-a-restart", kipAt1858, {
      wait(121000), expectTone(true), wait(30000), reboot(), wait(132500), expectTone(false), expectNvs("lastCall", 20261204),
      setRtc(2026, 12, 5, 18, 59), wait(70000), expectAsleep(false), expectTone(true), expectNvs("lastCall", 20261205),
    }},
    {"no-call-from-9-pm", {1, 50, true, 0, 0, {2026, 12, 4, 21, 30}}, {
      wait(130000), expectTone(false), expectBuzz(false), expectNvs("lastCall", 0),
    }},
    {"a-call-waits-while-a-sheet-is-in-use", {1, 50, true, 0, 0, {2026, 12, 4, 18, 59}}, {
      wait(500), tap("log"), wait(30000), tap("bezel.left"), wait(40000), expectTone(false), expectText("WARM-UP"),
      wait(25000), expectTone(true), expectNoText("WARM-UP"), expectBacklight(day), bubble,
    }},
    {"the-cave-holds-the-call-until-play", {1, 50, true, 0, 0, {2026, 12, 4, 18, 59}}, join({{wait(500)}, openCave, {
      expectText("CHOOSE CLIMBER"), wait(60000), expectTone(false), expectText("CHOOSE CLIMBER"),
      tap("select.back"), wait(800), expectTone(true), bubble, expectNvs("lastCall", 20261204),
    }})},
    {"a-board-turned-on-after-7-pm-calls", {1, 50, true, 0, 0, {2026, 12, 4, 20, 30}}, {
      wait(1500), expectTone(true), expectBuzz(true), bubble, expectNvs("lastCall", 20261204),
    }},
  };
  std::vector<Scenario> callsFromSleep = {
    {"at-7-pm-a-climber-with-nothing-logged-calls", kipAt1858, {
      wait(500), expectTone(false), expectBuzz(false), wait(119000), expectAsleep(true), wait(1500), expectAsleep(false),
      expectBacklight(day), expectTone(true), expectBuzz(true), bubble, expectNvs("lastCall", 20261204), shot("call"),
    }},
    {"an-unanswered-call-ends-and-the-board-sleeps-again", kipAt1858, {
      wait(121000), expectTone(true), expectBuzz(true), expectBacklight(day), wait(60000), expectBacklight(dayDim), wait(30500), expectAsleep(true),
      wait(600000), expectAsleep(true), expectTone(false), expectBuzz(false),
    }},
    // A whole-screen paint takes 31 ms at the Core2's 40 MHz SPI clock, and the
    // speaker still stays on until a last note it held up has been heard.
    {"a-paint-before-the-calls-last-note-still-lets-it-be-heard", kipAt1858, {
      wait(120200), expectTone(true), stallBeforeLastNote(31), wait(2000), expectToneCut(false),
    }},
    // Untouched from 6:58:29 PM, the board sleeps in the last instant of
    // 6:59:59 PM, and 7 PM comes as it sets its sleep timer.
    {"a-call-due-as-the-board-falls-asleep-still-comes", kipAt1858, {
      wait(29000), tap("scene-left"), rtcTurnsAtSleepIn(), wait(90500), expectAsleep(true), wait(2000), expectAsleep(false),
      expectTone(true), expectNvs("lastCall", 20261204),
    }},
    {"an-answered-call-dims-a-minute-after-the-tap", kipAt1858, {
      wait(121000), tap("scene-left"), wait(59000), expectBacklight(day), wait(1500), expectBacklight(dayDim),
    }},
    {"a-board-asleep-past-9-pm-stays-quiet", {1, 50, true, 0, 0, {2026, 12, 4, 18, 0}}, {
      wait(100000), expectAsleep(true), setRtc(2026, 12, 4, 21, 5), wait(60000), expectAsleep(true), expectTone(false),
      expectNvs("lastCall", 0),
    }},
  };
  // The sleep timer counts an RC clock that can run 3% or 5% fast or slow.
  // Left alone from 5:56 PM, the board sleeps at 5:57:30, wakes minutes
  // before 7 PM, and shorter timers bring it to the call by 7:00:02 PM. From
  // 11:58 PM its hour-long timer wakes it to roll the day, 3,690 s after boot
  // on time, 3,585 s with the timer 3% fast, and 3,801 s with it 3% slow.
  auto timerAt = [](int ppm, Scenario c) {
    c.timerPpm = ppm;
    return c;
  };
  const Seed kipAt1756 = {1, 50, true, 0, 0, {2026, 12, 4, 17, 56}};
  const Seed kipAt2358 = {1, 50, true, 0, 0, {2026, 12, 4, 23, 58}};
  auto callAt7 = [&](int ppm) {
    std::string pace = std::to_string(std::abs(ppm) / 10000) + "-percent-" + (ppm > 0 ? "fast" : "slow");
    return timerAt(ppm, {"a-sleep-timer-" + pace + "-still-wakes-the-board-for-the-7-pm-call", kipAt1756, {
      wait(3839000), expectAsleep(true), expectTone(false), wait(3000), expectAsleep(false), expectTone(true), expectBacklight(day),
      expectNvs("lastCall", 20261204),
    }});
  };
  std::vector<Scenario> driftingTimers;
  for (int ppm : {30000, -30000})
  {
    std::string pace = ppm > 0 ? "fast" : "slow";
    uint32_t wakeMs = ppm > 0 ? 3585000 : 3801000;
    driftingTimers.push_back(callAt7(ppm));
    driftingTimers.push_back(timerAt(ppm, {"a-sleep-timer-3-percent-" + pace + "-still-wakes-the-board-each-hour", kipAt2358, {
      wait(wakeMs - 10000), expectAsleep(true), expectNvs("ymd", 20261204), wait(20000), expectAsleep(true), expectNvs("ymd", 20261205),
    }}));
  }
  for (int ppm : {50000, -50000}) { driftingTimers.push_back(callAt7(ppm)); }
  std::vector<Scenario> everyCall;
  for (int c = 0; c < 4; ++c)
  {
    everyCall.push_back({std::string("every-climber-calls-at-7-pm-") + kNames[c], {c, 50, true, 0, 0, {2026, 12, 4, 18, 58}}, {
      wait(121200), bubble, shot("wave"), wait(300), bubble, shot("wave-up"), wait(3000), bubble, shot("stand"),
    }});
  }
  for (const std::vector<Scenario> *more : {&sleep, &nights, &nightDims, &headlamp, &everyLamp, &calls, &callsFromSleep, &driftingTimers, &everyCall})
  {
    cases.insert(cases.end(), more->begin(), more->end());
  }

  // Touches around sleep. A thumb holding the board rests on the bezel. Once
  // it has been down half a second it is not using the board, so the screen
  // dims under it and the call rings. The board still sleeps only once every
  // finger is up.
  std::vector<Scenario> touchesAroundSleep = {
    {"a-resting-thumb-lets-the-screen-dim-and-the-board-sleeps-once-it-lifts", kip, {
      wait(500), rest("bezel.left"), wait(60000), expectBacklight(day), wait(1000), expectBacklight(dayDim),
      wait(89000), expectAsleep(false), expectBacklight(dayDim), lift("bezel.left"), wait(300), expectAsleep(true), expectBacklight(0),
    }},
    {"a-resting-thumb-does-not-hold-the-call", {1, 50, true, 0, 0, {2026, 12, 4, 18, 59}}, {
      wait(500), rest("bezel.left"), wait(70000), expectTone(true), expectBuzz(true), bubble, expectNvs("lastCall", 20261204),
      lift("bezel.left"),
    }},
    // The tap lifts before the touch driver's first read after the wake.
    {"a-2-ms-tap-wakes-the-board-and-presses-nothing", kip, {
      wait(91000), expectAsleep(true), hold("send", 2), wait(300), expectAsleep(false), expectBacklight(day), expectNoText("+10"),
      expectNvs("dS", 0), tap("send"), wait(300), expectText("+10"), expectNvs("dS", 1),
    }},
    // The tap lands in the ms the hour-long sleep timer runs out, so the touch
    // and the timer end the same sleep.
    {"a-2-ms-tap-as-the-sleep-timer-runs-out-wakes-the-board", kip, {
      wait(91000), expectAsleep(true), waitForSleepTimer(), hold("send", 2), wait(300), expectAsleep(false), expectBacklight(day),
      expectNoText("+10"), expectNvs("dS", 0),
    }},
  };
  std::vector<Scenario> tapsBesideAThumb = inEitherSlotOrder({
    {"a-tap-beside-a-resting-thumb-presses-on-the-dimmed-screen", kip, {
      wait(500), rest("bezel.left"), wait(100000), expectAsleep(false), expectBacklight(dayDim),
      tap("send"), wait(300), expectBacklight(day), expectText("+10"), expectNvs("dS", 1), lift("bezel.left"),
    }},
    // A finger that lands before the one that woke the board is up, or has
    // rested on the bezel half a second, is part of the touch that woke it.
    {"a-tap-beside-the-thumb-that-woke-the-board-presses-once-the-thumb-rests", kip, {
      wait(91000), expectAsleep(true), rest("bezel.left"), wait(200), tap("send"), wait(300), expectAsleep(false),
      expectNoText("+10"), expectNvs("dS", 0), tap("send"), wait(300), expectText("+10"), expectNvs("dS", 1), lift("bezel.left"),
    }},
    {"a-tap-beside-the-finger-that-woke-the-board-presses-once-it-lifts", kip, {
      wait(91000), expectAsleep(true), rest("scene-left"), wait(200), tap("send"), wait(1000), expectAsleep(false),
      expectNoText("+10"), expectNvs("dS", 0), lift("scene-left"), wait(300), tap("send"), wait(300), expectText("+10"),
      expectNvs("dS", 1), expectNoText("CHOOSE CLIMBER"),
    }},
  });
  for (const std::vector<Scenario> *more : {&touchesAroundSleep, &tapsBesideAThumb})
  {
    cases.insert(cases.end(), more->begin(), more->end());
  }

  // Presence with the other features. A round of Catch is played by tilting,
  // and it counts as using the board until it ends: PLAY opens about 25 s
  // before the round's end, and the minute before the screen dims starts
  // there.
  std::vector<Scenario> roundsHoldSleep = {
    {"a-round-of-catch-keeps-the-screen-lit-until-a-minute-after-it-ends", kip, join({{wait(500)}, openLog, playWithDayTilts, {
      wait(60000), expectBacklight(day), expectText("TIME!"), wait(25000), expectBacklight(dayDim), wait(30000), expectAsleep(true),
    }})},
  };
  // PLAY opens at 6:59:45 PM, so the round runs past 7 PM to 7:00:10.
  std::vector<Scenario> roundsHoldCalls = {
    {"the-call-waits-for-a-round-of-catch-and-a-minute-after-it", {1, 50, true, 0, 0, {2026, 12, 4, 18, 59}}, join({{wait(44500)}, openLog, playWithDayTilts, {
      wait(15000), expectTone(false), expectNoText("TIME!"), expectText("SCORE"),
      wait(52200), expectTone(false), expectText("TIME!"), wait(16000), expectTone(true), bubble, expectNoText("TIME!"),
    }})},
  };
  // A tired climber sweats and asks for a rest only while it idles awake: not
  // asleep at night, and not while it calls, which has a bubble of its own.
  // The REST? bubble shows 3 s of every 5 s, so a check each second meets it.
  auto atTime = [](Seed s, int hour, int minute) {
    s.clock[3] = hour;
    s.clock[4] = minute;
    return s;
  };
  const Action sweat = expectColorIn(0, 20, 320, 180, 130, 200, 255);
  const Action noSweat = expectNoColorIn(0, 20, 320, 180, 130, 200, 255);
  std::vector<Action> noRestAsk;
  for (int i = 0; i < 6; ++i)
  {
    noRestAsk.push_back(wait(1000));
    noRestAsk.push_back(expectNoText("REST?"));
  }
  std::vector<Scenario> tiredAtNight = {
    {"a-tired-climber-asleep-at-night-neither-sweats-nor-asks-for-a-rest", atTime(kipWithEnergy(30), 23, 0), join({{
      wait(500), expectText("Z"), noSweat,
    }, noRestAsk, {
      noSweat, shot("tired-asleep"),
    }})},
  };
  std::vector<Scenario> tiredCalls = {
    {"a-tired-climber-calls-without-sweating-or-asking-for-a-rest", atTime(kipWithEnergy(30), 20, 30), join({{
      wait(1500), expectTone(true), bubble, noSweat,
    }, noRestAsk, {
      noSweat, wait(28000), expectText("REST?"), sweat,
    }})},
  };
  // Kip's send takes 8 s, and its banner shows from then for 2.2 s.
  std::vector<Scenario> levelUpAtNight = {
    {"a-climber-stays-awake-for-a-level-up-at-night-and-then-sleeps", atTime(grown(1, kStages[1].days - 1, 0), 23, 0), {
      wait(500), expectText("Z"), tap("send"), wait(8600), expectText("LEVEL UP!"), expectNoText("Z"), shot("level-up-at-night"),
      wait(2500), expectNoText("LEVEL UP!"), expectText("Z"),
    }},
  };
  for (const std::vector<Scenario> *more : {&roundsHoldSleep, &roundsHoldCalls, &tiredAtNight, &tiredCalls, &levelUpAtNight})
  {
    cases.insert(cases.end(), more->begin(), more->end());
  }
  return cases;
}
