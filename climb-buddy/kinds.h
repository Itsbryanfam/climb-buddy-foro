#pragma once

// What the log and day paths in pet.h tell each feature's rule: which kind
// of log it was, and how the days since the pet's saved day went.

enum class LogKind { Attempt, Send, WarmUp, Training, Endurance, Rest };

// How the days since a pet's saved day went. The pet of a climber who is
// not shown is paused, so its days away pass without decay.
enum class Gap { Lived, Paused };
