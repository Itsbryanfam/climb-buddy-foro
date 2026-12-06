#pragma once

// What the log path in pet.h tells each feature's rule: which kind of log it
// was.

enum class LogKind { Attempt, Send, WarmUp, Training, Endurance, Rest };
