# Lock-on, crashes and broken parts

<!-- diataxis: reference -->

What SDK 87 adds to fights with [movers](movers.md): guns that lock on from a seat, crash damage, and damage zones that
slow a vehicle, burn it or silence its guns.

## Lock-on

Fill `HfFixedGunDef.lock` before `add_fixed_gun`:

```c
gun.lock.range = 300;     /* metres; 0: no lock-on */
gun.lock.cone = 8;        /* degrees either side of the crosshair */
gun.lock.time = 1.5f;     /* seconds until it is locked */
gun.lock.turn_rate = 90;  /* degrees a second its rounds steer; 0: they fly straight */
gun.lock.targets = HF_LOCK_ANY; /* or HF_LOCK_GROUND, HF_LOCK_AIR */
```

- The seat that fires the gun locks the enemy nearest its crosshair, from the camera of that seat.
- SDK 124: `sides` picks who it locks (`HF_FIND_FRIENDLY` for a supply dart). Its own craft and crew never count.
- It never locks through a wall or the ground. Half a second out of the cone or out of sight lets the target go.
- A locked target is kept until it is lost. While a lock still builds, an enemy nearer the crosshair takes it over.
- `required` 1 keeps the gun from firing without a locked target.
- `fixed_gun_state` has `lock_target` and `lock_progress`, where 1 is locked, for your HUD.
- A round aims at the target's nearest guidance point. When the target dies, it flies on straight.

In co-op any player in the seat can lock. The host fires, so only the host sees the round steer; its hit counts for all.

## Crash damage

`add_mover_crash` makes impacts hurt a mover that has a physics body: fliers, hovers and boats, and from SDK 124 wheels,
and walkers and drivers moved through their body. Call it after `add_mover`:

```c
const HfMoverCrashDef crash = {.size = sizeof crash, .entity = MY_PLANE, .safe_speed = 4, .wreck_speed = 16,
    .explosion = HF_EXPLOSION_ORBITAL_SHELL_PROJECTILE_84_IMPACT};
api->add_mover_crash(mod, &crash);
```

- An impact is the speed the vehicle loses within 0.1 s, beyond its engine, wings and brakes.
- Up to `safe_speed` nothing happens. From `wreck_speed` on it is destroyed, with `explosion`.
- Between them the damage grows with the energy: max health × (v² - safe²) / (wreck² - safe²).
- Nothing counts before its first driver, so a rough delivery does no harm.
- The machine that moves the vehicle finds the impact and takes the damage. The mod's log shows the speed and health.

## Broken parts

Three more effects for [`add_damage_zone`](movers.md#damage-zones):

| `effect` | Field | Broken, it does this |
|---|---|---|
| `HF_ZONE_SLOW` | `slow`, default 0.4 | Takes this share of the top speed. Two broken zones multiply: 0.6 × 0.6 |
| `HF_ZONE_FIRE` | `burn`, default 50 | Damages the vehicle by this much a second |
| `HF_ZONE_GUN_OUT` | `guns`, 0 for every gun | Stops fixed gun N + 1 for each bit N |

- `repair_zones` ends all three.
- `HF_ZONE_SLOW` works on every mover except `HF_MOVE_GAME`.
- `broken_scale` (SDK 124) replaces `scale` once a zone is broken, such as 1 under an armour plate that held everything
  off. A hit in a broken zone lands in a whole zone behind it first.
- `break_explosion` (SDK 124) goes off where the last hit landed, such as its ammunition.
- They act on the machine that moves the vehicle, and it tells the others which zones are broken. So guns go out and
  `broken_scale` holds in co-op too, whoever shoots or drives.

## Soft parts

The game takes a vehicle's armour off a round before a damage zone sees it. A rifle round that can't penetrate a hull does
0 there, so it never breaks a zone on that hull.

For a soft part on an armoured vehicle, such as a rubber skirt, set the zone's `armor` (SDK 95) to a class of its own:

- A round with more penetration than `armor` counts in full, one with the same 0.65, one with less not at all.
- 2 is light, 3 medium, 4 heavy. Most rifles have 2.
- Explosions, fire and beams count as before, after the vehicle's own armour. So do hits another machine made.
- The vehicle itself takes what its own armour lets through, times `scale`.

## Zones on moving parts

A plain zone stays at `center` in the mover's frame, so a stepping leg or a turning turret leaves it. SDK 97 has two fields
for that:

- `leg`: a leg of `add_legs`, counted from 1. Hits within `radius` of the line hip, knee, foot count, wherever the leg
  stands. `center` isn't used. `zone_state` says in `half` which half took more of the damage, thigh or shin (SDK 103), so a
  mod knows where to [break the leg](legs.md#a-leg-that-breaks-off-sdk-103).
- `joint`: a joint's name, or `"#"` and its id in 8 hex digits. `center` is then in that joint's frame.

Name one of the two. A rotor (`strike_damage`) can have neither.

A zone counts only rounds that hit something. If a part has no hit shape in the unit's `.physics` file, rounds fly through
it. Give the part an actor on its own joint: the game moves that actor along with the joint in every physics step.

## An AI gun that yields to a player

`add_turret` with `HF_AIM_BOTH`, a `host` and a `seat` aims by AI while the seat is empty. While a player sits there, that
one gun sees no targets and holds its fire. Give the player's own gun with `add_fixed_gun` and `game_seat`.

`seat` counts from 1, the driver's. A seat closed with `mover_closed_seats` always reads as taken.

## A passenger's own weapon

`SeatCollection.own_weapon` says for each seat whether a passenger keeps the weapon in hand; 0 puts it away, for a
gunner inside a closed hull. The game reads it only where byte +0x110 of the seat record is not 0. The FRVs, the Bastion
and the Maelstrom have 0 there: on their copies it changes nothing, and a passenger who fires leans out. Not yet seen in
game.

## A passenger's firing arc (SDK 88)

The game lets a passenger fire all round, through the roof and the crew too. `mover_seat_arc` keeps one seat's fire to
its door. Call it once a seat on every machine, after `add_mover`:

```c
const HfSeatArc left = {sizeof left, 2, -90, 70, -40, 20}; /* seat 2: 70 degrees either side of the left door */
api->mover_seat_arc(mod, MY_GUNSHIP, &left);
```

| `HfSeatArc` | What it sets |
|---|---|
| `seat` | The seat, 0 the driver's, as `mover_closed_seats` counts them |
| `center` | Degrees right of the nose the arc centres on; a left door's is -90 |
| `yaw` | Degrees either side of it, 2 to 180; 0 takes the arc away again |
| `pitch_min`, `pitch_max` | Degrees down (negative) and up; -90 and 90 are no limit |
| `flags` | `HF_ARC_BLOCKED` (SDK 124): the weapon is stopped inside the arc instead |

- The angles are the craft's own, so the arc rolls and turns with it. They are the camera's, not the muzzle's.
- Outside the arc the trigger does nothing and a burst ends. A held trigger fires again 1° back inside.
- A weapon that fires when its trigger is let go, such as a charged one, still fires that shot at the edge.
- A seat has one allowed arc and any number of blocked ones, one for each `center`, for the craft's own tail or mast.
- The view itself still turns all round, and grenades and stratagems are not held.
- `seat_arc_state` gives a HUD this machine's `yaw`, `pitch` and `outside`. Show it, or the held trigger looks broken.
- It is for the weapon in hand. `add_fixed_gun` has its own arc (`aim_center`, `aim_yaw`).

Not yet seen in game.
