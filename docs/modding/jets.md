# Jets

<!-- diataxis: reference -->

What an `HF_MOVE_PLANE` mover can do beyond a runway take-off, since SDK 86: a launch sled, swivelling nozzles, a nose
snap and lost engines. SDK 88 adds ejecting and flying past the mission border, SDK 90 helicopters that fly themselves in,
and SDK 91 cargo hooks.
[Movers](movers.md#helicopters-and-planes) covers how a plane flies.

## Speed and load

- `drive.speed` goes up to 200 m/s for a flier. The game's physics stop a body there.
- Its wings share one load between pulling up and turning: `plane.pull_up`, or less where the airspeed lifts less.
  Its weight comes first. A bank steeper than the load allows turns only as hard as the load allows.
- A 7 g turn needs `pull_up` 7 and `bank_max` 82.
- `drive.boost_speed` is an afterburner's top speed.

## Launch sled

`plane.launch` takes off without a runway:

| Field | What it sets | Default |
|---|---|---|
| `accel` | m/s² it gains along the rail, its weight already carried | 0: no sled |
| `time` | Seconds the booster burns | 3 |
| `pitch` | Degrees the rail points up | 20 |
| `height` | Metres its root waits over the ground | `gear_height` |

A Pelican sets a plane down facing any way. Once it has sat down, HellForge looks 300 m along 36 headings and turns the
plane to the longest line free of rocks and inside the mission border, which takes up to 9 seconds. `launch` is
`HF_LAUNCH_NONE` until then: keep your sled under the plane, turning with it.

The plane then rises onto its rail and waits, nose up. The first throttle over half lights the booster,
once a craft. `drive.sounds.boost` plays then. HellForge draws no sled: show and drop your own by `mover_state`'s
`launch` (`HF_LAUNCH_RAIL`, `HF_LAUNCH_BURN`, `HF_LAUNCH_DONE`).

It leaves the rail at `accel` × `time`. Give it at least 1.2 × `stall_speed`, or it falls.

## Swivelling nozzles

`plane.vtol` with a `thrust` gives the plane nozzles, 0 degrees aft and 90 straight down. It can't have a sled too.

- It spawns with them down, so `lift` takes it straight up.
- `mover_nozzles(entity, degrees)` asks for an angle. Call it on the pilot's machine: HellForge sends it to the others.
- The nozzles carry what the wings can't, up to `thrust` × the sine of their angle. Aft, they push it forward.
- Past 90 they brake with up to `brake`, for `brake_time` seconds. Then they swing back to 90.

Slow and with the nozzles down, the pilot has hover controls:

| Input | In the hover |
|---|---|
| `lift` | Height, at `vtol.climb_rate`; it holds when let go |
| `throttle`, `strafe` | Speed, up to `hover_speed` |
| `steer` | Turns on the spot at `turn.rate` |
| The view's pitch | Tips the nose up to 10 degrees; the height stays |

They fade into a plane's controls as the wings take its weight, up to `stall_speed`. Swing the nozzles aft in steps:
all at once at low speed, it drops.

Water cools the engine for its full thrust. After `water_time` seconds on the nozzles, `thrust_dry` is left. It refills
as fast on the wings or the gear. `mover_state` gives `nozzles` and `water_left`.

With nobody aboard it slows down level, swings its nozzles down and lands straight down.

## Nose snap

`mover_nose(entity, &nose)` swings the nose off the flight path for a moment, to point its guns. `HfMoverNose` has
`pitch` and `yaw` in degrees, `time` in seconds and `brake`, the m/s² it costs. The flight path keeps following the
controls meanwhile. Call it on the machine that flies the plane.

## Ejecting

`mover_eject(entity, &eject)` throws this machine's Helldiver out of the craft it sits in. It works for any mover. Call
it on the game thread, on the machine of the rider who leaves. To empty every seat, call it on every machine: where
nobody sits in that craft, it returns 1 and logs nothing. Entity 0 (SDK 124) opens the parachute of a Helldiver who is
falling on foot; an `up_speed` above 0 throws them up first, so it works from the ground.

| `HfMoverEject` | What it sets | Default |
|---|---|---|
| `up_speed` | m/s the seat adds to the craft's own speed, along the craft's up | 15 |
| `fall_speed` | m/s down under the open parachute, 3 to 9 | 6 |
| `chute_delay` | Seconds until it opens; at once when already falling | 1 |

- The seat never fires downward, even from a craft on its back.
- The landing does no harm: the game hurts a Helldiver from 10 m/s down.
- Out of a jet at 120 m/s and 100 m up, the rider comes down after 20 s, 160 m further along.

HellForge draws no seat and no parachute. `eject_state` gives this machine's rider: `phase` (`HF_EJECT_RISING`, then
`HF_EJECT_CHUTE`), how far the parachute has filled in `open`, and `velocity`.

## Past the mission border

The game gives a Helldiver past the border 10 seconds, then the Destroyer fires. `mover_border(entity, &border)` gives
the riders of a mover more time. Call it once on every machine, after `add_mover`.

| `HfMoverBorder` | What it sets | Default |
|---|---|---|
| `time` | Seconds past the border before the game's warning and its 10 seconds begin | 30 |
| `edge_margin` | Metres from the edge of the map where that time ends at once | 24 |

- The time runs from the first moment outside, and refills only inside.
- A rider who gets out or ejects past the border keeps what was left of it, 30 s at most.
- `border_state` is for your HUD: `seconds_left` counts the game's 10 too and is 0 inside. `distance` is to the border,
  negative past it, and `edge_distance` to the edge of the map. Any mod may ask, with or without a mover.

The border's `radius` depends on the difficulty. HellForge's log says it once a mission.

## Flying in

`add_fly_in(&fly_in)` makes a called-in helicopter its own transport: HellForge flies it to the drop spot and lands it.
It takes an `HF_MOVE_HELI` mover of your own mod, or (SDK 124) a plane with `plane.vtol`, which comes in on its nozzles at
up to `vtol.hover_speed`. Call it on every machine, after `add_mover`. Give the stratagem the
payload `{craft, 0}`, with no Pelican.

| `HfFlyInDef` | What it sets | Default |
|---|---|---|
| `from_distance` | Metres from the spot it starts, 50 to 800 | 400 |
| `from_height` | Metres above the spot it comes in at, 20 to 300 | 60 |
| `speed` | m/s it comes in at, up to its `drive.speed` | `drive.speed` |
| `land_rate` | m/s it touches down at, 0.5 to 4 | 1.5 |

- It comes from behind the way the drop faces, or from the side where the ground lets it fly lower.
- It starts inside the map. On a small map that shortens the distance.
- It clears the ground on its way by 15 m, so over hills it comes in higher than `from_height`.
- `mover_state` gives `driver` as `HF_DRIVER_ARRIVE` until it is down, then `HF_DRIVER_NONE`.
- A player in its driver seat or your `mover_input` takes over at once, at the height it has.
- When it can't reach the spot, it lands where it is.
- When the player who called it leaves the game, the machine that gets the craft lands it below.

The machine of the player who threw the beacon flies it. The others see it as they see any craft another machine moves.

## Carrying cargo

`add_sling(&sling)` gives a helicopter a cargo hook. It lifts a load on a line and sets it down where you let go. It takes
an `HF_MOVE_HELI` mover of your own mod. SDK 124 also takes `HF_MOVE_HOVER` and `HF_MOVE_BOAT`, which tow or hang up to
twice their `body.mass`. Call it on every machine, after `add_mover`.

| `HfSlingDef` | What it sets | Default |
|---|---|---|
| `hook` | Metres from its root to the line's upper end: right, forward, up | its root |
| `line` | Metres of line, 2 to 40 | 8 |
| `reach` | Metres from the hook it can take a load up to, 2 to 60 | `line` + 2 |
| `max_mass` | kg it may lift, up to (`heli.thrust_max` - 1) x `body.mass` | none, set it |
| `climb_rate` | m/s it climbs at with `max_mass` | 1.3 |
| `cargo`, `cargo_count` | The kinds of thing it lifts, up to 64 | none, set them |

| `HfSlingCargo` | What it sets |
|---|---|
| `entity` | The entity resource it is |
| `mass` | kg it weighs on the line |
| `body_mass` | kg of its body in the game, when the game moves that body freely. A loose ammo box has 5. Else 0 |
| `top` | Metres above its root where the line holds it |
| `drag_area` | m2 that catch the wind (drag coefficient x area) |

- `sling_attach(craft, 0)` takes the nearest cargo in reach. Give an entity to choose one. `sling_release(craft)` lets go.
- Call both on the machine that flies the craft. HellForge tells the others.
- `sling_state` gives the load, the nearest cargo in reach and both ends of the line. Draw your line model between them.
- The load pulls on the craft. Its rotor carries the weight, never past `heli.thrust_max`, and it climbs slower.
- Supply racks and pods stand still in the game. HellForge swings and places those itself. They stay upright, stop at
  walls and come to rest on the ground.
- A craft that sets down over its load moves it 2.5 m to the side and lands beside it.
- A load that is destroyed on its line is gone from the hook: `sling_state` gives no cargo.
- A sling knows only cargo that appeared after `add_sling`.
- A player who joins while a load hangs sees it where it stood, until it is set down.

## With nobody aboard

- `control.auto_land_s` 0 or more: after that many seconds it glides down, lands and brakes to a stop.
- Negative: it coasts from the moment its pilot is out of the seat. Its throttle closes and its stick centres, so its
  wings keep the angle and bank they had. It slows, their lift fades with its speed squared, and it falls away to the
  ground.

## Lost engines and speed

Each call changes one craft, and each needs calling on every machine:

- `mover_thrust(entity, share)`: the engine's push. At 0 it glides. Hovers take it too.
- `mover_hover_thrust(entity, share)`: the nozzles' lift alone, on top of `mover_thrust`. A lost nozzle is 0 here.
- `mover_speed(entity, share)`: the top speed, forward, back and sideways, for any mover but `HF_MOVE_GAME`.
- `mover_height(entity, metres)` (SDK 124): a flying helicopter or hovering jet goes that high over the ground under it and
  holds that altitude until its pilot or a mod moves the lift. A negative height lets go.
