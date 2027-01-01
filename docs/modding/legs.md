# Legs

<!-- diataxis: reference -->

A walker's legs, posed by HellForge from its mover's movement ([movers](movers.md)).

## Legs (SDK 68)

`add_legs` walks a mover's leg joints with it, so a walker's legs need no code of its own. Call it after `add_mover`,
with an `HfLegsDef` for the same entity resource (its `entity` is the resource's low 32 bits).

- Each leg is a femur and a tibia joint, both children of the `body` joint and unrotated in it. Borrowed bones, such as
  an FRV's doors, work: HellForge poses them after the clips have run, then again before `on_pose`.
- To correct a leg yourself, such as for a flat foot, set `on_leg` ([below](#a-leg-corrected-by-the-mod-sdk-114)). Don't pose
  the femur or tibia in `on_pose`: the game may still draw HellForge's pose, and the leg flickers.
- Give each leg's rest `hip`, `knee` and `foot` points and its joints' rest axes, in the model frame (x right, y
  forward, z up). A two-bone solve bends each knee to the side its rest knee is on.
- `phase` sets when a leg's stance starts. Legs with one phase step together: 0 and 0.5 make tripods, and 0, 0.25,
  0.5 and 0.75 a four-beat crawl with `duty` 0.75. The body bobs by `bob` once a footfall.
- A planted foot sweeps back `stride` metres. At `speed` the gait is full; slower, the steps shorten, and at a stop
  every foot is planted. A turn on the spot steps as fast as a foot `turn_reach` out would move.
- `legs_pose(entity, HF_LEGS_BRACE, s)` (SDK 83: or `HF_LEGS_FOLD`), for one spawned unit (`HfSpawnEvent.entity`), lowers the body by `brace_drop` and moves the feet out by `brace_widen`.
  Pair it with `mover_hold` (SDK 66) for an anchored walker. Entity 0 (SDK 124) is every walker of the mod, here and in the
  other `legs_` calls.
- `legs_state(entity, leg, &state)` (SDK 124) gives a foot's place, whether it stands and on which unit. `planted` going
  from 0 to 1 is a footfall, for dust, a sound or damage.
- `legs_disable(entity, leg, 1)` holds a lost leg up, as high as a step. SDK 99: `lost_lift` holds its foot that many metres up
  instead and `lost_out` moves it out from the body (negative: in), so it looks lost. Lifting a foot straight up tips the
  thigh toward the hull; some `lost_out` keeps it clear. Cap the walker's speed yourself.

- SDK 103: `HF_LEG_OFF_KNEE` or `HF_LEG_OFF_HIP` instead of 1 [breaks the leg off](#a-leg-that-breaks-off-sdk-103).

- `legs_push(entity, right, ahead)` (SDK 105) draws the body up to 3 m from its place, over feet that stay, as a gun's recoil
  throws it. Call it each update while it moves, and with 0, 0 at the end. The vehicle itself doesn't move.

Every machine poses its own copy from that copy's movement, so nothing is sent. Call `legs_pose`, `legs_push` and `legs_disable`
on every machine.

## SDK 83 options

An `HfLegsDef` of the SDK 68 size still works. The fields after `brace_widen` add these options, with `flags`:

| Flag or field | What it does |
|---|---|
| `HF_LEGS_X_FORWARD` | The body joint's frame has x forward and y left: the feet sweep along x |
| `HF_LEGS_COXAE`, `coxa[]` | Each leg has a coxa joint, a child of the body, that yaws about z toward its foot and carries the leg (a spider's) |
| `HF_LEGS_CHAINED` | The femur is the coxa's child (or the body's), the tibia the femur's. Without it, every joint is the body's child |
| `HF_LEGS_STANCES`, `stance[]` | Standing foot points, for a model that rests folded |
| `HF_LEGS_CARRIES` (SDK 93) | The walker's fixed guns and damage zones go down with the body as it braces. Without it they stay where they are |
| `HF_LEGS_FOLDS`, `fold[]` | Folded foot points. A new unit starts folded, as in a hellpod; `legs_pose(entity, HF_LEGS_WALK, s)` unfolds it and `HF_LEGS_FOLD` folds it again |
| `gait2` | A second gait above `from_speed` (0.2 m/s either way), with its own `duty`, `lift`, `bob` and leg phases. A foot goes on from where it is in its step, and its leg comes into the new phase by stepping up to 1.8 times as fast, or by standing longer. Keep each leg's two phases an eighth of a cycle apart at most: half a cycle apart, its foot is dragged at each change |
| `rise`, `rise_z` | A joint (a deploy clip's) whose height over `rise_z` lifts the body and legs, as it rises out of a pod |

Give every point in the body joint's frame. Rest axes are the joints' local ones, as `joint_pose` `HF_POSE_LOCAL` gives
them; chained joints' axes are local to their parents.

## Feet on the ground (SDK 101)

Without these fields every foot steps to one flat height, level with the unit's root, whatever the ground does.

| Field | What it does |
|---|---|
| `ground_up`, `ground_down` | Metres a foot steps up over its standing height and reaches down under it, 0 to 20. Each planted foot stands on the terrain, rock or wreck under it. A swinging one goes to the height of the spot it steps to and clears what lies between. Both 0: off |
| `level` | Degrees, 0 to 30. A walker moved through its physics body holds that body upright on ground that slopes up to this under its feet, and leans by what is over it. With `body_sink` it leans less where its legs reach the ground without |

- Keep `ground_up` and `ground_down` within what the leg can bend. A foot past the leg's length stops short of the ground.
- Feet far apart run out of reach on a gentle slope: 70 m apart with 4 m each way, at 6.5 degrees. Set `level` low there. With
  `body_sink` the body still leans only as far as its feet need.
- The points must be in the unit's root frame.
- Feet pass Helldivers, enemies alive or dead, other vehicles and anything that moves by itself. A prop is ground or a wall like any rock, also one that can be destroyed,
  such as a tree or a container. Every machine casts the rays for its own copy, so nothing is sent.
- A leg whose knee rests out and over its hip never folds its thigh more than 10 degrees back over the body.
- A planted foot stays on its spot while the body moves and turns over it, and stands there when the walker stops. It lifts straight up from there and lets go of its spot once it is 0.3 m clear of it, or half its lift. A body that sinks meanwhile doesn't take it down. Slower
  than `speed` the steps get shorter, down to a quarter of `stride`; slower still they come less often.

### Walls and tall rocks

A walker with `ground_up` steps on nothing more than 1.25 times that over the ground its foot stands on. The body rises with its
feet, so a foot reaches a little over `ground_up`.

- A swinging foot goes round a taller rock, up to half a `stride` to either side, or comes down short of it.
- Where a foot finds no foothold ahead, a walker moved through its physics body stops, level, at three times its `brake`. That is
  at a wall, a building, or a drop deeper than `ground_down` and 1 m under its level or, on a slope, under the ground the foot
  stands on. The log names the place and the leg, and `mover_state`
  reads `HF_MOVER_BLOCKED`. It can still go back or turn away.
- Where only the feet on one side are shut out, it looks up to twice its half width over. With a way past there, it steps
  aside at 0.4 of its `speed` while the driver keeps it going. A wall or a cliff without one keeps it.
- Where one foot has no room for a turn, the walker steps aside at 0.4 of its `speed`, off what stands there, and turns on.
- A walker that is barred on every side may push through after it has tried them, so it never stays stuck.

### Feet that crush (SDK 106)

A heavy walker need not stop at a small building. With `crush` set, its feet go through what the game can destroy and that force
is enough for, and destroy it there, with the game's own rubble, sound and effects. Everything else stops it as before.

| Field | What it does |
|---|---|
| `crush` | The feet's demolition force, 0 to 255. 0: off. The game's own: an Exosuit 30, a Crusher 31, a Charger 41, a Factory Strider 50. Needs `ground_up` or `ground_down` |
| `crush_reach` | Metres, half a foot's width, 0 to 5 (0: 0.5) |

- Only the level's own things break: small buildings, walls, fences, containers. Entities stay, so a bunker, a Fabricator or an
  objective stops the walker.
- A thing with several stages may take several steps.
- The machine that moves the walker strikes, and the game tells the others.
- The mod's log names the first 40 things each walker crushes. Helldivers and enemies are not hurt by it.

## A body that rides on its feet (SDK 102)

Without these fields a walker with a physics body rests on its unit's own wheels, hidden under its outer feet. The highest
rock under a wheel then lifts the body, and it drops as the wheel leaves the rock.

| Field | What it does |
|---|---|
| `body_sink` | Metres, 0 to 20. HellForge carries the body at its standing height over the mean ground under its feet. The wheels' springs are shortened by this much and go slack, so nothing under a wheel lifts it. 0: off, it rests on its wheels |
| `body_over` | Metres, -10 to 10. It stands this much higher than it was modelled, or lower. Needs `body_sink` |

Set these for a walker that crosses rocks and is stopped by walls:

1. `HfMoverDef.body.mass`: the same mass as in the unit's physics file. The push that carries the body is worked out from it.
2. `ground_up` and `ground_down`, and `level` so the body stays upright.
3. `body_sink`: no more than `ground_up`. The feet must still reach up when they lose the ground and the body comes down on its
   wheels.
4. The wheels in the physics file: leave the springs as long as the landing needs. They carry the body until HellForge takes
   over, and again when fewer than three feet find ground. At least 0.5 m of each spring's length always stays.
5. The solid box in the physics file: its underside at the belly or higher, with the filter it has. What is lower passes under
   it. Taller things between the feet still stop it, and it can't fall through the ground.
6. Shapes that only rounds hit, on the belly and the legs, so shots still count there.

With `level`, a walker that is stopped on a slope, or whose hull nears it, leans with the slope up to its full angle and walks on.

On a slope the body rides higher or lower than the mean ground, so the uphill feet fold and the downhill ones stretch before it
leans.

The body rises and falls gently: a 1 m rock under one of four feet lifts it 0.25 m in about a second. While a foot can't reach
its ground from where the body is, as after a step down a drop, the body comes down quickly, so the foot doesn't hang in the
air. A body that something under its hull tips over is not lifted to free its low feet.

### A low hull over high ground (SDK 112)

The body follows the ground under its feet only. A rise or a rock between the legs can still reach a low hull, and holds it.
With these fields the body rises over what its hull would meet, up to 3 seconds ahead on its way.

| Field | What it does |
|---|---|
| `belly_wide` | Metres, up to 50. Half the width of the hull's underside |
| `belly_rear`, `belly_front` | Metres ahead of the root, -100 to 100. Where the underside begins and ends |
| `belly_z` | Metres, 0 to 50. How high the underside is over the root when the walker stands on level ground |
| `belly_over` | Metres, 0 to 10. The room it keeps under the hull. 0: off. Needs `body_sink` |

- Give it the box of the solid shape in the physics file.
- It rises as far as `ground_down` lets the legs reach. No foot loses the ground for it: over deep ground a foot steps to a higher spot near its own, or the walker stops.
- What stands higher than that on its way stops the walker, as a wall does. The log says where: "its hull can't rise over what
  stands at". While its driver keeps it going, it then steps sideways, the shorter way first, until it is past.
- It slows down before a thing its body has yet to rise for.
- A hull that comes no further, with nothing in sight, is held by something the rays missed. The walker goes round that too.
- With `crush`, the hull breaks what the feet would, 1 m before it meets it.
- The log also says when the body rises for something, and when the hull is on it all the same.

## A leg corrected by the mod (SDK 114)

`on_leg` in the `HfLegsDef` is called for each whole leg, once a frame, before the leg is posed. Change the two poses it gets,
and only yours reach the game.

```c
static void OnLeg(HfMod* mod, uint32_t unit, uint32_t leg, HfJointPose* femur, HfJointPose* tibia, void* user)
{
    Solve(&g_leg[leg], femur, tibia); /* your own maths: a flat foot, a hip that yaws */
    *femur = g_leg[leg].femur;
    *tibia = g_leg[leg].tibia;
}
```

- The poses are local to the joints' parents, as in `pose_joint`.
- It runs on the game's thread inside the scene update. Only work the poses out there, and call nothing of `HfApi`.
- Keep what you solved, and pose rams, hips and feet on a unit of your own with it in `on_pose`.
- A leg that broke off isn't passed. A pose with a value that isn't finite is left out, and HellForge's own stays.

## A walker that falls over (SDK 116)

`legs_topple(entity, right, ahead)` tips the walker toward that direction in its own frame, such as `0, 1` for onto its
nose once both front legs are gone. It turns about the edge its standing feet make, as fast as its weight would turn it.
It stops as its hull's lower edge (`belly_*`, else the hips) meets the ground. A hull 7 m up lands in one to two seconds.

Only the picture and the hit shapes move. The physics body stays as it stood, so destroy the walker once it is down. Call
it on every machine; `0, 0` stands the walker up again.

## A leg that breaks off (SDK 103)

`legs_disable(entity, leg, HF_LEG_OFF_KNEE)` breaks the tibia off, and the femur stays as a stump. With `HF_LEG_OFF_HIP`
femur and tibia come off together. The part falls away from the body, lies on the ground, then sinks into it.

| Field | What it does |
|---|---|
| `break_lie` | Seconds the part lies there, up to 600 (0: 20). It sinks at once when the walker is over 40 m away |
| `break_radius` | Metres, half the part's thickness: it lies this high (0: 0.3) |
| `break_fling` | Metres a second its broken end is thrown outward (0: just enough to fall away from the body) |
| `stump_sag` | Degrees, 0 to 60, the stump hangs lower than the leg stood |

- The part is the walker's own joints, so its mesh and hit shapes go with it. Hits on it do the walker no harm.
- Model the torn metal inside the joint, on both sides of the break: it shows once the leg is off.
- Put `"cullMargin": 45` beside `"parts"` in the unit's [`mesh`](data.md#copy). Without it the part vanishes when the
  walker is out of view.
- The first break holds: a leg off at the knee can't lose its femur later. 0 gives the whole leg back.
- Smoke and sparks are the mod's: hang them with `play_effect` on the femur's joint, or on the body's at the hip.

To break the leg where it was shot, read its zone. For a zone on a `leg`, `zone_state` gives `half`: the half that took
more of the damage, `HF_LEG_UPPER` or `HF_LEG_LOWER`.

```c
HfZoneState st = {sizeof st};
if (hf->zone_state(mod, walker, zone, &st) && st.broken)
    hf->legs_disable(mod, walker, leg, st.half == HF_LEG_UPPER ? HF_LEG_OFF_HIP : HF_LEG_OFF_KNEE);
```

Only the machine that moves the walker counts hits. Send the leg and its half to the others, and call `legs_disable` on
every machine: each works out the same fall for its own copy.
