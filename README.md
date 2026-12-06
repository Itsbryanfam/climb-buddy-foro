# climb-buddy
Fun interactable game-like program meant to keep climbers accountable. M5Stack Core2 compatible.

A tiny climbing pet for the M5Stack Core2. Pick one of four climbers. Each one lives in a painted place, at the size the art was drawn (nothing is scaled up). Log attempts, sends, and the work around them. Happiness goes up, the mood changes, and a send makes that climber climb to a higher spot and cheer.

The pictures are stored in the sketch, so no SD card is needed. All four climbers share one pet, so switching climbers keeps its happiness number, today's counts, and session counts. The pet and the climber you picked are saved on the board.

![The four places](sprites/previews/scenes.png)

## Hardware

You need:

- An M5Stack Core2 v1.3 (ESP32, 2.0 inch 320x240 touch screen)
- A USB-C cable that carries data, not a charge-only cable
- A computer with the Arduino IDE

No SD card is needed. The sketch runs from the board's flash.

## Set up the Arduino IDE

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) (2.x is fine) if you do not have it yet.
2. Open **File > Preferences**. Next to **Additional boards manager URLs**, click the icon on the right. Paste this URL on its own line, then click OK:

   `https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json`
3. Open **Tools > Board > Boards Manager**. Search for `M5Stack`. Install **M5Stack** by M5Stack. This download is large and can take a few minutes.
4. Open **Tools > Board > M5Stack Arduino** and choose **M5Core2**.
5. Open **Tools > Manage Libraries**. Search for `M5Unified`. Install **M5Unified** by M5Stack. If the IDE asks to install dependencies (M5GFX), say yes.

### If no port shows up

Core2 v1.3 talks to the computer through a CH9102 USB chip. After you plug it in, check **Tools > Port**.

- If a port appears, you are set. On Linux it often looks like `/dev/ttyUSB0` or `/dev/ttyACM0`.
- If nothing new appears, install the CH9102 driver from the [M5Stack download page](https://docs.m5stack.com/en/download), then unplug the board and plug it back in. On macOS you may also need to allow the driver in System Settings. The cable has to be a data cable. A charge-only cable will power the screen and still never show a port.

The Core2 product page has the same notes: [M5Stack Core2](https://docs.m5stack.com/en/core/Core2).

## Upload

1. Plug the Core2 into the computer with the USB-C data cable.
2. In the Arduino IDE, choose **File > Open** and open `climb-buddy/climb-buddy.ino`. The folder name matches the sketch name, which is what the IDE expects.
3. Check **Tools > Board** is **M5Core2**, then pick the new port under **Tools > Port**.
4. Click the Upload button (the arrow). The first compile takes a minute. When it finishes, the pet should show up on the screen.

If upload fails with a port error, close anything else that might be using the port (a serial monitor from an old window), pick the port again, and retry.

### Read the serial trace

The sketch can print short lines about what only the board can measure: paint times, free memory, how close the loop task comes to its stack limit, touch timing, and saves to flash. The trace is off by default, and then it adds nothing to the firmware.

1. Near the top of `climb-buddy/climb-buddy.ino`, delete the `//` in front of `#define CLIMB_BUDDY_TRACE 1`.
2. Upload the sketch.
3. Open **Tools > Serial Monitor** and set it to **115200 baud**.

To build with `tools/compile.sh` instead, run `DEFS=-DCLIMB_BUDDY_TRACE tools/compile.sh`.

Each line starts with `cb`, then the milliseconds since boot, then a word that names the line. To keep one kind of line, read the port with `arduino-cli` and filter it, for example `arduino-cli monitor -p /dev/ttyUSB0 -q --config baudrate=115200 | grep ' sec '`.

- `boot` comes once, at power on. `board` is the board the sketch was built for. `heap` is free internal RAM in bytes. `psram` is the PSRAM size and `psram_free` is the part still free. `canvas` says where the screen buffer landed, `psram` or internal `ram`, or `none` when there was no room for it. `stack` is the loop task's stack size in bytes.
- `sec` comes once a second. `paints` counts paints. `rects` and `px` count the rectangles and pixels sent to the screen. `slowest_us` is the longest paint in microseconds. `loop_us` is the average time of one pass through `loop()`. `heap` is free internal RAM. `stack_free` is the least free stack the loop task has had since boot. A value near 0 means the stack is close to overflowing.
- `touch down` has the finger's `x` and `y`, and `on`, the control under it. `touch up` has `on`, the control that the lift acts on, and `ms`, how long the finger was down. `none` means no control: the finger slid off, or landed on an empty spot (`log:none`, `clock:none`, and `cave:none` on the sheets and the cave).
- `drawn` follows each touch. `us` is the time from the start of the loop that read the touch to the end of the next paint.
- `log` names what you logged, with the `points` it earned and `happy` after. `undo` has `happy` after. `pet` has no fields.
- `day` comes when the clock reaches a later date than the pet's saved day: at boot, while the board runs, or just before a log. It has the old date `from`, the new date `to`, the days that cost happiness `decay_days`, and `happy` after. Saving the clock moves the day without a `day` line.
- `clock` has the time you saved.
- `nvs` follows every save to flash. `keys` is how many saved values changed. The pet and the day of the last evening call are saved together as one value. `us` is the time spent writing.

`stack_free` includes the stack that the trace's own printing uses, so the loop has a little more room with the trace off. `drawn` ends when the last pixel leaves the board. It does not include the time the touch chip takes to notice the finger, or the time the panel takes to show the new pixels.

To see the trace in the simulator, run `python3 tools/sim/bench.py --defs=-DCLIMB_BUDDY_TRACE --out /tmp/trace 2> /tmp/trace.txt`. Each scenario starts with its own `boot` line. The memory fields read 0 there. `slowest_us`, `drawn`, and the `nvs` time come from the computer's clock, so they rank paints against each other but say nothing about the Core2's speed.

## How to use this version

The first time you turn the board on, it opens a cave with the four climbers. Tap one to read a short note, then **CONFIRM**. **BACK** on that note returns to the cave. If the clock has never been set, that screen comes next, in the climber's own rock frame. A later boot skips whichever of those steps is already saved. Hold the play screen for about half a second, or tap **CLIMBER** on the log sheet, to open the cave again. A small **BACK** on that cave returns to play and keeps the current climber. Confirming a different climber keeps happiness and the day's counts and goes straight back to play, without asking for the time again. Once the pet has grown, every climber in the cave and on its note wears its own gear for the pet's stage, described further down.

All four climbers share one pet. Switching climbers keeps its happiness, energy, today's counts, session counts, stage, and record, and the new climber wears its own gear for the stage. A new pet starts at 50.

The top bar says **HAPPY**, then a meter and the number (0 to 100). The meter is blue when the climber is sad, amber when okay, and red when happy. The climber's name is on the right.

The pet also has energy, from 0 to 100, starting at 100. The **ENERGY** gauge at the top left of the scene shows it, green from 60, yellow below 60, and orange below 35, and it hides while a sheet is open or a level-up banner shows. Climbing and training spend it: a warm-up 5, an attempt 10, a send 20, training 25, and endurance 30. A logged rest brings back 60, and each new day brings back 10. It stays between 0 and 100. Energy never lowers happiness or the points a log earns, so logging always pays, even at 0. Below 35 the climber is tired. It idles calmly instead of pacing, with no hearts, a drop of sweat slides down beside its head, and for 3 seconds out of every 5 a bubble asks **REST?**. Asleep at night or calling at 7 pm it does neither. Undo gives back the energy with the log. Setting the clock brings none back, since today's progress just moves to the date you save. The numbers live in `energy.h`.

Every button and tile darkens the moment you touch it and acts when you lift your finger. Slide off before lifting to cancel.

The three circles printed on the bezel below the screen work as ATTEMPT, LOG, and SEND. A press on them that lasts past half a second does nothing, so a thumb resting there while you hold the board never presses anything. When a second finger touches, it takes over: its tap works, and the first finger does nothing when it lifts. The touch chip reads two fingers side by side on the same row as one touch, so keep them on different rows.

- Tap **ATTEMPT** to log an attempt. Happiness goes up by 2.
- Tap **SEND** to log a send. Happiness goes up by 10. The climber climbs, cheers, then comes back.
- Tap **LOG** to open the log sheet. Its four big tiles are warm-up (+3), training (+5), endurance (+5), and rest (+4). Anything you log, including rest, protects that day from the daily drop. **TODAY +N/40** on the title line is today's happiness from logging, and it turns gold at the cap. Beside it, **SESSION** shows this session's counts and the happiness gained today. Tap the summary to close it. The session counts reset. The daily totals stay saved. The row under the big tiles holds the tools. **CLIMBER** opens the cave. **CLOCK** opens the time screen filled in with the clock's current time. **STATS** opens the climber's record, described further down, and **PLAY** opens the game below. **BACK** at the top right of either returns to the log sheet. While the log sheet is open the middle button reads **CLOSE**, and ATTEMPT and SEND are dimmed and do nothing. Under the summary, the clock, STATS, and PLAY all three are dimmed.
- **PLAY** starts Catch, a 25 second game. Holds drop down a gym wall, and you tilt the board to run the climber along the crash pad under them: lean it toward the left edge to run left, toward the right edge to run right. A caught hold scores 1 and a gold one 3. The first holds show the way: one to the left, one at the left wall, then back to the right for a gold one. A gold bar under the title line runs down the round and turns orange near the end, and the score sits beside **BACK**. When time is up, **TIME!** shows the score and the best since the board started, or **NEW BEST!**. The climber cheers, with confetti, or slumps at 0. **AGAIN** plays another round, and **BACK** leaves at any time. The game earns no happiness, spends no energy, and saves nothing. The best score lasts until the board restarts.
- Every log floats the points it actually earned up from above the climber, and only those count toward TODAY. A send shows a big **+10**. When the daily cap or a full meter leaves nothing to earn, it shows **MAX**.
- For 5 seconds after a log, an **UNDO** chip sits at the top right of the scene, with a gold line that drains. Tap it to take the log back. Happiness, today's progress, and the session counts return to what they were, the climber stops, and **UNDONE** floats up. Only the last log can be undone. Opening the log sheet, the summary, the clock, or the cave ends the chance, and so does midnight.
- Tap the climber to pet it. It hops, two hearts float up, and no numbers change. Taps elsewhere in the scene do nothing.
- With no sheet open, press and hold anywhere on the screen for about half a second to open the cave and pick a different climber. A hold does not also press the button under your finger. **BACK** on the cave returns to play. Confirming goes back to play.

Logging can add at most 40 happiness in one day, and the meter never goes past 100. If a day ends with nothing logged, happiness drops by 10, at midnight if the board is on or at the next boot if it is off. Those two numbers live in `rewards.h`.

The pet grows up by logged days, the days you log anything, rest included. More logs on the same day still count it once, and a day with nothing logged takes nothing away. It starts as a **ROOKIE**. The 3rd logged day makes a **SCRAMBLER**, the 7th a **SENDER**, the 30th a **CRUSHER**, and the 100th a **LEGEND**. A stage once reached is kept. Each stage after ROOKIE adds gear to the climber's head, and the gear turns when they turn. The climber wears it in Catch too, at half size when the climber plays at half size. Dusty wears red shades, then a bucket hat, a cowboy hat, and a gold one. Kip's helmet flies a gold pennant, then a blue star flag, then a red pennant beside it, then a crown. Craggy pulls on a blue beanie, then adds a pompom, a brush, and a crown. Momo tucks a pink flower into the headband, then adds a teal feather, a red one, and a crown. The log that reaches a stage plays a level-up once its points have floated away, or after a send once the climber is home again, since the climb goes up under the banner. A banner pops up with **LEVEL UP!** over the new stage's name, the climber puts on the new gear with sparkles around it, and confetti pours out of the banner. It lasts about two seconds, and the energy gauge and a tired climber's sweat and **REST?** wait until it is gone. Undoing that log takes the stage and the banner back, and opening the cave ends the banner. The stages and their days live in `stages.h`.

**STATS** shows the pet's record. At the top are its stage, the climber's gear for it on a badge, and the next stage with the logged days so far out of the days it needs, over a bar that fills toward it. A ROOKIE's badge shows the first gear in shadow. Below are these rows.

- **DAYS TOGETHER** counts from the day you first picked a climber, which is day 1.
- **CLIMBS** counts every attempt and send, and **SENDS** the sends.
- **STREAK** is the logged days in a row, and **BEST** the longest streak. Today counts once you log it, and a streak still stands on a morning before you have. A day that ends with nothing logged ends it.
- **THIS WEEK** is the happiness gained since Monday, and **BEST** the most any week gained. Weeks run Monday to Sunday.

Undo takes a log back from every row. If the clock is set back before the day you first picked a climber, DAYS TOGETHER shows 1.

The clock is the Core2's built-in clock. If it has never been set, or its backup battery ran down, the board asks for the date and time after you pick a climber, and before the pet starts. That first time, CANCEL is dimmed, so the pet never starts on a made-up date. After the battery ran down, the screen starts from the last day the board saved, at noon, since the clock's own date is garbage then. A clock that already has a date is left alone on boot. Setting the clock never costs happiness: today's progress moves to the date you save. Month, day, and year are on the left. Hour (1–12), minute, and AM/PM are on the right. Each field has its own minus and plus button. Holding a button keeps stepping. SAVE stores it. CANCEL leaves the old time in place. The top bar and the session summary use the same 12-hour clock and month names. Open it again from **CLOCK** on the log sheet.

Mood:

- **Sad** at 30 or below. The climber slumps on the grey version of their place, and it rains.
- **Okay** from 31 to 60. A calm idle: Dusty blinks, Kip walks the ledge, Craggy chalks up, Momo sits.
- **Happy** above 60. They pace or bounce, hop on the beat, and a little heart pops up. The sky is the bright version.

In the okay and happy moods each place has a little life of its own. A hawk circles high over Dusty's canyon. Two birds cross Kip's sky now and then and fly behind Half Dome. Motes drift down Craggy's light ray and now and then glint. Two gulls wheel over Momo's bay.

From 9 pm to 7 am each place shows its night version. The canyon, Half Dome, and the bay get a moon and stars, and fireflies come out in Craggy's forest. The hawk, the birds, and the gulls are gone, and the screen glows dimmer. The climber goes to sleep at home, rising and settling with each breath under a Zzz. One that levels up on a night climb stays awake under the banner and goes to sleep when it goes. An attempt or a send at night is a night climb. The climber wears a headlamp across its brow, under whatever gear its stage has given it, and the beam lights the way the climber faces. A workout or a pat wakes it for a moment, and a rest lets it sleep on.

Left alone for a minute, the screen dims. After 90 seconds it turns off and the board sleeps, which makes the battery last longer. A thumb resting on the bezel while you hold the board does not count as using it. The screen still dims a minute after your last other touch, and the evening call still rings. The board sleeps only once every finger is off, so under a resting thumb the screen stays dimmed. A tap then lights it and presses what it lands on. Touch the screen anywhere to wake it. That touch only wakes the board, so it never presses the button under your finger, and a tap made while that finger is still down presses nothing either. A thumb that wakes the board from the bezel lets taps press once it has rested half a second. If the board slept past midnight, the new day is already there when the screen lights. A round of Catch is played by tilting, and it counts as using the board: the screen stays lit through the round and for a minute after it ends, and the evening call waits as long.

At 7 pm, if nothing is logged that day, the board calls. Rest counts as a log. A sleeping board wakes for it. The screen lights, a short tune plays, the board buzzes twice, and the climber waves under a bubble with a red mark. Any touch answers it, and a tap on a button still presses that button. Unanswered, the call stops after 30 seconds, and the screen dims and sleeps as usual. A board that was off at 7 pm calls when it is next on, until 9 pm. It calls at most once a day, never from 9 pm to 8 am, and a reboot does not make it call again. A sheet you are using holds the call until you close it or leave the board alone for a minute, and the cave holds it until you go back to play.

Turning the board off keeps the climber and the pet, with its happiness, today's counts, session counts, energy, stage, and record. The session counts start over only when you close the summary. A board that ran an older version of the sketch keeps its numbers.

## The cast

- **Dusty**, a chalk-dusted gecko, stands on the canyon floor. An attempt is a short cling on the main crack. A send climbs that crack and cheers on the rim.
- **Kip**, a goat in a red helmet, walks the low ledge on Half Dome. An attempt hops up two ledges, slips, and shakes it off. A send hops ledge to ledge to the top.
- **Craggy**, a boulder with a chalk bag, waits by the lavender crash pad. An attempt hops at the pad and slides off. A send tops out on the mossy boulder.
- **Momo**, a monkey in an orange headband, sits on a jungle shelf. An attempt reaches up the tufas and drops back. A send climbs to the upper shelf.

## The art

The drawings Cameron approved live in `art/`.

- `art/sprites/` is one 80x80 picture per pose, with a transparent background. Poses are `happy`, `happy_hop`, `okay`, `okay_alt`, `sad`, `sad_alt`, `send_climb`, and `send_cheer`.
- `art/backgrounds/` is the 320x180 scene for `happy`, `okay`, and `sad`. On the device that picture sits between a 20 pixel status bar and a 40 pixel button bar. It is drawn at 1x. It is not scaled.
- `art/ui/` is a rock frame for each climber, cut from that climber's okay background. Buttons and panels are a dark fill with that frame around the edge. `tools/make_ui.py` builds the frames.
- Text uses Press Start 2P, an 8px pixel font (SIL Open Font License, see `fonts/OFL.txt`). `tools/font_to_gfx.py` turns it into the bitmap font in the sketch. Titles are drawn at 16px.
- `art/pipeline/` and `art/HOW_THE_ART_WAS_MADE.md` describe how the character PNGs were painted.

The sketch does not read the PNGs. `tools/convert_art.py` turns them into RGB565 arrays in `climb-buddy/generated/`. The words are byte-swapped, the order the off-screen canvas keeps, so drawing copies them without converting each pixel. Transparent sprite pixels become magenta (`0xF81F`, stored as `0x1FF8`), and the sketch skips that color.

The converter also writes, for every frame, the top centre of the climber's head and which way the drawing faces. `drawAccessory` in `play.h` pins each stage's gear to that point, and mirrors it when the climber turns around. The headlamp is pinned the same way 6 px lower, across the brow, and the gear goes on over it. The Zzz, the REST? bubble and the call's bubble step aside for the gear, and `sim --check-headgear` checks that nothing drawn by the head covers any of it. Each pose's facing is set by hand in `FACING` in `tools/convert_art.py`. A climber pacing the scene or running in Catch is mirrored by that facing, so it faces the way it walks.

The gear the climbers grow into is in `art/gear/`, one small PNG per climber and stage, named like `goat_2.png`, with the pixel that sits on the head anchor in `art/gear/anchors.json`. `tools/make_gear.py` draws them from pixel maps in one palette. To change a piece, edit its map there, run `python3 tools/make_gear.py`, then the converter.

Each frame, the sketch compares what should be on screen with what is there. It redraws only the parts that changed in the off-screen canvas and sends only those parts to the display. The screen never flickers, and the display bus is idle most of the time.

Stand, walk, and climb positions for all four climbers are in `climb-buddy/layout.h`. That is the file to edit when a new background moves a ledge, a branch, or Craggy's crash pad. Then run the converter again.

After you change a PNG or `layout.h`, from the repo folder run:

```bash
pip install pillow
python3 tools/convert_art.py
```

Then upload the sketch again.

## Adding frames

The pose swaps are a bit stiff because each pose is a single picture. The playback code already walks a list of frames, so more drawings can be dropped in without changing `play.h`.

1. Export the new frame as an 80x80 PNG with a transparent background. PixelLab frames work if you crop or scale them to that size first.
2. Name it with the next number. `art/sprites/gecko_happy.png` is frame 0. The next one is `art/sprites/gecko_happy_1.png`, then `gecko_happy_2.png`, and so on. The same pattern works for every pose (`happy_hop`, `okay`, `okay_alt`, `sad`, `sad_alt`, `send_climb`, `send_cheer`) and every animal (`gecko`, `goat`, `boulder`, `monkey`).
3. Run `python3 tools/convert_art.py` and upload.

Each frame stays on screen for 125 milliseconds, then the next one in the list plays. The count updates itself. You do not edit the generated headers, and you do not have to touch the movement code. A new frame finds its own head anchor and faces the way the rest of its pose does. A new pose also needs its facing in `FACING`.

## What the pet does

One pet is shared by all four climbers. Besides its happiness, it has these parts, each described in "How to use this version":

- **Sleep.** Left alone for a minute, the screen dims. After 90 seconds the board sleeps. A touch wakes it.
- **Night.** From 9 pm to 7 am each place shows its night version on a dimmer screen, and the climber sleeps at home. An attempt or a send at night is climbed in a headlamp.
- **The evening call.** At 7 pm, on a day with nothing logged, the board calls: the screen lights, a tune plays, the board buzzes, and the climber waves.
- **Growth.** Five stages by logged days: **ROOKIE**, **SCRAMBLER** at 3, **SENDER** at 7, **CRUSHER** at 30, and **LEGEND** at 100. Each stage after ROOKIE adds gear to the climber's head, and the log that reaches it pops a **LEVEL UP!** banner.
- **STATS.** A tile on the log sheet opens the pet's record: its stage, days together, climbs and sends, the streak, and the week.
- **Energy.** Climbing and training spend it, and a logged rest and each new day bring it back. Below 35 the climber looks tired and asks for a **REST?**.
- **Catch.** **PLAY** on the log sheet starts a 25 second game, played by tilting the board.

## Check a change before you upload

`tools/sim` builds the sketch on a Linux computer with the same M5GFX drawing code the Core2 runs, then plays scripted taps on a virtual clock. Touch handling is M5Unified's own code. The panel, the clock, and the RTC are simulated, so the same script always draws the same frames. It needs `git`, `g++`, Python 3, and Pillow.

To run every check, from the repo folder run `tools/qa.sh`. It prints PASS or FAIL for each check and keeps each check's full output in a folder under `/tmp` named after the checkout, which each FAIL line names. A full run takes a few minutes. A full run needs `arduino-cli` (see below) and fails without it. `tools/qa.sh --quick` skips the sanitizers and the Core2 builds. Each check also runs on its own:

- `tools/check_generated.sh` rebuilds the art headers and the rock frames into empty folders and fails if `climb-buddy/generated` or `art/ui` differs, including a file the scripts no longer make.
- `python3 tools/check_text_layout.py` fails when a label spills out of its box or sits off center.
- `python3 tools/sim/qa.py` plays the acceptance cases in `tools/sim/qa_cases.h`, which cover every rule in "How to use this version", including reboots, clock changes, midnight, switching climbers, and saves from older versions. A failing case prints the step, the text on screen, the saved values, and a screenshot path. Name cases to run only those, for example `python3 tools/sim/qa.py attempt-adds-2 send-adds-10`. The case `accessories-sit-on-the-head` draws a mark at the head anchor of poses that face left, right, and front, both ways round, and fails when one lands off the head. The case `frames-cover-any-box` draws every rock and limestone frame around boxes from the smallest to more than twice as long as its strips and fails when a frame leaves its border bare or paints past it. Built with `SIM_SANITIZE=1`, as `tools/qa.sh` builds it, it also fails when a frame reads past its strip art. The case `climbers-face-the-way-they-walk` stages every climber idling in each mood and playing each action, and fails when one moves sideways while its drawing faces the other way.
- `python3 tools/sim/bench.py --parity --b-defs=-DCLIMB_BUDDY_FULL_REDRAW` checks that the partial redraw misses nothing. Each paint draws only what its `Scene` value holds, so anything new on screen needs a field in `Scene` and a rect in `sceneDamage`. This check fails when one is missing. The full-redraw build repaints the whole screen on every frame, so even a change that comes alone, such as a pressed button on a still sheet, shows up in the comparison. It plays the scenarios in `scenarios()` in `tools/sim/sim.cpp`, not the acceptance cases, which play in the full-redraw build. Something new on screen needs a scenario there that shows it moving.
- `python3 tools/sim/fuzz.py --seeds 1-200` plays random taps, slides, holds, pauses, spells left alone, clock jumps to evenings and nights, a clock sheet left open while the clock moves days on, and power cuts from 200 seeds. After every loop it checks that the pet's happiness, today's counts, the saved values, the screen and its light, sleep, and the evening call all follow the rules. A power cut lands between two writes to flash, then the board boots from what flash kept, which must be the last whole save, never half of one. A cut while the clock is being saved must boot the pet as the whole clock save leaves it or as no save would. A finding prints the seed and the step. Add `--shrink` to cut it down to a short step list, and play that back with `tools/sim/build/fuzz/sim --fuzz-replay <file> fuzz-<seed>`.
- Put `SIM_SANITIZE=1` in front of any simulator command to build it with AddressSanitizer and UndefinedBehaviorSanitizer. The run then stops at the first read or write out of bounds or undefined operation, which on the board would show as garbage pixels or a random reset.
- `python3 tools/stack_report.py --max-used 50` builds for the Core2 and prints the deepest stack use of `setup()` and `loop()` that the compiler can see. It fails above half of the loop task's 8 KB stack. The figure is a lower bound: calls through virtual methods and into precompiled libraries are left out, and the report lists them.

To measure speed, run `python3 tools/sim/bench.py --out /tmp/now`. For each phase of the scripted tour, it prints how many frames reached the screen each second, how much data crossed the display bus, and how fast taps got a visible response. Add `--cpu` to count CPU instructions with valgrind, or `--video 25` to save a GIF of each scenario.

- To compare with another commit, run `python3 tools/sim/bench.py --ref main --out /tmp/main`, then `python3 tools/sim/bench.py --compare /tmp/main/summary.json /tmp/now/summary.json`.
- To check that a change leaves the picture exactly as it was, run `python3 tools/sim/bench.py --parity --a main`.
- To check that the sketch still behaves when time passes in the middle of one loop, as it does on the device, run `python3 tools/sim/bench.py --tick-per-read --out /tmp/tick` and look at the shots in `/tmp/tick/shots`. The climber should still climb after a send.
- To refresh the pictures in `sprites/previews`, run `python3 tools/sim/previews.py`. It needs `gifsicle`, which shrinks the GIFs without changing a frame.
- To compile the firmware without the Arduino IDE, run `tools/compile.sh`. It needs `arduino-cli` with the M5Stack board package and M5Unified, which these commands install:

```bash
arduino-cli config add board_manager.additional_urls https://static-cdn.m5stack.com/resource/arduino/package_m5stack_index.json
arduino-cli core update-index && arduino-cli core install m5stack:esp32
arduino-cli lib install M5Unified
```

## Judge a change blind

`tools/eval/ab.py` turns two builds of the sketch into a packet a judge can compare without knowing which is which. It builds the simulator from two sketch folders, or with two sets of `-D` flags, records the days in `tools/sim/life.h` from both as videos and event logs with `tools/eval/record.py`, estimates each one's battery life with `tools/eval/power.py`, and deals them to Version 1 and Version 2 by a seed. The judge reads `tools/eval/judge_prompt.md` and the packet, and a key file kept outside the packet says which build is which. It needs `ffmpeg`. To judge the sketch against an older commit, check that commit out beside this one. Both folders build with this checkout's `tools/sim`, so the older sketch must still compile against it.

```bash
git worktree add /tmp/before HEAD~1
python3 tools/eval/ab.py --seed 7 --packet /tmp/packet --key /tmp/key.json --a-sketch /tmp/before/climb-buddy --b-sketch climb-buddy
```

`.audit/evidence/tamagotchi-judging.md` records how the parts above were judged this way. Each was judged against the app without it, and stayed only if the version with it won twice, with the labels swapped the second time. The headlamp was asked for, so it stayed though one of its rounds saw no difference. One pet per climber lost to one shared pet and was dropped.

## Roadmap

- A 3D-printed case shaped like a climbing hold.
