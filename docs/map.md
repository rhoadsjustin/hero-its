# The V1 map: Three Holds

`/Game/Maps/ThreeHolds` is the start map. It is a round valley with three holds on a triangle, about
139 m apart. Everything is repeated for each third and mirrored, so no base has an advantage.

| Hold | Who | Marker | Position (cm) |
|---|---|---|---|
| West | Player 1 | PlayerStart tagged `Player1` | -8000, 0 |
| North-east | AI faction | TargetPoint tagged `EnemyBase` | 4000, 6928 |
| South-east | Player 2 | PlayerStart tagged `Player2` | 4000, -6928 |

With one human, the third hold is empty. With two, enemy waves alternate between the players who have
a town hall. A third human has no hold of their own here: they get a spot from `ExtraPlayerBaseOffsets`.

Each hold starts beside 6,800 wood and 3,200 stone. More of both lies further out.

## Guarded spots

`ATargetPoint` actors tagged `GearSpot` mark places for neutral guards and gear. The map only marks
them; it spawns nothing.

| Spot | Count | Extra tag | Where |
|---|---|---|---|
| Shrine | 3 | `GearSpotHome` | 36 m from the centre, on the way out of each hold |
| Ruin | 3 | none | 82 m from the centre, halfway between two holds |
| Old ring | 1 | `GearSpotHard` | The middle of the map |

`AHeroMapInfo` (one per map) holds the play radius, which limits the command camera, and
`AHeroMapInfo::FindMarkers` finds actors by tag.

## Changing it

The map is generated, so edit the scripts, not the `.umap`:

- `Art/Map/layout.py`: where everything goes, in metres. `python3 Art/Map/layout.py` checks fairness
  and spacing in a second.
- `Art/Blender/environment.py`: the trees, stone, rocks, shrine, ruin, ring, ground and backdrop.
- `Art/Unreal/build_map.py`: places it all, with the light, sky and fog.

```
scripts/cloud/import-art.sh --environment   # only after changing models or the ground
scripts/cloud/build-map.sh                  # writes Content/Maps/ThreeHolds.umap
scripts/cloud/map-showcase.sh               # review screenshots, about 6 minutes
```

## Walking

The game builds the navmesh when the map loads and updates it as buildings go up and come down.
Units, workers and raiders use it through `HeroNavigation`. The playtest reports `NavCheck` with the
path from the player's hold to the enemy town hall. Trees and stone block walking at the trunk only.

Anything solid that changes size after it is spawned must call `FNavigationSystem::UpdateComponentData`,
as `AHeroBuilding` does; otherwise paths ignore part of its footprint. The playtest reports a `BUG` if any
building or resource has walkable ground inside it.
