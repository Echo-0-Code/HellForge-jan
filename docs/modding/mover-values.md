# One unit's values

<!-- diataxis: reference -->

`mover_set(entity, property, part, value)` (SDK 126) changes one spawned unit of a [mover](movers.md), such as one
with a broken axle, and leaves the others as `add_mover` made them. `mover_get` reads the value. Call `mover_set` on every
machine.

| `HF_MOVER_` | Value |
|---|---|
| `SPEED`, `REVERSE_SPEED`, `STRAFE_SPEED`, `ACCELERATION`, `BRAKE`, `TURN_RATE` | The def's, in its units and ranges; `TURN_RATE` takes `turn.rate_top` along |
| `CAMERA_BACK`, `CAMERA_UP` | The def's camera |
| `SPEED_SHARE`, `THRUST_SHARE`, `HOVER_THRUST_SHARE` | 0 to 1 of what it has, as `mover_speed`, `mover_thrust`, `mover_hover_thrust` |
| `HOLD`, `HEIGHT`, `NOZZLES` | As `mover_hold`, `mover_height`, `mover_nozzles` |
| `GUN_ROUNDS`, `GUN_LOCKED`, `GUN_RATE`, `GUN_SPREAD` | Of gun `part` (from 1; 0 sets every gun), as `fixed_gun_set` |
| `STRUT` | SDK 128, read only: metres wheel `part` (from 1) has moved up on its [strut](struts.md) |
| `CATAPULT` | SDK 128, read only: a plane's `HF_LAUNCH_` state on a [catapult](decks.md#catapult-sdk-128) |

- `HF_MOVER_OWN` as the value gives the unit its own back.
- Only the mod that added the mover sets the def's values. `add_mover` called again keeps them over its new ones.
- A value its mode has no use for is refused, and the mod's log says why.
