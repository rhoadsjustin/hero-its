# Hero RTS

Unreal Engine 5 project for the hero-based RTS described in [HERO_RTS_HANDOFF.md](HERO_RTS_HANDOFF.md).

## Open the project

1. Install Unreal Engine 5.8 from the Epic Games Launcher, and Visual Studio 2022 with the
   "Game development with C++" workload (Windows).
2. Install Git LFS (`git lfs install`). Maps and assets (`.uasset`, `.umap`) go through LFS.
3. Right-click `HeroRTS.uproject` > **Generate Visual Studio project files**.
4. Open `HeroRTS.sln`, set the `HeroRTSEditor` / `Development Editor` configuration, build, then
   run (or double-click `HeroRTS.uproject` and accept the prompt to build the module).
5. Press Play. You start as the hero on the engine's default template map.

A different engine version works too: right-click the `.uproject` > **Switch Unreal Engine version**.

## Controls (first version)

| | Keyboard and mouse | Xbox controller |
|---|---|---|
| **Toggle view** | Tab | View button |
| **Third person** | WASD move, mouse look, Space jump | Left stick move, right stick look, A jump |
| **Command view** | WASD or screen edge pan, wheel zoom, Q/E rotate, left click select, right click order | Left stick pan, triggers zoom, right stick rotate, A select, X order (at screen centre) |

Select and order are stubs: they mark the ground and log, until units exist.

## Layout

| Path | What it is |
|---|---|
| `Source/HeroRTS/Game/` | Server-side rules (`AHeroRTSGameMode`), replicated match state (`AHeroRTSGameState`) and per-player state (`AHeroRTSPlayerState`) |
| `Source/HeroRTS/Hero/` | `AHeroCharacter`, the third-person hero |
| `Source/HeroRTS/Player/` | `AHeroPlayerController` (input and the view toggle) and `ACommandViewCamera` (the local top-down camera rig) |
| `docs/` | Design notes for what has been built |

See [docs/hero-controller.md](docs/hero-controller.md) for how the view toggle works and which
choices are guesses.
