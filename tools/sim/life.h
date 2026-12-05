// Days in a climber's life with the board, for tools/eval/ab.py. A build with
// -DSIM_LIFE runs these in place of the bench scenarios. They touch the board
// only with taps, waits, clock changes, tilts and restarts, and find the log
// sheet's tiles by the labels drawn on them, so they run on every variant of
// the sketch: where a variant draws no such label, the tap is skipped.
//
// Before every jump of the clock the board is left alone for two minutes,
// long enough to dim and fall asleep if it does, because tools/eval/power.py
// charges the skipped hours at the state the board is in when the clock
// jumps. The first touch after a jump lands on bare scenery, where on a board
// that dimmed or slept it does nothing but wake the board.

void add(std::vector<Action> &steps, std::initializer_list<Action> more) { steps.insert(steps.end(), more); }

void later(std::vector<Action> &steps, int year, int month, int day, int hour, int minute, const char *what)
{
  add(steps, {wait(120000), setRtc(year, month, day, hour, minute), label(what), wait(300), tap("scene-left"), wait(500)});
}

// A jump straight into a restart, which wakes the board without a touch.
void restartLater(std::vector<Action> &steps, int year, int month, int day, int hour, int minute, const char *what)
{
  add(steps, {wait(120000), setRtc(year, month, day, hour, minute), label(what), reboot(), wait(2500)});
}

void logTile(std::vector<Action> &steps, const char *text, int after = 1500)
{
  add(steps, {tap("log"), wait(500), tapLabel(text), wait(after)});
}

// Closes whatever the last tile opened, by whichever of these it shows.
void closeSheet(std::vector<Action> &steps)
{
  add(steps, {tapLabel("Tap to close"), wait(300), tapLabel("BACK"), wait(300), tapLabel("CLOSE"), wait(1000)});
}

void switchClimber(std::vector<Action> &steps, const char *name)
{
  logTile(steps, "CLIMBER", 900);
  add(steps, {tapLabel(name), wait(1000), tapLabel("CONFIRM"), wait(1200)});
}

std::vector<Scenario> lifeScenarios(void)
{
  std::vector<Scenario> all;
  {
    std::vector<Action> s;
    add(s, {label("morning"), wait(3000), tap("pet"), wait(2500), tap("pet"), wait(2500)});
    later(s, 2026, 12, 5, 16, 0, "gym");
    logTile(s, "WARM-UP", 2000);
    add(s, {tap("attempt"), wait(3000), tap("attempt"), wait(2500), tap("send"), wait(3000),
            tap("attempt"), wait(2500), tap("send"), wait(3000)});
    logTile(s, "TRAINING", 2000);
    logTile(s, "SESSION", 3000);
    closeSheet(s);
    later(s, 2026, 12, 5, 19, 30, "evening");
    add(s, {tap("pet"), wait(3000)});
    later(s, 2026, 12, 5, 22, 28, "night-climb");
    add(s, {tap("attempt"), wait(3000), tap("send"), wait(3000)});
    logTile(s, "ENDURANCE", 3000);
    later(s, 2026, 12, 6, 2, 0, "overnight");
    add(s, {wait(3000)});
    later(s, 2026, 12, 6, 7, 15, "next-morning");
    add(s, {tap("pet"), wait(2500), tap("pet"), wait(3000)});
    all.push_back({"climbing-day", {1, 50, true, 0, 0, {2026, 12, 5, 7, 30}}, s});
  }
  {
    std::vector<Action> s;
    add(s, {label("morning"), wait(3000), tap("pet"), wait(3000)});
    later(s, 2026, 12, 6, 12, 30, "noon");
    add(s, {wait(2000)});
    later(s, 2026, 12, 6, 16, 0, "afternoon");
    add(s, {wait(2000)});
    add(s, {wait(120000), setRtc(2026, 12, 6, 18, 55), label("evening"), wait(65 * 60000)});
    add(s, {tap("scene-left"), wait(1100)});
    logTile(s, "REST", 3000);
    add(s, {tap("pet"), wait(3000)});
    all.push_back({"lazy-day", {1, 50, true, 0, 0, {2026, 12, 6, 8, 0}}, s});
  }
  {
    // Twelve of the fourteen days are logged; on days 4 and 11 nobody touches the board.
    std::vector<Action> s;
    add(s, {label("day-1"), wait(2000)});
    logTile(s, "WARM-UP");
    later(s, 2026, 12, 8, 18, 0, "day-2");
    add(s, {tap("attempt"), wait(1200), tap("send"), wait(1200)});
    logTile(s, "TRAINING");
    later(s, 2026, 12, 9, 18, 0, "day-3");
    logTile(s, "ENDURANCE");
    add(s, {tilt(0, 0, -1000), wait(1000), tilt(0, 0, 1000), wait(800)});
    later(s, 2026, 12, 11, 18, 0, "day-5");
    logTile(s, "SESSION", 2000);
    closeSheet(s);
    later(s, 2026, 12, 12, 11, 0, "day-6");
    add(s, {tap("attempt"), wait(1200), tap("send"), wait(1200)});
    logTile(s, "WARM-UP");
    later(s, 2026, 12, 13, 11, 0, "day-7");
    logTile(s, "REST");
    restartLater(s, 2026, 12, 14, 18, 0, "day-8");
    logTile(s, "TRAINING");
    later(s, 2026, 12, 15, 18, 0, "day-9");
    logTile(s, "STATS", 1500);
    closeSheet(s);
    logTile(s, "ENDURANCE");
    later(s, 2026, 12, 16, 18, 0, "day-10");
    switchClimber(s, "DUSTY");
    logTile(s, "TRAINING");
    later(s, 2026, 12, 18, 18, 0, "day-12");
    logTile(s, "PLAY", 1200);
    add(s, {tilt(-700, 0, 700), wait(800), tilt(700, 0, 700), wait(800), tilt(0, 0, 1000), wait(800)});
    closeSheet(s);
    logTile(s, "ENDURANCE");
    later(s, 2026, 12, 19, 11, 0, "day-13");
    switchClimber(s, "KIP");
    logTile(s, "WARM-UP");
    later(s, 2026, 12, 20, 11, 0, "day-14");
    logTile(s, "CLOCK", 1200);
    add(s, {tapLabel("CANCEL"), wait(900)});
    logTile(s, "REST", 2500);
    all.push_back({"two-weeks", {1, 50, true, 0, 0, {2026, 12, 7, 18, 0}}, s});
  }
  return all;
}
