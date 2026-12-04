#pragma once

// Change these if a reward feels too big or too small.
// They are the only place the point values live.

const int kGainAttempt = 2;
const int kGainSend = 10;
const int kGainWarmup = 3;
const int kGainTraining = 5;
const int kGainEndurance = 5;
const int kGainRest = 4;

// Happiness lost per day with no logged activity.
// A logged rest (or any log) protects that day.
const int kDailyDecay = 10;

// Most happiness the buttons can add in one day. The meter still stops at 100.
const int kDailyCap = 40;
