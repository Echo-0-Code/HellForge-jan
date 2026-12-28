# Orbital drops (SDK 93)

<!-- diataxis: reference -->

`add_orbital_drop(&drop)` makes a ground vehicle its stratagem's own transport. It falls from orbit, brakes on its
rockets and lands on level ground near the beacon. Give the stratagem the payload `{vehicle, 0}`, with no Pelican.
Without this call such a vehicle falls freely and goes through the ground.

It takes a mover of your own mod that walks, drives, hovers or that the game moves, with `body.mass` set to the kg of
its physics body. A helicopter flies in with [`add_fly_in`](jets.md#flying-in). Call it on every machine, after
`add_mover`.

| `HfOrbitalDropDef` | What it sets | Default |
|---|---|---|
| `from_height` | Metres above its spot it starts, 100 to 1500 | 800 |
| `speed` | m/s it falls at, 20 to 95 | 90 |
| `brake` | m/s² its rockets slow it by, 5 to 60 | 18 |
| `land_speed` | m/s it touches down at, 0.5 to 8 | 3 |
| `stand` | Metres its root is over the ground when it stands, -2 to 20 | 0 |
| `radius` | Metres round its middle that must be level, 2 to 30 | 8 |
| `uneven` | Metres of height difference allowed in there, 0.2 to 10 | a quarter of `radius` |
| `search` | Metres from the beacon's spot it may land, 1 to 100 | 40 |
| `explosion` | The explosion as it lands | none |
| `approach_height` | Metres over the ground from which it comes down slowly, 5 to 100 | 0, no such stretch |
| `approach_speed` | m/s down at `approach_height`, from there eased evenly to `land_speed` | 5 |

With the defaults it takes about 12 seconds.

For a soft, watchable landing, set `approach_height`: the rockets brake hard down to `approach_speed` there, then ease it
down to `land_speed` on little more than its weight. 20 m at 5 m/s with `land_speed` 1.5 adds about 5 seconds.
`HF_DROP_APPROACH` is defined when your SDK has both fields.

## Where it lands

- It lands at the beacon's spot when that is level enough, else at the nearest place that is.
- It stays off water deeper than 0.5 m, off roofs and inside the map.
- It keeps clear of every other vehicle and mech, wrecks and ones still falling too. The gap is its own `radius` plus
  three quarters of theirs for a dropped one, or plus `ground.reach` (at least 5 m) for any other. With a big `radius`,
  set `search` so that a second one finds room. When no place is clear, it takes the one farthest from them and the log
  says so.
- When nowhere is level, it takes the least rough place it looked at.
- The explosion hits the vehicle too. Pick one its armour takes, or add its damage to the vehicle's health.

## Flames and sound

HellForge draws no flames. `drop_state(entity, &state)` works on every machine and gives your mod what it needs:

| `HfDropState` | Meaning |
|---|---|
| `phase` | `HF_DROP_FALLING`, `HF_DROP_BRAKING`, `HF_DROP_DOWN`, or `HF_DROP_NONE` when it came some other way |
| `height` | Metres from its feet to the ground |
| `speed` | m/s down |
| `burn` | Its rockets' share of full thrust, 0 to 1 |
| `age` | Seconds since it appeared |

`mover_state` gives `driver` as `HF_DRIVER_ARRIVE` on the machine that moves it. The mover holds the vehicle
from the update after its landing, or from `start_delay` after its spawn when that is later.

The machine of the player who threw the beacon moves it. When that player leaves, the machine that gets the vehicle
lands it.
