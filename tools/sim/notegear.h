// sim --check-note-gear stages the cave's note for each climber at every
// stage, resting and hopping, and checks that the gear the climber wears
// there stays inside the note's frame. Each gear that crosses into the frame
// prints one line, and the exit status is the number of such lines.

namespace notegear
{
  int check(void)
  {
    const Rect &note = kNoteRect;
    const Rect inner = {note.x + kLimeSlice, note.y + kLimeSlice, note.w - 2 * kLimeSlice, note.h - 2 * kLimeSlice};
    int misses = 0, worn = 0;
    for (int who = 0; who < kCharacterCount; ++who)
    {
      for (int stage = 0; stage < kStageCount; ++stage)
      {
        for (bool hop : {false, true})
        {
          Rect gear = caveGearRect(caveClimber(who, infoClimberRect(hop), hop), gearFor(who, stage));
          if (rectEmpty(gear)) { continue; }
          worn += 1;
          Rect kept = clipRect(gear, inner);
          if (kept.x == gear.x && kept.y == gear.y && kept.w == gear.w && kept.h == gear.h) { continue; }
          misses += 1;
          printf("%s at stage %s %s: the gear at {%d, %d, %d, %d} crosses %d rows and %d columns into the frame, whose inside is {%d, %d, %d, %d}\n",
                 kCharacters[who].name, kStages[stage].name, hop ? "hopping" : "resting", gear.x, gear.y, gear.w, gear.h, gear.h - kept.h,
                 gear.w - kept.w, inner.x, inner.y, inner.w, inner.h);
        }
      }
    }
    if (misses == 0) { printf("%d gears stayed inside the note's frame\n", worn); }
    return misses;
  }
}
