# Notes for Claude sessions

- Before pushing C++ changes, compile them: run `scripts/cloud/install-engine.sh` (once per container),
  then `scripts/cloud/build.sh`. Both must pass. Don't push code that hasn't compiled.
- Automation tests go under `Source/HeroRTS/Tests/` with names starting `HeroRTS.` so `build.sh` runs them.
- Disk is tight after the engine install (about 13 GB free). Don't trim engine plugins; Chaos
  destruction needs Takes through ChaosCaching.
- Design lives in `HERO_RTS_HANDOFF.md`. Keep game rules server-side (GameMode, GameState, PlayerState).
- To play a whole match headless after building, run `scripts/cloud/playtest.sh` (see docs/playtest.md).
  It exits 0 only if the bot wins; read the `PLAYTEST|EVENT` lines for what happened.
