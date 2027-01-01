<!-- diataxis: how-to -->

# Add a boss mission

`add_boss_mission` (SDK 117) adds a mission whose objective is one large enemy of your mod's. The war table
offers it in operations like the game's own missions.

```c
static const HfBossMission kHunt = {
    .size = sizeof(HfBossMission), .name = "Eliminate the Behemoth", .lowest = 8, .highest = 9,
    .weight = 1.0f, .enemies = 0.5f, .side_objectives = 1};

mission = hf->add_boss_mission(mod, &kHunt); /* in hellforge_mod_init; 0 is refused */
```

The mission is a copy of one of the game's Eliminate missions, so the game places the site with that mission's targets
in it: a Bile Titan, unless you name another `faction`. Your mod swaps its own enemy in, on the host, from a tick:

1. `boss_mission_target(mod, mission)` returns the entity that holds the objective, or 0.
2. Spawn your enemy at that entity's place.
3. Call `boss_mission_take(mod, mission, boss)` until it returns 1.
4. Remove the entity from step 1. Removing it first completes the objective at once.

If you spawn the enemy anew later, take again with the new entity.

| Field | Meaning |
|---|---|
| `name`, `briefing` | The mission's texts; `name` is also the objective's title and line in the mission. A `NULL` briefing keeps the copied mission's |
| `lowest`, `highest` | Difficulties, 1 to 10; 10 includes a mod's level 11 |
| `weight` | How often operations offer it; the game's missions are about 1 |
| `enemies` | Scales enemy budgets and patrols while the mission is set up; 0 or 1 leaves them |
| `side_objectives` | At most this many kinds of side objective |
| `faction` | `HF_BOSS_TERMINIDS` (0 too), `HF_BOSS_AUTOMATONS` (the game places Devastators) or `HF_BOSS_ILLUMINATE` (a Harvester) |

## Several targets

For a mission where a number of enemies must die, use `boss_mission_group` (SDK 119) instead of take:

1. Once `boss_mission_target` gives the site, spawn the first group.
2. Call `boss_mission_group(mod, mission, entities, count, 1)` until it returns 1, then remove the entity the game placed.
3. Spawn each further group when you like, and add it with the same call.
4. Pass `0` as the last argument with the last group.

## Other calls

| Call (SDK 119) | What it does |
|---|---|
| `boss_mission_current(mod, &difficulty)` | Your boss mission set up now, or 0, and the difficulty |
| `boss_mission_offer(mod, mission, 0)` | Stops the operations offering the mission; 1 offers it again |
| `boss_mission_marker(mod, mission, position)` | Moves the objective's pin on this machine's map |

## Limits

- There is room for sixteen boss missions. One operation lists 32 missions, so the fullest Terminid one takes 13 of them.
- Every player needs the mod.
