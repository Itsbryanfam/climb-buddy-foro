# Tamagotchi features plan

## Goal

Make climb-buddy feel like a Tamagotchi for a climber. Build every recommendation from the gap analysis, plus headlamps on night climbs, which the user asked for. QA each feature with the repo's tools. Keep a feature only if a blind Gemini Neon judge prefers the app with it.

A feature is done when all of these hold:

1. `tools/qa.sh` passes with the feature on. That means acceptance cases for every rule it adds, fuzzer rules for every state it changes, full-redraw parity, sanitizers, both Core2 builds, and the 50% stack budget.
2. The build with the feature off also compiles and passes its own cases.
3. The README describes the feature.

After the judging, a kept feature loses its switch and becomes plain code. A dropped feature leaves no code, art, cases, fuzzer rules, or README text behind.

## Features and switches

Every feature is on by default. Defining the switch turns it off. `climb-buddy/features.h` maps each define to a `constexpr bool`, for example `kNight`. Code branches with `if (kNight)` rather than `#ifdef`, so every line compiles in every build and the cleanup can delete branches by hand. Use `#if` only where the off build must not carry art in flash.

| Define that turns it off | Feature | Owner |
|---|---|---|
| `CLIMB_BUDDY_SHARED_PET` | One pet per climber. Each climber keeps its own happiness, day, session, growth, stats, and energy. Switching climbers swaps pets. | A1 |
| `CLIMB_BUDDY_NO_SLEEP` | The screen dims after 60 s without a touch and sleeps after 90 s. A touch wakes it, and the waking touch presses nothing. | B1 |
| `CLIMB_BUDDY_NO_NIGHT` | From 21:00 to 07:00 the scene is the night version, the climber sleeps with Zzz, and the backlight dims. | B1 |
| `CLIMB_BUDDY_NO_HEADLAMP` | A log at night is a night climb, and the climber wears a headlamp with a light beam while it climbs. The user asked for this. | B1 |
| `CLIMB_BUDDY_NO_CALLS` | At 19:00, if nothing was logged today, the board wakes, the climber calls with an alert, and it plays a tone and buzzes. It calls at most once a day and never between 21:00 and 08:00. | B1 |
| `CLIMB_BUDDY_NO_GROWTH` | Life stages earned by logged days, each with its own gear and a level-up moment. | B2 |
| `CLIMB_BUDDY_NO_STATS` | A STATS sheet with days together, current and best streak, total climbs and sends, and this week against the best week. | B2 |
| `CLIMB_BUDDY_NO_ENERGY` | Energy that training spends and rest restores. A tired look when it runs low. It never lowers happiness or points. | B3 |
| `CLIMB_BUDDY_NO_GAME` | A PLAY tilt mini-game on the motion sensor. It earns no happiness. | B3 |

## Data shapes (A1 owns them)

- **`Pet`** (`climb-buddy/pet.h`) holds everything saved for one climber:
  - happiness
  - `Progress` (today)
  - `Session`
  - `Growth`: born day, logged days, stage
  - `Stats`: streak, best streak, total attempts, total sends, total logs, the week's start day, the week's gain, best week
  - `Energy`: level from 0 to 100

  Feature owners fill in the rules for their fields, and A1 adds the fields themselves.
- **Rules.** There is one log path, `applyLog(Pet &, kind, today)`, which returns the points earned. There is one day path, `rollToToday(Pet &, today)`. Each feature's part is a function in that feature's header, and the two paths call it, so there is one way to do each task.
- **Pets.** `Pet pets[kCharacterCount]` holds the pets. `pet()` returns the active climber's pet, or `pets[0]` when `SHARED_PET` is on.
- **Inactive climbers are paused.** Only the active climber's day rolls. Switching to a climber relabels its saved day to today with no decay.
- **`World`** holds board-wide state that has to survive a reboot. For now that is only `lastCallYmd`, for the calls.
- **`Saved` v2** is version 2, then `pets[4]`, then `World`. It is written field by field over zeros, with its size pinned by a `static_assert`, in one NVS write.
  - Loading a v2 blob reads everything.
  - A v1 blob (68 bytes) or the old separate keys load into the active climber's pet.
  - The other climbers start fresh, at happiness 50 and born today.
- **`Presence`** (B1 owns it): `enum class Presence { Awake, Dim, Asleep, Calling }` is the one source of truth for the screen and backlight. One function, `stepPresence(now, touched)`, makes every transition.

## Stages

Stages A1 and A2 run in parallel and are merged before stage B. B1, B2, and B3 then run in parallel. After them come integration, judging, cleanup, and the PR. Every owner works in its own worktree off `cursor/tamagotchi-816c`.

### A1 firmware foundation

- **Files.** `climb-buddy/*` (new `features.h` and `pet.h`), `tools/convert_art.py`, `climb-buddy/generated/*`, `tools/sim/sim.cpp` (only the readback in `savedFields`), `tools/sim/fuzz.h` (only per-pet rules), `tools/sim/qa_cases.h` (only new cases), and `README.md`.
- **Pet model and saves.** Build the `Pet` and `World` model and `Saved` v2 with its migrations, and the per-climber pets behind `SHARED_PET`.
- **Accessory anchors.** `convert_art.py` writes a head anchor for every frame of every pose: the top centre of the opaque silhouette, plus the facing. Add `drawAccessory` to `play.h`. The headlamp and the gear both use these anchors.
- **Tool row.** The log sheet's tool row gets four tiles: CLIMBER, CLOCK, STATS, and PLAY. STATS and PLAY open empty sheets with a BACK button, so B2 and B3 only fill them in.
- **Checks.** Add cases for per-climber pets, switching, pausing, and all three migrations. Update the fuzzer's model for per-climber pets. `tools/qa.sh` must pass with the feature on and with `SHARED_PET` defined.

### A2 simulator and judging foundation

- **Files.** `tools/sim/shim/*`, `tools/sim/sim.cpp` (ops and recorder), new `tools/eval/*`, and new scenario files.
- **Shims.** Add `M5.Speaker.tone` and `M5.Power.setVibration`, both recorded with their times. Add the backlight, through `M5.Display.setBrightness`, `sleep`, and `wakeup`. Add `M5.Power.lightSleep` with timer and touch wake: virtual time jumps to whichever comes first. Add `M5.Imu.getAccel`, fed by a `tilt(x, y, z)` op.
- **QA ops.** Add `expectTone`, `expectBuzz`, `expectBacklight`, `expectAsleep`, and `tilt`.
- **Recorder.** The recorder writes MP4. Each frame is the screen with a caption strip below it that shows the simulated clock and any tone, buzz, or sleep event. The screen shows backlight dimming and darkness. Long stretches with nothing changing compress to a short "time passes" card.
- **Judging tools.**
  - `tools/eval/ab.py` builds two variants by defines, records the same scenarios for both, and labels them Version 1 and Version 2 at random. The key goes outside the packet. It writes the packet: the videos, neutral event logs, and a facts sheet.
  - `tools/eval/power.py` estimates battery hours on the Core2's 390 mAh battery from the recorded backlight, CPU-awake, light-sleep, speaker, and vibration time. Its assumptions are stated, and both versions use the same ones.
  - `tools/eval/judge_prompt.md` holds the neutral prompt.
- **Scenarios.** Write three day-in-the-life scenarios that use only taps, waits, clock settings, tilts, and reboots, so they run on any variant:
  - **A climbing day:** morning, a gym session in the afternoon, the evening, a night climb, sleep, and the next morning.
  - **A lazy day:** nothing logged, the evening call, then a logged rest.
  - **Two weeks fast-forwarded:** logs on most days, a check of stats, switching climbers.

### B1 presence (sleep, night, headlamp, calls)

- **Owns** `climb-buddy/presence.h` and the night art step in `convert_art.py`. Night versions of each background are graded from the day art at conversion time and get stars.
- **Hooks** go in `loop()`, `paint()`, and the `Scene` for night, sleeping, the headlamp and beam, and the call alert.
- **Wake.** On wake, roll the day before painting.
- **Checks.** Add acceptance cases and fuzzer rules for each rule.

### B2 progression (growth, stats)

- **Owns** `climb-buddy/growth.h` and `climb-buddy/stats.h`, the gear art (small pixel-art accessories), the STATS sheet, and the level-up moment.
- **Checks.** Add cases and fuzzer rules for each rule.

### B3 vitals and play (energy, tilt game)

- **Owns** `climb-buddy/energy.h` and `climb-buddy/game.h`, the energy display, and the PLAY sheet.
- **Checks.** Add cases and fuzzer rules for each rule.

### Integration, judging, cleanup

- **Integration.** Merge B1, B2, and B3. `tools/qa.sh` must pass with everything on, and with each switch off.
- **Judging.** For each switch, run `ab.py` for the full app against the full app with that one switch off. Two blind runs on `gemini-4-neon-xhigh` judge each packet, with the version labels swapped between the runs. Keep the feature only if the version with it wins both runs. The headlamp is a direct request, so it is judged and reported, and kept unless it is broken.
- **Cleanup.** Remove the switches of kept features and delete dropped features entirely. Run `tools/qa.sh`, update the README, run a cross-vendor code review, and open the PR.
