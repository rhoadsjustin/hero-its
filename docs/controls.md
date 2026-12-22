# Controls (milestone 1)

Each view has its own bindings, and only that view's bindings are active. The hero's combat
bindings are taken away in command view, so a button never does two things at once.

## Third person (the hero)

| Action | Keyboard and mouse | Xbox pad |
| --- | --- | --- |
| Move | W A S D | Left stick |
| Look | Mouse | Right stick |
| Jump | Space | A |
| Attack (combo) | Left click | X |
| Block (hold) | Right click | LT |
| Shield Bash | Q | RB |
| War Cry (Age 2) | F | Y |
| Switch to command view | Tab | View |

Gear has no button: once a chest's guards are dead, walk up to it and the hero puts the gear on.

## Any time

| Action | Keyboard and mouse | Xbox pad |
| --- | --- | --- |
| Pause / resume (single-player only) | Esc or P | Start (Menu) |

Esc cancels a building ghost first; press it again to pause.

## Menus (start, pause, controls, result)

| Action | Keyboard and mouse | Xbox pad |
| --- | --- | --- |
| Move the highlight | Up / Down or W / S | D-pad or left stick |
| Choose the highlighted item | Enter or click | A |
| Back | Backspace | B |

A match opens on the start screen, paused. Restart and "Play again" skip it. The pause and result
screens show the match time and stats (kills, buildings razed, hero deaths, soldiers trained and
lost, wood and stone gathered). While a menu is up, no gameplay key does anything.

## Command view (the army and the base)

| Action | Keyboard and mouse | Xbox pad |
| --- | --- | --- |
| Pan | W A S D, screen edge | Left stick |
| Zoom | Mouse wheel | Triggers |
| Rotate | Q / E | Right stick |
| Select a soldier or worker (shift adds) | Left click | A (under the reticle) |
| Box select / paint select (soldiers win over workers) | Left drag | Hold A and pan over them |
| Select everything on screen (soldiers win) | - | RB |
| Clear the selection | Left click on empty ground | B |
| Select the whole army | Z | LB |
| Select idle workers | X | D-pad left |
| Order (move, attack; workers gather, or repair a damaged building of yours) | Right click | X |
| Jump the camera to your hero | H | L3 (click the left stick) |
| Jump the camera to your town hall | Home | R3 (click the right stick) |
| Place town hall / barracks / tower | 1 / 2 / 3 | D-pad up cycles |
| Place, cancel, rotate the ghost | Left click, right click or Esc, R | A, B, RB |
| Train a soldier at the barracks | T | Y |
| Train a worker at the town hall | V (or T over the town hall) | D-pad down |
| Advance to the next age (Age 2, then Age 3) | U | D-pad right |
| Switch to third person | Tab | View |

The HUD shows wood, stone, army size and worker count (top left), the age, clock and next objective
(top right), and the hero's level, health and XP (bottom left). The bottom row shows the hero's
abilities with their cooldowns, or in command view the build and train cards with their prices.
Prompts show pad buttons or keys, whichever was used last.

Orders by target: soldiers attack an enemy and move anywhere else. Workers gather from a
resource node they are sent to, and otherwise walk to the spot and wait there (they keep any
load and stop auto-gathering until sent to a node again).

### On a pad

The cursor is a reticle in the middle of the screen: pan the map under it with the left stick.
The game switches to it as soon as you touch the pad (the mouse cursor hides) and back to the
mouse as soon as you move it or press a key.

- Tap A to select what is under the reticle. Hold A and pan to paint a selection: everything of
  yours that passes within the ring is added. Letting go keeps soldiers and drops workers if the
  paint caught both, like the mouse box.
- X orders at the reticle. On bare ground next to an enemy, the order snaps to that enemy (aim
  assist), within the same ring as paint select (2.5 m zoomed in, 9 m zoomed out).
- While a building ghost is up, A places, B cancels and RB rotates, instead of selecting.

`scripts/cloud/playtest.sh --gamepad` plays a whole match with pad buttons and the left stick
only, as a check that nothing needs a keyboard or mouse.

All gamepad choices are guesses to confirm on a real pad. The ring sizes can be set in Config/DefaultGame.ini
under `[/Script/HeroRTS.HeroPlayerController]` (PaintSelectRadiusNear / Far).
