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

Objectives and extraction keep their structures. Grass and small plants are not touched.

Each generation logs one `level_shape:` line with the number of points set and the game's own height range, and one line
for every generator step left out.
