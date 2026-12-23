# Jets

<!-- diataxis: reference -->

What an `HF_MOVE_PLANE` mover can do beyond a runway take-off, since SDK 86: a launch sled, swivelling nozzles, a nose
snap and lost engines. [Movers](movers.md#helicopters-and-planes) covers how a plane flies.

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

Once it has sat down, the plane rises onto its rail and waits, nose up. The first throttle over half lights the booster,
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

## With nobody aboard

- `control.auto_land_s` 0 or more: after that many seconds it glides down, lands and brakes to a stop.
- Negative: it coasts. Its throttle closes and its stick centres, so its wings keep the angle and bank they had. It slows,
  their lift fades with its speed squared, and it falls away to the ground.

## Lost engines and speed

Each call changes one craft, and each needs calling on every machine:

- `mover_thrust(entity, share)`: the engine's push. At 0 it glides. Hovers take it too.
- `mover_hover_thrust(entity, share)`: the nozzles' lift alone, on top of `mover_thrust`. A lost nozzle is 0 here.
- `mover_speed(entity, share)`: the top speed, for a plane or any mover on the ground.
