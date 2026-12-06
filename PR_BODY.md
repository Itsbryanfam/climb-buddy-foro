## Why

This brings three rounds of work from Bryan's fork back to climb-buddy. Each round was reviewed and merged in the fork first:

1. **Play.** The play screen was rebuilt for speed and feel, with every claim measured on the real sketch ([fork #1](https://github.com/Itsbryanfam/climb-buddy-foro/pull/1)).
2. **QA.** A toolchain now tests the whole app, including what is hard to test by hand, and the bugs it found are fixed ([fork #2](https://github.com/Itsbryanfam/climb-buddy-foro/pull/2)).
3. **Tamagotchi.** The pet now feels like a Tamagotchi. Each feature stayed only if a blind Gemini Neon judge preferred the app with it. Night climbs also get headlamps ([fork #3](https://github.com/Itsbryanfam/climb-buddy-foro/pull/3)).

This branch's `main` is an ancestor, so it merges without conflicts. The fork's working notes (`.audit/`) are left out. Only the blind-judging record comes along, as `tools/eval/judging.md`.

![Key frames from the final build](https://raw.githubusercontent.com/Itsbryanfam/climb-buddy-foro/5bb205dc55e311bdc3ff7e4cfa017e96958e34e7/media/tamagotchi_features_key_frames.png)

## What changes for a climber

- **Smoother screen.** The climber moves on every frame with a shadow and dust. Each place has a little ambient life, such as a hawk, birds, light motes, or gulls.
- **Log sheet.** It is now a tile sheet with the points on each tile and a TODAY counter. Every log floats its points, UNDO takes it back for 5 s, and tapping the climber pets it.
- **Sleep.**
  - **Dimming.** The screen dims after a minute alone. At 90 s it turns off and the board light-sleeps.
  - **Waking.** Any touch wakes it, and that touch presses nothing.
  - **Battery.** The estimated life is 34.9 h, against 5.5 h without sleep.
- **Night.** From 9 pm to 7 am each place shows its night version and the climber sleeps at home. A night attempt or send is climbed in a headlamp.
- **The 7 pm call.** On a day with nothing logged, the board wakes, plays a short tune, buzzes, and the climber waves. It calls at most once a day, and never from 9 pm to 8 am.
- **Growth.**
  - **Stages.** ROOKIE, SCRAMBLER at 3 logged days, SENDER at 7, CRUSHER at 30, and LEGEND at 100.
  - **What a new stage brings.** Each one adds gear drawn for each climber, shown in play and in the climber picker, and a LEVEL UP! banner.
- **STATS.** It shows the stage, days together, climbs and sends, the streak, and this week against the best week.
- **Energy.** Logs spend it, and a logged rest and each new day bring it back. Below 35 the climber sweats and asks **REST?**. Energy never lowers happiness or points.
- **Catch.** **PLAY** on the log sheet starts a 25 s game steered by tilting the board.
- **One pet for all four climbers.** A board that ran the current sketch keeps its climber, happiness, day counts, and session counts.

## Round 1: speed and feel

Each paint now diffs a `Scene` value against the scene on screen, and pushes only the changed rects in one SPI transaction.

| Whole tour | Before | After |
|---|---|---|
| SPI traffic | 4536.8 KB/s | 132.3 KB/s |
| Changed frames during a send | 9.0 /s | 29.7 /s |
| Tap to visible response, median | 33 ms | 4 ms |
| Shortest touch target | 17 px | 36 px |

The renderer change was pixel-identical to the old sketch: 0 of 7,054 instants differ.

## Round 2: QA toolchain and the bugs it found

- **`tools/qa.sh`** runs every check with one command.
- **The simulator** builds the real sketch against the real M5GFX code and M5Unified's touch handling, on a virtual clock.
- **Acceptance cases.** There is one case per rule in the README, and they read what is on screen.
- **Fuzzer.** It plays seeded random touches, clock jumps, and power cuts between flash writes, against a model of every allowed change.
- **Sanitizers.** The simulator builds with AddressSanitizer and UndefinedBehaviorSanitizer.
- **Static checks.** One check guards the stack budget, and another checks that the art headers match their sources.
- **A serial trace** reports from a real board.

Bugs it found and fixed:
- A pet left on past midnight never started a new day.
- Saving the clock could decay happiness to 0.
- A power cut mid-save could decay happiness for days that never passed.
- Session counts were lost at every reboot.
- A finger resting on the glass made other taps dead.
- A thumb on the bezel opened the climber picker.
- A boot near the `millis()` wrap froze painting.

## Round 3: Tamagotchi features, judged blind

For each feature, `tools/eval/ab.py` built the app with and without it. It recorded three simulated days from each as captioned videos with event logs and battery estimates, and a seed dealt them to Version 1 and Version 2. A `gemini-4-neon-xhigh` judge saw only that packet. A second judge saw a twin packet with the labels swapped. A feature stayed only if the version with it won both rounds.

| Feature | Round 1 | Round 2 | Result |
|---|---|---|---|
| Sleep | won (5) | won (5) | kept |
| Night | won (4) | won (4) | kept |
| Headlamp | no real difference (5) | won (4) | kept as requested |
| Evening call | won (4) | won (4) | kept |
| Growth | won (4) | won (4) | kept |
| STATS | won (4) | won (4) | kept |
| Energy | won (3) | won (3) | kept |
| Catch | won (4) | won (3) | kept |
| One pet per climber | lost (4) | not run | dropped |

The number in brackets is the judge's confidence. The judge preferred one shared pet, so switching climbers keeps the pet's state.

A panel of three models (Claude Opus, Gemini Neon and Claude Sonnet) then reviewed the code. Every finding was fixed with a check that fails without its fix, including these:
- Catch read the tilt backwards on a real Core2.
- The 7 pm call could slip to 8 pm.
- A touch right as the board fell asleep was lost.
- A power cut during a clock save could cost a day.

![The climber picker before and after: each climber wears the pet's gear](https://raw.githubusercontent.com/Itsbryanfam/climb-buddy-foro/5bb205dc55e311bdc3ff7e4cfa017e96958e34e7/media/climber_picker_gear_before_after.png)

## Checks

- **`tools/qa.sh` on this branch:** all 8 checks pass. That covers 246 acceptance cases, redraw parity across 73,819 instants with 0 differences, 200 sanitized fuzz seeds, both Core2 builds, and the stack check.
- **Fuzz seeds 1 to 3000:** all clean over 259.82 simulated hours. The runs include power cuts, sleep-clock drift up to ±5%, thumbs resting on the bezel, and taps of 1 to 5 ms.
- **Core2 build, against the current `main`:**

| Measure | Value | Change from `main` |
|---|---|---|
| Flash | 3,550,227 bytes (54%) | +591,828, mostly night scenes, gear, and ambient art |
| Globals | 34,592 bytes | +5,888 |
| Stack, worst case | 34.2% of the 8 KB loop task | |

## Saves

- **Format.** Saves are one 120-byte blob, written in a single NVS write.
- **Older boards.** A board that ran the current sketch keeps its separate keys, and they load into the one pet. A day it had already logged counts toward growth and the streak.

## Confirm on a board

All of this was tested in the simulator, not on a Core2.
- **Catch.** Lean the board left, and the climber should run left. The sign comes from M5Stack's axis diagram and the MPU6886 datasheet.
- **The night screen just before sleep.** It sits near the bottom of the AXP192's backlight range. Check that it is still readable.
- **Touches around sleep.** The handling is tested against M5Unified's real touch and sleep code, but only in the simulator.

## Reviewing

- **Start with the README.** "How to use this version" and "What the pet does" describe every rule. "Check a change before you upload" and "Judge a change blind" describe the tools.
- **Read the fork's PRs for each round.** [#1](https://github.com/Itsbryanfam/climb-buddy-foro/pull/1), [#2](https://github.com/Itsbryanfam/climb-buddy-foro/pull/2) and [#3](https://github.com/Itsbryanfam/climb-buddy-foro/pull/3) have the per-round discussion and reviews.

## Demo

These are simulator recordings of this branch. Each opens in GitHub's video player.

- **[A climbing day](https://github.com/Itsbryanfam/climb-buddy-foro/blob/5bb205dc55e311bdc3ff7e4cfa017e96958e34e7/media/climbing_day_night_headlamp_climb_and_sleep.mp4):** sleep, then a night attempt and send in a headlamp.
- **[A day with nothing logged](https://github.com/Itsbryanfam/climb-buddy-foro/blob/5bb205dc55e311bdc3ff7e4cfa017e96958e34e7/media/lazy_day_evening_call.mp4):** the 7 pm call.
- **[Two weeks](https://github.com/Itsbryanfam/climb-buddy-foro/blob/5bb205dc55e311bdc3ff7e4cfa017e96958e34e7/media/two_weeks_with_gear_in_the_climber_picker.mp4):** level-ups, STATS, energy and REST, climber switches with gear in the picker, and Catch.
