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
| `HF_LEVEL_NO_SLOPE_ROCKS` | SDK 121: only the rock formations on slopes, such as those of a hill you raise |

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

## Something of your own on the map (SDK 121)

With `HF_LEVEL_PLAN`, `plan` is called before a map's first `height` call. It gets the sites the map has set aside, so
you can pick a spot for a place of your own, and it can keep a circle free of structures, rock groups and trees.

```c
static float gSpot[2], gFloor;

static void Plan(const HfLevelMap* map, HfLevelClear* clear, void* user)
{
    for (uint32_t i = 0; i < map->count; i++)
        if (map->sites[i].kind & HF_LEVEL_SITE_TARGET) gSpot[0] = map->sites[i].x + 250.0f, gSpot[1] = map->sites[i].y;
    gFloor = map->ground(map, gSpot[0], gSpot[1], 100.0f); /* the game's own height there */
    *clear = (HfLevelClear){gSpot[0], gSpot[1], 100.0f};
}

HfLevelShape shape = {sizeof shape, HF_LEVEL_PLAN, Stage, NULL, 0.0f, Plan};
```

- `sites` are the objectives, the extraction, outposts and points of interest. `kind` marks the objectives, and with
  `HF_LEVEL_SITE_TARGET` the place where a boss mission's target stands.
- `border` (SDK 122) is the distance from the map's middle to the mission's border, 0 when it does not read.
- `difficulty` and `mission` (SDK 124) say what the map is for. `mission` is your boss mission's handle, 0 for any other.
- The circle may be 500 m wide each way from its middle (SDK 121: 400 m).
- Keep your spot away from the other sites; what belongs to one stays, even inside the circle.
- Use nothing random: every player's machine makes the same map and has to pick the same spot.
- Your own models go there once the mission runs. Enemies' paths do not know them.
- HellForge before SDK 121 refuses the shape, so the call returns 1.

To clear only part of the circle, set `HF_LEVEL_KEEP` and `keep` (SDK 122). It is asked about each structure and tree in
the circle; 1 lets it stand.

```c
static int Keep(float x, float y, uint32_t what, void* user)
{
    const float dx = x - gSpot[0], dy = y - gSpot[1], reach = what == HF_LEVEL_STRUCTURE ? 80.0f : 40.0f;
    return dx * dx + dy * dy > reach * reach; /* a structure is asked about by its middle: leave room */
}
```

The game's worker threads ask about trees, several at once and while the mission runs. Only read what `plan` wrote.

Each generation logs one `level_shape:` line with the number of points set and the game's own height range, and one line
for every generator step left out.
