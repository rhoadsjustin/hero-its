# HUD, menus and combat feedback

Everything here is drawn or played on each player's own machine from replicated state. No rule lives here.

- **HUD** (`Economy/ResourceHUD`): drawn with `FHeroCanvas` (`UI/HeroCanvas`), which works in 1080p units,
  keeps to the TV safe area and never goes below 26 px text. Colours are linear. Text needs a font
  with a `UFont` behind it (the engine's Roboto); the canvas silently skips Slate-only fonts.
- **Menus** (`UI/HeroMenuComponent`): start, pause, controls and result screens, with their own input.
  A normal single-player run opens on the start screen. `-HeroSkipStart` skips it, and
  `-HeroStartScreen` forces it on for scripted runs, which skip it by default.
- **Feedback** (`Feedback/HeroFeedbackSubsystem`): watches health, levels, ages and the result, and turns
  changes into chunk bursts, damage numbers, sounds, pad rumble and alerts. Use `OrderMarker` and
  `Notice` instead of debug draws and on-screen debug messages, which a Shipping build leaves out.
- **Sounds** (`Content/Audio`): synthesized placeholders. `Art/Audio/make_sounds.py` writes the WAVs and
  `scripts/cloud/import-audio.sh` runs it and imports them. A sound is `EHeroSound::<Name>` in code and
  `/Game/Audio/S_<Name>` on disk.

Balance numbers changed for V1 (all in Project Settings > Game):

| Setting | Was | Now |
| --- | --- | --- |
| Hero health regeneration, after 8 s without damage | none | 25 per second |
| XP for killing a soldier | 20 | 30 |
| First enemy wave / largest wave | 2 / 6 | 3 / 8 |
| Seconds between waves | 150 | 120 |
