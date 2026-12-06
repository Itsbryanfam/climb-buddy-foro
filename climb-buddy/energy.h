#pragma once

// Energy, a climber's second need. Climbing and training spend it, harder
// work more. A logged rest brings back a lot and each new day some. Below
// kEnergyTired the climber looks tired and asks for a rest. Energy never
// changes happiness or the points a log earns, so logging always pays.

#include "kinds.h"
#include "switches.h"

struct Energy {
  int level;
};

const int kEnergyFull = 100;
const int kEnergyTired = 35;
const int kEnergyRest = 60;
const int kEnergyPerDay = 10;

const int kSpendWarmup = 5;
const int kSpendAttempt = 10;
const int kSpendSend = 20;
const int kSpendTraining = 25;
const int kSpendEndurance = 30;

inline int energyChange(LogKind kind) {
  switch (kind) {
    case LogKind::Attempt:
      return -kSpendAttempt;
    case LogKind::Send:
      return -kSpendSend;
    case LogKind::WarmUp:
      return -kSpendWarmup;
    case LogKind::Training:
      return -kSpendTraining;
    case LogKind::Endurance:
      return -kSpendEndurance;
    case LogKind::Rest:
      return kEnergyRest;
  }
  return 0;
}

inline void addEnergy(Energy &e, int change) {
  e.level += change;
  if (e.level < 0) {
    e.level = 0;
  }
  if (e.level > kEnergyFull) {
    e.level = kEnergyFull;
  }
}

inline void logEnergy(Energy &e, LogKind kind) {
  if (kEnergy) {
    addEnergy(e, energyChange(kind));
  }
}

// Each day the climber lives through brings some back. A paused climber's
// time stands still, so its days away bring back nothing, just as they cost
// it no happiness.
inline void restOvernight(Energy &e, int days, Gap gap) {
  if (kEnergy && gap == Gap::Lived) {
    addEnergy(e, days * kEnergyPerDay);
  }
}

inline bool tired(const Energy &e) {
  return kEnergy && e.level < kEnergyTired;
}
