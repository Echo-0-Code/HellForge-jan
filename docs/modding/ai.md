# Orders for AI units

<!-- diataxis: how-to -->

SDK 31 lets a code mod give AI units orders, and SDK 32 gives any walker a navmesh route. A unit keeps the game's own brain: it aims, fights and walks with its
own animations. HellForge only tells its path agent where to go, through the game's own movement call. Orders come
from the comms wheel's Follow me and Hold position, or from the mod. The types are in `hellforge_ai.h`, which
`hellforge_mod.h` includes.

## Contents

- [Before you call](#before-you-call)
- [Put a unit on the players' side](#put-a-unit-on-the-players-side)
- [Obey the comms wheel](#obey-the-comms-wheel)
- [Give orders from code](#give-orders-from-code)
- [Hear the wheel's orders](#hear-the-wheels-orders)
- [When a point cannot be reached](#when-a-point-cannot-be-reached)
- [Co-op](#co-op)
- [Which units can be ordered](#which-units-can-be-ordered)
- [Walk a unit with no path agent](#walk-a-unit-with-no-path-agent)
- [Navmesh routes for any walker](#navmesh-routes-for-any-walker)

## Before you call

- Check `hf->size >= offsetof(HfApi, ai_state) + sizeof(void*)`; an older HellForge has none of these calls.
- Set `"sdk": 31` in `hellforge-mod.json`.
- Call `ai_obey` from `hellforge_mod_init`; call `ai_order` on the game thread.

## Put a unit on the players' side

A unit's side is its `FactionComponentData` record (`HfFaction`). Give your entity copy a record of its own that
says 1 (Helldivers). The game reads it when the unit spawns, so the unit is friendly for its whole life.

```c
static const HfSet friendly[] = {{HF_FIELD_AT(Faction, factions, 0), HF_U32(1)}, {0}};
static const HfEntityDef walker = {.size = sizeof(HfEntityDef), .name = "my_name/my_mod/walker",
    .base = HF_ENTITY_SCOUT_STRIDER, .set = friendly};
uint64_t entity = api->register_entity(mod, &walker);
```

- The factions are bits: 1 Helldivers, 2 Terminids, 4 Illuminate, 8 Automatons, 16 wildlife.
- Do not change a living unit's side in the game's faction table. The game writes it back within seconds, and an
  enemy squad's member that changes side is removed.
- Enemies shoot a friendly unit, and its brain picks enemies as targets.
- A copy of an enemy needs the enemy's package loaded, or the game crashes when it spawns. Enemies have no loadout
  package, so call `load_package` when a mission starts (`hf_on_mission_start`); it was resident 1 s later in tests.
  Asking for an enemy package on the ship froze the war table after the mission pick. The Scout Strider and its pilot
  are in `0x094394C2A2C22F36`.
- A Scout Strider copy aims but never fires with its native aim (`TargetingComponentData` +8 damping 1, +12 spring
  10). Damping 10 and spring 25 on the copy's own record let it fire. Its gun is a mount-slot child
  (`2a346bf4552997e2`) with no faction record of its own, so it follows the walker. Its hits carry the gun's network
  id as dealer: match a unit's hits by its children too.

## Obey the comms wheel

`ai_obey` makes every unit of an entity obey Follow me and Hold position. No other code is needed.

An obeying unit's melee abilities (damage kind 6, such as the Scout Strider's kick) deal nothing to its own side. The
brain swings them at whatever stands in reach, so without this a unit that follows at a few metres kicks the Helldiver
it follows. Its gunfire and explosions still hit friends in the way, as a sentry's do.

```c
HfAiObey obey = {sizeof obey};
obey.entity = entity;
obey.follow_distance = 8.0f;
api->ai_obey(mod, &obey);
```

| Field | Default | What it does |
|---|---|---|
| `range` | 60 m | A unit obeys a speaker this close |
| `follow_distance` | 6 m | Follow me keeps it this far from the speaker |
| `hold_radius` | 3 m | It may stray this far from its hold point |
| `rider` | none | A seated pilot's entity: the nearest one within 8 m gets the same moves |
| `start_order` | none | `HF_ORDER_FOLLOW`: a new unit follows the nearest Helldiver |
| `nav_preset` | `HF_NAV_TROOPER` | A unit with no path agent: the size its routes are found for |

Units with a S.E.A.F. brain (615 to 631) answer the wheel themselves, so `ai_obey` leaves them alone.

## Give orders from code

`ai_order` gives one unit an order. `ai_state` says how it goes.

| Order | What the unit does |
|---|---|
| `HF_ORDER_FOLLOW` | Keeps `follow_distance` from `target`; fights while it is close. When a followed Helldiver dies, it follows that player's next Helldiver, or the nearest one standing. With nobody standing, it waits |
| `HF_ORDER_HOLD` | Stays at `point` (NULL: where it stands) and walks back when pushed off |
| `HF_ORDER_GOTO` | Walks to `point`, then holds there |
| `HF_ORDER_NONE` | Hands the unit back to its own brain |

```c
float there[3] = {120.0f, 40.0f, 6.0f};
if (api->ai_order(mod, unit, HF_ORDER_GOTO, 0, there) == 0)
{
    HfAiState s = {sizeof s};
    api->ai_state(mod, unit, &s); /* s.status: HF_AI_MOVING, then HF_AI_THERE */
}
```

`ai_order_ex` (SDK 124) takes an `HfAiOrder` with a `follow_distance` and `hold_radius` for that order alone. Use it to give
each unit of a squad its own ring around a Helldiver. The next order goes back to the values of `ai_obey`.

## Hear the wheel's orders

`hf_on_order` calls back for each Follow me, Hold position and Need supplies, on every machine. `HfOrderEvent` names
the speaker's Helldiver, its peer and position, and whether it was this machine's player.

Need supplies (`HF_ORDER_SUPPLY`, SDK 73) reaches only the mod's code: no unit walks to it by itself, and `ai_order`
refuses it. Other machines hear it only when they run HellForge SDK 73 or later.

Every other wheel item, such as Mark or Thanks, comes as `HF_ORDER_OTHER` (SDK 124) with its id in `item`.
`modloader.log` names each id the first time it is picked.

```c
static void Ordered(HfMod* mod, const HfOrderEvent* e, void* user)
{
    if (e->order == HF_ORDER_FOLLOW) HF_API(mod)->ai_order(mod, g_unit, HF_ORDER_FOLLOW, e->speaker, NULL);
}
hf_on_order(mod, Ordered, NULL, 0);
```

## When a point cannot be reached

HellForge hands the path agent a point again only when the point has moved, so a long path gets time to finish. A
unit that makes no headway for 4 s goes through these steps:

1. It walks to a point halfway along the straight line.
2. It tries points 6 m to either side of that line.
3. It stands still with `HF_AI_UNREACHABLE` and tries again after 10 s, or sooner when the point moves 5 m.

The unit's log lines name each detour and give its path agent's goal.

## A unit that falls behind

A following unit more than 16 m past its follow distance walks the speaker's trail instead of the straight line:

- HellForge keeps a point every 4 m of the speaker's route, up to 24 points.
- The unit walks to the trail point nearest to it, then on along the trail.
- The speaker stood on each point, so a path to it exists where the straight line climbs a cliff.
- On the trail, HellForge takes the path back from the unit's own brain after 0.5 s instead of 2 s. Its combat moves would
  otherwise drag it further off.

## Co-op

- Each machine orders only the units it simulates; for a mission's units that is the host.
- An order from any player reaches every machine. The game sends its own comms message in some missions only, so
  HellForge sends the wheel's orders on the mod channel too. Each order is raised once.
- `ai_order` on a machine that does not simulate the unit is refused: send the request to the host with `send`.
- When the host leaves, the machine that inherits an `ai_obey` unit takes it over within a second. It keeps the last
  wheel order it heard for the unit, else the rule's `start_order`.

## Which units can be ordered

A unit needs a brain, which comes with the unit it copies. A unit with a navmesh path agent walks itself.

| Base | Path agent |
|---|---|
| S.E.A.F. troopers, Helldivers | Yes |
| Scout Striders, Automaton infantry and walkers | Yes |
| Sentries, emplacements, props | No: HellForge routes it and [your mod walks it](#walk-a-unit-with-no-path-agent) |

A model on a copied unit must be rigged to that unit's skeleton, because the brain sends animation events its body
plan expects.

## Walk a unit with no path agent

A unit with no path agent, such as a sentry your mod walks, still obeys `ai_obey` and `ai_order`. HellForge keeps its
order, follow distance, trail, detours and rests, and finds a navmesh route for it. Your mod only moves it.

1. Set `"sdk": 32` or later and call `ai_obey`, with `nav_preset` for the unit's size.
2. On the host, read `ai_state` every update. Older HellForge builds leave `steered` at 0.
3. While `status` is `HF_AI_MOVING` or `HF_AI_DETOUR`, walk the unit toward `point`, the route's next corner.
4. Stand it while `status` is `HF_AI_THERE`, `HF_AI_UNREACHABLE` or `HF_AI_IDLE`.

| `HfAiState` field | For a unit with no path agent |
|---|---|
| `steered` | 1 |
| `point` | Where to walk now: the route's first corner over a metre away, or the order's point before the route is found |
| `goal` | Where the route ends |
| `order`, `target` | The order and the entity it follows, for the mod's own fight moves |

Speed, turning, steps and fight moves stay the mod's. A unit the mod does not move makes no headway, so after 4 s it
takes a detour as a walker does.

## Navmesh routes for any walker

SDK 32 gives a mod its own path agent, so a unit with none (a sentry your mod walks, a prop, a camera) can still go
round buildings. The game answers in one or two updates; your code moves the walker along the corners.

1. Check `hf->size >= offsetof(HfApi, nav_route_close) + sizeof(void*)` and set `"sdk": 32`.
2. Open a route per walker with `nav_route_open` and an `HfNavProfile`:
   - `preset`: `HF_NAV_TROOPER` (0.79 m), `HF_NAV_VEHICLE` (1.05 m) or `HF_NAV_VEHICLE_WIDE` (2.1 m);
   - or `entity`: path as that entity does (its Navigation record);
   - or `profile` and `radius`.
3. On the game thread, `nav_route_ask(mod, route, from, to)`. HellForge moves `to` onto the ground there.
4. Every update, `nav_route_read(mod, route, from, &state, corners, 64)`. Steer at the first corner farther than
   your walker's radius.
5. `nav_route_close` when the walker goes.

| `state.status` | Meaning | What to do |
|---|---|---|
| `HF_ROUTE_SEARCHING` | No answer yet | Keep the last route, or walk straight |
| `HF_ROUTE_READY` | Corners to the goal | Follow them |
| `HF_ROUTE_PARTIAL` | Corners that stop short | Follow them, then ask again |
| `HF_ROUTE_FAILED` | No answer in 3 s | Walk straight; ask again later |
| `HF_ROUTE_NONE`, `HF_ROUTE_OFF` | Nothing asked this mission, or no mission | Walk straight |

- Each ask restarts the search. Ask again only when the goal moved more than about 2 m, or after 2 s without
  headway; asking every update never finishes a route.
- A route belongs to one mission. In the next one it reads `HF_ROUTE_NONE` until you ask again.
- Routes are found on the machine that asks. Walk the walker on the host and send its position to the other players.
- Keep a simple mover beside it. A walker that steps straight at its goal, with ground rays for its footing, is enough
  in open ground and is the fallback whenever there is no route.
