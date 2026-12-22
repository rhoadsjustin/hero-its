# Hero RTS

Unreal Engine 5 project for the hero-based RTS described in [HERO_RTS_HANDOFF.md](HERO_RTS_HANDOFF.md).

## Open the project

1. Install Unreal Engine 5.8 from the Epic Games Launcher, and Visual Studio 2022 with the
   "Game development with C++" workload (Windows).
2. Install Git LFS (`git lfs install`). Maps and assets (`.uasset`, `.umap`) go through LFS.
3. Right-click `HeroRTS.uproject` > **Generate Visual Studio project files**.
4. Open `HeroRTS.sln`, set the `HeroRTSEditor` / `Development Editor` configuration, build, then
   run (or double-click `HeroRTS.uproject` and accept the prompt to build the module).
5. Press Play. You start as the hero on the Three Holds map ([docs/map.md](docs/map.md)).

A different engine version works too: right-click the `.uproject` > **Switch Unreal Engine version**.

## Build in the cloud (Linux, no editor UI)

Cloud sessions compile with Epic's Linux engine image (UE 5.8.4), so no local machine is needed.

1. The environment needs `GHCR_TOKEN` (a classic GitHub token with `read:packages`, from an account
   in the EpicGames GitHub org) and network access to `ghcr.io` and `pkg-containers.githubusercontent.com`.
2. `scripts/cloud/install-engine.sh` unpacks the engine to `/opt/ue-rootfs` (about 24 GB download,
   45 GB on disk, roughly 10 minutes). It is skipped if the engine is already there.
3. `scripts/cloud/build.sh` compiles `HeroRTSEditor` and `HeroRTS`, then loads the project in a
   headless editor and runs the `HeroRTS` automation tests.
4. `scripts/cloud/package.sh` packages the game and plays a match in the packaged build. Windows packaging
   and signing are in [docs/packaged-builds.md](docs/packaged-builds.md).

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
