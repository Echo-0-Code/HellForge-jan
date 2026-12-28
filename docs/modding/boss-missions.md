<!-- diataxis: how-to -->

# Add a boss mission

`add_boss_mission` (SDK 117) adds a Terminid mission whose objective is one large enemy of your mod's. The war table
offers it in operations like the game's own missions.

```c
static const HfBossMission kHunt = {
    .size = sizeof(HfBossMission), .name = "Eliminate the Behemoth", .lowest = 8, .highest = 9,
    .weight = 1.0f, .enemies = 0.5f, .side_objectives = 1};

mission = hf->add_boss_mission(mod, &kHunt); /* in hellforge_mod_init; 0 is refused */
```

The mission is a copy of the game's "Eliminate Bile Titan", so the game places the site with a Bile Titan in it. Your mod
swaps its own enemy in, on the host, from a tick:

1. `boss_mission_target(mod, mission)` returns the entity that holds the objective, or 0.
2. Spawn your enemy at that entity's place.
3. Call `boss_mission_take(mod, mission, boss)` until it returns 1.
4. Remove the Bile Titan. Removing it first completes the objective at once.

If you spawn the enemy anew later, take again with the new entity.

| Field | Meaning |
|---|---|
| `name`, `briefing` | The mission's texts; a `NULL` briefing keeps the Titan mission's |
| `lowest`, `highest` | Difficulties, 1 to 10; 10 includes a mod's level 11 |
| `weight` | How often operations offer it; the game's missions are about 1 |
| `enemies` | Scales enemy budgets and patrols while the mission is set up; 0 or 1 leaves them |
| `side_objectives` | At most this many kinds of side objective |

- There is room for six boss missions.
- Every player needs the mod.
