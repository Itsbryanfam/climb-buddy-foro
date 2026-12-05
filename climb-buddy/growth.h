#pragma once

// Life stages. A climber grows by logged days: days with any log, rest
// included. The day's first log counts the day, so more logs that day add
// nothing, and a day without one takes nothing away. A stage once reached is
// kept. pet.h includes this after the structs it uses.

#include "stages.h"
#include "switches.h"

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
