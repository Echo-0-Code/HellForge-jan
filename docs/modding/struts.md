# Struts (SDK 128)

<!-- diataxis: reference -->

`mover_struts` lets a big vehicle of [`add_mover`](movers.md) ride on up to 16 wheels with long, soft travel. A hill then lifts
the wheel that meets it, and the body stays level.

A unit's own physics wheels are four, on stiff springs, so a hill under one lifts that whole corner. With struts HellForge
reads the ground under every wheel, carries the body itself, and slackens those springs.

## Give a vehicle struts

```c
HfStruts s = {.size = sizeof s, .count = 12, .radius = 9.0f, .up = 3.5f, .down = 3.0f, .soft = 0.3f};
s.balance[1] = -0.6f; s.balance[2] = 10.8f;                 /* the body's centre of mass */
s.at[0][0] = -13.0f; s.at[0][1] = 62.5f; s.at[0][2] = 8.5f; /* and so on for each wheel */
hf->mover_struts(mod, kVehicle, &s);                        /* once, after add_mover, from the same mod */
```

| `HfStruts` | What it is |
|---|---|
| `count` | 3 to 16 wheels |
| `radius` | Of a wheel, in metres |
| `up`, `down` | How far a wheel moves from its place at rest. Past `up` the strut is at its stop and lifts the body |
| `soft` | Metres over which the push grows to its limit. 0: 0.3, or half the shorter travel |
| `balance` | The body's centre of mass |
| `at` | Each wheel's middle, standing on level ground |

Places are in metres in the root's axes: x right, y forward, z up.

## How a strut pushes

- At rest each wheel carries an equal part of the weight, so place them evenly around `balance`.
- Lifted by `soft` metres, a wheel pushes twice its part and no more, as the relief valve of a heavy transporter's axle does.
- Hanging by `soft` metres, it pushes nothing and drops to follow the ground.
- The stop at `up` is 20 times as stiff.

Twelve wheels of 18 m under a 150 m hull, simulated at 4 m/s over a 3 m hill, lift a corner 0.2 m. Four stiff springs lift it
2.8 m.

## Draw the wheels

`mover_get(mod, entity, HF_MOVER_STRUT, wheel, &travel)` gives how far a wheel has moved from its rest place, up
positive. `wheel` counts from 1. It works on every machine, so add it to the wheel's height in `on_render`.

## Limits

- For `HF_MOVE_WALK`, `HF_MOVE_DRIVE` and `HF_MOVE_TRACKS`. 8 vehicles can have struts.
- HellForge reads three wheels an update, each at seven points. Small rocks between those are missed.
- The wheels' solid shapes stay where the body has them.
- Until somebody first drives a vehicle that `entity_set_down` holds, its own springs carry it.
- If the game's springs can't be slackened, the vehicle stays on them and the mod's log says so.
