#pragma once

// The life stages and the logged days each one needs. growth.h holds the
// rule that moves a climber through them, and the scene shows them.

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
