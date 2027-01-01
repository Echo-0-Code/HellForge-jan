# Models

<!-- diataxis: reference -->

A data spec's `model` resource builds a unit of your own from a glTF 2.0 file, the format Blender exports. Every node
becomes a joint and every mesh draws, rigid on its node. Node names give the levels of detail (LODs) and shadow casters.
No game model is copied. This page lists what HellForge reads from the file and what the spec says about it.

## Contents

- [In the data spec](#in-the-data-spec)
- [The file](#the-file)
- [Joints](#joints)
- [Meshes, LODs and shadows](#meshes-lods-and-shadows)
- [Materials](#materials)
- [Physics and animations](#physics-and-animations)
- [Your own clips on a game unit's animations](#your-own-clips-on-a-game-units-animations)
- [Lights (SDK 72)](#lights-sdk-72)
- [Limits](#limits)

## In the data spec

```json
{ "model": "models/carbine.glb", "name": "yourname/your_mod/carbine",
  "materials": { "Body": "0x7F112ACD09A5E523" }, "physics": "0x968211C0033DCE64" }
```

| Field | Value |
|---|---|
| `model` | a `.glb` file in the mod folder, or a `.gltf` with its buffer files beside it (required) |
| `name` | the unit's name, the mod's own resource path (required) |
| `materials` | the material resource for each of the model's material names, `0x<hash>` or a name (required) |
| `lods` | the share of the screen at which each LOD starts, such as `[1, 0.5, 0.25]`; default the weapons' own |
| `physics` | a game unit whose physics (collision) the unit takes under its own name |
| `animationsFrom` | a game unit whose animations the unit plays |
| `clips` | [your own animations](#your-own-clips-on-a-game-units-animations) in that unit's states |
| `ragdoll` | a game unit whose ragdoll profile the unit takes under its own name |
| `cullMargin` | metres every cull box grows by each way (above 0, at most 50); default 0 |
| `tiles` | `true` when the model has [parts that masks show and hide](#parts-that-masks-show-and-hide); default `false` |

The file is part of the spec, so changing it rebuilds the data and changes the modlist code. HellForge writes the
whole unit itself, so mod sync treats it as content ([data specs](data.md#data-specs)). A weapon names the unit in its
`unit` field ([content](content.md)).

## The file

HellForge reads the default scene's nodes: each node's name, parent and translation, rotation and scale (a matrix
without shear also works), and its mesh. A mesh's primitives are triangles with positions, normals and one to three UV
sets. Every primitive has a material. Sparse accessors, morph targets and other primitive modes are refused.

Coordinates are metres. A weapon points down +Y with +Z up and +X to its right. These are Blender's own axes: model in
Blender as the gun sits in the game and export with the glTF exporter's default "+Y Up" setting. HellForge turns
glTF's Y-up back to the game's Z-up, (x, y, z) to (x, -z, y).

## Joints

Every node is a joint with the node's name, and HellForge adds the root joint `StingrayEntityRoot` above the scene's
root nodes. Names must be unique. The game finds a weapon's hands, sight and attachment points by joint name, so a
weapon model has these joints. On the AR-23 Liberator they are at:

| Joint | Position (x, y, z) |
|---|---|
| `IK_right` (the trigger hand) | 0.038, -0.094, 0.001 |
| `IK_left` (the support hand) | -0.074, 0.132, 0.051 |
| `sight` | 0, -0.1, 0.21 |
| `attach_muzzle` | 0, 0.385, 0.127 |
| `attach_mag` | 0, -0.187, 0.109 |
| `attach_optic` | 0, 0.068, 0.193 |
| `attach_underbarrel` | 0, 0.245, 0.035 |
| `attach_ammo` | 0, -0.13, -0.023 |
| `attach_paintjob` | 0, -0.035, 0.132 |
| `ejector` | 0.007, -0.139, 0.123 |

Put them where your gun's grip, sights and muzzle are. The `model-carbine` example has them at the Liberator's places.

## Meshes, LODs and shadows

A mesh is rigid on its own node, so parent a moving part's mesh to the joint that moves it. A skinned mesh bends: each
vertex keeps up to four of its skin's joints, the heaviest first. Weights under 1/256 are dropped and the rest scaled to
add up to 1. A belt, strap or cable skinned over a chain of joints bends as clips move them.

A node's name says where its mesh draws:

| Name | Draws as |
|---|---|
| `body` | LOD 0 |
| `body_lod1` to `body_lod7` | that LOD |
| `body_shadow`, `body_lod1_shadow` | the shadow caster of that LOD |

The meshes of one LOD are drawn together, so a gun can be several nodes. Every LOD from 0 up needs a mesh. A LOD without
a shadow caster casts its own geometry, except the last of several, which casts none.

## Materials

`materials` names the material resource each of the model's material names draws with: a game material, or your own
copy of one in the same spec, such as a recoloured one ([copy](data.md#copy)). The model's UVs sample that material's
textures.

## Physics and animations

`physics` gives the unit a game unit's collision under its own name. Without it the engine gives the unit a default
body. For a weapon, name its base weapon's unit.

For a hull of your own, give an object instead (SDK 78). `from` names the game unit, and `file` or `bytes` changes its
physics as for a [vehicle](vehicles.md#physics-of-its-own). A `file` must have been made from `from`:

```json
"physics": { "from": "0x968211C0033DCE64", "file": "physics/hull.physics" }
```

`animationsFrom` makes the unit play a game unit's animations, its bones and state machine. Their clips hold each joint's
whole local transform, not an offset from rest. So every joint those animations move must be a joint of your model,
with the same name and the same rest transform, or the build is refused with the joint named. Joints they do not move
can be anything. [`clips`](#your-own-clips-on-a-game-units-animations) lifts this rule.

`ragdoll` gives the unit a game unit's ragdoll profile, the physics bodies a chain or hose hangs from. The bodies
follow joints by name, so the model needs the same joints, at the same rest poses. A backpack's feed belt
(`TwoPointChainComponentData`) is such a unit: the Maxigun's belt is `0x9BA9F700137C6325`, with joints `boss`,
`chain_01` to `chain_12` and `end`. Give a belt of your own `"ragdoll"` and `"animationsFrom"` that unit.

A belt is culled by its rest pose's box, at the pack. Stretched to a weapon, it vanishes once the pack is out of view.
Give it a `"cullMargin"` of its reach, such as `1.5`.

## Your own clips on a game unit's animations

With `clips`, the unit keeps the game unit's state machine and plays your animations in it. The game's AI drives it as
it drives the game unit. Your joints need not rest where that unit's do, and you can add joints of your own.

```json
"animationsFrom": "0x64090088502435DD",
"clips": {
  "file": "models/bug_animations.glb",
  "replace": { "0x7BA67CA99D5653F6": "fly", "0xB3A93440FF62836E": { "clip": "bite", "seconds": 0.8 } },
  "add": { "bug_roar": { "clip": "roar" }, "bug_idle": { "clip": "preen", "loop": true, "blend": 0.3 } }
}
```

| Field | Value |
|---|---|
| `file` | the `.glb` or `.gltf` with the animations; default the model |
| `replace` | game clip ids, each with the name of the animation to play instead |
| `add` | events of your own, each with the animation that event plays |
| `seconds` | how long a replaced clip lasts; default the animation's own length |
| `loop`, `blend` | whether an added clip repeats (default `false`), and the seconds it blends in (default 0.2) |
| `hold` | `true`: an added clip stays on its last frame instead of ending, such as a death |
| `then` | the event whose added clip follows at the end of this one, such as open, then a loop |
| `joints` | the joints an added clip moves, each with all below it; the others keep the clip under it, such as a walk |

- Here `animationsFrom` names a game unit: for a rig that several units share, one of those units, not the rig's id.
- One animation can replace several clips. A replaced clip keeps the game clip's events, spread over its new length.
  Clips that add onto another clip cannot be replaced.
- The other clips keep the game's motion, with joint positions moved to where your joints rest.
- Play an added clip by sending the entity its event with `TriggerAnimationEvent`. One that does not loop or hold ends by
  itself, and the event `clips_off` ends any of them.
- An added clip ends with the event `<its event>_end`, so no other added clip may have that name.
- An added clip with no keys on `StingrayEntityRoot` leaves the root to the clips under it. One with such keys, or one
  that holds, sets it.
- Your joints that an animation moves and the game unit lacks become bones, weighted in blends as the joint they hang on.
- A clip holds positions up to 10 m from a joint's parent. A joint further out keeps the game unit's place.
- Animations use linear or step keys; cubic splines are refused.

## Lights (SDK 72)

A node with a `KHR_lights_punctual` light, which Blender exports from its light objects, gives the unit a light on
that node's joint. It is on from the spawn and moves with the joint, so `pose_joint` aims it.

| glTF | In the unit |
|---|---|
| `type` | `point` an omni light, `spot` a spot, `directional` a directional light |
| `intensity` | Candela, turned into lumens over the cone: `cd x 2 pi (1 - cos outer)` for a spot, `cd x 4 pi` for a point |
| `color` | Linear RGB, scaled so its brightest channel carries the lumens |
| `range` | Where its light ends, metres. None: where it is down to 0.25 lux, 1 to 200 m |
| `spot.innerConeAngle`, `outerConeAngle` | The spot's half-angles, radians, up to pi/2 |

The game's lights carry their strength in lumens. The M-102 FRV's headlights hold about 2,048 in a 30 degree half-angle,
an LED headlamp's output. The light shines along its node's -Z, which is the joint's +Y in the game.

## Parts that masks show and hide

One model can hold several versions of a part, such as three heads. The entity's `VisibilityMaskComponentData` record
decides which are drawn. It can also draw one version at random per spawn, the same for every player.

1. Give each version a tile of its own, 1 to 31: add the tile's number to the U of its first UV set. The rest of the
   model stays on tile 0. Do this in every LOD and shadow mesh.
2. Set `"tiles": true` on the model.
3. Give the entity a record of its own, and write the masks into it at `HF_EVENT_ENTITIES_READY` (`component_record`).

| Offset | Content |
|---|---|
| +0x000 | 64 masks of 8 bytes: name (`uint32_t`), tile (`uint16_t`), starts hidden (`uint8_t`) |
| +0x200 | 4 random sets of 32 bytes: set name (`uint32_t`), then up to 7 mask names (`uint32_t`) |

- A set shows one of its masks at the spawn, each with the same chance. Let all of a set's masks start hidden.
- A mask whose tile is empty in the model stands for no part. A mask listed twice has twice the chance.
- With `tiles`, the first UV set is stored in full floats, 4 bytes more a vertex. Half floats would blur high tiles.
- A triangle's corners must lie on one tile, so U stays below the next whole number. HellForge refuses others.
- The material's shader must read the mask. Those of the game's Terminids and Automatons do.
- Hit shapes, health and attacks do not follow the mask.

## Limits

- Each vertex is rigid on one joint or weighted on up to four. A model with weighted vertices is written in the game's
  skinned layout (four half weights), as the Recoilless Rifle's backpack straps are. Vertices are written with three UV
  sets (the first repeated when the file has fewer), as most of the game's weapons have them.
- Cull boxes are the rest pose's. Geometry that a clip or ragdoll moves far outside them can be culled early; grow
  them with `cullMargin`.
- At most 64 lights. They cast no shadows.
- The game crashes on a vertex or index buffer over 128 MiB, so HellForge refuses a model that needs one. Render meshes
  share one vertex buffer and shadow meshes another, 28 to 40 bytes a vertex (4 more with `tiles`). Equal vertices are stored once.
- A weapon's attachments (magazine, muzzle, optic) are still its base's units, drawn at your `attach_` joints.

Example: `model-carbine`, an original carbine of boxes with its charging handle on the `bolt` joint.
