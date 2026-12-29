# How the world calls work

<!-- diataxis: explanation -->

This page is for people working on HellForge itself. It explains what the SDK 21 and 27 calls read and call in the engine.
The mod's side is in [modding/world.md](modding/world.md), and the rest of the mod machinery in
[internals.md](internals.md).

## What each call uses

The SDK 21 calls (`world_calls.c`) call the engine's own C API, the table at game.dll+0x3326308, as the game's Lua
bindings do. Each slot and the first bytes of its function are checked before the first call.

| Call | Reads or calls |
| --- | --- |
| `play_effect` | the World table (+0x8): create particles (+0x278), link them to a unit (+0x338); the Unit table (+0x18): node, pose, alive |
| `stop_effect` | the World table: stop spawning (+0x2A8) or destroy (+0x298). An id that already ended is ignored |
| `find_enemies` | the health manager's records (game.dll+0x3326688) and the faction manager's masks (game.dll+0x3326CB8) |
| `armory_weapon` | the menu object (game.dll+0x347CE38): its state at +0; the customize screen at +0x158, its weapon at +0x10; the Armory at +0x60 |
| `add_armory_tab`, `add_menu_tab` | a menu screen's tab bar: its labels (+0xDFE8, count +0xE068) and selected index (+0xE06C) |

- Effects play in the gameplay world, the Game's +0x10E8. A particles resource must pass the Application table's
  can-get check (+0x388) first, as an unloaded one crashes the engine.
- An effect is created at the node's world pose and linked with the "destroy" orphan policy. The unit's death then
  ends it.
- The Armory's selected id is read as its CUSTOMIZE finds it (0x1458192, 0x18D2270). The item list at the
  screen's +0x7FDE8 holds the selected category and index, each category's count and the ids in one array.
- The link call does not check its unit, so the unit's alive check comes first.
- A shared effect travels on the mod channel under the id `@hellforge.effects`, which no mod id can take. It names
  the entity by network id; the receiver finds it with `entity_of_network` and plays the effect on the game thread.

## Decks of moving vehicles

- `movers_deck.c` (SDK 107) hooks nothing. It reads the carrier's root pose and body speed each update, before the craft move.
- `ActorVelocity` gives the speed of the body's centre of mass, not of its root. Where that lies is learnt from how the root
  moves as the carrier turns.
- The game steps its physics after this update, by the same time. So a pose is one update ahead of the last speeds.

## Hull materials

- The game changes a vehicle's hull body's physics material through helldivers2.exe+0x796650 (actor, name hash):
  - VehicleMotionUpdate (0x7152F0): another one off the wheels, `vehicle_car` back on them.
  - The tanks' update (0x7051E0): `vehicle_tank_drop` as one is delivered, `vehicle_tank` afterwards.
- Only the body changes (+0x6A). The hull's shapes keep the material of the `.physics` file.
- Havok gives a new contact room for soft-contact data by the shapes' material flags. Its solver asks by the body's.
  A hard shape on a soft body therefore reads address 0 at helldivers2.exe+0xE598E9.
- `movers_hull.c` hooks the change: a hull whose file has a material without soft contacts keeps it.

## Where a call-in starts

- game.dll+0x6A8F00 puts a call-in's origin 800 m above its spot, and up to 200 m to one side. The spawn adds nothing.
- The beacon's record holds the spot the game chose at +0x610 and the beacon itself at +0x3A8.
- `add_fly_in` (`movers_fly_in.c`) reads that spot in the activation hook and changes the pose in the SpawnEntity hook.
  Both run on the thrower's machine, which keeps the authority over the craft.
- `add_orbital_drop` (`movers_drop.c`, SDK 93) uses the same two hooks. It pushes the vehicle's body on its way down.
- They act only on what the call-in itself spawns. A Pelican spawns its cargo inside its own spawn, so that stays.

## Loads on a line

- `ActorAddImpulse` moves only a body the game simulates. A loose ammo box has one. Supply racks and hellpods have only
  keyframed and static actors with no mass, so `add_sling` (`movers_sling.c`) swings those as a point and places their root.
- Neither racks nor pods have a NetworkPhysicsComponent, so the game sends no moves of theirs. Each machine swings the
  load itself. The one that flies the craft sends when it took it, when it let go and where it came to lie.

## The game's tab bars

`add_armory_tab` (SDK 26) and `add_menu_tab` (SDK 27), in `menu_tabs.c`, share the game's tab bars with it. Each bar is
the same widget inside a menu screen, and each screen reacts to a tab change in its own code.

- The bar takes up to 8 text ids through its label setter (0x17AAC50) and its selection through 0x17ABFC0.
- The bar shows its labels in a fixed width (+0xE084, 1000 on the Armory, set each frame by the bar's visual 0x17AA5D0)
  and scrolls when they are wider (+0xE080). HellForge hooks the bar's layout (0x17AC4B0) and widens the Armory's bar to
  its labels' width, up to 1500, so the categories with SKINS all show.
- The list on show is found by its labels: the bar's first ids match one of the game's lists. The mods' ids follow.
- Each frame, HellForge finds the screen the menu shows (menu object +0, game.dll+0x347CE38) and puts the mods' labels
  back whenever the game set its list alone. The Armory also sets its lists inside a frame (0x1457350, 0x1457A10), so
  those two are hooked.
- The callbacks follow the bar's selected index: on a mod's label it is selected, off it or with the screen closed it
  is not.

| Bar | Screen (menu +) | Bar in the screen | Vanilla lists (game.dll+) | A mod's index |
| --- | --- | --- | --- | --- |
| Armory | +0x60 | +0x570 | 0x32E2688 (5), 0x33108B0 (3), 0x33111F0 (3), 0x32D4E28 (6) | its select (0x14570B0) would read past its tab records: hooked, returns first |
| Loadout | +0xB0 | +0xF950 | 0x32E26E8 (1 or 2) | its select (0x1470D90) would take it as a page: hooked, returns first |
| Space Station | +0x150 | +0x10F8 | 0x21E9D00 (3) | its update acts on 0 to 2 only |
| Customize | +0x158 | +0x660 + 0x4D0 | 0x21E6738 (2) | its update acts on 0 and 1 only |
| Info Terminal | +0x68 | +0x4D8 | 0x328C9EC (1) | its update ignores tab changes |

- The label setter and the bar's update (0x17AA950) and visual (0x17AA5D0) are left unhooked. The Vanilla Plus
  Megapack places its own detours there, pinned to their first bytes.
- The Escape menu (+0xC8) and Change Bindings (+0xD0) bars, both at +0x4E0, take no mod tabs. The Escape bar's 4th
  label is the MODS tab (below). The Megapack's MODS tabs accept the game's 3 labels or a 4th MODS, and nothing else.
- The Store (+0x80) labels its bar through another setter (0x17AAFA0) with 12-byte records. The Superstore (+0x90)
  writes the index straight into its page state. Neither is supported yet.
- The SKINS page (SDK 45) is the weapons page with other labels and the title SKINS:
  - The Armory screen's +0x30 is the category: 0 weapons, 1 armour, 2 cosmetics. The overview's select (0x1456EF0)
    sets it.
  - Byte +0x34 is 1 while a page shows. 0x1457350 opens a page with 1, and the grid input's back key closes it with 0.
  - HellForge's SKINS label never reaches the game's select. The next input or frame selects category 0 and opens the
    page, and the open's hook sets the SKINS labels and the title (0x17AB370).
  - The SKINS list has no game ids, so it is known by its first label.

## The WEAPONRY overview's boxes

`add_loadout_box` and `set_loadout_layout` (SDK 42, `loadout_boxes.c`) add boxes to the overview at Armory screen
+0x44698. Its code holds and counts exactly 3 boxes, so HellForge keeps the extra ones and drives them with the game's
per-box calls.

| Part | Where | Notes |
| --- | --- | --- |
| Boxes | overview +0x330, 3 of 0x3010 | type +0x3000 (1, 3, 4), UI id +0x3004 (+ 0x58EFE12E), highlighted +0x3008 |
| Build | 0x18E18F0 (overview), 0x18E0900 (box) | box 0 is a child of +0x220; box i of box i - 1, anchor (1, 0), x = 14 |
| Set-up | 0x18E1FF0, on each show | label 0x18DE230, item art +0x19D0, preview cell 0x178E170 and 0x18E10B0 |
| Preview | overview +0x9450 slot, +0x9360 cells | a 2 x 3 cell grid; each box takes a whole row, so the extra boxes take a second free slot (+0x728 state) while the overview shows, queued for drawing with 0x1391890 |
| Per frame | 0x1456BB0 | 0x18DC5D0 on box +0x1158; the hover test 0x178F970 covers +0x110 only |
| Selection | +0x9458, 0x18E2F90, 0x18E2DE0 | the game's index stays -1 while an extra box is selected |
| Highlight | 0x18E1150 | animates the box from 326 to 500 wide; `wide_width` and `box_width` replace those |
| Close | 0x18E1DC0, with the Armory screen | each box's image leaves the thumbnail manager's list (+0x2B80) before its Gui goes; 0x1943710 does it for an extra box |
| Mode | +0x945C | 0 WEAPONRY, 1 APPAREL; the extra boxes show on WEAPONRY only |

- A confirm on an extra box writes index 0, opens the page (0x1457350) and picks the box's mod tab on the bar.
- The overview is built with the Armory screen. If that happened before the hooks, the first update builds the boxes.

## The escape menu's MODS tab

`mods_tab.c` and `mods_tab_model.c` show the `add_option` (SDK 30) rows in a MODS tab after GAME, SOCIAL and OPTIONS.
They port the Vanilla Plus Megapack's Mod Options Menu (0BSD) and keep its review of every offset and function.

- The tab is a 4th label set through the label setter, which is called and never hooked. The game draws it and cycles
  Q/E over it.
- On MODS, the OPTIONS content shows with its category buttons relabelled, one per mod. The shown panel's rows are
  rebuilt from HellForge's own setting descriptors.
- Every row names setting 139, whose value type is none, so no game setting is read or written.
- Edits wait for APPLY (Tab), which saves them and calls each mod's `on_change`. Leaving with edits opens the game's
  UNAPPLIED CHANGES dialog, whose confirm discards them.
- Past 8 mods, the buttons show 7 at a time and the 8th turns the pages.
- It waits up to 60 s after the game loads for the 25 functions, the tab and category labels and setting 139.

It steps aside so the menu never shows two MODS tabs:

- When the Megapack is loaded and its `mod_options_menu` component is on (its `settings.ini`), that menu draws the tab.
  HellForge's rows reach it through the bundled HellForge Mod Options Lua mod.
- When the bar already has a 4th tab that is not HellForge's, its tab stays off for the session.
- `modloader.log` says which with a `mods tab:` line.

## Sight, projectiles, sides and poses

The SDK 28 calls (`world_sight.c`, `joint_poses.c`) replace reads and hooks that several mods had each made.

| Call | Reads or calls |
| --- | --- |
| `line_of_sight` | the exe's world id (0x79F860) of the physics world (game.dll+0x346BFA0), then its raycast (0x7F4590) |
| `find_projectiles`, `set_projectile` | the projectile pool (game.dll+0x347CEA8): flags +0x203C, flights +0x3040, sources +0x3B040, hits +0x4D040, types +0xE5040 |
| `get_ping` (`pings.c`) | the marker system (game.dll+0x347CE30): 128 entries of 0x58 bytes at +0x10, oldest +8, end +0xC |
| `faction_of`, `side_of`, `find_entities` | the faction and health managers, as `find_enemies` reads them |
| `on_pose` (SDK 100) | the engine's hand-over of poses to the renderer (exe 0x1B20E0), near the end of the scene update (0x1B0B10). A unit that a callback wakes gets its entry in the engine's table of changed nodes there (0x1B6200): the table was sized before |
| `on_render`, `pose_joint`, `joint_pose` | the engine's script render step (exe 0x689BC0), set_local_pose (0x1FCAD0), update_unit (0x1B2DC0) and the Unit calls |

- The raycast takes the game's own preset for its filter (exe+0x27B9440 entry 1: 2, 5, 0x393D9518, 0x80000009).
  Other values return no hits at all.
- The raycast calls through the world's scene unchecked (exe+0x27BA870, 0xB0 a world, the scene at +0x20). A world
  with no scene would crash it, so the scene is read first.
- The AI casts its rays as 24 jobs over a batch (game.dll+0x347D7E0, rows at +0x40008). A ray is cast only when every
  row reads done, as they share the scene. Rays merely queued for the next kick do not matter.
- A hit record is 44 bytes: the distance at +24, the unit at +28.
- A pool slot is in flight when its flags read 2 (in use, not ended) and its hit record's impact flag (+0xB9) is 0.
  The hit record's +0 is the peer credited.
- The marker ring is in the order of the first pings. A unit pinged again after its marker went keeps its place and
  restarts at age 0. A squad member's first answer sets the age to -8 s and clears flag 0x200, so an answered ping's age
  does not tell when it was made.
- Sides follow the AI's perception gather (0x887270): a mask sharing a bit with the seer's is friendly, no mask is
  neutral, and any other mask is hostile.
- The render step is where the game has animated every unit and the frame has not rendered yet. The terminal camera
  hooks it for the same reason. Poses queued outside a callback are set there first, then the callbacks run, then each
  touched unit is updated once.

## Seeking missiles

`seeking.c` (SDK 81) reads and writes what the game's guided rounds use.

| What | Where |
| --- | --- |
| Lock points | FactionComponent manager `[game + 0x3326CB8]`: map +0x12050, descriptors +0x12068, rows of 0x60 at +0x12070. Row +0x00 aim node, +0x10 up to 16 guidance nodes, +0x50 count. |
| A node's position | The scene graph `[[game + 0x3326308] + 0x18]` +0x88 (unit, node), as 0x916FA0 reads it. |
| SeekingMissile manager | `[game + 0x3326DF0]`: map +0x20, descriptors +0x38, timers +0x40 (12 bytes: delay over, guidance over, seconds flown), instances +0x50 (0x38 bytes). |
| Instance | +0x00 target network handle (field 0xAC08FE53), +0x04 node (0x69A47345), +0x0C target point (0x7A4BDBBE), +0x34 guiding (0xD69E362D), +0x35 engine, +0x36 launched. |
| Calls | 0xFD9AF0 entity to handle; 0xFD97E0 queues a field by pointer; 0x645D90 sets guiding and sends it; 0x645B80 engine; 0x645940 launch; 0x8CE620 explosive owner. |

The update (0x642760) switches on the data's mode (+0x00). Mode 2 follows the target's node every update while
guiding is set, and clears target and guiding near the end. A fired round gets its target only from its spawn context
(0x6467F0 reads +0x79C and +0x7A0), so writing the instance is enough. 0x916FA0 reads row -1 for an entity with no
row and a node other than 0x10, so `seeking_target` refuses that pair.

The update moves the missile and never tests for a hit. A projectile that follows it collides and deals the damage.
A gun's shot gets one from 0x641050, which calls 0x646030 when the record's +0xAD is set. That spawns the projectile
and keeps its slot in flight row +0x00. Its type is record +0xB0, or else the weapon's projectile (spawn context
+0x424). A spawned missile has neither, so `launch_seeking` calls 0x645E70 after the launch. It does the same and tells
the other machines.

## Destructibles

What can be destroyed is a record in the destruction system (`[game.dll + 0x346D528]`, 12 bytes each at +0xC5F78: unit,
template u16 at +4, stage u8 at +7, flags at +8). A template has up to three stages, each with a demolition template: the
force a blow needs. A blow of enough force moves the record on, and `0x13E2930` sends that to the other machines itself.

| Function | What it answers or does |
|---|---|
| `0x13E1850(system, unit)` | it is registered, not invulnerable, and has a stage left |
| `0x13E2530(0, unit, force)` | this force breaks its next stage |
| `0x13E2930(0, unit, at, way, strength, force, all, peer)` | the blow. A unit without a record crashes it, so ask both first |
| `0x13E1960`, `0x13E2660`, `0x13E2BA0` | the same three for an instance id, which a physics hit gives in place of a unit when bit 23 of its actor is set |

An entity's unit (`0xFD9980`, not the none handle) is the game's to break by damage. Giants carry their force in
`OverlapDamageComponentData`: 8 zones of 0xC0 bytes, the force at +0x4C and +0x50. `HfLegsDef.crush`
(`movers_legs_crush.c`) makes the calls of `0x13D9B60`, in its order. Read in the code; not proven in game yet.

## Where to go next

- [internals.md](internals.md): the rest of how HellForge implements mods.
- [multiplayer.md](multiplayer.md): how co-op works, including the mod channel.
- [sdk-reference.md](sdk-reference.md): every SDK call, component, table and constant.
