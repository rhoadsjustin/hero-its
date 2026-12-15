# Milestone 1: how the work is split

Five pieces run in parallel. Each owns a folder under `Source/HeroRTS/` and talks to the others
only through the shared contract below. Change the contract in its own small PR, not inside a feature PR.

## Shared contract (in main)

| What | Where | Rule |
|---|---|---|
| Wood and stone, `FResourceAmount` | `Game/HeroRTSTypes.h` | All costs and gathered amounts use it |
| Player resources | `AHeroRTSPlayerState::AddResources`, `TrySpend`, `CanAfford`, `OnResourcesChanged` | Server only writes; spend through `TrySpend` |
| Faction age | `AHeroRTSPlayerState::SetFactionAge`, `OnFactionAgeChanged` | Progression sets it; others listen |
| Hero level | `AHeroRTSPlayerState::SetHeroLevel`, `OnHeroLevelChanged` | Progression sets it; army reads it for the cap |
| Team | `AHeroRTSPlayerState::GetTeamId` | Units and buildings copy the owner's team id |
| Damage | `UGameplayStatics::ApplyDamage` / `AActor::TakeDamage` | Every damageable actor (hero, unit, building, dummy) handles `TakeDamage`, so combat, units and towers need no shared header |
| Deaths | `AHeroRTSGameMode::ReportKill(Victim, Killer)` | Call once when health reaches zero, with the `EventInstigator` from `TakeDamage` as Killer. It gives hero XP, handles hero respawn and runs the win check. Heroes and town halls that are simply destroyed are caught anyway |
| Town halls | `AHeroRTSGameMode::RegisterTownHall(Actor, TeamId)` | Buildings calls it when a town hall is finished. The hero respawns in front of it while it stands |
| Match result | `AHeroRTSGameState::GetWinningTeam`, `OnMatchStateChanged` | Read-only for the HUD |

## Pieces

| # | Piece | Owns | Depends on |
|---|---|---|---|
| 1 | Warlord combat | `Hero/`, `Abilities/` | Damage rule; age delegate for the Age 2 weapon swap |
| 2 | Economy | `Economy/` (resource nodes, workers, HUD counts) | Resources API |
| 3 | Buildings | `Buildings/` (placement ghost in command view, town hall, barracks, tower, building health, Chaos visuals) | Resources API, damage rule |
| 4 | Army | `Units/` (one unit type, AI, select, move, attack, army cap) | Hero level delegate, team, damage rule |
| 5 | Progression and win | `Progression/`, `Game/` rules (XP, Age 1 to 2, respawn, enemy stand-ins, win check) | Resources API, damage rule |

Each piece puts its numbers (costs, XP, health) in data assets or config, not code, and adds
`HeroRTS.*` automation tests under `Source/HeroRTS/Tests/`.
