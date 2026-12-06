# Blind judging of the Tamagotchi features

Each packet held the full app and the app with one feature off, recorded on the same three scenarios
(`climbing-day`, `lazy-day`, `two-weeks`) by `tools/eval/ab.py`, with the version labels dealt by a seed.
A `gemini-4-neon-xhigh` judge saw only the packet folder: `judge_prompt.md`, `facts.md`, six videos and six event logs.
Round 2 used a twin packet with the labels swapped. A feature stays only if the version with it wins both rounds.
The headlamp was a direct request, so it stays unless broken.

| Feature | Round | Packet | Seed | Feature in | Verdict | Confidence | Feature won |
|---|---|---|---|---|---|---|---|
| Sleep | 1 | `ca836ce1` | 42 | Version 2 | Version 2 | 5 | yes |
| Sleep | 2 | `6c238c40` | 1042 | Version 1 | Version 1 | 5 | yes |
| Night | 1 | `c8dd4ec7` | 43 | Version 1 | Version 1 | 4 | yes |
| Night | 2 | `25c68637` | 1043 | Version 2 | Version 2 | 4 | yes |
| Headlamp | 1 | `1898d6a1` | 44 | Version 1 | no real difference | 5 | no |
| Headlamp | 2 | `eddc0b1d` | 1044 | Version 2 | Version 2 | 4 | yes |
| Evening call | 1 | `887a3a56` | 45 | Version 1 | Version 1 | 4 | yes |
| Evening call | 2 | `4db67fbd` | 1045 | Version 2 | Version 2 | 4 | yes |
| Growth | 1 | `71d36a0e` | 46 | Version 2 | Version 2 | 4 | yes |
| Growth | 2 | `6475a11d` | 1046 | Version 1 | Version 1 | 4 | yes |
| STATS | 1 | `659bd5d0` | 47 | Version 1 | Version 1 | 4 | yes |
| STATS | 2 | `a777c765` | 1049 | Version 2 | Version 2 | 4 | yes |
| Energy | 1 | `fee51d6c` | 48 | Version 2 | Version 2 | 3 | yes |
| Energy | 2 | `f5aafb27` | 1048 | Version 1 | Version 1 | 3 | yes |
| Catch | 1 | `1feb806b` | 49 | Version 1 | Version 1 | 4 | yes |
| Catch | 2 | `693b46f4` | 1049 | Version 2 | Version 2 | 3 | yes |
| One pet per climber | 1 | `bc74b0f8` | 41 | Version 1 | Version 2 | 4 | no |

For one pet per climber the full app is the one with a pet per climber; the judge preferred one shared pet,
so a climber switch keeps happiness, energy, the day and the stage, and cannot freeze missed days or refill energy.
Round 2 was not run for it, since a loss in round 1 already drops it.

Kept: sleep, night, evening call, growth, STATS, energy, Catch, and the headlamp. Dropped: one pet per climber.
