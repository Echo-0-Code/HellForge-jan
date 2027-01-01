# Worn parts

<!-- diataxis: reference -->

Where every player's Helldiver and its bones are, and backpacks with parts that follow those bones: a suit's arm and leg
plates, a frame with moving struts, a light on the wearer's head. Both calls are SDK 98.

- Check `hf->size >= offsetof(HfApi, add_worn) + sizeof(void*)` and set `"sdk": 98` in `hellforge-mod.json`.
- The structs and the bone list are in `hellforge_worn.h`, which `hellforge_mod.h` includes.
- Both calls only read or pose units on this machine. Every machine does it for every player, so nothing is sent.

## A backpack with parts on the body

Name each joint of your model and the bone it goes with. HellForge does the rest, for every wearer:

```c
static const HfWornPart kParts[] = {
    {"chest_plate", HF_BONE_CHEST},
    {"arm_plate_l", HF_BONE_L_SHOULDER},
    {"arm_plate_r", HF_BONE_R_SHOULDER},
    {"shin_plate_l", HF_BONE_L_KNEE},
    {"shin_plate_r", HF_BONE_R_KNEE},
};
HfWornDef suit = {sizeof suit, sizeof kParts[0]};
suit.item = packResource; /* the entity resource you gave register_entity */
suit.parts = kParts;
suit.part_count = sizeof kParts / sizeof kParts[0];
suit.off = HF_WORN_OFF_FOLD;
hf->add_worn(mod, &suit); /* once, from hellforge_mod_init */
```

`add_worn` returns the definition's id, or 0 with the reason in `modloader.log`.

| Field | Default | Meaning |
|---|---|---|
| `size`, `part_size` | required | `sizeof(HfWornDef)` and `sizeof(HfWornPart)` |
| `item` | required | The backpack's entity resource. One definition an item |
| `parts`, `part_count` | required | 1 to 64 parts, copied by the call |
| `hide` | 0 | `HF_HIDE_HELMET` hides the wearer's own helmet while they wear the item |
| `off` | `HF_WORN_OFF_REST` | Taken off, the parts go back to the model's pose. `HF_WORN_OFF_FOLD` folds them away |

A part has a `joint` (its name in the model, or `#` and its 8-digit id), a `bone` and a `mode`:

| Mode | The part |
|---|---|
| `HF_PART_FOLLOW` | Stays on its bone as the model has it |
| `HF_PART_HELMET` (SDK 127) | The same, and folds away on its wearer's own screen while the view is within 0.35 m of the bone |

`spin` (SDK 127) turns a part about its joint's own +z axis, in degrees a second up to 3600 either way: a radar dish or a
fan. Each machine turns it by its own clock. Set `"sdk": 127` for the mode or the spin; an older HellForge ignores the spin.

## The model

Build the model around the Helldiver in its rest pose, with each part where it sits on the body. HellForge reads both rest
poses from the loaded units, so no offsets go in code, and a joint you move in the model needs no code change.

- The model's origin is the backpack bone: 1.34 m up and 0.18 m behind the middle of the body. The model's +y points out of
  the wearer's back and its +x to the wearer's left.
- Give each part a joint of its own. It may not be the root, and it may not hang on another part's joint.
- Where the joint sits does not matter. A part turns with its bone.
- Raise the model's [`cullMargin`](models.md) so that arms and legs stretched far out are still drawn.
- `offset` in an `HfWornPart` (SDK 124) moves a part from its place in the model: x, y, z in metres in the unit's space, up
  to 10 each. Use it to fit one model to several suits.
- Joints you don't name stay on the back, with the backpack's root.

An item with a part that has no joint or no bone is folded away, and the log names the part.

## Bones

`HF_BONE_...` names the 23 bones that carry the body and `HF_BONE_BACKPACK`. They are node ids, so `joint_pose` takes them
too. All Helldivers have one skeleton: body types and armour are separate units that hang on it.

| Bones | Names |
|---|---|
| Body | `HIPS`, `SPINE`, `CHEST`, `NECK`, `HEAD` |
| Arms, `L_` and `R_` | `SHOULDER` (upper arm), `ELBOW` (forearm), `HAND`, `FINGER` |
| Legs, `L_` and `R_` | `THIGH`, `KNEE` (shin), `FOOT`, `BALL`, `TOE` |

Another node of the skeleton works too: pass its `hf_node_id`.

## Finding the players

`find_players` fills an array with the players of the mission or ship and returns how many it wrote:

```c
HfPlayer players[8];
const uint32_t count = hf->find_players(mod, players, 8, sizeof players[0]);
for (uint32_t i = 0; i < count; i++)
{
    float head[16]; /* row-major, position at [12..14] */
    if (!players[i].unit || !hf->joint_pose(mod, players[i].unit, HF_BONE_HEAD, HF_POSE_WORLD, head)) continue;
    /* ... */
}
```

| Field | Meaning |
|---|---|
| `peer` | Who it is, as in `HfPlayerEvent` |
| `flags` | `HF_PLAYER_LOCAL`, `_DOWNED`, `_DEAD`, and `_FIRST_PERSON` for the view down a sight |
| `entity`, `unit` | The Helldiver, or 0 while the player waits for a reinforcement |
| `vehicle` | The vehicle they sit in, or 0 |
| `backpack`, `backpack_unit`, `backpack_resource` | The backpack they wear, or 0 |

Any thread may call it. For poses without a frame's delay, read the bones in an
[`on_pose`](world.md#posing-joints) callback.

## What happens when

- **In a vehicle, down, or dead**: the parts stay on the body, ragdoll included.
- **In first person**: the game hides the whole backpack while this machine's player looks down a sight. Other players
  still see it.
- **Taken off or dropped**: `off` applies, within a tenth of a second.
- **Your own poses**: a joint named here overrides `pose_joint`. Parts are placed after `on_pose`'s stages,
  before the frame's poses go to the renderer, and again after `on_render` when a mod posed something in it.

HellForge follows up to 16 wearers at once, and all mods together have 64 definitions. Only backpacks have parts.
