#pragma once

// Life stages. A climber grows by logged days: days with any log, rest
// included. The day's first log counts the day, so more logs that day add
// nothing, and a day without one takes nothing away. A stage once reached is
// kept. pet.h includes this after the structs it uses.

#include "switches.h"

struct Stage {
  int days;
  const char *name;
};

const Stage kStages[] = {
  {0, "ROOKIE"},
  {3, "SCRAMBLER"},
  {7, "SENDER"},
  {30, "CRUSHER"},
  {100, "LEGEND"},
};
const int kStageCount = sizeof(kStages) / sizeof(kStages[0]);

inline int stageFor(int loggedDays) {
  int stage = 0;
  while (stage + 1 < kStageCount && loggedDays >= kStages[stage + 1].days) {
    stage += 1;
  }
  return stage;
}

inline void growOnLog(Growth &g, bool firstToday) {
  if (!kGrowth || !firstToday) {
    return;
  }
  g.loggedDays += 1;
  int reached = stageFor(g.loggedDays);
  if (reached > g.stage) {
    g.stage = reached;
  }
}
