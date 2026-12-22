# Headless playtest bot

`scripts/cloud/playtest.sh` plays a whole milestone 1 match with no GPU or display, using the scripted
player in `Source/HeroRTS/Playtest/`. Build first (`scripts/cloud/build.sh`), then:

```
scripts/cloud/playtest.sh            # up to 45 game minutes
scripts/cloud/playtest.sh 900        # give up after 15 game minutes
scripts/cloud/playtest.sh --gamepad  # the same match with Xbox pad buttons and the left stick only
```

It runs `UnrealEditor-Cmd HeroRTS.uproject -game -nullrhi -benchmark -fps=30 -HeroPlaytest`, so the match
runs in fixed 1/30 s steps as fast as the CPU allows (a 5 minute match takes under a minute). The bot only
exists when `-HeroPlaytest` is on the command line, and is compiled out of shipping builds.

## What the bot does

1. Checks the match can start on its own: the starting stockpile pays for a town hall and the map has
   resource nodes (the game lays some out when the map has none). Fails with `FAIL_CANNOT_START` if not.
2. Places the town hall (the starting workers come with it), then the barracks and tower when it can
   afford them (command view, Tab).
3. Trains workers with V and units with T, up to the army cap.
4. Walks the hero to the target dummies and attacks with left click for XP (dummies stop giving XP at
   hero level 2), and fights raiders that come near the base.
5. Watches the enemy's first attack wave hit the base and the tower and army deal with it.
6. Kills its own hero once and checks the respawn at the town hall.
7. Walks to the nearest gear chest, kills its guards and picks the gear up (`GearStart`, `GearTaken`).
8. Buys Age 2 with U, then attacks: the army clears the enemy's defenders, then the enemy town hall;
   War Cry (F), Shield Bash (Q) on the enemy hero, until the game declares a winner.

Real key presses go through `APlayerController::InputKey` (Tab, T, V, U, left click, Q, F). Placing
buildings and ordering units call the functions a click ends in, because there is no cursor without a
display.

With `-HeroPlaytestGearFirst` on the command line it goes for the chest as soon as the town hall stands,
for short runs that only look at gear.

## Scaffolding

Things the game can't do yet are done directly and logged as `SCAFFOLD`, so the report tells them apart:
a larger floor if the map's is too small, and the hero death for the respawn check.

## Output

Lines start with `PLAYTEST|`: `EVENT` (milestones and checks), `SNAP` (every 5 s: resources, XP, army,
positions), `ENT` (where things were placed) and one `RESULT` line (`WIN`, `LOSS`, `TIMEOUT` or `FAIL_*`).
The script exits 0 only on a win. The full log is `/tmp/herorts-playtest.log`.

## Screenshots

`scripts/cloud/playtest-render.sh` plays the same match with real rendering: Vulkan on the CPU (Mesa
lavapipe) on a virtual X display. It saves a screenshot every 15 game seconds and at each milestone to
`Saved/Screenshots/LinuxEditor/HeroPlaytest/`. It manages about one frame a second, so a match takes about
45 minutes. Install the driver and display once per container: `apt-get install -y mesa-vulkan-drivers xvfb xauth`.

`scripts/cloud/ui-tour.sh [width] [height]` takes one picture of every screen instead (start, controls, first
moment, fight, command view, selection, pause, enemy base, town hall falling, victory) in about five
minutes, into `Saved/Screenshots/LinuxEditor/HeroUi/`. Run it after any HUD change and look at the
pictures (they show pad prompts; add `-HeroUiTourKeys` in the script for keys): a headless run cannot tell you that text is missing.

## Two-player network check

`scripts/cloud/nettest.sh` starts a listen server (the host player) and a client that joins it on
127.0.0.1, both headless with `-HeroNetCheck` (`Source/HeroRTS/Playtest/HeroNetCheck.*`). It takes about
two minutes, most of it loading. The client does a second player's basics through the server, one
step at a time, and logs `NETCHECK|STEP|<name>|PASS` or `FAIL`:

1. Connect: a hero, a player state, and both players visible.
2. Opponents: the client is on its own team (not the host's) and its hero starts at its own base.
3. Resources: the starting stockpile replicated.
4. CommandView: Tab goes to the server and the view mode comes back (and stays).
5. PlaceTownHall: the placement request reaches the server and the town hall replicates back.
6. TrainWorker: V queues a worker at that town hall and the worker shows up.
7. MoveHero: holding W moves the hero (server-authoritative movement).
8. PauseRefused: P does not pause a two-player match.
9. Gear: a piece of gear given on the host replicates to the client with its effect, and the map's chests are visible.

The host logs `NETCHECK|HOST` lines (players, teams, the client's town hall). The script exits 0 only
if the client's `NETCHECK|RESULT` is `PASS`. Logs: `/tmp/herorts-net-host.log`, `/tmp/herorts-net-client.log`.

Teams: each human gets their own team (decided 2026-12-17: people play against each other), so a
two-player match is a free-for-all with the AI faction. The second player's base is a `PlayerStart`
tagged `Player2` if the map has one, otherwise the first ground spot in
`UHeroRTSProgressionSettings::ExtraPlayerBaseOffsets`, with its own resource nodes.
