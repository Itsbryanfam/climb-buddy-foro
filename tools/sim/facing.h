// sim --check-facing stages each climber the way the scene does, every
// kTickMs, while it idles in each mood and while it plays each action, and
// checks that a climber moving sideways faces the way it goes. A tick counts
// as a move when the climber covers 2 px or more, and as a miss when the
// drawing faces against the move both before and after it, so a turn or a
// change of pose is not a miss. Each miss prints one line, and the exit
// status is the number of misses.

namespace facing
{
  int check(void)
  {
    struct Run
    {
      const char *name;
      int act;
      int happiness;
    };
    const Run runs[] = {
      {"idling happy", kActIdle, 100},
      {"idling okay", kActIdle, 50},
      {"trying", kActTry, 100},
      {"climbing", kActClimb, 100},
    };
    const uint32_t start = 100000, span = 8000;
    int misses = 0;
    int moves = 0;
    for (int who = 0; who < kCharacterCount; ++who)
    {
      for (const Run &run : runs)
      {
        gAct = run.act;
        gActStart = start;
        Actor before = {};
        for (uint32_t now = start; now < start + span; now += kTickMs)
        {
          PlayScene scene = {};
          stageClimber(scene, who, run.happiness, now);
          if (gAct != run.act) { break; }
          const Actor &after = scene.actor;
          int moved = after.x - before.x;
          if (before.frame && std::abs(moved) >= 2)
          {
            moves += 1;
            Facing against = moved > 0 ? Facing::Left : Facing::Right;
            if (shownFacing(before) == against && shownFacing(after) == against)
            {
              misses += 1;
              printf("%s %s: moved %+d px at %u ms, facing the other way\n", kCharacters[who].name, run.name, moved, now - start);
            }
          }
          before = after;
        }
      }
    }
    gAct = kActIdle;
    if (misses == 0) { printf("%d moves faced the way the climber went\n", moves); }
    return misses;
  }
}
