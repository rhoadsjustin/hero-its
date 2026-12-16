# Headless playtest bot

`scripts/cloud/playtest.sh` plays a whole milestone 1 match with no GPU or display, using the scripted
player in `Source/HeroRTS/Playtest/`. Build first (`scripts/cloud/build.sh`), then:

```
scripts/cloud/playtest.sh            # up to 45 game minutes
scripts/cloud/playtest.sh 900        # give up after 15 game minutes
```

It runs `UnrealEditor-Cmd HeroRTS.uproject -game -nullrhi -benchmark -fps=30 -HeroPlaytest`, so the match
runs in fixed 1/30 s steps as fast as the CPU allows (a 5 minute match takes under a minute). The bot only
exists when `-HeroPlaytest` is on the command line, and is compiled out of shipping builds.

## What the bot does

1. Places the town hall, then the barracks and tower when it can afford them (command view, Tab).
2. Trains units with the T key up to the army cap.
3. Walks the hero to the target dummies and attacks with left click for XP.
4. Sends three enemy units into the base and watches the tower and army deal with them.
5. Kills its own hero once and checks the respawn at the town hall.
6. Buys Age 2, then attacks: army ordered onto the enemy town hall, War Cry (F), Shield Bash (Q) on the
   enemy hero, until the game declares a winner.

Real key presses go through `APlayerController::InputKey` (Tab, T, left click, Q, F). Placing buildings and
ordering units call the functions a click ends in, because there is no cursor without a display.

## Scaffolding

Things the game can't do yet are done directly and logged as `SCAFFOLD`, so the report tells them apart:
the starting stockpile for the town hall, resource nodes (the template map has none), five workers (nothing
trains them, and they can't be selected), buying Age 2 (no key or button), the enemy raid, and the hero death.

## Output

Lines start with `PLAYTEST|`: `EVENT` (milestones and checks), `SNAP` (every 5 s: resources, XP, army,
positions), `ENT` (where things were placed) and one `RESULT` line (`WIN`, `LOSS`, `TIMEOUT` or `FAIL_*`).
The script exits 0 only on a win. The full log is `/tmp/herorts-playtest.log`.

## Screenshots

`scripts/cloud/playtest-render.sh` plays the same match with real rendering: Vulkan on the CPU (Mesa
lavapipe) on a virtual X display. It saves a screenshot every 15 game seconds and at each milestone to
`Saved/Screenshots/LinuxEditor/HeroPlaytest/`. It manages about one frame a second, so a match takes about
45 minutes. Install the driver and display once per container: `apt-get install -y mesa-vulkan-drivers xvfb xauth`.
