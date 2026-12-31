# The ground's shape

<!-- diataxis: how-to -->

A mod can set the ground of generated maps: a flat stage for filming, hills, or a boss arena (`level_shape`, SDK 118).
The game still builds the rest of the map around it: objectives, the landing, the navmesh and the minimap follow the
new heights.

```c
static float Flat(float x, float y, float* height, void* user)
{
    *height = 0.5f; /* metres */
    return 1.0f;    /* all of it; 0 keeps the game's ground, values between blend */
}

HfLevelShape shape = {sizeof shape, HF_LEVEL_NO_ROCKS | HF_LEVEL_NO_OUTPOSTS | HF_LEVEL_NO_POIS, Flat, NULL};
if (hf->size >= offsetof(HfApi, level_shape) + sizeof(void*)) hf->level_shape(mod, &shape);
```

- `x`, `y` are metres from the map's middle. A normal map is 2,048 m across; the mission border is well inside that.
- The shape applies to maps generated after the call. `hf->level_shape(mod, NULL)` gives the game's ground back.
- Every player generates the map for themselves, so everyone needs the same mod with the same settings.
- The height points are a few metres apart, so features smaller than about 20 m will not show well.
- The biome's fine ground detail is still drawn on top, so "flat" is not perfectly smooth.
- Water sits at about 0 m or a little below in most places. Ground below that becomes a lake.

| Flag | Leaves out, on the whole map |
|---|---|
| `HF_LEVEL_NO_ROCKS` | structures and rock groups placed by the map's areas and along routes, rock formations on slopes |
| `HF_LEVEL_NO_OUTPOSTS` | enemy outposts |
| `HF_LEVEL_NO_POIS` | points of interest and their satellites |
| `HF_LEVEL_THIN_TREES` | SDK 120: scattered trees 6 m or taller, all but the share in `trees` |

Objectives and extraction keep their structures, and the trees that are part of them. Grass, bushes and small plants
are not touched.

## For one boss mission only (SDK 120)

`boss_mission_shape(mod, mission, &shape)` gives a shape to the maps of one of the mod's
[boss missions](boss-missions.md). Other missions keep the game's ground. It goes before a `level_shape`.

```c
static float MuchFlatter(float x, float y, float* height, void* user)
{
    *height = 4.0f;
    return 0.85f; /* 15 % of the game's relief stays */
}

HfLevelShape shape = {sizeof shape, HF_LEVEL_NO_ROCKS | HF_LEVEL_THIN_TREES, MuchFlatter, NULL, 0.08f};
if (hf->size >= offsetof(HfApi, boss_mission_shape) + sizeof(void*)) hf->boss_mission_shape(mod, mission, &shape);
```

Call it after `add_boss_mission`, once; it stays until the mod is taken out or gives NULL.

Each generation logs one `level_shape:` line with the number of points set and the game's own height range, and one line
for every generator step left out.
