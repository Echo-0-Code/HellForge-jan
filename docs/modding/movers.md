# Movers

<!-- diataxis: how-to -->

SDK 35 lets HellForge move a unit itself: a sentry that walks, a cart that drives, any object your mod spawns. You
describe how it moves once with `add_mover`. A driver then gives it a throttle and a steer: your code with
`mover_input`, the custom AI with `ai_drive`, or the player in its driver's seat. The types are in `hellforge_move.h`,
which `hellforge_mod.h` includes.

SDK 62 replaced `HfMoverDef` with a compact layout: shared blocks (`body`, `drive`, `turn`, `ground`, `control`,
`sounds`) and one block for its type (`plane`, `heli`, `hover`, `boat`, `walk`; `wheels` for `HF_MOVE_WHEELS`). A
zero field takes a default derived from its other values. An older `HfMoverDef` is refused. A drivetrain is
`ground.drivetrain`; a lift craft (an airship) is a helicopter with `body.buoyancy`.

## Contents

- [Before you call](#before-you-call)
- [Describe how it moves](#describe-how-it-moves)
- [Water](#water)
- [Drivetrains and your own drive code](#drivetrains-and-your-own-drive-code)
- [Wheeled vehicles](#wheeled-vehicles)
- [Tracked vehicles](#tracked-vehicles)
- [Hover vehicles](#hover-vehicles)
- [Helicopters and planes](#helicopters-and-planes)
- [Mouse steering](#mouse-steering)
- [Fixed weapons](#fixed-weapons)
- [Closed seats (SDK 82)](#closed-seats-sdk-82)
- [Damage zones](#damage-zones)
- [Boats](#boats)
- [Legs (SDK 68)](#legs-sdk-68)
- [Ride height (SDK 72)](#ride-height-sdk-72)
- [Slopes, tilt, boost and sounds](#slopes-tilt-boost-and-sounds)
- [Drive it from code](#drive-it-from-code)
- [Let the custom AI drive it](#let-the-custom-ai-drive-it)
- [Let it fight](#let-it-fight)
- [Read how it moves](#read-how-it-moves)
- [Change it live](#change-it-live)
- [What HellForge does each update](#what-hellforge-does-each-update)

## Before you call

- Set `"sdk": 62` in `hellforge-mod.json` and build against SDK 62's `hellforge_move.h`: `add_mover` refuses an older `HfMoverDef`.
- Call `add_mover` and `ai_drive` from `hellforge_mod_init`.
- Walkers and drivers run on the host. HellForge sends their pose to the other players about 10 times a second, and their copies glide to it.
- The game's own physics no longer move a walker or driver. Leave out any movement code of your own for it.

## Describe how it moves

```c
HfMoverDef walker = {sizeof walker};
walker.entity = MY_SENTRY;
walker.mode = HF_MOVE_WALK;
walker.drive.speed = 3.5f;
walker.ground.step_up = 0.6f;
api->add_mover(mod, &walker);
```

`mode` is `HF_MOVE_WALK` (default), `_DRIVE`, `_TRACKS`, `_HOVER`, `_HELI`, `_PLANE`, `_BOAT` or `_WHEELS`. Every
field is 0 by default, which takes the default below. The blocks every vehicle has:

| `body.` field | Default | What it does |
|---|---|---|
| `mass` | walker, driver, hover 3000 kg; heli 2500; plane 1100; boat 4000 | Its physics body's mass, 0.5 to 5,000,000 kg. Pushes scale with it |
| `unit_inertia[3]` | 0: the FRV's | Its physics data's chassis unit inertia, yaw / roll / pitch ([Helicopters and planes](#helicopters-and-planes)) |
| `buoyancy` | 0 | The share of its weight something else holds up, 0 to 0.99: a lift craft's gas, or the physics file's extraGravity |
| `stiffness` | ground 3 Hz; hover, flier 1.2; boat 0.6 | How fast it settles: a hover's height and level, a boat's float, a flier into its bank or climb, a walker's or driver's tilt to the ground |
| `damping` | ground 1; others 0.7 | That settling's share of critical damping. Under 1 it sways past and back |
| `side_drag` | hover 0.5 /s; heli 0.8; plane 3; boat 2 | How fast a sideways slide dies |
| `side_grip` | 0: no cap | Hover, flier or boat: the most its skirt or hull holds sideways, in g |
| `tilt_limit` | 0: upright | Degrees a walker or driver pitches and rolls with the ground; a heli's most tilt to speed up (30) |

| `drive.` field | Default | What it does |
|---|---|---|
| `speed` | walk, drive 4 m/s; tracks 10; hover 22; heli 40; plane 60; boat 12 | Top speed forward, at most 40 m/s (a flier 120). Wheels: a governor |
| `reverse_speed` | 0: no reverse | Top speed backward in m/s. A negative value is a share of `speed`: -0.5 is half |
| `acceleration` | 8 m/s²; hover 3; heli 5; plane from `plane.takeoff_run`, else 4; boat 1.5; tracks 2 | How fast it speeds up |
| `brake` | `acceleration` | How fast it slows down, stops or turns about |
| `boost_speed`, `boost_time` | none, 3 s | [Slopes, tilt, boost and sounds](#slopes-tilt-boost-and-sounds) |
| `strafe_speed` | half of `speed`; hover 5; heli 10 | A walker's or flier's sideways top speed at full `strafe` |

| `turn.` field | Default | What it does |
|---|---|---|
| `rate` | 120 °/s; hover 57; heli 45; plane 30 (on its gear); boat 20; tracks 40 | Its fastest turn |
| `rate_top` | `rate` | Hover, flier or boat: its turn at full steer at top speed. It blends from `rate` at a stand |
| `radius` | 0: on the spot; plane 8 m; boat 12 | Its tightest circle. Above 0 it turns only while it moves, like wheels |

| `ground.` field | Default | What it does |
|---|---|---|
| `step_up`, `step_down` | 0.5 m, 1 m | The highest step it climbs and the deepest drop it steps down |
| `reach` | 0.6 m | How far its body reaches ahead of its root: a wall this close blocks it. A hover also takes it as how far its hull reaches ahead and to each side, for its path plan |
| `max_slope` | from `step_up` | [Slopes, tilt, boost and sounds](#slopes-tilt-boost-and-sounds) |
| `water`, `wade_depth` | wade, 0.8 m (drive 0.5, tracks 1.2) | [Water](#water) |
| `grip`, `drivetrain` | 0.7 (tracks 1), none | [Drivetrains](#drivetrains-and-your-own-drive-code) |

| `control.` field | Default | What it does |
|---|---|---|
| `mouse_steer` | 0: the keys | [Mouse steering](#mouse-steering) |
| `start_delay` | 0 s | Time after its spawn before HellForge moves it; it also waits until no Pelican carries it and the game stops moving it. One set down with `entity_spawn` starts right after the delay |
| `auto_land_s` | 3 s | A flier: seconds with nobody flying it (its crew dead or gone) before it comes down. Negative: never |
| `land_rate` | half the heli's `climb_rate` | A heli: m/s it sinks coming down on its own. An airship's is slow, about 1 |
| `roll_rate` | 90 °/s | A mouse-steered plane's fastest roll, a light jet's |
| `view_turn_gain`, `view_turn_max` | 0.5, 0.6 rad/s | A mouse-steered plane: turn asked per radian off the view's heading, and the fastest |
| `drive`, `drive_user` | none | [Your own drive code](#drivetrains-and-your-own-drive-code) |

Then the block for its type: `plane` ([Helicopters and planes](#helicopters-and-planes)), `heli` (the same),
`hover` ([Hover vehicles](#hover-vehicles)), `boat` ([Boats](#boats)), or `wheels` ([Wheeled vehicles](#wheeled-vehicles)).
`sounds` is in [Slopes, tilt, boost and sounds](#slopes-tilt-boost-and-sounds).

## Water

A walker or driver looks at the water where each step lands. `wade_depth` is the deepest water it wades, or its draft
when it floats.

| `water` | What deeper water does |
|---|---|
| `HF_WATER_WADE` (default) | It wades to `wade_depth` and stops at deeper water: `status` is `HF_MOVER_BLOCKED` |
| `HF_WATER_DRY` | It stays out of all water |
| `HF_WATER_FLOAT` | It floats across, `wade_depth` (its draft) under the surface |
| `HF_WATER_SINK` | It goes along the bottom, however deep |

The defaults are real fording depths: about 0.8 m for a person (mid-thigh) and 0.5 m for an SUV. A hover always crosses
water. `mover_state` gives `water_depth`, the water over the ground where it is.

## Drivetrains and your own drive code

`ground.drivetrain` says which axles of an `HF_MOVE_DRIVE` push. With one, its tyres' `grip` caps how hard it speeds
up and brakes, and slopes pull on it.

| `ground.drivetrain` | Grip it pushes with |
|---|---|
| 0 | Grip never limits it, as in SDK 35 |
| `HF_AXLE_FRONT` | The front axle's load. It falls uphill, as the load moves back |
| `HF_AXLE_REAR` | The rear axle's load. It grows uphill |
| `HF_AXLE_BOTH` | All of its weight |
| (`mode` `HF_MOVE_TRACKS`) | All of its weight, with `grip` 1. It pivots on the spot, and a hard turn slows it: half its speed at full steer |

- `grip` is tyre friction: 0.7 (the default) for dirt and gravel, about 0.9 for tarmac, 0.3 for mud.
- Every wheel brakes, so braking is capped at `grip` × g whatever the axles.
- The load moves back by about a quarter of (a/g + the slope's sine), a car's ratio of centre of mass height to wheelbase.
- A slope its grip can't climb holds it still. `mover_state` gives `grade` and the axles pushing now in `driven`.

In any mode, a `control.drive` function replaces HellForge's push from the inputs. HellForge calls it on the host's game thread
every update, before it moves the unit. Fill `HfMoverPush` with `forward` and `side` in m/s² and `turn` in radians a second. HellForge keeps the ground, steps,
water and top speeds.

Don't call these from it; HellForge refuses them there: `mover_*`, `legs_*`, `add_fixed_gun`, `add_damage_zone`,
`fixed_gun_state`, `fixed_gun_refill`, `zone_state` and `repair_zones`.

```c
static void MyDrive(HfMod* mod, uint32_t entity, const HfMoverState* s, float dt, HfMoverPush* push, void* user)
{
    push->forward = s->throttle * 2.0f; /* a winch that pulls at 0.2 g */
    push->turn = s->steer * 0.5f;
}
```

## Wheeled vehicles

`HF_MOVE_WHEELS` (SDK 60) is for a vehicle copy whose unit physics holds the game's wheel data: an FRV copy, or a
copy with its own physics file. The game's own vehicle physics moves it: a ray and a spring per wheel, tyre friction
per axle, engine and gearbox. HellForge adds no pushes, so grip, slopes and roll-overs are the game's.

HellForge gives the inputs the game reads, at the game's motion update:

- The seat's keys, or a mod's `mover_input` over them. A negative throttle is S, as a player reverses.
- `drive.speed` and `drive.reverse_speed` as governors: the throttle fades out over the last `wheels.governor_fade` (1 m/s) under them. `speed` defaults to 40, the cap. A `reverse_speed` of 0 leaves reverse ungoverned.
- The aids and tyre values in `HfMoverDef.wheels` below.

| `wheels.` field | Default | What it does |
|---|---|---|
| `wheelbase` | 0 | Metres between the axles. `corner_g` needs it |
| `steer_lock` | 40 | Its physics data's steering lock (VRS), degrees |
| `corner_g` | 0 (off) | Above the speed where a full steer asks for more sideways g, the steer is cut to `atan(corner_g × g × wheelbase / v²)` + `slip_margin` |
| `slip_margin` | The front tyres' slip angle | Degrees the cut lock keeps, since a tyre reaches its grip only at its slip angle (VRW word 16; the FRV's front 12.5) |
| `friction` | 0 (the file's) | Every tyre's friction (VRW word 13), set live |
| `max_friction` | 0 (the file's) | Its friction when sliding fast (VRW word 14) |
| `slip_angle` | 0 (the file's) | VRW word 16, degrees |
| `front_friction` | 0 (`friction`) | The front axle's tyres instead: Havok axle 0 (VRW word 1), the FRV's steered pair |
| `front_max_friction` | 0 (`max_friction`) | The front axle's `max_friction` |
| `governor_fade` | 1 m/s | How far under a governor's speed the throttle fades out (SDK 62) |

- Give the front tyres less grip than the rear and bias the brakes to the front. Then the front lets go first and it pushes wide; the other way round, the tail lets go and it spins. The FRV's file has it the other way round (front 0.63, rear 0.60).
- Keep `corner_g` and `friction` under its static stability, half track ÷ centre-of-mass height, or it tips before it slides.
- The game reads inputs only while a Helldiver sits in the driver's seat, so `ai_drive` refuses this mode.
- `control.mouse_steer` and a `control.drive` function are refused: the game's wheels move it.
- `mover_state` reads speed, turning, grade, pitch and roll from its pose on every machine.

## Tracked vehicles

`HF_MOVE_TRACKS` turns on the spot. Without a `tracks` block it turns at `turn.rate` at any speed and drops to half
speed at full steer. Once it stands it keeps its pose, so it doesn't rock on boulders. Give `tracks.tread` and HellForge works out skid steering and engine power instead:

| `tracks.` field | Default | What it does |
|---|---|---|
| `tread` | 0 (the simple model) | Metres between the left and right tracks' centres |
| `contact` | 1.5 x `tread` | Metres of one track on the ground |
| `side_friction` | 0.5 (dirt) | The tracks' sideways friction as they slew at a pivot. It falls as the turn widens (Steeds: divided by 0.925 + 0.15 x radius / tread) |
| `power` | 0 (no cap) | Watts at the sprockets. The turn and the climb share it |
| `rolling` | 0.05 | Rolling resistance, a share of the weight (steel tracks on firm ground) |

- A turn takes `side_friction` x weight x `contact` / 4 newton metres to slew the tracks. The tracks push against it on
  the `tread` lever, up to `ground.grip` x half the weight on each side. If a turn needs more, it widens.
- With `power`, the push is the tracks' grip or the power over the speed, whichever is less. The slope and rolling
  resistance take their share, and `drive.acceleration` caps what is left. The turn (moment x turn rate) and the climb
  (resistance x speed) share the power, and both slow down together, keeping the radius.

```c
m.mode = HF_MOVE_TRACKS;
m.body.mass = 1750000.0f;
m.drive.speed = 4.0f;
m.turn.rate = 4.0f;               /* the fastest pivot it is asked for */
m.tracks.tread = 11.2f;
m.tracks.contact = 19.0f;         /* L/T 1.7: skid steering works at 1.2 .. 1.8 */
m.tracks.power = 10.5e6f;         /* 14 MW of engines, 75 % to the sprockets */
```

## Hover vehicles

`HF_MOVE_HOVER` is for a vehicle with a physics body and seats. It stays the game's physics body, so it collides,
replicates and seats players as before. HellForge pushes its chassis on the machine that simulates it:

- It holds `hover.height` over the ground or water, by a spring at `body.stiffness` and `body.damping`.
- It levels its roll and pitch, and turns at the steer's rate. It turns on the spot unless `turn_radius` is above 0.
- Thrust is `drive.acceleration` along its level heading. Air drag tops it out at `speed` and `reverse_speed` (-0.7 is the tested craft's).
- `drive.brake` slows it against its whole slide, and holds it still with no throttle below 1.5 m/s.
- `body.side_drag` sets how long a sideways slide lasts.
- It takes hold once the surface is within twice `hover.height`, never while it hangs under the Pelican.

| `hover.` field | Default | What it does |
|---|---|---|
| `height` | 1.5 m | Its root over the ground or water. On land it plans its climb over the ground on its path for the next 2 s (at most 70 m, three lanes across its `reach`): it starts up early enough to clear a rise or rock with about half a g of push, and over a drop it sinks only as fast as it can stop again |
| `height_min`, `height_max` | `height` | The heights the `lift` input moves it between, up to 25 m |
| `climb_rate` | 2 m/s | How fast full `lift` raises or lowers it |
| `climb_max`, `sink_max` | 2 m/s, 4 m/s | It never pushes up climbing faster than `climb_max`, and sinks to a surface far below (off a ledge) no faster than `sink_max` |
| `vent_tilt` | 0: off | A skirted cushion. It lifts square to its hull, so it drifts down slopes its thrust or `brake` can't hold. Tilted this many degrees off the up it rights toward, it vents: no lift, no righting |
| `nose_follow` | 0: level | SDK 67, with `control.mouse_steer`: degrees, up to 30, its nose tips toward the crosshair's point. A gun fixed to the nose aims up and down that far. Its lift stays straight up |
| `rest_height` | 0: it hovers on | SDK 92, a skirt or skids: its root over the ground with its fans off, 0.02 m or more. See below |
| `rest_friction` | 0.6 | SDK 92: the friction of the skirt it rests on. 0.6 holds slopes up to about 27 degrees |
| `half_width` | 0: `ground.reach` on every side | SDK 94, a long hull: metres from its middle to its side, `ground.reach` being its half length. It climbs only for what its hull passes over, and lies over the ground under its bow, stern and sides. It rides over steps up to `ground.step_up`; a higher rock or a wall stops it |

Its mass, buoyancy, stiffness, damping, side drag and side grip are in `body`, its slower turn at speed is
`turn.rate_top`. A hover's `strafe_speed` defaults to 5 m/s, and its `control.drive` function, if any, gives forward
and sideways pushes and a turn.

Without `rest_height` a craft with nobody in it hovers on. Its brake holds it only below 1.5 m/s, so one dropped or left
faster slides away. With it, the lift fan runs down in 2 s once the driver's seat is empty and no mod or AI drives. The
craft sets down and friction stops it; a passenger alone doesn't lift it. It lifts in 2 s when a driver gets in.

Over water the fan runs on and its brake stops it at any speed. `mover_height` can set such a craft as low as `rest_height`,
where it counts as set down. A craft whose root is the bottom of its skids takes 0.02.

With `vent_tilt`, set `body.tilt_limit` too, so it lies along the ground. Its brake holds it on a slope while it stands
with no throttle, up to `brake` of the slope's pull.

Make the physics data match:

- Set its `VRA` extraGravity z to `body.buoyancy` × 9.81. If HellForge stops pushing, it then settles at the rest.
- Lower its wheels' friction to about 0.02, so they never drive it or hold it.
- Set `VRD` word 11 to 0. Touching wheels pin it below 2 m/s otherwise.
- Move its get-on joints down by the height it gains, so the prompts stay in reach.

The seated driver's W, S, A and D drive it, and the lever's reverse and neutral count. `mover_input` wins over the seat,
and the seat over `ai_drive` while its driver gave input in the last 2 s. `mover_state` gives `height` over the surface.

## Helicopters and planes

`HF_MOVE_HELI` and `HF_MOVE_PLANE` are fliers. Like a hover, a flier is the game's physics body with seats, and HellForge
pushes its chassis. A helicopter's values are in its `heli` block, a plane's in `plane`, with heights up to 500 m.

```c
HfMoverDef heli = {sizeof heli};
heli.entity = MY_GUNSHIP;
heli.mode = HF_MOVE_HELI;
heli.drive.reverse_speed = -0.3f;
heli.heli.ceiling = 60.0f;

HfMoverDef jet = {sizeof jet};
jet.entity = MY_JET;
jet.mode = HF_MOVE_PLANE;
jet.drive.speed = 110.0f;
jet.plane.stall_speed = 18.0f;
jet.plane.takeoff_run = 60.0f;   /* sets drive.acceleration: takeoff_speed^2 / 2 run */
jet.plane.landing_run = 80.0f;   /* sets plane.wheel_brake: landing_speed^2 / 2 run */
api->add_mover(mod, &heli);
api->add_mover(mod, &jet);
```

| `heli.` field | Default | What it does |
|---|---|---|
| `thrust_max` | 1.3 | Its rotor's most thrust over its weight, 1.05 to 3 |
| `ceiling` | 40 m | Where its thrust, thinning with altitude, carries only its weight (over where it first sat) |
| `climb_rate` | 5 m/s | How fast full `lift` moves its collective |
| `gear_height` | 1 m | Its root over the ground sitting on its gear |
| `spool_time` | 1 s | How long its blades take between flat on its gear and flying pitch |
| `mouse_pitch` | `HF_HELI_PITCH_COLLECTIVE` | With `mouse_steer`, what the view's pitch moves: its height, or its nose (`HF_HELI_PITCH_NOSE`, SDK 64) |
| `level_zone` | 3° | `HF_HELI_PITCH_NOSE`: view pitch either side of level that hovers. Negative: none |

| `plane.` field | Default | What it does |
|---|---|---|
| `stall_speed` | 0.45 × `speed` | Where its wings, at their most lift, just carry its weight |
| `takeoff_speed` | 1.15 × `stall_speed` | On its gear, a pull-up counts only from here: it rotates and lifts off. Real planes rotate at 1.1 to 1.2 × stall |
| `landing_speed` | 1.3 × `stall_speed` | The speed it comes in at when it lands on its own, a real approach speed |
| `takeoff_run` | 0 | Metres from a stand to `takeoff_speed` at full throttle. Sets `drive.acceleration` when that is 0 |
| `landing_run` | 0 | Metres from `landing_speed` to a stop on its wheel brakes. Sets `wheel_brake` when that is 0 |
| `wheel_brake`, `air_brake` | `drive.brake` | m/s² throttle back slows it on its gear and aloft |
| `climb_rate` | 8 m/s | The climb its spare thrust holds at top speed; a steeper one costs speed |
| `climb_max` | 30° | The steepest climb or dive the pilot can ask |
| `bank_max` | 40° | Its steepest bank at full steer |
| `pull_up`, `push_down` | 4 g, 1 g | The most load its wings take either way |
| `alpha_max` | 14° | The wing's angle of attack at its most lift: how far the nose sits over the flight path |
| `path_gain` | 1.5 /s | How fast the flight path turns onto the asked climb |
| `glide` | 3° | The glide it takes with nobody flying it |
| `gear_height` | 1 m | Its root over the ground sitting on its gear |
| `ceiling` | 160 m | Over where it first sat: the pilot can't climb past it |

Four values describe most planes: `drive.speed`, `plane.stall_speed`, `takeoff_run` and `landing_run`.

Both wait until they sit on the ground, such as after a Pelican drop.

How a helicopter climbs:

- `lift` moves its collective: the altitude where its thrust equals its weight moves at `heli.climb_rate`. Let go and
  that altitude stays, so it settles there.
- Altitude counts from the ground where it first sat down, not from the ground under it. Hills don't lift it: fly
  around them or climb over them.
- Thrust thins with altitude like air, which slows the climb near `heli.ceiling`.
- `thrust_max` is its rotor's most thrust over its weight. A higher one climbs harder at full lift.
- SDK 85: `mover_thrust(entity, share)` gives one craft `share` (0 to 1) of `thrust_max`, as when it loses engines.
  Only that craft is weaker, and its ceiling falls. Call it on every machine.
- `body.damping` sets how fast its climb settles.
- When nobody has driven it for `control.auto_land_s` (its crew dead or gone), it lowers the collective at
  `control.land_rate` and lands.
- Resting on its gear with the collective down, it flattens its blades in `spool_time`. Its whole weight then settles it on
  its gear springs. Raising the collective brings the pitch back.
- Landed, it brakes to a stop at `drive.brake` from any speed. Throttle, strafe and steer do nothing until the collective
  comes up.
- On its gear it stays as it lies, up to `body.tilt_limit`. Past that it rights itself back to it. With no input its
  wheel brakes hold its spot on a slope, up to `drive.brake`.

How a plane takes off and lands:

- It sits on its gear at `plane.gear_height`. Nothing lifts it but its wings: rolling, they carry at most 0.9 of its
  weight, so it stays on its gear until the pilot pulls up at `takeoff_speed` or faster.
- Climbing out, under `landing_speed` and within 15 m of its gear, it pulls at most 1.15 g, as a real rotation does.
  It builds speed in a shallow climb instead of zooming up on the margin its wings first have (SDK 64).
- Aloft, `lift` sets its climb angle, up to `climb_max` either way. Its wings pull it onto that path, at most
  `pull_up` and `push_down`.
- Climbing costs speed and diving gains it. `plane.climb_rate` is the climb its spare thrust holds at top speed.
- It levels off as it nears `plane.ceiling`. The ground under it stays its floor.
- When nobody has driven it for `control.auto_land_s`, it comes in at `landing_speed` on a `glide` slope, touches
  down and brakes to a stop on its wheel brakes.

A helicopter hovers in place and turns on the spot. Its thrust tilts toward the way it speeds up, up to 30° or
`body.tilt_limit`. `strafe` slides it sideways. A lift craft (an airship) is a helicopter whose `body.buoyancy`
carries most of its weight (0.9), with a low `thrust_max` (about 1.1), a small `tilt_limit`, a slow turn and a slow
`control.land_rate`.

A plane needs airspeed:

- Its wings carry its weight at `stall_speed` and grow with speed squared. Below it, it sinks. [Jets](jets.md) adds
  a launch sled, swivelling nozzles and lost engines (SDK 86).
- On its gear it rolls and steers like a car, with an 8 m `turn.radius`.
- Aloft, steer banks it up to `bank_max`, and the bank sets the turn: g × tan(bank) / speed.
- Throttle below 0 brakes: `air_brake` aloft, `wheel_brake` on the ground. Rolling slower than 1.5 m/s, it parks.

Set its physics data as for a hover: `VRA` extraGravity at `body.buoyancy`, wheels at low friction, and `VRD` word 11 at 0.

`body.unit_inertia` is its physics data's chassis unit inertia in m² per kg: yaw, roll and pitch, `VRD` words 12
to 14. Times `body.mass` it is the body's inertia, which the game sets from those words.

- HellForge turns and rights the craft with it, about its own axes, so it settles as fast as `body.stiffness` says.
- Left at 0, HellForge pushes it as it would the FRV's chassis (yaw 1, roll and pitch 0.9).
- A walker or driver whose body moves it turns with its yaw too. Left at 0, its yaw is 2, a car's.
- Give it for any flier whose `VRD` words differ from the FRV's. Without it, a 20 t gunship at yaw 21 turns 20 times
  slower than asked, and a light helicopter at 0.37 is pushed nearly 3 times too hard.
- Hovers and vessels read it too.

A seated driver gives throttle and steer, and `lift` with Space (up) and Control (down).

## Mouse steering

SDK 48's `control.mouse_steer` 1 lets a seated driver fly with the mouse. The mover turns and climbs toward where the camera looks.

- A plane aloft banks into the turn, up to `plane.bank_max`, rolling at most `control.roll_rate` (90° a second). On its gear, or below
  `stall_speed`, it steers like a car.
- It steers at the point under the crosshair, not along the camera's direction (SDK 64). That is the first
  thing the camera's ray hits within 800 m, else 800 m out. Units within 4 m plus `camera.back` of the root are its
  riders or parts, and the ray passes them. The game's vehicle camera sits about 4 m off
  the craft, so a nose parallel to the view would miss the crosshair by that.
- A plane aloft also turns with the point's own drift across its nose, so a target under the crosshair isn't trailed
  while flying past.
- A flier's `lift` follows the point's pitch from the craft. A plane's nose points along its flight path plus its
  wing's angle of attack, so the path aims that much lower and the nose, with its fixed guns, lands on the point.
  The path follows up to `plane.climb_max`. A helicopter moves its collective, past 3° of pitch in full.
- With `heli.mouse_pitch` `HF_HELI_PITCH_NOSE` (SDK 64), a helicopter flies as a pilot's cyclic does. Its nose
  points at the crosshair's point, at most `body.tilt_limit`. The rotor pushes it that way at
  g·tan(tilt): look down to fly forward, up to back off. Drag sets its top speed `drive.speed` at the most tilt.
- Within `heli.level_zone` of level it hovers. It levels its nose against any drift and slows at most 2 m/s² to a
  stop. Past the zone the nose blends to the view over another zone's width.
- After lift-off or taking the seat in the air, the nose stays level until the pilot looks level, or looks 3° further
  away from level.
- In nose mode Space/Control, else W/S, move its collective; it holds the height it is left at.
- A plane holds its height only while the camera is within about 1.5° of level. Only the ground limits a dive.
- A/D steer by hand while held, such as a roll. Space and Control still move `lift`.
- W/S move a throttle lever that stays where it is left. S with the lever closed brakes, as throttle below 0 does.
- It counts as driven while this machine's Helldiver sits in the seat, lever closed included. A hovering helicopter
  doesn't set down by itself.
- Only this machine's driver steers by its camera, another machine's with the keys.
- `mouse_steer` 2, `HF_MOUSE_STEER_KEYS` (SDK 67), drives like a car: W/S drive while held (S brakes, then
  reverses), and the mouse always steers. A/D strafe a hover or walker at `strafe_speed`.
- The game's "vehicle camera centering" option swings the camera, and so the aim, back behind a moving vehicle.
  HellForge holds the option off while this machine's Helldiver flies a `mouse_steer` craft, and gives the player's
  setting back half a second after they stop (SDK 61).

`view_pose` (docs/modding/world.md) reads the same camera, for a HUD that marks where the mover flies.

### The driver's camera (SDK 64)

The game's vehicle camera orbits about 4 m around a fixed point near the vehicle's front seats, sized for the FRV. A
big craft's driver looks out from inside its hull. `HfMoverDef.camera` moves it:

| `camera.` field | Default | What it does |
|---|---|---|
| `back` | 0 | Metres behind the game's camera along the view, 0 to 60 |
| `up` | 0 | Metres higher, -5 to 30 |
| `seats` | 0 | SDK 88: bit N set applies it in seat N, 0 the driver's. 0: the driver's alone |

It applies while this machine's Helldiver sits there or is sitting down (the driver's seat is the `attach_driver` joint),
`mouse_steer` or not. A gun with `HF_GUN_AIM_VIEW` aims from the moved camera. Before each frame renders, HellForge moves the camera along the view and up.
The view's direction stays, so the mouse aims as before. Ground or a wall in between stops it 0.4 m short, unless passed
within 0.5 s; riders and guns never do. It eases out at 12 m/s.

## Fixed weapons

SDK 47's `add_fixed_gun` gives a mover a gun or rocket pod locked to its nose. Its driver aims by pointing the vehicle.

```c
HfFixedGunDef gun = {sizeof gun};
gun.entity = MY_GUNSHIP;
gun.projectile = HF_PROJECTILE_MG43_MACHINE_GUN; /* or add_projectile's type */
gun.rounds = 500;
gun.fire_rate = 900;
gun.muzzle[0] = -0.6f; gun.muzzle[1] = 1.4f; gun.muzzle[2] = 0.7f;
gun.seat[1] = 0.2f; gun.seat[2] = 1.0f;
uint32_t id = api->add_fixed_gun(mod, &gun);
```

- It fires while a Helldiver sits within 1.2 m of `seat` and holds `trigger`: the fire button (left mouse) or the
  aim button (right mouse). Any player can: a joiner's machine tells the host, which fires the shot. That holds when a
  joiner moves the walker, too.
- SDK 53: `fallback_seats` (up to 3, `fallback_count`) are more seats that may fire it, after `seat` in priority
  order. Only the highest one with a Helldiver in it fires. With `seat` a gunner's and the driver's as
  `fallback_seats[0]`, the driver fires it alone and a gunner who climbs in takes it over. It stays one gun: one fire
  rate and one magazine, whichever seat fires it. `fixed_gun_state`'s `seat` says which seat fires it now.
- Each round is a `spawn_projectile` shot, on the host and credited to its Helldiver, that passes through the mover itself.
- `burst` fires that many rounds a press; 0 fires while held. `spread`, `converge` and `recoil` shape the shots.
- Points are metres in the mover's frame: x right, y forward, z up.
- `fixed_gun_state` reads a unit's rounds. `fixed_gun_refill` adds rounds, 0 for full.
- SDK 66: `fixed_gun_lock(entity, gun, 1)` makes a gun ignore its trigger (rounds kept; 0 frees it; gun 0 = every gun), for a
  gun that may fire only braced, cooled or unstowed. `fixed_gun_rate(entity, gun, rpm)` changes its rate live (1 .. 6000; 0 = its
  own `fire_rate`), for a rate that follows power or crew. Both run on the host and are not saved.
  `fixed_gun_sound` (SDK 93) plays one shot's sound on this machine.
- SDK 66: `mover_hold(entity, 1)` keeps a mover where it is: every input (driver, mod, AI) reads as none, so it brakes at its
  own rate and stays. 0 frees it. Host; not `HF_MOVE_GAME`. For a braced walker or a stowed vehicle.
- `fixed_gun_set_rounds` (SDK 67) sets them, at most `rounds`. A gun fed from a battery sets what the charge left
  allows, and it stops at 0.

### Magazines and fire sounds (SDK 80)

| Field | Default | What it does |
|---|---|---|
| `magazine` | 0 | Rounds loaded at a time, out of `rounds`. 0: every round fires without a pause |
| `reload` | 5 s | Seconds an empty magazine takes to change while rounds are left |
| `sound_start`, `sound_stop`, `sound_shot` | 0 | Wwise events posted on the mover when it starts firing, stops, and each round |
| `sounds_of` | 0 | A weapon entity with `ProjectileWeapon`: its fire sounds fill the events left 0 |

- `fixed_gun_state` gives `magazine_rounds` and `reload_left`.
- Sounds play where its rounds are counted: the host, and a joiner's machine for its own seat.

### Spin-up and a chin turret (SDK 56)

`spool` gives a rotary gun its spin-up: the seconds its barrels take from still to `fire_rate`. It fires as they speed
up, from a twentieth of the rate, and slows down as fast when the trigger is let go.

`aim` `HF_GUN_AIM_VIEW` makes the gun a chin turret that turns toward what the firing seat's camera looks at:

```c
gun.spool = 0.5f;
gun.aim = HF_GUN_AIM_VIEW;
gun.aim_yaw = 100.0f;                          /* either side of the nose */
gun.aim_pitch_min = -60.0f; gun.aim_pitch_max = 15.0f;
gun.aim_speed = 120.0f;                        /* degrees a second */
gun.pivot[1] = 2.75f; gun.pivot[2] = 1.45f;    /* the turret's pivot; the muzzle swings round it */
```

- It aims at the first thing the camera's line hits within 600 m, so its rounds cross that line there.
- It slews at `aim_speed` and stops at the edge of its arc. With nobody in its seats it stays where it points.
- A joiner's camera aims it too: the joiner's machine sends its aim to the host, which fires the shot.
- `converge` doesn't apply. `spread` and `recoil` do.
- A `mouse_steer` helicopter with its pilot's own turret turns toward the view, but the view's pitch aims the gun.
  Space and Control move its collective.

SDK 72: `aim_center` turns the arc off the nose: degrees right of the nose it centres on (a left broadside gun -90, a
tail gun 180), with `aim_yaw` either side of it. The gun rests at its centre until a seat turns it, and turns the short
way round inside its arc. A NOSE gun and SDK 71 mods keep the nose (0).

`fixed_gun_state` gives `spin` (0 still, 1 at `fire_rate`) and `aim_yaw`, `aim_pitch` (degrees right and up of the
nose). Pose the turret's joints and turn its barrels with them in an `on_render` callback ([world.md](world.md)). The
host sees each seat's aim; another joiner's machine sees only its own.

### A gun for one game seat, on a vanilla vehicle (SDK 64)

The game fires a vehicle's own mounted guns by seat role: every gunner seat fires the same gun. To give a second
gunner a gun of its own, make it a fixed gun that the game seat fires:

```c
HfMoverDef car = {sizeof car};
car.entity = MY_FRV_COPY;
car.mode = HF_MOVE_GAME;      /* the game drives it; HellForge runs only its guns and zones */
api->add_mover(mod, &car);

HfFixedGunDef gun2 = {sizeof gun2};
gun2.entity = MY_FRV_COPY;
gun2.game_seat = 17;          /* seat map node 16, + 1 */
gun2.aim = HF_GUN_AIM_VIEW;   /* plus projectile, muzzle, pivot and arc as above */
api->add_fixed_gun(mod, &gun2);
```

- `HF_MOVE_GAME` reads only `entity`. HellForge never moves the vehicle or reads its driver.
- `game_seat` is the seat map node + 1. The game's seater record says who sits there, so seats a few centimetres
  apart don't mix. `seat` and `fallback_seats` are not used with it.
- Keep that seat out of the game's gunner role (a seat library can make it a passenger seat). A gunner seat also fires
  the vehicle's own gun.

## Closed seats (SDK 82)

An FRV copy keeps seats its data can't remove, and the switch-seat key (C) offers them. Close them after `add_mover`:

```c
api->mover_closed_seats(mod, MY_FRV_COPY, (1u << 3) | (1u << 4)); /* seats 3 and 4; 0 opens all */
```

Each update, on every machine, HellForge clears those seats in the game's free-seat mask, which C reads.

## Damage zones

SDK 47's `add_damage_zone` puts a sphere on a mover that takes the hits landing in it.

| Field | Default | What it does |
|---|---|---|
| `effect` | `HF_ZONE_PLAIN` | `_ENGINE`: broken, it comes down at `sink`. `_CONTROL`: it also spins at `spin`. [SDK 87's](mover-damage.md#broken-parts) |
| `center`, `radius` | 0.5 m | Where the sphere is, in the mover's frame |
| `leg`, `joint` | none | SDK 97: it [moves with a leg or joint](mover-damage.md#zones-on-moving-parts) |
| `health` | 500 | Damage it takes before it breaks |
| `armor` | 0: the vehicle's own | [Its own armour class](mover-damage.md#soft-parts), 1 to 10 |
| `scale` | 1 | × the damage the vehicle itself takes from a hit in it; negative: none |
| `sink`, `spin` | 5 m/s, 60 °/s | The broken zone's descent and spin |

- A broken engine or control zone lowers a helicopter's collective and brings it down at `sink`, as autorotation
  does. A high `sink`, such as 30 m/s for a lost rotor, makes it fall. A plane glides down.
- Zones see a hit before `HF_ON_DAMAGE_PRE` listeners, so listeners get the scaled amount.
- `zone_state` reads a zone. `repair_zones` makes one, or all, whole again.
- In co-op a zone's health counts down only on the machine that simulates the mover, where a break acts. The other
  machines still scale the hits they compute.
- A mover takes up to 24 zones and 8 fixed guns. All movers together take up to 64 of each.

A zone with `strike_damage` is a spinning disc, such as an open rotor, swept against the scenery every 0.1 s:

- The ground and static objects such as trees strike it: each new contact, and each second one lasts, takes
  `strike_damage` of its health.
- A unit it touches, such as a building, is bumped when `strike_speed` is set. Slower than `strike_speed` toward it,
  the mover is pushed back unharmed. Faster, the zone breaks and `strike_explosion` goes off where it touched.
- `disc` is the disc's axis in the mover's frame, and `radius` its radius. Hits land in it only within 0.2 m of the
  disc's plane, so a big rotor doesn't take the hits on the cabin under it.
- A flier's discs sweep nothing while a Pelican carries it, for 4 s after it first stands over ground, and while a
  helicopter's blade pitch is under 90 %.

## Boats

`HF_MOVE_BOAT` is a vessel: the game's physics body with seats, pushed like a hover.

- HellForge's buoyancy holds its root `boat.draft` under the water's surface. The spring is `body.stiffness`.
- It is pushed and braked like a hover, and steered by a rudder: it turns only while it moves, no tighter than `turn.radius`.
- `body.side_drag` is its keel: how fast a sideways slide dies.
- In water shallower than its draft plus `boat.keel` it sits aground, and HellForge lets go until it floats again.

Spawn a boat on the water: one dropped on land sits aground.

| Field | Default |
|---|---|
| `drive.speed`, `drive.acceleration` | 12 m/s, 1.5 m/s² |
| `turn.rate`, `turn.radius` | 20 °/s, 12 m |
| `boat.draft`, `boat.keel` | 0.5 m, 0.2 m |
| `body.mass`, `body.side_drag`, `body.stiffness` | 4000 kg, 2 /s, 0.6 Hz |

`mover_state` gives `height` as its root over the surface, negative under it, and `water_depth` under it.

## Legs (SDK 68)

`add_legs` walks a mover's leg joints with it: see [Legs](legs.md).

## Ride height (SDK 72)

`ride` holds a walker's, driver's or tracks' root over the ground it travels on, for a drone that flies low along a
walker's path. Its root, and so its position, collision and line of sight, is up there. Steps, walls and routes stay
the ground's, so give it a `ground.step_up` near its height to fly over rocks.

| `ride.` field | Default | What it does |
|---|---|---|
| `height` | 0: on the ground | Metres over the ground, up to 25 |
| `climb_rate` | 3 m/s | How fast it climbs to higher ground or a greater height |
| `sink_rate` | `climb_rate` | How fast it sinks. It never goes under the ground |

It starts on the ground at its start delay and climbs to `height`. `mover_height(entity, metres)` sets one spawned
unit's height (negative: its def's), on the host. It sets a hover's height too. `mover_state` gives the height in
`height`, and other machines follow it.

## Slopes, tilt, boost and sounds

- `ground.max_slope` is the steepest incline a walker or driver climbs. A step is a sudden rise and a slope a long one, so the
  incline is read over at least 0.5 m and averaged over 2 m of travel. The default rises `step_up` in 1 m: 27° for 0.5 m steps.
- `body.tilt_limit` above 0 pitches and rolls a walker or driver with the ground under it, up to that angle. Its body
  settles onto the ground's tilt at `body.stiffness` and `body.damping`: under 1 a heavy walker or tank sways. A hover then
  rights itself to the ground's slope instead of level, and harder once it tilts past it. 0 keeps it upright.
- `drive.boost_speed` is its top speed while the `boost` input holds. A full boost lasts `boost_time` and refills in twice
  that. A hover's fans push harder to reach it.
- `drive.strafe_speed` is a walker's or hover's sideways top speed at full `strafe`. A driver doesn't strafe.

`sounds` holds one Wwise event per change of state, posted on its unit (`hf_wwise_id`). 0 is none.

| Slot | Posted when |
|---|---|
| `start`, then `moving` | It sets off. `moving` can start a loop |
| `stop`, then `idle` | It comes to rest. `idle` also plays when it starts |
| `boost` | A boost begins |
| `blocked` | A step, wall, slope or water stops it |

A loop that `moving` or `idle` starts is your sound bank's to end, on the next `start` or `stop` event.

SDK 69: on a vehicle copy, HellForge also sets two game parameters on its engine sound, on every machine:

| Parameter | Value |
|---|---|
| `hf_engine_power` | 0 to 1: the throttle, or a flier's thrust over 1.5 times its weight, whichever is more; it spools over about 0.6 s. A copy on another machine follows its speed (15 m/s reads as 1) |
| `hf_engine_speed` | its speed, m/s |

A looping engine sound with `curves` on them follows the engine ([data.md](data.md#sounds)).

## Drive it from code

On the host's game thread, call `mover_input` every update while you drive. An input holds for half a second.

```c
HfMoverInput in = {sizeof in, 1.0f, 0.3f}; /* full ahead, a little left */
api->mover_input(mod, entity, &in);
```

`throttle` runs from -1 (full reverse) to 1 (full ahead). `steer` runs from -1 (full right) to 1 (full left). A mod's
input wins over `ai_drive` for as long as it holds, so a mod can make its own fight moves.

A unit with a driver's seat, such as a vehicle copy, is also driven from it in any mode. A walker, driver, rail or
tracked mover reads the seat on the host, so there it is the host's own player who drives it.

SDK 37 adds three inputs. `mover_input` gives all three. A seated driver gives `lift` with Space (up) and Control
(down), on a craft its seat drove in the last 30 s.

| Input | Range | What it does |
|---|---|---|
| `strafe` | -1 right .. 1 left | Slides a walker or hover sideways |
| `lift` | -1 down .. 1 up | Moves a hover's height or a heli's collective at its `climb_rate`; a plane's climb angle, up to `plane.climb_max` |
| `boost` | 0 or 1 | Boosts while its boost lasts |

## Let the custom AI drive it

`ai_drive` gives a mover's units to the custom AI: Follow me and Hold position, routes round buildings, the leader's
trail, detours ([Orders for AI units](ai.md)). The AI only gives the inputs a driver would, so it never turns a vehicle
on the spot.

```c
HfAiDrive ai = {sizeof ai};
ai.start_order = HF_ORDER_FOLLOW;
ai.follow_distance = 3.0f;
api->ai_drive(mod, MY_SENTRY, &ai);
```

| Field | Default | What it does |
|---|---|---|
| `start_order` | none | `HF_ORDER_FOLLOW`: a new unit follows the nearest Helldiver |
| `range` | 60 m | It obeys a speaker this close |
| `follow_distance` | 6 m | Follow me keeps it this far from the speaker |
| `hold_radius` | 3 m | It may stray this far from its hold point |
| `nav_preset` | `HF_NAV_TROOPER` | The size its routes are found for |
| `arrive_distance` | 3 m | It slows down within this distance of where it goes |

### An AI body (SDK 79)

A mover on a unit the game moves as an AI body, such as a copy of an enemy, owns that motion on the host:

- The unit's brain still runs (perception, animation events), but its path agent moves it no more. `ai_drive` walks it
  on HellForge's routes.
- Its speed goes to the game as the body's velocity, so its own walk animation plays at that speed.
- `walk.lateral` (`HF_MOVE_WALK`, m/s²) keeps speed × turn rate under a narrow stance's tip-over limit: it brakes
  before a sharp turn and turns only as tight as its speed allows.

## Let it fight

From SDK 37, `ai_drive` can also move a unit to fight. Its turret aims and fires on the game's AI ([Turrets](turrets.md));
these fields only choose where the unit stands. A unit fights only when `engage_range` or `retreat_health` is set.

```c
ai.engage_range = 40.0f;
ai.keep_distance = 15.0f;
ai.retreat_health = 0.3f;
ai.retreat_style = HF_RETREAT_FIGHT;
```

| Field | Default | What it does |
|---|---|---|
| `engage_range` | 0 | It drives onto enemies this close. 0: it fires only from where its orders take it |
| `keep_distance` | 12 m | Engaging, it stands this far from its target |
| `leash` | 25 m | Fighting, it strays at most this far from whom it follows or its hold point |
| `react_time` | 0.5 s | An enemy stays in range this long before it moves to engage |
| `retreat_health` | 0 | Below this share of its health it retreats from enemies near it. 0: it never retreats |
| `retreat_style` | `HF_RETREAT_RUN` | `HF_RETREAT_RUN` turns and drives back. `HF_RETREAT_FIGHT` backs off facing the enemy |
| `owner` | `HF_OWNER_ANY` | `HF_OWNER_CALLER`: only the Helldiver nearest it when it lands. `HF_OWNER_CODE`: only `ai_order` |
| `spacing` | 0 | Standing, it keeps this far from other friendly units. Helldivers are left out |

`range` is how near a speaker must be for any order to reach it. A unit retreats from enemies within `engage_range`,
or within 30 m when that is 0. Once the fight is over it goes back to its order.

## Read how it moves

`mover_state` answers on any thread. Use `speed` and `turning` to animate legs or wheels.

On the other players' machines, a walker's or driver's `status` is `HF_MOVER_REMOTE`. Its other fields are the host's, so
the same animation code works there. When the game hands the unit to another machine, as when the host leaves, that
machine moves it on from where it shows.

| Field | Meaning |
|---|---|
| `status` | `HF_MOVER_MOVING`, `HF_MOVER_BLOCKED`, `HF_MOVER_WAITING` (its start delay, or a hover not over a surface) or `HF_MOVER_REMOTE` |
| `driver` | `HF_DRIVER_MOD`, `HF_DRIVER_AI`, `HF_DRIVER_SEAT` (the player in its driver's seat) or `HF_DRIVER_NONE` |
| `position`, `yaw` | Where its root is, and its heading (radians, counter-clockwise from +Y) |
| `speed`, `turning` | Metres a second along its heading, and radians a second to the left |
| `throttle`, `steer` | The inputs it moves by now |
| `height`, `water_depth`, `grade`, `driven` | SDK 36: a hover's height, the water there, the slope ahead, the axles pushing |
| `pitch`, `roll`, `boost_left`, `boosting`, `strafe`, `lift` | SDK 37: its tilt in radians, its boost, the two new inputs |
| `thrust`, `vertical_speed` | SDK 56: a flier's thrust over its weight, and m/s up (see below) |

SDK 56's `thrust` is a helicopter's thrust over its weight now: 1 holds its height, more climbs, `thrust_max` at
most, near 0 with its blades flat on its gear. A plane's is what its wings carry over its weight. Other movers give 0.
On the other players' machines a flier is the engine's copy, so `thrust` there comes from how it climbs, eased over
0.3 s. Drive a rotor's pitch, a wing beat or an engine sound with it on every machine.

## Change it live

SDK 54: call `add_mover` again for the same entity, on the game thread, to replace its definition. An option's
`on_change` is a good place ([ui.md](ui.md#tuning-values-in-the-editor-sdk-54)).

- The checks of a first call apply, and a refused call keeps the old definition.
- Its units keep their state: position, speed, height and seats.
- The mode stays: a call with another `mode` is refused.
- Only the mod that added the mover may change it. Another thread is refused.
- The mod's log lists what changed, such as `drive.speed 12 -> 14, hover.height 2 -> 3`.

## What HellForge does each update

1. It sets the speed from the throttle, no faster than `acceleration` and `brake` allow, and its tyres' grip.
2. It turns by the steer: at `turn.rate`, or no tighter than `turn.radius` when it has one.
3. It casts rays for the ground ahead. Units nearby are passed; rocks, walls and props are solid.
4. A step within `step_up` and `step_down`, and water its `water` setting allows, is taken. A walker tries 35, 70 and 105 degrees to either side first.
   Code (`ai_drive`, `mover_input`) never drives it off an edge deeper than `step_down`; a seated driver can.
5. When no step works, `status` is `HF_MOVER_BLOCKED` and the speed drops to 0.
6. It writes the root's position and heading only when it moved or turned; standing still, its parent holds it.
7. When the game moves it, such as a Pelican drop or a push, it goes on from there.
8. A unit with a simulated physics body snaps its root back to the body, so HellForge pushes the body instead (`body.mass`) once nothing carries it. Ground, walls and height stay the body's. A keyframed body follows the root, so such a unit is moved by its root.
