# Effects, enemies and the armory

<!-- diataxis: how-to -->

Three SDK 21 calls let a code mod act on the world around the player. `play_effect` hangs particles on an entity, on
this machine or on every machine of the lobby. `find_enemies` lists the enemies near a point. `armory_weapon` names the
weapon the armory's customize screen shows. SDK 28 adds line of sight, projectiles near a point, the side an entity
is on, and joint poses set just before a frame renders. The types are in `hellforge_world.h`, which `hellforge_mod.h`
includes.

## Contents

- [Before you call](#before-you-call)
- [An entity's unit](#an-entitys-unit)
- [An effect every player sees](#an-effect-every-player-sees)
- [Enemies near a point](#enemies-near-a-point)
- [The weapon in the armory](#the-weapon-in-the-armory)
- [Line of sight](#line-of-sight)
- [Where a player pings](#where-a-player-pings)
- [Projectiles near a point](#projectiles-near-a-point)
- [Friend or foe](#friend-or-foe)
- [Posing joints](#posing-joints)
- [The camera](#the-camera)
- [How far enemies see an entity](#how-far-enemies-see-an-entity)
- [Supply racks](#supply-racks)
- [End an entity](#end-an-entity)
- [Spawn an entity](#spawn-an-entity)
- [Seeking missiles](#seeking-missiles)
- [Limits](#limits)

## Before you call

- The manifest needs `"sdk": 21` (28 for the SDK 28 calls), and the code checks `hf->size` before each call.
- `play_effect` and `stop_effect` run on the game thread only: in a game event, or in an `on_game_thread` callback
  ([the game thread](runtime.md#the-game-thread)). Elsewhere they are refused, and your log says so.
- `line_of_sight`, `get_ping`, `set_projectile` and `entity_unit` run on the game thread only too.
- `find_enemies`, `find_entities`, `find_projectiles`, `faction_of`, `side_of` and `armory_weapon` may be called from
  any thread.
- `joint_pose` reads on the game thread or in an `on_pose` or `on_render` callback.

```c
#define HAS(hf, call) ((hf)->size >= offsetof(HfApi, call) + sizeof (hf)->call)
if (!HAS(hf, armory_weapon)) { hf->log(mod, "needs HellForge with SDK 21"); return 0; }
```

## An entity's unit

`entity_unit(mod, entity)` (SDK 126) gives the unit that draws an entity, for `joint_pose`, `pose_joint` and the
engine's own functions. It is 0 when the entity or its unit is gone, and off the game thread.

Ask for it in every frame you use it. The engine reads through a unit's handle without a check, so a kept one crashes
the game in the frame after its entity went, as when a mission ends.

## An effect every player sees

A backpack that vents steam, as a Coolant Pack does, needs three things:

1. Particles that are loaded. Load their package with `load_package`, or put them in a session package of your mod's
   data ([packages](runtime.md#packages)). Unloaded particles are refused.
2. The entity to hang them on, such as the player's entity from `HfPlayerEvent`.
3. Which node of its unit they hang from. `""` is the unit's root, and `"#1a2b3c4d"` names an unnamed joint by its
   id. A node the unit lacks is refused.

```c
static uint32_t g_steam;

static void OnSpawn(HfMod* mod, const HfPlayerEvent* e, void* user)
{
    const HfApi* hf = HF_API(mod);
    if (!e->local || !e->entity) return;            /* only the machine of the player who wears it */
    HfEffect fx = {0};
    fx.size = sizeof fx;
    fx.flags = HF_EFFECT_SHARED;                     /* every machine plays it on its own copy of the player */
    fx.particles = hf->resource_hash("<particles>"); /* the name of your particles resource */
    fx.entity = e->entity;
    fx.node = "<node>";                              /* a node of the Helldiver's unit, "" for its root */
    fx.position[1] = 0.1f;                           /* 10 cm up from the node, in the node's own axes */
    g_steam = hf->play_effect(mod, &fx);             /* 0: refused, your log says why */
}
```

HellForge keeps 256 effects to stop later. Give an impact or a flash `HF_EFFECT_ONCE` (SDK 124): it takes no place, and
never pushes out a looping one.

Stop it when the vent closes. `HF_EFFECT_STOP` lets the particles already out fade, and `HF_EFFECT_DESTROY` removes
them at once:

```c
if (g_steam) hf->stop_effect(mod, g_steam, HF_EFFECT_STOP);
```

A shared effect is played by one machine for everyone. So only the machine that owns the event should call it with
`HF_EFFECT_SHARED`, as above. If every machine called it, each player would see the effect twice. Without the flag
the effect is this machine's only.

An effect linked to an entity goes when its unit goes, and every effect ends when the game's state changes. Its
handle then no longer stops anything. With `entity` 0 the effect plays at `position` in the world.

## Enemies near a point

`find_enemies` fills an array with the living enemies inside a radius, nearest first, and answers how many it wrote:

```c
HfFoundEnemy near[16];
float centre[3] = {x, y, z};
uint32_t n = hf->find_enemies(mod, centre, 25.0f, near, 16);
for (uint32_t i = 0; i < n; i++)
    if (!(near[i].flags & HF_FOUND_DOWNED)) hf->log(mod, "%u at %.1f m, %d health", near[i].entity, near[i].distance, near[i].health);
```

| Field | Meaning |
| --- | --- |
| `entity`, `unit` | the enemy's entity id and its unit's handle |
| `resource` | its type, as `HF_ENTITY_...` or an entity a mod added |
| `position`, `distance` | its unit's root in the world, and how far it is from `centre` |
| `health`, `max_health` | its health pool now, and its full pool (-1 when that does not read) |
| `faction` | its faction mask. Bit 0 is the Helldivers' side |
| `flags` | `HF_FOUND_DOWNED`, and `HF_FOUND_AUTHORITY` when this machine simulates it |

An enemy is any entity whose faction is not the Helldivers' side. An entity with no faction counts when its type is
an enemy type. Only a mission has enemies; elsewhere the call answers 0. It reads every health record, so call it a
few times a second at most, not every frame.

## The weapon in the armory

`armory_weapon` gives the loadout id (`HF_ITEM_...`) of the weapon the armory works on. It reads two screens:

| `menu` | Screen | The id |
| --- | --- | --- |
| `HF_MENU_ARMORY` | the Armory's grid, with CUSTOMIZE and EQUIP | the item selected in it, the one CUSTOMIZE would open |
| `HF_MENU_CUSTOMIZE` | the customize screen of one weapon | the weapon it shows |

On any other menu, or with nothing selected, it answers 0. On the Armory's armour tabs the id is the armour piece's.
Its `menu` argument, which may be `NULL`, gets the menu state on top:

```c
uint32_t menu = 0, weapon = hf->armory_weapon(mod, &menu);
if (menu == HF_MENU_ARMORY && weapon == HF_ITEM_AR23_LIBERATOR) hf->set_status(mod, "Liberator selected");
```

Call it again whenever you need it: the screens change weapon without telling your mod. The Armory's answer follows a
click or the gamepad's selection, not the mouse hovering over an item.

## Line of sight

`line_of_sight` casts the engine's physics ray from one point to another, as a turret checks it can see its target.
It needs `"sdk": 27`, and runs on the game thread in a mission:

```c
HfSight how = {0};
how.size = sizeof how;
how.ignore[0] = turretUnit;   /* the turret's own body */
how.ignore[1] = wearerUnit;   /* the Helldiver who carries it */
how.skip_to = 1.0f;           /* the last metre is the target itself */
HfSightHit hit;
uint32_t seen = hf->line_of_sight(mod, muzzle, target, &how, &hit);
if (seen == HF_SIGHT_BLOCKED) hf->log(mod, "blocked %.1f m out by unit %u", hit.distance, hit.unit);
```

Water blocks the ray. With `HF_SIGHT_PAST_WATER` in `flags` (SDK 124) it does not.

| Answer | Meaning |
| --- | --- |
| `HF_SIGHT_CLEAR` | nothing that counts lies on the line |
| `HF_SIGHT_BLOCKED` | `hit` gets the first hit that counts: its distance, the unit (0 for terrain) and where |
| `HF_SIGHT_UNKNOWN` | the ray was not cast now; your log says why |

`HF_SIGHT_UNKNOWN` comes most often while the AI's own rays are being cast, which share the scene. Ask again next
update, or decide what an unknown answer means for your mod: a point-defence turret may fire anyway.

## Where a player pings

`get_ping` gives a Helldiver's newest ping that still shows, on every machine. It needs `"sdk": 89`. A gun can aim at
what its gunner pinged:

```c
HfPing ping = {sizeof ping};
if (hf->get_ping(mod, gunner, &ping) == 0) AimAt(ping.position); /* gunner: the player's entity */
else AimAlongTheView();
```

| Field | Meaning |
| --- | --- |
| `position` | where the pinged unit is now, or the point on the ground |
| `entity` | the pinged unit's entity, 0 for a point on the ground |
| `type` | the game's own number for the kind of ping |
| `age` | seconds since the ping, or since a squad member last answered it |
| `seconds_left` | until its marker goes; thousands when it stays as long as the unit does |

- It answers 1 when there is no ping: none was made, its 8 seconds are over, the player took it back, or the unit died.
- Pings on items do not count, nor do squad marks and stratagem beacons. The newest ping on a unit or the ground does.
- The position is the unit's root, at its feet. Check `line_of_sight` before a gun that fires straight.
- It only reads, so it sends nothing. The squad's games tell each other about pings, and another player's ping arrives
  a moment later than on their own machine.

## Projectiles near a point

`find_projectiles` lists the shots in flight within a radius, nearest first, of one type or of any (`type` 0).
`set_projectile` moves one, by the `slot` it was found in:

```c
HfFoundProjectile shots[32];
uint32_t n = hf->find_projectiles(mod, turret, 60.0f, 0, shots, 32);
for (uint32_t i = 0; i < n; i++)
    if (shots[i].type == rocketType)
    {
        float slow[3] = {shots[i].velocity[0] * 0.02f, shots[i].velocity[1] * 0.02f, shots[i].velocity[2] * 0.02f};
        hf->set_projectile(mod, shots[i].slot, shots[i].type, NULL, slow); /* a burned-out rocket falls */
    }
```

| Field | Meaning |
| --- | --- |
| `slot`, `type` | its place in the projectile pool, and its `ProjectileType` |
| `position`, `velocity`, `distance` | where it is, how fast it moves (m/s), and how far it is from `centre` |
| `source` | the entity that fired it, 0 when none reads |
| `peer` | the peer of the player its hits are credited to, 0 for none |

Shots that already hit are left out. `set_projectile` refuses a slot that no longer holds a flying shot of that type,
so a slot used again by another shot is safe. It moves this machine's copy only: run it on every machine, or on the
host when the shot's effect is the host's.

## Friend or foe

`faction_of` gives an entity's faction mask, and `side_of` says which side it is on, seen from a mask:

```c
uint32_t side = hf->side_of(mod, entity, HF_FACTION_HELLDIVERS);
if (side == HF_SIDE_HOSTILE) aim = 1;
```

The rule is the game AI's own. No mask is `HF_SIDE_NEUTRAL`, a mask sharing a bit is `HF_SIDE_FRIENDLY`, any other
mask is `HF_SIDE_HOSTILE`. Seen from the Helldivers, an enemy type with no mask is hostile, as `find_enemies` counts
it. A drone of yours sees with its own mask: `hf->side_of(mod, entity, hf->faction_of(mod, drone))`.

`find_entities` lists the living entities of any sides, as `find_enemies` lists enemies. A medic drone finds hurt
teammates like this:

```c
HfFind q = {0};
q.size = sizeof q;
q.sides = HF_FIND_FRIENDLY;
q.flags = HF_FIND_HURT | HF_FIND_NOT_DOWNED;
memcpy(q.centre, drone, sizeof q.centre);
q.radius = 20.0f;
HfFoundEnemy hurt[8];
uint32_t n = hf->find_entities(mod, &q, hurt, 8);
```

Since SDK 124 a query can name a status effect (`effect`, `effect_level`), and `HF_FIND_COUNT` answers how many there
are instead of how many fit.

SDK 58 adds two filters to `HfFind`. `resource` keeps one entity type, and `faction` keeps entities whose mask shares a
bit with it. Each answer's flags also carry its side: `HF_FOUND_HOSTILE`, `HF_FOUND_FRIENDLY` or `HF_FOUND_NEUTRAL`. A
mod built for an older SDK sets the smaller `size`, and finds as before.

## Posing joints

A turret head that turns is a joint your mod sets each frame. For a backpack's parts that follow the wearer's bones, use
[`add_worn`](worn.md) instead. Set the joint after the game has animated the units and before the renderer gets the
frame's poses, or it can be drawn a frame late. SDK 100's `on_pose` calls you back at that moment:

```c
static void OnPose(HfMod* mod, void* user)
{
    const HfApi* hf = HF_API(mod);
    float hand[16];
    if (!hf->joint_pose(mod, wearerUnit, hf_node_id(mod, "<bone>"), HF_POSE_WORLD, hand)) return;
    HfJointPose head = {{1, 0, 0, 0, 1, 0, 0, 0, 1}, {0, 0, 0.4f}, {1, 1, 1}, 0};
    /* ... turn head.axes towards the target, using hand ... */
    hf->pose_joint(mod, packUnit, hf_node_id(mod, "<joint>"), &head);
}
hf->on_pose(mod, HF_POSE_STAGE_WORN, OnPose, NULL); /* once, from hellforge_mod_init */
```

The second argument is the stage. The stages run in this order, whatever order the mods loaded in:

| Stage | For |
|---|---|
| `HF_POSE_STAGE_VEHICLES` | Turrets, legs and doors: what riders sit on |
| `HF_POSE_STAGE_RIDERS` | Helldivers |
| `HF_POSE_STAGE_WORN` | Suits and backpacks. `add_worn`'s parts are placed after it |
| `HF_POSE_STAGE_DONE` | Reading what the renderer gets. `pose_joint` is refused in it |
| `HF_POSE_STAGE_SCENE` (SDK 123) | Runs first, before the engine works the frame's positions out. For joints the game sets every frame itself (a vehicle's wheel and steering joints, bones) and for fast parts such as rotors |

- Use `HF_POSE_STAGE_SCENE` if a part flickers between your pose and an older one. A pose set later is drawn on some
  frames only. `joint_pose` reads the last frame's world poses there. An older HellForge refuses the stage.

- After each stage HellForge updates the units it posed, so the next stage reads them as they will be drawn.
- `update_unit_pose` does that at once for one unit, for a callback that must read what it has just posed.
- Only the picture follows. The game worked out hits and physics before, on its own poses.
- If the engine's hand-over did not run in a frame, the first three stages run in the render step instead.

- `pose_joint` takes the joint's pose in its parent's frame: three axis rows, the offset from the parent, the scale.
- In an `on_pose` or `on_render` callback it applies at once. Called elsewhere, such as in `on_game_thread`, it applies at
  the next frame's render.
- Units that hang on a posed unit, such as a Helldiver's armour and helmet, are updated after it.
- Animated joints are set again by the game each frame, so pose them every frame.
- `on_render` (SDK 28) runs in the render step, when the renderer has the frame's poses already. It can draw the game's pose
  of an animated joint instead of yours, and any joint of a moving unit a frame late.
- `joint_pose` reads a joint's world pose (a 4x4 row-major matrix, position at `[12..14]`) or its local pose.
- Node ids are `hf_node_id(mod, "<name>")`; 0 is the unit's root.

## The camera

SDK 48's `view_pose` reads where this machine's camera is and looks, as the last frame rendered it. Use it for a HUD
marker over a point in the world:

```c
HfView view = {sizeof view};
if (!hf->view_pose(mod, &view)) return;
const float d[3] = {p[0] - view.position[0], p[1] - view.position[1], p[2] - view.position[2]};
const float depth = d[0] * view.forward[0] + d[1] * view.forward[1] + d[2] * view.forward[2];
const float k = 540.0f / tanf((view.fov > 0 ? view.fov : 0.96f) / 2);
const float x = draw->width / 2 + (d[0] * view.right[0] + d[1] * view.right[1] + d[2] * view.right[2]) / depth * k;
const float y = 540.0f - (d[0] * view.up[0] + d[1] * view.up[1] + d[2] * view.up[2]) / depth * k;
```

- Any thread, such as an overlay screen's draw callback. 0 before the first frame, or on another game build.
- The vectors are unit length, in world space with Z up.
- `fov` is the camera's vertical field of view as the last frame rendered it, so it narrows while aiming down sights. It is 0 before the first frame; 0.96 rad is the game's default view.

## How far enemies see an entity

`set_visibility(mod, entity, scale)` (SDK 55) scales how far enemy eyes see one entity. An eye's reach is its own
range times the target's visibility, and this scale multiplies that visibility.

```c
/* each update, on the game thread of every machine: a third of a vanilla FRV's reach, like a Helldiver on foot */
if (HAS(hf, set_visibility)) hf->set_visibility(mod, frv, 0.33f);
```

| Scale | Meaning |
| --- | --- |
| 1 | the game's |
| 0 | back to the game's 1 |
| 0.01 .. 10 | that share of the reach; outside it, clamped |
| below 0 | refused (logged once) |

- Game thread only. It writes this machine's memory and sends nothing, so call it on every machine.
- It answers 0 when the entity has no visibility record, such as a unit that is gone.
- A rider is an entity of its own: scale each seated Helldiver too, and pass 0 when one gets out.
- When the mod is taken out, HellForge puts 1 back on every entity it scaled.
- Firing still reveals: the game's floor while a unit fires is not scaled.

## Supply racks

`supply_rack` (SDK 72) sets what one box from your supply rack gives. The rack is an `add_entity` copy of a resupply
entity, so Press E, the box count, the network and the HUD stay the game's.

```c
HfSupplyRack half = {sizeof half, .primary = 0.5f, .secondary = 0.5f, .support = 0.5f};
HF_API(mod)->supply_rack(mod, myRack, &half); /* in hellforge_mod_init */
```

- Each share is part of a resupply pod box: 1 a full box, 0.5 half, up to 4.
- `support` also fills an ammo backpack. Stims and grenades stay a full box.
- The host decides, as the game does. A box from any other entity is unchanged.
- At most 16 racks across all mods, added at init.

A resupply pod's zone starts off and turns on once the pod lands, so a copy shows no Press E prompt. Two fixes (SDK 74):

- Set `Interactable` `zone<N>_enabled` to 1 in the copy's block: the zone is on when it spawns.
- Turn a zone on or off while the game runs, such as when the rack is empty. Call it on the game thread, on the host:

```c
hf_fn_InteractZoneSet(mod)(hf_global_InteractableManager(mod), entity, 2, 0); /* zone 2 off */
```

## End an entity

`entity_remove` (SDK 75) ends a spawned entity now, such as the old drone when a new one is called. The game removes it
later in the same frame and tells the other machines.

```c
if (HF_API(mod)->entity_remove(mod, oldDrone) != 0) { /* refused: the log says why */ }
```

- Call it on the game thread, on the host or in a solo game. A joiner is refused.
- It ends the entity without its death: no death effect, no wreck.
- With no Health record, a mod can keep its own hit pool from `hf_on_damage` and `damage_penetration`, then remove it.

## Spawn an entity

`entity_spawn` (SDK 77) spawns one entity of a resource at a point, such as supply boxes left behind by a destroyed
carrier. It returns the new entity's id, or 0 when refused.

```c
const float at[3] = {x, y, z + 0.3f}, facing[2] = {0, 0};
uint32_t box = HF_API(mod)->entity_spawn(mod, HF_ENTITY_SUPPLIES, at, facing);
```

- Call it on the game thread, on the host or in a solo game, in a mission.
- The entity's unit must be loaded in this mission, as it is when a loaded stratagem or enemy uses it. Otherwise
  the call is refused and the log says why.
- A resource with a network type is seen by every player. The log says when one exists on this machine only.
- At most 32 spawns a second across all mods.

### Set a vehicle down

`entity_set_down` (SDK 96) spawns an entity in a pose with a lean, given by its `ahead` and `up` directions. A walker or
driver of `add_mover` that is moved through its physics body keeps that pose, height and lean included, until it is
first driven. Without it, a long vehicle rocks from wheel to wheel on uneven ground.

```c
HfSetDown how = {sizeof how, {x, y, z}, {0, 1, 0.02f}, {0, -0.02f, 1}, {0, 0, 1.2f}, {2.0f, 0.8f, 2.0f}};
uint32_t tank = HF_API(mod)->entity_set_down(mod, my_tank, &how);
```

`balance` is the way from the root to the body's centre of mass, and `unit_inertia` its yaw, roll and pitch inertia per
kg. Values far over the real ones make it shake. The rules of `entity_spawn` apply.

## Seeking missiles

SDK 81 lets a mod pick what a guided round flies at, using the points the game's own guided weapons aim at. All four
calls run on the game thread, in a mission. Each refusal is logged with its reason.

| Call | What it does |
| --- | --- |
| `guidance_points(mod, entity, out, capacity)` | Fills `out` with the entity's lock points (`HfGuidancePoint`) and returns how many. |
| `seeking_target(mod, missile, target, node)` | Aims a flying SeekingMissile entity at a target's point. Target 0 clears it. |
| `homing_target(mod, slot, target, node)` | Gives a `homing` rule's shot in a pool slot its target and point. |
| `launch_seeking(mod, resource, position, direction, owner, target, node)` | Spawns a seeking missile on a direction, starts it, and aims it. |

A lock point's `node` is its index in the entity's guidance list (0 to 15). An entity with no list has one point,
`HF_GUIDANCE_AIM`, its aim point. Points follow the body, so a round aimed at a head keeps aiming at the head.

```c
HfGuidancePoint p[16];
uint32_t n = HF_API(mod)->guidance_points(mod, enemy, p, 16);
if (n > 0 && HF_API(mod)->line_of_sight(mod, muzzle, p[0].position, NULL, NULL) == HF_SIGHT_CLEAR)
    HF_API(mod)->seeking_target(mod, missile, enemy, p[0].node);
```

- `seeking_target` steers only missiles whose SeekingMissile data is mode 2 (an entity target), such as the guided
  rounds of a lock-on weapon. It works where the missile is simulated: the host for a spawned one. Find your own
  missiles with `HF_ON_SPAWN`.
- The missile's guidance delay still applies. Near its target the game ends the guidance, as it does for its own
  rounds; call it again to aim at another target.
- `homing_target` takes `HF_GUIDANCE_NEAREST` for the point nearest the shot. The shot keeps that target while it
  lives, then the rule picks again. Find the slot with `find_projectiles`.
- `HF_HOMING_AIM_GUIDANCE` in `HfHoming.flags` makes a homing rule aim at the nearest lock point, not at the root plus
  `aim_height`.
- The missile carries its hit round: the projectile the game's gun gives it (the W.A.S.P. missile hits as the
  W.A.S.P. does). A mod's copy of a missile names its own at `HfSeekingMissile` offset 0xB0, or it does no damage
  (logged).
- `launch_seeking` is host only and counts towards `entity_spawn`'s 32 a second. `owner` (0 for none) gets the kill
  credit of the missile's explosive.
- Walls do not stop any of these. Check `line_of_sight` first, as the game's lock does.

## Shields on and off

`shield_set` (SDK 79) turns a spawned entity's Shield on (1) or off (0), as the SH-51 turns its wall. The vanilla
wall controller serves only a player's backpack, so a mod's own wall uses this.

```c
HF_API(mod)->shield_set(mod, wall, enemyNear);
```

- Call it on the game thread, on every machine, from the same test on each.
- The entity must have a Shield record; otherwise the call is refused and logged.

## Limits

- 256 effects at once across all mods and players. An effect counts until you stop it or the game's state changes,
  also after its particles ended. A new one past that stops the oldest (as `HF_EFFECT_STOP` does) and takes its
  place; the log says so once.
- 64 shared effect messages a second from one machine. Past that, the effect plays on this machine only, and your log
  says so.
- A shared effect needs an entity the other machines know: a networked one, such as a player. An entity with no
  network id is refused.
- The other machines need the same particles loaded. Mod sync makes every player run the same mods.
- 256 `on_pose` and `on_render` callbacks across all mods, and 1024 poses queued outside them a frame.
- Only the reviewed game build (25480438). On another, these calls are refused and `modloader.log` says why.
