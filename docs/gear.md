# Hero gear

Decided 2026-12-21: a small set of gear for V1, half for battle and half for command, found at
random in guarded chests on the map, lasting one match. No rarities and no inventory screen.
Code is in `Source/HeroRTS/Gear/`. All numbers are first-pass guesses, in Project Settings > Game >
Hero Gear (`UHeroGearSettings`).

| Gear | Kind | Effect |
| --- | --- | --- |
| Rune Whetstone | Battle | Hero deals 25% more damage |
| Bearhide Cloak | Battle | Hero has 300 more health |
| Storm Gauntlet | Battle | Shield Bash is ready 40% sooner and stuns 1 s longer |
| Jarl's Banner | Command | Soldiers deal 20% more damage |
| Steward's Ring | Command | Workers gather 40% faster |
| Muster Horn | Command | Soldiers and workers train 40% faster |

## Rules

- Each piece exists once per match, so in versus only one player can have it.
- A chest stays shut, and its contents unknown, until all its guards are dead. Then the gear
  floats over it and the first living hero to walk up takes it. There is no button.
- Gear is kept through hero deaths. A restart clears it.
- Guards are neutral (`HeroRTSTeams::Neutral`). They attack players' heroes and soldiers within 7.5 m,
  and leave workers and the AI faction's waves alone. Led more than 13 m from their post they walk
  back and heal.
- A normal spot has 3 guards. A hard spot has 4 and a champion. A guard is worth 10 XP.
- The AI faction does not collect gear.

## Putting spots on a map

Place any actor (a plain `TargetPoint` is enough) on the ground with these actor tags. Its forward
is the way the guards face. Leave about 5 m of flat, open ground around it.

| Tag | Meaning |
| --- | --- |
| `GearSpot` | A gear spot |
| `GearSpotHome` (extra) | A base's own spot: always gets a chest |
| `GearSpotHard` (extra) | Stronger guards, and always gets a chest |

There are 6 pieces, so with more than 6 spots some of the untagged ones stay empty, at random.
A map with no spots gets `UHeroGearSettings::FallbackSpots`, laid out around the first player start.

## Adding a piece

Append it to `EHeroGear`, fill in its name, description, kind and effect in `HeroGear.cpp`, call
the effect where it applies, and add its model to `Art/Blender/gear.py` and the `GEAR` list in
`Art/Unreal/import_art.py`.
