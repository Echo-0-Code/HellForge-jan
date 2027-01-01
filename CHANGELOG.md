# Changelog

What changed in each HellForge release, newest first, as a player updating from the release before sees it. Numbers
are GitHub issues and pull requests (#24); short hashes are commits on `dev`. Each pull request adds its lines under
Unreleased, and a release renames that section ([CONTRIBUTING.md](CONTRIBUTING.md#changelog)).

<!-- docs-lint-ok: D5 a release log grows with every release; each section stays short -->

## Unreleased

On `dev`, since 0.5.0-beta.

### Added

- **A big vehicle's wheels can have long, soft travel, so one hill no longer lifts it** (`mover_struts`, SDK 128,
  [struts](docs/modding/struts.md)).
- **Mods can throw planes off a moving deck with a catapult** (`deck_launch`, SDK 128,
  [decks](docs/modding/decks.md#catapult-sdk-128)).
- **Mods can change one unit's speed, brakes, turning or camera while it is out** (`mover_set` and `mover_get`, SDK 126,
  [one unit's values](docs/modding/mover-values.md)). One call covers what nine set one value each for before.
- **A worn backpack's parts can spin, or fold away from their wearer's own view** (`HF_PART_HELMET` and `spin` of `add_worn`,
  SDK 127, [worn parts](docs/modding/worn.md)).
- **Mods can ask for an entity's unit, a key meant for the game and a field's number in one call each** (`entity_unit`,
  `key_held`, `screens_open`, `hf_number`; SDK 126, [world](docs/modding/world.md#an-entitys-unit),
  [keys](docs/modding/runtime.md#keys-of-your-own)).
- **Stratagems of every mod can share role headings** such as "Vehicles & Exosuits" by naming one (`HF_HEADING_VEHICLES`,
  SDK 126, [headings](docs/modding/content.md#selection-headings)).
- **Mods can set picks in all three weapon configs** (`set_item_pick_template`, SDK 125,
  [patterns](docs/modding/patterns.md#picks-on-any-item)), not only in the one shown.
- **Mods can add their own Armory categories** (`add_armory_page`, SDK 125, [menus](docs/modding/ui.md)), such as MELEE,
  each with a page of its own tabs.
- **Mod screens get typed text and the mouse's side buttons** (`HfInput.text`, `HF_MOUSE_X1`, `HF_MOUSE_X2`, SDK 125,
  [screens](docs/modding/overlay.md#hfinput)), in the player's keyboard layout.
- **Mods' attachments fit the game's own weapons too** (`add_attachment`, SDK 125,
  [attachments](docs/modding/content.md#attachments-of-your-own)), 10 on each, 40 with the raised catalogue.
- **One sound event can pick from several WAVs** (`"wav"` takes a list, SDK 125, [sounds](docs/modding/data.md#sounds)),
  so repeated shots do not sound the same.
- **Paints as data can copy Urban Camo, Night Solid and Venus Solid by name**
  ([paints](docs/modding/patterns.md)), besides Arctic Camo.
- **AI units of any faction can fight for their own side, each order can have its own distances** (`ai_order_ex`) **and
  mods hear every comms wheel item** (`HF_ORDER_OTHER`; SDK 124, [orders for AI units](docs/modding/ai.md)).
- **Status effects can fill from damage by element or kind** (SDK 124, [status effects](docs/modding/status-effects.md)),
  and `find_entities` finds or counts who has one.
- **One call changes a fixed gun while it is out** (`fixed_gun_set`, SDK 124, [movers](docs/modding/movers.md)): its
  rounds, rate, spread, lock, projectile and shot sound, so a gun can switch ammunition.
- **A turret can hold its fire when told to** (`turret_hold`), for more of its host's seats (`hold_seats`), and rest at any
  angle to its caller (`face_yaw`; SDK 124, [turrets](docs/modding/turrets.md)).
- **Slings on hovers and boats, call-ins for hovering jets, a parachute for a Helldiver on foot, and `mover_height` for
  helicopters** (SDK 124, [jets and helicopters](docs/modding/jets.md)).
- **Gun locks on friends** (`lock.sides`), **plates that expose what is under them or explode** (`broken_scale`,
  `break_explosion`) and **impact damage on every mover with a body** (SDK 124,
  [mover damage](docs/modding/mover-damage.md)).
- **`legs_state` tells where a walker's foot is and when it stands** (SDK 124, [legs](docs/modding/legs.md)).
- **A passenger's firing arc can hold fire inside it** (`HF_ARC_BLOCKED`, SDK 124,
  [mover damage](docs/modding/mover-damage.md)), for the craft's own tail or rotor mast.
- **Mods can pose a joint before the engine works out the frame** (`on_pose` with `HF_POSE_STAGE_SCENE`, SDK 123,
  [posing joints](docs/modding/world.md#posing-joints)), so a spinning part on a wheel joint no longer flickers back.
- **A game that stops answering while it starts now leaves a trace.** When the window has not answered for 30 s, the
  log names where its threads stand (`hang:` and `freeze:` lines in `modloader.log`).
- **A mod can set down a place of its own on a map** (`plan`, SDK 121, [level shape](docs/modding/level-shape.md)).
  It sees the map's sites first, and a circle round its spot is kept free of structures, rocks and trees. Since SDK 122
  it also sees the mission's border, and `keep` picks what may stand in the circle.
- **A boss mission can have its own ground** (`boss_mission_shape`, SDK 120, [level shape](docs/modding/level-shape.md)):
  the shape applies to that mission's maps only, and most of the tall trees can be left out.
- **Boss missions can have several targets** (`boss_mission_group`, SDK 119, [boss missions](docs/modding/boss-missions.md)),
  be withdrawn and move their map pin. There is room for sixteen.
- **Mods can set the shape of the ground** (`level_shape`, SDK 118, [level shape](docs/modding/level-shape.md)): flat
  stages, hills or a boss arena on generated maps, without rocks, outposts or points of interest if wanted.
- **A mod's model can bring its own animations to a game unit** (`clips`,
  [models](docs/modding/models.md#your-own-clips-on-a-game-units-animations)).
- **A vehicle falling from orbit can come down slowly for the last stretch** (`approach_height`,
  [orbital drops](docs/modding/orbital-drop.md)).
- **Mods can add a boss mission** whose objective is one enemy of theirs (`add_boss_mission`, SDK 117,
  [boss missions](docs/modding/boss-missions.md)).
- **Mods can make a walker fall over** as it loses its legs (`legs_topple`, SDK 116, [legs](docs/modding/legs.md)).
- **A friend who joins your game is paid too.** After a mission in your lobby they get the XP, requisition slips, medals and
  samples it paid, and their weapons earn XP. What a lost connection held back arrives when you next play together.
  Both players need this version ([co-op](docs/multiplayer-in-game.md#mission-rewards-in-co-op)).
- **Mods can edit the game's own models.** A data mod can move a piece of a unit onto another joint, so code can turn it
  (`rig`). It can leave pieces or triangles out (`cut`, `keep`, `erase`), and give a piece a visibility tile of its own
  (`tiles`) ([data mods](docs/modding/data.md#edit)).
- **A walker's mod corrects its legs without flicker (SDK 114).** `on_leg` hands a mod each leg before it is posed, so the game
  gets one pose of it a frame ([legs](docs/modding/legs.md#a-leg-corrected-by-the-mod-sdk-114)).
- **A clip can start from a pose of its own (SDK 113).** In an `animations` file, a key at time 0 sets a joint's start for that
  clip, so walking and flying clips loop without a jump ([animations](docs/modding/animations.md#clips)).
- **A walker lifts its hull over rocks between its legs (SDK 112).** A mod can say where the underside of a walker's hull is. The
  body then rises over what the hull would meet, and stops before what it can't clear
  ([legs](docs/modding/legs.md#a-low-hull-over-high-ground-sdk-112)).
- **Entities from parts can fire arcs and lose a component (SDK 112).** A part adds `ArcWeaponComponentData` to a base whose
  network type has none, and `HF_PART_NONE` leaves one of the base's components out
  ([parts](docs/modding/enemies.md#an-entity-from-parts)).
- **Long vehicles turn on uneven ground (SDK 110).** A mover on legs or wheels can push its turn with its grip on a long lever
  (`walk.turn_lever`), so it no longer sits fast in dips ([movers](docs/modding/movers.md)).
- **Upstream HellForge up to 21 December.** This version has upstream's `dev` branch up to #675. Upstream's SDK 22 and 23
  calls (#600, #601) are this HellForge's own, under the names and SDK numbers they already had here. Its new
  `HfProjectile.title` and `provider_...` calls (#617) are SDK 104.
- **A stratagem's models load only when it is picked (SDK 108).** A mod's stratagem can bring packages of its own. The game
  loads them before a mission in which a player of the squad has it, and lets them go after it
  ([packages](docs/modding/runtime.md#load-a-stratagems-models-only-when-picked)).
- **A mod's own sounds can be heard (SDK 111).** `sounds` takes a game mixer nested under another. Before, it took only root
  mixers, which the game keeps silent ([sounds](docs/modding/data.md)).
- **A mod weapon's model loads only when it is shown or picked (SDK 109).** Its package loads together with the package of the
  weapon it copies ([packages](docs/modding/runtime.md#load-a-weapons-model-only-when-picked)). A session takes 1024 packages of its
  mods, not 64.
- **Vehicles stand on a moving vehicle (SDK 107).** A mod can give a carrier decks. Planes, helicopters and hover vehicles
  stay on them while it drives, turns and leans, take off from them and land on them ([decks](docs/modding/decks.md)).
- **Heavy walkers crush small buildings (SDK 106).** A mod can give a walker's feet a demolition force, as the game's own giants
  have. The feet then go through what that force destroys, and destroy it. Rocks, terrain, bunkers and objectives still stop it
  ([legs](docs/modding/legs.md#feet-that-crush-sdk-106)).
- **Walk on while a mod's screen is open.** A screen with `HF_SCREEN_WALK` takes the mouse, but W A S D and left Shift still move
  the Helldiver ([overlay](docs/modding/overlay.md)).
- **A walker rocks back as its gun fires (SDK 105).** A mod can push a walker's body over its planted feet, and the knees bend
  for it ([legs](docs/modding/legs.md)).
- **A walker's leg breaks off (SDK 103).** A mod can break a leg at the knee or at the hip, whichever half took more damage.
  The part falls beside the walker, lies there a while and sinks into the ground, and the stump stays
  ([legs](docs/modding/legs.md#a-leg-that-breaks-off-sdk-103)).
- **A walker rides on its feet (SDK 102).** Its body can follow the mean height of the ground under its feet, so a rock under
  one foot no longer throws it up, and planted feet stay on their spot
  ([legs](docs/modding/legs.md#a-body-that-rides-on-its-feet-sdk-102)).
- **A walker's feet find the ground (SDK 101).** Each foot can stand on the terrain or rock under it, and the body can hold
  itself upright on uneven ground ([legs](docs/modding/legs.md#feet-on-the-ground-sdk-101)).
- **Poses in time for the picture (SDK 100).** Mods can pose Helldivers, vehicles and suits just before the game draws them,
  in a fixed order, so parts no longer trail a frame behind ([posing joints](docs/modding/world.md#posing-joints)).
- **A walker's lost leg looks lost (SDK 99).** A mod can say how high and how far out a lost leg hangs, and it rises there in
  half a second instead of at once ([legs](docs/modding/legs.md)).
- **Suits and backpacks that move with the body (SDK 98).** A backpack's parts can follow the wearer's bones, so a mod can
  build a suit from a model and a list of joints. Mods can also find every player, their bones and what they wear
  ([worn parts](docs/modding/worn.md)).
- **Damage zones that move with a part (SDK 97).** A zone can cover a whole walker leg as it steps, or follow a joint such
  as a turret's ([movers](docs/modding/mover-damage.md#zones-on-moving-parts)).
- **Setting a vehicle down with a lean (SDK 96).** A mod can spawn a vehicle leaning as the ground does, and it keeps that
  pose until it is first driven ([world calls](docs/modding/world.md#set-a-vehicle-down)).
- **Vehicle fights (SDK 87).** Guns lock on from a seat, impacts damage fliers, hovers and boats, and an AI gun holds
  its fire while a player sits at it. Broken parts can slow a vehicle, burn it or silence its guns
  ([lock-on, crashes and broken parts](docs/modding/mover-damage.md)).
- **Room for 32 behaviours.** All mods together can add 32 behaviours instead of 8
  ([content](docs/modding/content.md)).
- **Size of carried units.** `Attachable` has `keep_scale`: a unit made smaller or bigger with `Unit` `scale_min` keeps
  that size when a hellpod or Pelican delivers it ([reference](docs/sdk-reference.md#hfattachable)).
- **Walk animation speed.** `Locomotion` has `animation_speed_turn_range`, `animation_speed_straight`,
  `animation_speed_turning` and `animation_speed_max`, so the legs of a resized enemy keep pace with its movement
  ([reference](docs/sdk-reference.md#hflocomotion)).
- **Aim at pings (SDK 89).** `get_ping` gives a player's newest ping and where the pinged enemy is now
  ([world](docs/modding/world.md#where-a-player-pings)).
- **Helicopters fly themselves in (SDK 90).** With `add_fly_in`, a called-in helicopter needs no Pelican. It comes from
  400 m away and lands at the drop spot ([jets](docs/modding/jets.md#flying-in)).
- **Cargo hooks (SDK 91).** With `add_sling`, a helicopter lifts supply racks, boxes and other loads on a line and sets
  them down ([jets](docs/modding/jets.md#carrying-cargo)).
- **Treads on parts that turn (SDK 94).** A model part named `<joint>@<other>` rides the first joint with the material of
  the other, so a tank's belts can sit on pods that steer ([vehicles](docs/modding/vehicles.md#a-model-of-its-own)).
- **Drops from orbit (SDK 93).** With `add_orbital_drop`, a tank or walker needs no Pelican. It falls from 800 m, brakes
  on its rockets and lands on level ground near the beacon ([orbital drops](docs/modding/orbital-drop.md)).
- **Braced guns (SDK 93).** `HF_LEGS_CARRIES` lowers a braced walker's guns and damage zones with its body, and
  `fixed_gun_sound` plays a gun's shot for a round your mod fires. `add_legs` also takes joints by id, as `#62792650`
  ([legs](docs/modding/legs.md#sdk-83-options)).
- **Hovercraft among rocks (SDK 94).** A hover jumped up to 17 m over a rock beside it. It now stops at the top, and
  no longer drifts off while in the air. With `hover.half_width`, a long one rides over low rocks and is stopped by high
  ones; caught on one, it tips down to the ground instead of hanging level in the air
  ([movers](docs/modding/movers.md#hover-vehicles)).
- **Soft parts on armoured vehicles (SDK 95).** Rounds that a vehicle's armour stops can break a damage zone with an
  `armor` of its own ([movers](docs/modding/movers.md#damage-zones)). `damage_penetration` gives the armour penetration
  as a number; it gave a float's bits.
- **Empty hovercraft set down (SDK 92).** With `hover.rest_height`, a skirted craft's lift fan runs down once nobody
  drives it, and friction holds it on slopes. Before, one could slide away ([movers](docs/modding/movers.md#hover-vehicles)).
  A craft on skids can rest right on the ground (0.02 m), and a stiff hover no longer flips below 23 FPS.
- **Ejecting (SDK 88).** `mover_eject` throws a rider out of a craft with its speed and brings them down on a parachute
  ([jets](docs/modding/jets.md#ejecting)).
- **Past the mission border (SDK 88).** `mover_border` gives a mover's riders more time past the border, and
  `border_state` gives the seconds left ([jets](docs/modding/jets.md#past-the-mission-border)).
- **A passenger's firing arc (SDK 88).** `mover_seat_arc` lets a passenger's own weapon fire only inside an arc of the
  craft, and `seat_arc_state` tells a HUD when it holds fire
  ([passenger's arc](docs/modding/mover-damage.md#a-passengers-firing-arc-sdk-88)).
- **A gunner's camera (SDK 88).** `HfMoverDef.camera.seats` moves the camera in other seats than the driver's
  ([movers](docs/modding/movers.md#the-drivers-camera-sdk-64)).
- **Jets (SDK 86).** Planes fly up to 200 m/s, take off from a launch sled (`plane.launch`) and hover on swivelling
  nozzles (`plane.vtol`, `mover_nozzles`). `mover_nose` snaps the nose off the flight path. `mover_thrust` takes planes
  and hovers, and `mover_speed` slows one craft ([jets](docs/modding/jets.md)).
- **A launch sled finds its own way out.** A Pelican sets a plane down facing any way, sometimes at a rock. Its sled now
  turns it to the longest clear line first, and the booster waits until it is up on its rail
  ([jets](docs/modding/jets.md#launch-sled)).
- **Tanks come to rest on rocks.** A long tracked vehicle rocked for as long as it stood on boulders. It now settles for
  3.5 seconds and keeps that pose until it is driven, or until the ground under it is gone
- **A load destroyed on its line no longer crashes the game.** The helicopter's sling lets it go
  ([jets](docs/modding/jets.md#carrying-cargo)).
- **Gun kick and spread (SDK 86).** `recoil_impulse` rocks a light body with each round, and `fixed_gun_spread` changes
  a gun's cone while it plays ([movers](docs/modding/movers.md#fixed-weapons)).
- **Thrust per craft (SDK 85).** `mover_thrust` sets one helicopter's share of its `thrust_max`, so a craft that lost
  engines is weaker on its own ([movers](docs/modding/movers.md#helicopters-and-planes)).
- **Leg options (SDK 83).** For spider walkers, `add_legs` takes coxa and chained joints, an x-forward body, standing
  and folded feet (`HF_LEGS_FOLD`), a second gait by speed and a rising body ([legs](docs/modding/legs.md#sdk-83-options)).
  Movers take 256 units at once (was 64).
- **Closed seats (SDK 82).** `mover_closed_seats` keeps a mover's seats out of the switch-seat key, such as seats an FRV
  copy's data can't remove ([movers](docs/modding/movers.md#closed-seats-sdk-82)).
- **Seeking missiles (SDK 81).** `guidance_points`, `seeking_target`, `homing_target`, `launch_seeking` and
  `HF_HOMING_AIM_GUIDANCE` let a mod aim guided rounds at the game's lock points
  ([world](docs/modding/world.md#seeking-missiles)).
- **Fixed-gun magazines and fire sounds (SDK 80).** `magazine` and `reload` give a fixed gun magazine changes, and its
  fire sounds come from Wwise events or another weapon's (`sounds_of`), each shot's with the game's `CyclingTime`
  ([movers](docs/modding/movers.md#magazines-and-fire-sounds-sdk-80)).
- **Movers on AI bodies, walk.lateral, shield_set (SDK 79).** A mover owns an AI body's motion and drives its walk
  animation ([movers](docs/modding/movers.md#an-ai-body-sdk-79)); `shield_set` turns a wall on or off
  ([world](docs/modding/world.md#shields-on-and-off)).
- **entities.tsv.** Every entity's component list in the session's log folder, beside `arsenal.tsv`
  ([debugging](docs/modding/debugging.md)).
- **Spawn an entity (SDK 77).** `entity_spawn` spawns one entity of a loaded resource at a point, on the host
  ([world](docs/modding/world.md#spawn-an-entity)).
- **A hit's armour penetration (SDK 76).** `damage_penetration` in a damage callback
  ([runtime](docs/modding/runtime.md)).
- **End an entity (SDK 75).** `entity_remove` ends a spawned entity now, on the host
  ([world](docs/modding/world.md#end-an-entity)).
- **Interact zones on and off (SDK 74).** `Interactable` `zone<N>_enabled` turns a zone on at spawn, and
  `InteractZoneSet` with `hf_global_InteractableManager` turns it on or off live, for a rack copied from a resupply pod
  ([world](docs/modding/world.md#supply-racks)).
- **Need supplies reaches mods (SDK 73).** The comms wheel's Need supplies raises `hf_on_order` with
  `HF_ORDER_SUPPLY` on every machine ([AI](docs/modding/ai.md#hear-the-wheels-orders)). The first pick of each other
  wheel line is logged with its id.
- **Transport Pelicans fly over their own cargo.** A behaviour based on the transport Pelican puts its cargo on its
  flight's ignore list, so cargo with solid walls (`player_blocker` actors) no longer pushes it up and away from the
  beacon. The log says so once per drop.
- **A removed transport Pelican leaves no downwash behind.** `HF_DEPART_REMOVE` takes the Pelican away through its own
  destroy stage, which stops its downwash effect first.
- **Guard Dog drones in the content header.** `HF_ENTITY_AXAR23_GUARD_DOG_DRONE` and the Rover, Hot Dog and Dog Breath
  drones name the flying entities, which carry the Health records; the plain names stay the backpacks.
- **Models carry lights; walkers fly low (SDK 72).** A glTF node's `KHR_lights_punctual` light becomes a unit light on
  its joint ([models](docs/modding/models.md#lights-sdk-72)). `HfMoverDef.ride` and `mover_height` hold a walker's root
  over its ground, for drones ([movers](docs/modding/movers.md#ride-height-sdk-72)).

- **Walkers' legs walk (SDK 68).** `add_legs` poses a mover's leg joints from its movement: a gait of any leg
  count, a two-bone knee, the body's bob, a brace pose and lost legs ([movers](docs/modding/legs.md#legs-sdk-68)).

- **Lock a gun, change its rate, hold a vehicle still (SDK 66).** `fixed_gun_lock`, `fixed_gun_rate` and `mover_hold`:
  a gun that fires only when braced, a rate that follows power, or a walker that stands still while anchored
  ([movers](docs/modding/movers.md)).

- **Hover bikes (SDK 67).** `hover.nose_follow` tips a `mouse_steer` hover's nose toward the crosshair, so its fixed
  gun aims up and down. `mouse_steer` 2 drives with held W/S, A/D strafing, and `fixed_gun_set_rounds` feeds a gun
  from a battery ([movers](docs/modding/movers.md#mouse-steering)).
- **Helicopters fly by their nose (SDK 64).** `heli.mouse_pitch` `HF_HELI_PITCH_NOSE` points a `mouse_steer`
  helicopter's nose at the crosshair, and its tilted rotor flies it that way, as a cyclic does. A `level_zone` around
  level hovers ([movers](docs/modding/movers.md#mouse-steering)).
- **A big vehicle's driver camera (SDK 64).** `HfMoverDef.camera` moves the driver's camera further back and up, so
  the driver of a craft bigger than the FRV no longer looks out from inside its hull ([movers](docs/modding/movers.md#the-drivers-camera-sdk-64)).
- **Turn a unit's animation off (SDK 64).** `UnitDisableAnimationStateMachine` and `UnitEnableAnimationStateMachine`
  by name: with a vehicle copy's state machine off, its clips no longer set a posed bone back on some frames
  ([sdk reference](docs/sdk-reference.md#unitdisableanimationstatemachine)).
- **Mouse-steered craft aim at the crosshair's point.** They steer the nose at the first thing under the crosshair,
  not along the camera's direction a few metres off. A plane allows for its wing's angle of attack and the point's
  drift, so its fixed guns land on the point instead of trailing or riding over it ([movers](docs/modding/movers.md#mouse-steering)).
- **Planes climb out gently.** Just off its gear, under `landing_speed`, a plane pulls at most 1.15 g, as a real
  rotation does ([movers](docs/modding/movers.md#helicopters-and-planes)).
- **Stop events and charge sounds (SDK 65).** A data spec's `sounds` give every sound a `<event>_stop` event, and a sound's
  `stops` lists sounds its event ends first. WeaponHeat names the wind-up sounds (`charge_start_audio_event`,
  `charge_complete_audio_event`, `charge_release_audio_event`, `charge_drained_audio_event`, `audio_node`), traced in
  the game's heat step, so a weapon with a longer charge can have a charge sound that lasts.
- **A gun for one seat (SDK 64).** `HF_MOVE_GAME` puts fixed guns on a vehicle the game drives, and
  `HfFixedGunDef.game_seat` gives one game seat its own camera-aimed gun ([movers](docs/modding/movers.md#a-gun-for-one-game-seat-on-a-vanilla-vehicle-sdk-64)).
- **Two guns, two mouse buttons (SDK 63).** `HfTurretDef.trigger` puts a turret on a host's gunner left or right
  mouse button, so one seat fires two guns as the TD-110 Maelstrom does ([turrets](docs/modding/turrets.md#two-guns-two-buttons)).
- **Every vehicle value in one compact `HfMoverDef` (SDK 62).** `add_mover`'s definition is now shared blocks
  (`body`, `drive`, `turn`, `ground`, `control`, `sounds`) and one block for the vehicle's type (`plane`, `heli`,
  `hover`, `boat`, or `wheels`) ([movers](docs/modding/movers.md#describe-how-it-moves)).
  - Values HellForge fixed in code are fields now. A plane has take-off and landing speeds and runs, wheel and air
    brakes, climb angle, wing load limits and glide. A helicopter has its blade spool time.
  - Fliers flown by nobody come down after `control.auto_land_s` at `control.land_rate`. A plane comes in at its
    landing speed and brakes to a stop. A lift craft is a helicopter with `body.buoyancy`.
  - A walker's or driver's body settles onto the ground's tilt at `body.stiffness` and `body.damping`.
  - Unset fields default from the vehicle's other values: a plane needs only top speed, stall speed and its two runs.
  - Clean break: an older `HfMoverDef` is refused, so movers must be rebuilt against SDK 62's header.
- **Planes fly on their wings.** A plane no longer climbs to `hover.height` by itself after take-off. The pilot rolls,
  pulls up and flies: lift grows with airspeed squared, the mouse sets a climb or dive of up to 30°, climbs cost speed
  and dives gain it ([movers](docs/modding/movers.md#helicopters-and-planes)).
- **Fliers turn with their own inertia (SDK 61).** `HfMoverDef.unit_inertia` takes a craft's chassis unit inertia from
  its physics data (`VRD` words 12-14), and HellForge turns and rights it about its own axes with it. The guess from
  its spin is gone: the game's spin damping could push it 100 times too high, and a light helicopter shook apart
  ([movers](docs/modding/movers.md#helicopters-and-planes)).
- **Mouse steering keeps its aim.** While a `mouse_steer` craft is flown here, the game's vehicle camera centering is
  held off, so the camera no longer swings back behind the craft a second after each mouse move
  ([movers](docs/modding/movers.md#mouse-steering)).
- **Wheeled vehicles on the game's physics (SDK 60).** `HF_MOVE_WHEELS` drives a vehicle copy with the game's own
  wheels, tyres and gearbox. HellForge adds the seat's or a mod's inputs, speed governors, a steering cut under
  `wheels.corner_g` and live tyre values, front and rear apart ([movers](docs/modding/movers.md#wheeled-vehicles)).
- **Skirted hovercraft (SDK 59).** `HfMoverDef.side_grip` caps a hover's sideways grip so it slides, `vent_tilt`
  lifts it square to its hull and vents the cushion past that tilt, and `turn_rate_top` slows its turn at speed
  ([movers](docs/modding/movers.md#hover-vehicles)). A hover with no reverse no longer creeps on at 0.3 m/s while
  braking.
- **Item picks, and find_entities by type and faction (SDK 58).**
  - `item_pick` and `set_item_pick` pick for any item. A pack's or emplacement's card takes a paint, and an item the
    game keeps no picks for gets a local entry ([patterns](docs/modding/patterns.md#picks-on-any-item)).
  - `HfFind` gains `resource` and `faction` filters, and answers carry their side ([world](docs/modding/world.md)).
  - The older calls stay as they were.
- **Lists of armour, helmets and capes (SDK 57).** `HF_LIST_ARMORY_ARMOUR` takes the list rules, filters and bands
  the weapon grids do. `#` matches the armour's weight class and `@` its passive ([lists](docs/modding/lists.md)).
- **The Armory stops reloading items you already looked at.** The new `armory-hold` performance fix keeps the preview's item packages loaded for the ship visit ([performance fixes](docs/performance.md#armory-hold)). The bundled Vanilla Plus Megapack's Armory Preview Cache keeps its leases between Armory visits on the ship. It holds up to 512, leaves room in the reference map for a mission, and now leases mod items too.
- **Gun turrets and spin-up for fliers' fixed guns, and a flier's thrust (SDK 56).** `HfFixedGunDef.spool` gives a
  rotary gun its spin-up. `aim` `HF_GUN_AIM_VIEW` makes it a chin turret that follows the firing seat's camera within
  an arc, a joiner's included. `mover_state` gives a flier's `thrust` and `vertical_speed`, so a mod can animate rotors
  or wings with them on every machine.
- **Weapon paints without code.** A mod lists its paints under `paints` in `hellforge-data.json`: a base paint, a
  colour table edit and camo shapes by name. HellForge builds the colour tables and adds the paints, so a paint mod
  needs no C.
- **Status effect looks on carried pieces.** An enemy's mount slots, such as an Automaton's gun, show its effect
  level too, from look rows for the carried unit.
- **Stealth for mods (SDK 55).** `set_visibility` scales how far enemy eyes see one entity, such as a quiet vehicle
  and its riders. It is a local write on the game thread, and HellForge puts the game's value back when the mod is
  taken out.
- **Tune mods' values live in the editor (SDK 54).** The editor's new MOD VALUES tab (F8) lists every mod's options, a
  page per mod, as sliders, toggles and choices. `HF_OPTION_EDITOR_ONLY` keeps a tuning row out of OPTIONS > MODS.
  `option_info` lists any mod's options and `apply_option` sets one as the player would.
- **Movers, turrets and status effects change live (SDK 54).** Calling `add_mover`, `add_turret` or
  `add_status_effect` again on the game thread replaces the definition. Units keep their state and entities their
  meters, and the mod's log says what changed.
- **Fixed guns fire for any player, and from more than one seat (SDK 53).** A joiner in a gun's seat now fires it
  (the host fires the shot). `HfFixedGunDef.fallback_seats` lists more seats in priority order: the highest one taken
  fires the gun, so a driver can fire it alone and a gunner who climbs in takes it over.
- **Modpacks: a mod installed under one pack starts off in the others.** A new testing mod no longer turns on in a
  gaming pack.
- Mods can use `InteractableComponentData` and `InteractableMinigameComponentData` by name for entity parts,
  owned records and prompt or minigame edits.
- **Mod screens draw Chinese, Japanese and Korean text.** These characters came out as `?` before. The overlay now takes
  them from a Windows font (Microsoft YaHei, or JhengHei on Traditional Chinese Windows) the first time a screen draws
  them (#634).
- **Skip incompatible Lua mods.** The default-on Experimental setting skips confirmed Lua runtime mismatches for the
  current launch without changing the Mods page switches. Check Console or the mod's row to see why it was skipped.
  Moving a declared Lua dependency for launch does not prevent unrelated live mod changes (#628, #664).
- **The in-game editor's key can be changed.** It is still F8. On the editor's SETTINGS tab, click "Key that opens and
  closes the editor" and press the key you want, or Escape to keep yours. RESET TO F8 puts F8 back. The game no longer
  gets the key you pick (#592).
- **Edit mod settings in F8 (#617, #662).** Find them on the item page or under Mods for settings without a page.
  Mods groups fields by item and can restore one field or all changes to that item for the selected mod.
  Apply and Discard work across pending edits. Revert All includes mod fields outside the selected page.
- **Edit copied projectile stats in F8 (#618, #662).** The changes stay on the copy. Local Stats follows copies and
  named projectile, damage and explosion choices even if their numeric IDs change. Refused live edits leave the previous save intact.
  F8 restores a saved named weapon swap after the weapon data loads.
- **Item presets in the F8 editor (#610, #662).** Save and reuse applied stat edits for individual items without replacing
  your other items' settings. A locked item no longer interrupts the sandbox transfer of other items.
  Preset search ignores case, including in accented names.
- **F8 mission and operation settings (#620).** Set Sandbox mission rewards, including objective XP, by faction,
  mission type and difficulty; set operation bonuses by faction and difficulty and Pelican call-in delay per mission.
- **Super Earth is playable.** Its seven mega cities now offer missions at every difficulty, as in the live war's
  Battle for Super Earth. Super Earth stays Super Earth's: an enemy attacks it. In All planets open the Illuminate
  attack. In Custom planets you can give Super Earth any enemy, with that enemy's subfactions and surges, like any
  other planet. The HellForge war and the live war stay as their servers send them.
- **Mods can add boosters (SDK 84; upstream SDK 21).** `add_booster` puts a booster of the mod's own in the loadout's booster picker,
  with its own name, description and icon. Its effect is the mod's code (`booster_active` says when the mission has it)
  or its base booster's. All mods share 10 boosters. `examples/mods/booster-example` adds two
  ([boosters](docs/modding/boosters.md)).
- **The launcher can show other languages (#603).** Settings > LAUNCHER LANGUAGE picks one, or Auto follows Windows'
  display language. A language needs a word list, in the same format as the in-game editor's; none ships yet
  ([launcher-translations.md](docs/launcher-translations.md)).

- **Mods' warbonds can sell Forge Credits.** An item `{ "forgeCredits": 100, "cost": 25 }` in
  `hellforge-warbonds.json` gives 50, 100 or 300 Forge Credits, bought once, as the game's own warbonds give Super
  Credits. The Warbond Example's Forge Armory sells 100 ([warbonds](docs/modding/warbonds.md#items)).
- **More fields players asked for in the in-game editor (#638).**
  - Every round and projectile page has its Caliber, which with the drag sets how fast the air slows it.
  - Every explosion has Fire left behind: the G/40-K Melta Mine's flame pillar is its Small fire, and None puts it out.
  - The impact grenades, the G/40-K Melta Mine, the TM-1 Lure Mine, the TED-63 Dynamite and the MS-11 Solo Silo's
    missile have their Explosion delay, and the G/SH-39 Shield its Device duration.
  - Every vehicle, the TD-220 Bastion and TD-110 Maelstrom too, has a Damage multiplier and a Damage over time
    multiplier for its whole body and each damage zone: Critical, Normal, Reduced, Symbolic or None.
  - The R-2 Amendment, R-2124 Constitution and SG-97 Sweeper have a Bayonet (when fitted) melee section: its hit
    volume, which sets its reach, and its damage.
- **Three more editor fields from the feature requests (#640).**
  - The Helldiver page has Starting stims and Maximum stims, beside Stims from supply.
  - Every flamethrower has a Spool-up time, how long the trigger is held before the flames come out. That includes
    the TX-41 Sterilizer, the Flame Sentry, the Stoker's underbarrel, the guard dogs, the Lumberer, the FRV and the
    G-142 Pyrotech.
  - The Orbital Airburst Strike and Eagle Cluster Bomb have their Shrapnel count and Shrapnel cone. Every explosion
    that shows a shrapnel count has its Shrapnel cone too.
- **Search, filters, bulk actions and presets on the Mods page.** Search by name or id, and show only mods that are on,
  off or of one kind. Tick several mods, or Ctrl- and Shift-click rows, to enable, disable or remove them at once.
  Presets save which mods are on and their order under a name. Switching to one shows what changes first, and never
  installs or deletes a mod. Export list... writes your mods to a file a friend imports as a preset
  ([presets](docs/mods.md#presets-and-mod-lists)) (#633).

### Changed

- **Updating a big mod builds only what changed.** HellForge keeps the data packages a new version left as they were, and no
  longer reads every file of a folder mod again at each start ([packages](docs/modding/data.md#packages-of-your-own)).
- **Large models take less video memory.** HellForge writes vertices that a model's meshes have in common only once. Most
  models on the M-102 FRV take about half, and look the same.
- **A plane's wings share their load.** A banked turn now takes its part of `plane.pull_up`, and near `stall_speed` a
  steep bank turns less ([jets](docs/modding/jets.md#speed-and-load)).
- **A turret gun's recoil pushes against its bore.** `recoil` of an `HF_GUN_AIM_VIEW` gun pushed along the nose, also
  when it fired sideways ([movers](docs/modding/movers.md#fixed-weapons)).

- **Walkers and drivers turn with their own yaw inertia.** A body-driven walker or driver now turns with
  `body.unit_inertia`'s yaw, as a hover does, so a heavy walker no longer needs a made-up value to turn at the right
  speed ([movers](docs/modding/movers.md#helicopters-and-planes)).

- **`find_enemies` and `find_entities` work on the ship.** They listed nothing outside a mission, so a test in the
  ship's dev room found no targets ([sdk reference](docs/sdk-reference.md)).

- **Submarines, rails and the drivetrain modes are gone (SDK 62).** `HF_MOVE_SUB`, `HF_MOVE_RAIL` and `add_rail` are
  removed (`add_rail` now always answers 0), and `HF_MOVE_DRIVE_FWD`, `_RWD` and `_4WD` are `HF_MOVE_DRIVE` with
  `ground.drivetrain` ([movers](docs/modding/movers.md#drivetrains-and-your-own-drive-code)).

- **Movers take up to 5,000 t.** `add_mover` accepts a `body.mass` up to 5,000,000 kg, so airships, super-heavy tanks
  and other large craft fit.
- **Tracked movers skid-steer and run on engine power (SDK 63).** A `tracks` block (`tread`, `contact`,
  `side_friction`, `power`, `rolling`) makes a tracked vehicle's turn cost what slewing its tracks costs, and lets slopes
  and turns slow it down on its engine's power ([movers](docs/modding/movers.md#tracked-vehicles)). Without the block,
  tracks drive as before.
- **Tank bodies.** A tank copy's unit takes a mod's own model: HellForge now writes the tanks' packed bone weights and
  replaces their flagged render meshes (it used to refuse them, or change only the shadow).
- **Turrets in parts.** A part on a gun's `traverse` now turns with the turret only: HellForge points a bone slot the
  mod's parts leave unused at the joint, where the gun's meshes bound only its elevation and barrels.
  Only a joint no mesh group reaches is pointed at this way, so a part on a tank's track parent keeps the tread's
  material. A part may name its joint by hash (`o #9dee49c0`), as `joints` does.
- **Moved pivots.** A joint given `"clips": true` moves in the base's clips too, so a tank gun can pitch about a
  trunnion of its own. See [vehicles](docs/modding/vehicles.md#moving-seats-and-joints).
- **Long movers climb hills.** The wall check ahead of a walker, driver or tracked mover rises at its `ground.max_slope`,
  so a vehicle with a long `ground.reach` no longer takes a gentle hill for a wall.
- **Faster start: hooks go in together.** HellForge queues the hooks placed after the mods' set-up and puts them in at
  most once a second, under one thread freeze each. A load event's hooks go in once its handlers are done. A game-thread
  callback's hooks go in when that update's callbacks are done. Hooks outside `game.dll` go in at once. Each hook used to
  freeze every thread, about 5 s of each start. `modloader.log` times every freeze and says why it came.
- **Each session logs how long its start-up steps take.** `timings.txt` in the session's log folder has HellForge's
  steps up to the game's launch; `cli-output.txt` has the mod staging steps' lines (`timing:`).
- **Sessions start about 17 s sooner.** The in-game editor's catalogue is built only when HellForge changed or its
  files did (`editor-catalog.stamp`), not before every session.
- **A package timeline for slow loads.** `package-timeline.tsv` in the session's log folder has when each game package
  appears, finishes loading and goes; `modloader.log` names each load's slowest packages.
- **Linux setup adds HellForge to the app menu, with an icon.** It writes
  `~/.local/share/applications/hellforge.desktop` and `~/.local/share/icons/hicolor/512x512/apps/hellforge.png` (#623).
- **GameGuard's leftover files are removed.** HellForge never runs GameGuard, and the live game uses Easy Anti-Cheat.
  The launcher now deletes GameGuard's files from your game copy (an early version copied them), from a Steam download of the game
  setup kept, and from Steam's own HELLDIVERS 2 when that runs Easy Anti-Cheat. A Steam game of another build keeps
  them. The launcher's log lists what it removed (#593). This fork cleans only its own copy; Steam's folders are never touched.
- **The bundled Megapack has the changes of its 0.2.8 (#595).** It checks game objects and menu pages again before it
  edits them, and its keyboard-only overflow bindings open with F13, since other mods use upstream's F4. Lua menus for
  it are a separate, optional download that comes with the launcher.
- **The bundled Vanilla Plus is now CowboyBingus's Vanilla Plus Megapack.** It is 25 small mods in one, each switched
  on or off on the MODS tab of the escape menu, and it comes on. Vanilla Plus's three fixes are three of them. An update
  moves the old Vanilla Plus, and any Megapack copy you added yourself, to `mods-retired`. Your Megapack settings stay.
  Its mods:
  - Fixes: Better Stratagem Bounce, Hellpod Steering Unlocked, Reinforcement Beacons Fixed, Consistent Vaulting,
    Shallow Water Diving, Flame Damage Fixed, Enemy Collision Synchronized.
  - Weapons and gear: Arc Thrower Revamped, Sentry Aim Retention, Laser Sentry Cooldown, Sticky Grenade Handles,
    Foliage Pass-Through, Controllable Hover Pack, Holster Your Shield, Hellpod Drop Hold.
  - The ship and menus: Ship Station Hotkeys, Mod Options Menu, Mod Bindings Menu, Clickable Scrollbars, Armory
    Preview Cache, Match Your Colors, Better Lobby Management, Stratagem Hero Expanded, Sound Systems Rebalanced.
  - Know Your Constellation can draw forecasts on the war table and briefing, without an additional loader (#595).
- **Up to 256 packages.** HellForge holds up to 256 packages a session instead of 64, so mods with many packages are
  no longer refused while the game has room. Friends' packages leave 64 of them for your own (#597).

### Fixed

- **A row a mod copied (`copy_row`) gets its own values back when the mod is taken out while the game runs.** They stayed
  until the next session.
- **Two programs that save a setting at the same moment no longer undo each other.** The app, the launcher and the CLI
  now wait for one another, and a crash or power cut leaves the old file or the new one, never half.
- **Walkers move and stand better.** A sidestep works at high frame rates, a tilting one no longer flips at low ones, and a
  held one brakes even when its mod drives it. AI walkers go round vehicles that players drive.
- **Walkers whose model has x forward** look for the way past an obstacle, fall over and are pushed on the right side.
- **A helicopter or plane whose pilot's game hands it over in the air** flies on instead of falling.
- **A pilot who lets go of the keys** no longer makes a helicopter land by itself.
- **Hovers, boats, helicopters and planes moved by another player's game** say so in `mover_state` and refuse inputs there.
- **A slowed mover** is slower backward and sideways too, wheels, boats and helicopters among them.
- **Fixed guns and damage zones added later** start full on units that are already out.
- **A mod taken out while the game runs** takes its decks, firing arcs, border times and supply racks with it.
- **What other players' games send is now checked before it is used.** Shared stat changes must name a stat HellForge
  knows, with a value it can hold. Only a craft's pilot or owner can steer, fire or move it on your machine, and only a
  player's own game gives orders in their name. A host's mission reward is limited to one very good mission's worth.
- **A mod in a sandboxed game can no longer read your saved Steam sign-in**, which the asset kit keeps for its fetches
  (Windows).
- **Adding a mod that runs code says so first.** Add mods shows when a mod runs its own code, or carries data HellForge
  cannot check, and adds it once you confirm.
- **Nothing in the game can turn on Play with strangers or co-op over Steam relays by itself.** You do that in the
  launcher, which a running session follows.
- **A mod can no longer fill your drive.** Zips and asset recipes have a size limit, and a mod from a host is checked
  before its files are rebuilt.
- **A mod is always built with HellForge's own compiler**, never with one the mod brings, and only from the files friends
  compare it by.
- **Save logs leaves the crash dump out**, since it holds the game's memory. Save crash report still offers it.
- **Sync Inventory's temporary certificate is valid for the game's server only.**
- **A walker's foot no longer hangs in the air for a moment as it steps down a steep drop**: its body now comes down
  quickly when a foot can't reach the ground.
- **A helicopter that lands with cargo on its line no longer destroys it.** The load goes aside, and the craft comes
  down beside it.
- **AI-driven mod walkers no longer stand inside each other**: they move apart, go round one another and stop beside
  one already at the spot ([movers](docs/modding/movers.md)).
- **A mod walker's empty support hellpod is removed** once the walker has stepped off, instead of staying as an open
  hole.

- **A mod's seeking missiles do damage** (`launch_seeking`). They flew to the target and passed through it, because the
  game's gun gives each missile the round it hits with and HellForge did not (B/MM-12 Quiver).
- A hang of the game's renderer: the screen stood still when several threads ran out of room for graphics uploads at once (seen when a very large model appeared).
- **Steam's game recording keeps the game's sound.** With multiplayer on, HellForge joined Steam as Helldivers 2 before the
  game did, and on many starts Steam then recorded the whole run without sound. It now joins after the game has logged in.
- **Many mods together no longer leave some of them switched off.** All mods shared room for 256 event callbacks, and packs that
  register one for each item filled it, so mods loaded last by name were refused and did not start. There is no limit now.
- **A walker no longer stands for good beside a low rock.** A rock in the way of the feet on one side stopped it until the
  driver backed off. It now steps sideways round it while the driver keeps going ([legs](docs/modding/legs.md#walls-and-tall-rocks)).
- **Fewer crashes in the NVIDIA driver at startup.** The in-game editor made a hidden swap chain while the game was
  already drawing, which could crash `nvwgf2umx.dll` 15 to 20 s after the start. It now uses what the overlay host found.
- **The game no longer dies while a Helldiver drops in when a mod's unit joins at that moment.** A unit that a mod posed for the first
  time in `on_pose` was missing from the engine's table of the frame's changes, and the engine read past its end. HellForge now
  adds it.
- **Walker legs no longer flicker or part from their pistons.** HellForge set a walker's legs once more after the mod had corrected
  them, so a frame held two poses of the leg and either was drawn ([legs](docs/modding/legs.md)).
- **The game no longer dies seconds after some starts.** Windows could map `game.dll` across a 4 GB boundary, which its copy
  protection can't handle. HellForge now keeps it off them ([crash guards](docs/crash-guards.md)).
- **A walker's feet no longer slide as it sets off.** When it had stopped with a foot part way through a step, that foot was carried
  along on the ground as it walked on. Now the foot stands where it came to rest and lifts from there.
- **A walker's feet lift straight up after a sprint.** They were carried along close over the ground, which looked like dragging. On uneven
  ground its sinking body also took them down again as they lifted.
- **A walker's planted feet stay put on rocks.** A foot slid as the body leaned or rose over it, and one that had stepped round a
  rock was dragged up to 1 m when the turn flipped. Now each stays on its spot, and a leg about to be dragged lifts at once.
- **Mods can add more one-way shield walls.** The game's table for them (the SH-51's wall) had room for one mod wall; every
  further one was left out (`component 194's table is full`). It now holds seven of them.
- **Mod weapons that load when picked have their base's sounds again.** The package of the gun a weapon copies was never
  loaded with it, so its shot was silent unless someone carried that gun (`set_weapon_package`).
- **Long vehicles no longer slow down in a turn over rocks.** A mover with `walk.turn_lever` turned at a fraction of its rate
  while the ground held it. It now pushes ahead of what the ground takes, up to its grip.
- **Walkers with many legs no longer drag their feet when a turn flips.** With eight legs, no late leg could lift out of turn. Now
  one more than the gait's own may ([legs](docs/modding/legs.md)).
- **Big walkers no longer stop for good on uneven ground.** A walker with feet far apart took ground just past a foot's reach for
  a cliff, stopped, and could go neither on nor back, with a foot in the air. Now it comes down and leans for that ground. It still
  stops at walls and cliffs ([legs](docs/modding/legs.md#walls-and-tall-rocks)).
- **Mods can bring up to 64 vehicles, walkers and sentries that HellForge moves.** `add_mover` refused every one past 32, all mods
  together. The room for their fixed guns grows with it to 512, for damage zones to 1024.
- **Models and textures too large for the game are refused.** A vertex buffer, index buffer or texture over 128 MiB
  crashed the game at the start. HellForge now leaves that mod's data out and names the file
  ([limits](docs/modding/models.md#limits)).
- **Only the one in the seat drives.** A Helldiver standing on or beside a vehicle, within 1.6 m of the driver's seat, counted as
  its driver: the engine started, and a helicopter or plane followed their view and keys. Its guns also counted anyone within
  1.2 m of their seat. Both now ask the game who sits where.
- **A crash as a mission ends.** With a walker such as the Jericho still standing, the game could crash when it left the mission's
  scene. HellForge moved the walker's joints in the scene the game had just changed to, which does not have it. It now leaves
  units of another scene alone, also when a mod asks for them.
- **Units that come by hellpod start moving at once.** Walkers, tracked units and walking mines stood still for a minute after
  landing. HellForge took their hellpod for a Pelican that still carries them. It now waits for Pelicans only.
- **Calling some modded units crashed the host.** A unit that adds health to a game type without it (such as the Scuttler
  mines and the Packhound) needs starting values of its own. HellForge looked for memory near the game's, and found none once
  the game had filled it. They now go in the game's own list, which grows. A unit that can't get them is refused at load.
- **Searching the stratagem picker.** A mod's search box and filter work on the stratagem picker again. HellForge took its own
  change to the picker's code for another game build's and left the picker's list alone. Five more game functions that
  HellForge changes are no longer refused to mods for the same reason.
- **A walker no longer climbs buildings.** Its feet took a low roof for ground and its body leaned with it. Now they step round
  what is too tall for a leg, and at a wall, a building or a deep drop it stops, level
  ([legs](docs/modding/legs.md#walls-and-tall-rocks)).
- **A walker turns on beside a boulder.** With a tall rock or a drop in the way of one foot it refused to turn that way. It now
  steps aside and turns on ([legs](docs/modding/legs.md#walls-and-tall-rocks)).
- **Walkers walk round trees and containers.** Whatever could be destroyed was air to a walker's feet and to units HellForge
  moves, so a foot went through a container. Only Helldivers, enemies and vehicles are passed now.
- **A walker's body stays level on steeper ground.** One that rides on its feet uses the whole reach of its legs before it leans.
- **A walker's feet no longer drag.** A foot steps sooner when a turn flips in full walk, the first short steps clear the ground,
  and a step over a rock rises before the rock. A foot left behind steps early instead of sliding, sometimes into a rock.
- **Rocks under a walker's hidden wheels don't lift it.** Their springs go slack while its feet carry it.
- **A walker's body and a wheeled mover's tyres reach the game's wheels.** HellForge looked for the engine's vehicle calls in
  the wrong module and refused them. So a walker stayed on its springs instead of its feet, a mod's tyre grip was never set,
  and a wheeled vehicle's steering was cut more at speed than meant.
- **No false "refused" for a package asked for at start.** `load_package` refused a package that only a game entity names
  when a mod asked before the entity data was loaded. It now answers that the package is still loading, and judges it once
  the data is there. With so many mod items that the game's package table had to grow, it refused such packages for the
  whole session; that is fixed too.
- **Tanks slow down uphill.** A tracked vehicle that HellForge pushes through its physics body drove up any slope at full
  speed. `tracks.power` now limits it there too, forward and backward. Level, downhill and braking stay as they were.
- **Slow tanks turn.** A tracked vehicle on a physics body stopped being helped against its tyres' sideways grip once it was
  within 2.9 degrees per second of the turn it wanted. A tank that asks for 4 barely moved. It now gets the turn it asks for
  on level ground, as far as its tracks' grip allows.
- **The view when a gunner switches seats.** On a tall vehicle whose mod moves the gunners' camera out, the view dropped
  under the hull for a moment and flew back out. In some seats it stayed there. It now stays outside.
- **Orbital drops land nearer to the beacon.** The search looked only every 6 to 8 m for a big vehicle, and one rock it met
  could rule out good places next to it. A tank could come down 20 m farther off than it had to. The search now looks every
  3 to 3.5 m and drops a place only for ground that lies under it. The log says how level the chosen place is.
- **Orbital drops keep off other vehicles.** The search for a landing place looked through vehicles and mechs, so a second
  big walker could land on the first one's deck. It now stays clear of each one, standing, wrecked or still falling.
- **Orbital drops on rough ground.** With no level place on its grid, the search now looks between the grid's places too. It
  finds a level one more often, and a less rough one otherwise.
- **Damage at the start of an orbital drop.** A tank called in from orbit lost up to 250 health before it fell, as the
  game took its sudden start for an impact. It now gets up to speed over a third of a second.
- **Sliding after an orbital drop.** Nothing held a walker or tank until it had come to rest by itself, so on uneven
  ground it could roll away for seconds after its landing. HellForge now holds it from the moment it touches down.
- **Vertical speed after an orbital drop.** `mover_state` kept a landed walker's or tank's last falling speed as its
  `vertical_speed`. It now gives the speed the vehicle has.
- **A freeze while the game starts.** Two of HellForge's threads could pause each other while both changed game code, and
  the game stopped responding for good. Now one waits for the other.
- **Vehicles set down by a mod stay there.** A walker or driver spawned with `entity_spawn` could slide for many metres
  before HellForge moved it, and a parked one crept down slopes
  ([movers](docs/modding/movers.md)).
- **Helicopters lift off level.** With `heli.mouse_pitch` nose mode, a craft flew off nose down when the view still
  pointed down from boarding. The nose now waits until the pilot moves the view
  ([mouse steering](docs/modding/movers.md#mouse-steering)).
- **Own models on tank guns.** A copy of a tank's gun with a model of its own showed the game's barrel up close.
- **Tank drivers.** The mover camera, the lift keys and the hidden gear row did nothing in the driver's seat of a copied
  tank.
- **Helicopters with a gunner's turret** (`heli.mouse_pitch` nose mode) fly by the pilot's view again: they brake to a
  hover at a level view instead of coasting ([mouse steering](docs/modding/movers.md#mouse-steering)).
- **`border_state` answers any mod.** It was refused until a mod had called `mover_border`
  ([jets](docs/modding/jets.md#past-the-mission-border)).
- **Helicopters and hovercraft keep their height at a low frame rate.** The game's physics moves things at most 50 ms a
  frame, but HellForge pushed for the whole frame, so below 20 FPS they climbed
  ([movers](docs/modding/movers.md#helicopters-and-planes)).
- **A landed helicopter no longer creeps down a slope.** Its wheel brakes hold its spot, up to `drive.brake`
  ([movers](docs/modding/movers.md#helicopters-and-planes)).
- **A mover waits until its Pelican lets go.** Under a hovering Pelican a vehicle hangs still, which counted as landed, so
  HellForge could start moving a walker or a tank in the air ([movers](docs/modding/movers.md#describe-how-it-moves)).
- **A crash after the Armory with an extra loadout box, when the picture size changes.** With a box such as Melee
  Slot's MELEE, the game could crash once the Armory had been closed and the render size then changed, for example
  while quitting.
- **Hooks in Direct3D go in at every start.** Windows can load `D3D12Core.dll` among the game's own memory, and at some
  starts none was free near it. Four hooks were then refused, so Enemy Shaders drew no frost and Frame Generation was
  incomplete. HellForge now keeps memory free there, and its fallback moves any usual function start
  ([how](docs/modding/hooks.md)).
- **Status effect meters count what a weapon passes on.** The feeds ran before the mods' `ApplyStatus` hooks, so a hit a
  mod weakens for a big target filled the meter in full. They run after them now
  ([status effects](docs/modding/status-effects.md)).
- **The backend hears of every mod item at each start.** The loader rewrote `registered-items.json` for each item, and a
  rewrite while a mod that adds to the file had it open was lost (`could not be created (32)`). It is written once the
  mods are set up, again until it is in, and again when an older list is put back
  ([weapons](docs/internals.md#weapons)).
- **HellForge's hooks run after the mods' in four more places.** They came first, so a mod's change went unseen
  ([hook order](docs/modding/hooks.md#several-mods-one-function)):
  - A mod's `VehicleMotionUpdate` hook reads the driver's own input for a mover, and the mover follows what it writes.
  - A mod's `VehicleHudUpdate` hook runs while a mover hides the gear row.
  - `damage_penetration` knows a hit whose target or penetration a mod changed.
  - A comms wheel order a mod stops or swaps is not obeyed as first picked.
- **Vehicles left out when many are installed.** Two of the game's tables were full (`component 96's table is full`), so
  the last vehicles and bombs were not added. Both grow now, and so do eight more that were nearly full
  ([how](docs/internals.md)). All mods together can also have 128 `on_render` callbacks instead of 32, so suits and
  vehicles past the 32nd move their joints again.
- **More than three mod weapons with a feed belt or hose.** The game's table for backpack belts and hoses had room for
  three copies, so a fourth weapon's backpack was left out (`component 252's table is full`). It grows now, and so do the
  jump packs' two tables ([how](docs/internals.md)).
- **Mods can name every component of the entity profile.** The loader kept 64 of its 65, so a mod naming
  `WieldableComponentData` was refused. It keeps 128, and `modloader.log` says when one is left out.
- **A helicopter that lands on rocks lies still.** It turned itself to the slope under its root while on its gear and to
  level just above it, so a long hull pried itself up and hopped for minutes. It now stays as it lies, up to
  `body.tilt_limit` ([movers](docs/modding/movers.md#helicopters-and-planes)).
- **A vehicle's fixed guns no longer hit the vehicle.** Their rounds pass through it, its other guns and its crew, as
  the game's own mounted guns' do ([movers](docs/modding/movers.md#fixed-weapons)).
- **`hf_fn_RemoveStatus` ends a status by entity and type.** It named the game function that takes a receiver and an
  entry index. That function is now `hf_fn_RemoveStatusEntry`.
- **Copies of the Directional Shield's wall.** `register_entity` takes the SH-51's shield wall as a base; it refused every
  copy before (`component 194 is not understood`). The game has room for one such copy.
- **A mover made with `entity_spawn` walks.** With keyframed collision, such as a mine's or a sentry's, HellForge pushed
  its body, which the engine ignores, so it stood still ([movers](docs/modding/movers.md#what-hellforge-does-each-update)).
- **Movers take bodies from half a kilogram.** `add_mover` refused a `body.mass` under 50 kg, so a walking mine stayed
  still ([movers](docs/modding/movers.md)).
- **A walker a joiner moves fires its guns.** The host fires them from the seats' triggers, and `fixed_gun_lock` and
  `fixed_gun_rate` work on it.
- **Units that obey the comms wheel keep obeying when the host leaves.** The machine that inherits one takes it over
  with the last order it heard ([AI](docs/modding/ai.md#co-op)).
- **Updating or switching a mod during a session leaves nothing of the old one behind.** Its vehicles, turrets, status
  effects, menu tabs, WEAPONRY boxes, texts, tips, preview fits and trait lines go or pass to the new version. A
  refused update leaves the running version whole ([live mods](docs/modding/live.md#a-code-mod-that-opts-in)).
- **Mod camouflage keeps its pattern when another camouflage mod is switched during a session.** The paints of the mods
  that stay are sent again with the new layer numbers.
- **A HellForge-driven vehicle's engine sound plays.** Its driver's keys go to HellForge, so the game's engine often
  never started and its start sound never played. While a driver sits in a mover, HellForge now turns the game's own
  engine on, and off 3 s after the seat empties.
- **A hover climbs slopes its thrust can climb.** The cushion's push past the craft's weight leaned back with the hull,
  so the extra push a climb needs pushed it down the slope. That part now pushes straight up; a 0.27 g craft climbs about 15°.
- **Rotors no longer strike while spooling up.** A helicopter's discs sweep nothing until its blade pitch reaches
  90 %, so a craft perched on a ledge keeps its rotors as it starts.
- **AI-driven movers no longer walk off ledges.** A unit that `ai_drive` or `mover_input` moves stops at a drop deeper
  than `step_down` and goes round it; before, only drops of up to 3 m stopped it.
- **Quitting no longer crashes in a module that is gone.** The game unloads `game.dll` while its web thread can still
  log through it, or report a web request that failed. HellForge now clears both callbacks as `game.dll` unloads
  ([crash guards](docs/crash-guards.md)).
- **Closing the game from HellForge no longer crashes at `helldivers2.exe+0x626296`.** When the session runner stopped
  the game, or the game quit with an exit code other than 0, a full job pool still crashed it. HellForge now ends the
  game there with the game's own exit code ([crash guards](docs/crash-guards.md)).
- **No gears on HellForge-moved vehicles.** Helicopters, planes, hovers and boats no longer show the game's gear row,
  and Shift, Ctrl, W and S no longer change a gear: S once left a hover in reverse, so W reversed too.

- **Walkers' legs move (SDK 68).** `add_legs` matched its entity against each spawned unit's id instead of the
  resource given to `add_mover`, so no unit's legs were ever posed; it now looks the legs up through the unit's mover.

- **A dropped tank lands instead of falling through the ground.** A walker or tracked mover starts only once its root
  holds still between two samples half a second apart. Before, it started at `start_delay` while its drop still fell.
- **A hover reads the ground ahead.** On land it holds its height over the ground 0.4 s ahead too, so a fast hover
  bike climbs a rise instead of running into it. With `HF_MOUSE_STEER_KEYS`, S now brakes and reverses.

- **A parked walker on a vehicle's body stands on the ground.** A walker or driver whose unit has a physics body is
  pushed through that body once nothing carries it, not only after it first moves. Parked after a Pelican drop, it
  was held at the drop height while the body pushed back.

- **Heavy helicopters settle on their gear.** A landed helicopter that keeps bouncing on its gear springs now
  flattens its blades after 1 s with the collective down, instead of hovering a metre up.
- **The armour list keeps its search band's height when a mod rebuilds it.** A mod that rebuilt the open armour list
  itself, such as Armor Transmog, got the full column height, so the last rows sat below the edge.

- **A big mouse-steered craft rocked nose up and down.** The crosshair's ray stopped on its own parts 6 to 7 m from its
  root, past the 4 m it passed, so the nose was asked +26° and then -20° as the ray cleared them. It now passes units
  within 4 m plus `camera.back` of its root.
- **A hovering craft or helicopter lands on props.** Its ground ray passed every unit, so on a container's roof it read
  the terrain 3.2 m below, kept its blades pitched and never counted as landed. Rays now pass only characters (a
  faction, or an enemy by type) and stop on the level's units and props.
- **Fliers and hovers resting low on their wheels read the ground.** The ray down skipped ground nearer than 0.5 m to
  the root. A craft whose root rests lower (the AH-4 Eagle's at 0.46 m) read no ground at rest. It took itself for
  flying and floated about 0.85 m up. The ray now starts 0.5 m higher.

- **A mod's sound bank plays.** A data spec's `sounds` bank was never loaded into Wwise, so its events were silent.
  The mod loader now loads each bank through the game's Wwise plugin once its package is resident.
- **Mouse-flown planes and helicopters follow the view.** A plane no longer keeps `hover.height` over the ground while
  flown, which lifted it over hills and stopped every dive. A view's pitch past 3° is followed in full. A helicopter
  with its lever closed no longer sets down by itself, and it turns onto the view without swinging past. A
  flier's yaw now uses its own inertia, measured in flight, so a heavy one such as the AH-4 Eagle reaches `turn_rate`.

- **Armour, helmets and capes under a search box.** A weapon list's band no longer stays on the Armory's other pages,
  which share the weapon grid's widgets. Their last row was cut off and the list ran back to the top.
- **A crash after the Armory with an extra loadout box.** A box such as Melee Slot's MELEE now updates only while
  the Armory shows its overview. Outside it the box lets go of its preview, and it is set up again on return.
- **Search on the Armory's mod pages, and stratagems by designation.** A list filter now also works on the pages mods
  add under SKINS, and stratagem rows are named as the game labels them, so `MG-43` finds the Machine Gun. A preview's
  fit survives a click on a paint in CUSTOMIZE. A helicopter's rotors no longer strike the craft that drops it, and a
  status a mod applies itself feeds no status effect meter.
- **Your own copy of the bundled Megapack stays.** A copy you installed yourself, of the same or a newer version than
  the bundled one, is no longer moved away or overwritten: the bundled copy steps aside. An older copy still goes to
  `mods-retired`, whole, and the launcher log and `versions.log` now say why.
- **Faults the game's own code confirmed.** 18 more faults from the review, checked against the game's code, are
  fixed. Walkers and drivers keep moving when the host leaves and another machine takes them over. A mover's unit with
  no behaviour of its own hears comms wheel orders. Zone health is counted only where a craft is simulated. The editor
  no longer patches a method table when another overlay is in the way. A weapon copied from another mod's copy gets its
  attachments. The loader checks who serves the live-edit pipe, and a hung Steam bridge call ends after 30
  seconds.
- **Fixes from a review of the whole code.** 96 faults found by reading the launcher, the local backend, the session
  runner, the mod loader, the editor and the overlay are fixed. A downpatch file no longer carries a player's swapped
  upscaler. A mod taken out live leaves no menu tabs, tips, hooks or mover parts behind. A mod settings file that
  cannot be read is kept instead of reset.
- **More mods can be changed while the game runs.** A paint mod or a stratagem layout mod set up again keeps the paints
  and placements its earlier load made, instead of being refused. A list search mod taken out no longer leaves its
  filter or a second band behind.
- **Armory previews with a fit no longer show too big at first.** On a pick, the camera framed the new item with the
  last item's box, or with the box of a unit still loading, for about half a second. An item with `set_preview_fit` now
  shows its last fitted box until it is framed again, also on its first view in a session: the boxes are kept in
  `mod-options\hellforge.preview-boxes.txt`.
- **Several mods can add camouflage shapes.** Every mod's layers on a game array texture now stack in load order,
  instead of the top mod's copy replacing the others. A paint names its layer by PNG (`[r, g, b, "<png>"]` in a
  `lut` cell), and HellForge writes the number that layer has on each player's machine.
- **find_enemies and other position reads see every unit class.** A unit's position was read for two pinned classes
  only, so units of other classes were left out. The scene-graph offset now comes from each class's own getter.
- An interrupted Sync Inventory could leave the normal game unable to connect on Windows, even after uninstall.
  A second process now retries cleanup if the capture dies. Uninstall checks the redirect and certificate before
  deleting HellForge. After a power loss, use **Play > Clean up**.
- **Copied attachments use their own models (#646).** A mod's copied optic, muzzle or magazine can display its own model
  when the original attachment's lookup key differs from its model's name. The original attachment is unchanged.
- **Editor changes past 8192 are kept.** A session now takes 32768 stats edits, four times as many. A Local Stats file
  over it was refused whole at the next start, so every editor change seemed reverted. The Mods page now names the
  count and the limit, and the editor warns when a save goes past it (#665).
- **Editor presets keep every saved change.** Enemy family swaps in spawn compositions, the patrol and straggler
  settings and other fields HD2R Editor has no key for were left out of a preset and its change count. They are
  written under HellForge's own keys now, which HD2R Editor skips and HellForge reads back (#663).
- **Mods' explosions and projectiles in the editor's pickers.** A mod's explosions were missing from the explosion picker
  when the game loaded its projectiles after its entities. The editor now looks again once they load. Mods' projectiles
  are in the projectile picker too, under Mods, with their names.
- **Sandboxed sessions keep the loadout and settings when one file can't be written back (#649).** One file in the
  installation that was read-only or held by another program (a sync client, an antivirus scan) stopped the whole copy
  back after a sandboxed session. The next launch then started from an empty profile. Read-only files are
  now replaced, a held file is tried again, and one that still fails no longer stops the rest. `session.log` names it.
- **Windows Sandbox leaves less data after a normal quit (#586, #587).** Finished sessions no longer keep a second
  copy of the verified shader cache. The next launch still reuses the saved copy.
- **No more crash at start with Hell Forge Difficulty and mod attachments (#574).** Level 11's mission countdown and
  mods' weapon attachments both add rows to the game's entity deltas. When the countdown went first, the game could
  crash as it loaded. The countdown now waits for the attachments. A table that can't be read is left alone and
  logged instead of crashing.
- **Magazine and attachment edits work with mods that add attachments or patterns (#582).** With a mod such as
  Scope of Authority on, editor and stats file changes to a weapon's magazine size, starting and spare magazines and
  attachments said "next respawn" but never reached the game. The game reads a copy of those values that HellForge
  makes to add the mods' attachments, and the edits went to the original. The copy now follows them, from your next
  respawn.
- **A stratagem's Input code shows its arrows again (#566).** The in-game editor showed garbled text such as "â??"
  instead of the arrows, so the code could not be edited from what it showed. Type U, R, D and L, or the arrows.
- **The editor no longer says NEXT BOOT for changes the game already took.** An attachment's or default magazine's
  stats and a status multiplier change when you apply them. A weapon takes them when it is next built. Their pages
  still said NEXT BOOT, while the CHANGES list said EDITED. A stratagem's unlimited mission uses now read "next
  mission", not "next launch".
- **The Vanilla Plus Megapack on HellForge 0.5.** Since 0.5 makes room for 4,096 entities, the pack no longer found
  your Helldiver. Vaulting, diving, the hover pack, shield holstering, Match Your Colors, reinforcement beacons and
  the ship hotkeys waited for it in vain. Armory Preview Cache no longer found the item catalogue 0.5 moved. Both are
  read where the game has them now.
- **The Megapack's Hellpod shortcut is F9.** It was F8, which also opens the in-game editor. A key you bound yourself
  stays.

- **No crash entering the ship with Difficulty 11 and mods' attachments.** The game's entity delta table has rows
  after its last named delta that are not deltas. The level 11 countdown's copy kept them, and the attachments followed
  their values past the end of the copy (`c0000005` at `hellforge_modloader.dll+0x88b94`). Both now follow only named
  deltas, on the game thread (#496, #518).
- **Crashes opening or reopening a weapon's customize screen.** A paint the weapon's item block lacks left its card
  from the screen's last build, whose item was freed by then, so the third or so reopening of a support weapon's
  CUSTOMIZE crashed. Each build now starts with an empty card list. A card left with no item or type, as also happens
  right after the Armory unloads packages, is skipped where it is drawn and sorted last, instead of crashing the game
  at `game.dll+0x1493712` (#536, #547).
- **PLAY works again when a sync's catalogue cannot be used.** The launcher stayed at "no game catalogue" until the
  next good sync. Such a game now plays with HellForge's built-in catalogue, as one never synced does. The launcher
  says to run Sync Inventory again.
- **Co-op no longer crashes when a mod copies a part the game sends no network type for.** A `register_entity` or
  `add_entity` copy of such a part (a vertical grip, say) took a short id of its own. On the other machines, every mod
  entity sorted after it then arrived as the one before it. Equipping a mod gun crashed the whole lobby at once, even
  with everyone on the same mods. Such a copy now has no short id, as its base, and no longer crashes when it spawns in
  hand. Its log line says `short id -1` (#548).
- **The Mods page keeps its place when you change a mod.** Switching a mod on or off, opening its details or moving it
  made the list jump back to the top or to the Per Player group. It now stays where you were (#535, #553).
- **The game no longer crashes after the title screen when a mod's start-up is slow.** A weapon that fires a projectile
  a mod added could be built before HellForge had made room for that projectile. This happened when a mod's
  `HF_EVENT_GAME_LOADED` handler took a few seconds. Such a weapon now fires its base's projectile until the room is
  made, and its own from then on (#544).
- **Spawn Composition edits in the editor now stay after a restart.** A group's count, and some tech level and
  player count changes, went back to the game's at every launch, while the enemy family stayed. The saved edits of a composition are
  now checked together, so a count no longer waits for its group's enemy family (#502).
- **The Galactic war map shows Super Earth as Super Earth again, not "WAYWARD".** The war data has two placeholders,
  NEW INSIGHT and WAYWARD, at Super Earth's spot with no sector. The map drew them on top of Super Earth, so its
  tooltip and a click went to WAYWARD. They're now left out of the map, the planet search and Custom planets. All
  planets open no longer gives them a campaign.
- **Smaller faults in effects, texts, menu tabs, stratagem icons, weapon picks, paints and skinned models.** A full
  effects table stops its oldest effect. `add_text` keeps its texts apart from a live change, so a live mod's text
  shows at once. `add_menu_tab` returns 0 on another game build. `set_stratagem_icon` checks the build before it
  writes. `set_weapon_pick` refuses a game item the weapon does not offer. Mods' attachments get catalogue room before
  the automatic paints, and without the larger arrays only weapons a pattern names are painted. A skinned vertex with
  no weight no longer fails the build.
- **Adding several mod zips at once no longer closes the launcher.** Add mods... and the Mods page read the mods folder
  at the same time and could delete each other's unpacked copies, so an update went in beside the mod it updates. A
  zip replaced during that reading no longer breaks the page, and an error while adding is a line in the log (#635).
- **The Mods list stays where it was when a mod changes.** Switching, moving, removing or updating a mod draws the list
  again. The rows in view now stay in place, and the switch or button that had the keyboard focus keeps it (#635).
- **Mods' boosters can be picked in the loadout (#651, #659).** Picking a booster a mod added with `add_booster` (the
  booster example's, for one) went back to no booster or the one picked before. The loadout sent any booster past the
  game's 20 as "no booster". It now sends the mod's.

### For mod makers

- **A prebuilt DLL for an SDK after 20 must name this HellForge.** Upstream's later SDKs use the same numbers for other
  functions, so its manifest needs `"fork": "hellforge-jan"` ([prebuilt mods](docs/modding/tools.md#prebuilt-mods)).
  Mods that ship their sources are unaffected.
- **Supply racks (SDK 72).** `supply_rack` sets what one box from a mod's supply rack gives, such as half a box of
  ammo ([world](docs/modding/world.md#supply-racks)).
- **`HF_ON_ORDER` is event kind 19 (was 18).** Upstream's `HF_ON_ANIMATION` (#573) took 18. A mod built with an older
  header that listens for orders needs a rebuild; until then it would get animation events instead.
- **`load_package` takes Orbital Laser's package.** A mod that calls in or copies the Orbital Laser can load its assets
  when it is not in the player's loadout. Before, the package was refused as not in the catalogue.
- **`load_package` takes the FRVs' call-in packages.** A mod that copies the M-102 Gunner, M-103 Supply or M-104
  Incinerator FRV can load its base's package, which holds the vehicle's models and animations. Without it the copy
  showed a purple "?" and crashed as it landed. Package ids read by Yui Astin (#555).
- **11 UI element functions by name, to build your own UI.** `hf_fn_` now reaches the game's calls that set up a UI
  element or a text element and add it to a parent. Others set its position, size, pivot, anchor, opacity and layer,
  and lay it out ([SDK reference](docs/sdk-reference.md#functions)). They are for calling, not hooking (#570).
- **Every mapped function resolves by name.** The loader kept only the first 512 of the 559 functions mapped for
  game build 25480438, so `function` and `hook_function` answered "not a mapped function" for the rest, `UnitWorldPose`,
  `UnitNode` and `LightSetEnabled` among them. It now has room for 1,024, and a mappings update that outgrows that fails
  the build, for mapped globals too (#597, #604).
- **More exosuits.** Mods can register more than six additional exosuit variants between them.
- **Copied projectiles can have display titles (#617).** Set `HfProjectile.title` to label your copy for tools without
  changing its identity or what fires it.
- **Mod-owned editor settings (#617).** Authors can offer typed local settings and named choices on an existing Browse
  item page. The editor can report when a setting takes effect and whether the mod saved it.
- **A manifest can say which mods it requires and where it loads.** `requires` names mods with the versions that
  work, and `loadAfter` and `loadBefore` place the mod next to others. The Mods page and the Console warn when one is
  not met, and Fix order moves the mod on the player's click
  ([required mods and load order](docs/modding/concepts.md#required-mods-and-load-order)) (#632).
- **An added weapon's armory traits can be set.** `hf_record` and `hf_set` on `LoadoutEntry` reach the weapon's own
  loadout entry, so its trait labels (armour penetration, Explosive, Stun...) change for that weapon only. Before, both
  found no record ([what it shares](docs/modding/content.md#what-it-shares)) (#597).
- The crash note in `modloader.log` covers Lua errors too (`crash: Lua error e24c4a02 raised: "..."`), with the
  message, the game addresses on the stack and the modules outside the game. One that no Lua call catches ends the
  game. The game's log then says only `Unhandled exception: 3796650498 (0xe24c4a02)`. This happens at the first planet
  hover when a Lua mod replaced the game's boot script and did not start it, and the note says so (#568, #581, #605).
- **Skinned models bend.** A mod model's skinned glTF mesh keeps up to four weighted joints per vertex, in the
  game's own skinned layout, so belts, straps and cables bend between joints as clips move them
  ([models](docs/modding/models.md#meshes-lods-and-shadows)). Models without weights build as before (#598).
- **BC7 textures.** A data spec texture can be `"format": "bc7"`, the game's own format for a weapon's `base_data`.
  It keeps a normal map about twice as close to the PNG as `bc3`, at a quarter of `rgba8`'s size
  ([textures](docs/modding/textures.md#formats)) (#598).
- **A unit edit renames material slots.** A unit `edit` with `slots` renames a game unit's material slots, so a support
  weapon whose body has a slot of its own, such as the Stalwart, takes the game's paints on `m_weapon`
  ([data](docs/modding/data.md#edit)) (#598).
- **`load_package` loads any weapon, sentry, vehicle, backpack or pickup of the game.** Mods can now load the
  melee secondaries, for example. They can pass the item's entity instead of looking up its package. Packages of armor,
  helmets, capes and vanilla stratagems work too, as do game packages a mod's data patches (#578).
- **`load_package` takes the FRVs' call-in packages.** A mod that copies the M-102 Gunner, M-103 Supply or M-104
  Incinerator FRV can load its base's package, which holds the vehicle's models and animations. Without it the copy
  showed a purple "?" and crashed as it landed. Package ids read by Yui Astin (#555).
- **11 UI element functions by name, to build your own UI.** `hf_fn_` now reaches the game's calls that set up a UI
  element or a text element and add it to a parent. Others set its position, size, pivot, anchor, opacity and layer,
  and lay it out ([SDK reference](docs/sdk-reference.md#functions)). They are for calling, not hooking (#570).
- **Animation events and states by name.** `hf_fn_TriggerAnimationEvent` and `hf_fn_SetAnimationVariable` send an
  entity's animation state machine an event or a variable, as the game's own code does, and both can be hooked.
  `hf_global_AnimationManager` is the manager they use. Three more start one part of the way in or at a speed,
  like the game's reloads. Seven unit calls reach a unit's state machine directly. They check for an event and send
  one now, queued, or with a start and a speed. Others read each layer's state, switch a layer straight to a state,
  or queue a variable ([SDK reference](docs/sdk-reference.md#functions)) (#572).
- **First-person animations.** First person is a unit of its own with its own state machine, and
  `hf_global_AvatarManager`'s `first_person_unit` names it, so the unit calls reach it. `hf_fn_AbilityAnimationEvent`
  sends the Helldiver's reloads and draws to both views, and can be hooked (#572).
- **Animation events as a game event.** `hf_on_animation` tells a mod each event the game sends an entity's animation
  state machine: the entity, the event's name hash and whether it also goes to the other machines
  ([Logic at run time](docs/modding/runtime.md#game-events)) (#573).
- **A premium entry can name alternatives.** `any:<entry>,<entry>` in a manifest's `premium` list is owned when any
  listed entry is, such as `any:item:<token>,item:<token>` for a warbond's two tokens. Each listed entry counts toward
  the 32 entries, and a nested `any:` refuses the mod. The docs also no longer say that an `item:` the game data
  doesn't name is never owned: it is owned once the synced inventory holds it
  ([premium content](docs/modding/concepts.md#premium-content)) (#635).
- **Attachments on weapons with weapon levels.** An attachment a mod adds to a primary was held but missing from its
  Customize screen. It now shows there from weapon level 1 (#636).
- **The loadout screen's stratagem slots by name.** `hf_fn_` now reaches 20 more of the game's functions. They build a
  lobby card's loadout panel, show a loadout on it and write it back, and move its focus and hover. Others put a
  stratagem in a card's slot and send the card's loadout to the lobby, or open the stratagem selection and take its
  input. The rest set up the slot widgets and their outlines, and read menu input and the cursor. Ten can be hooked
  ([SDK reference](docs/sdk-reference.md#functions)) (#630).
- **The in-mission stratagem list by name.** `hf_fn_` now reaches 13 more of the game's functions. They load, copy and
  empty a player's stratagem list, use one of its entries as its beacon activates or ends, and start its cooldown.
  Others tell whether an entry can be used now and whether the Eagles have uses left, and open and update the HUD's
  list. Twelve can be hooked ([SDK reference](docs/sdk-reference.md#functions)) (#631).
- **Stratagem balls, the ship inventory and the input by name.** `hf_global_` now reaches three more of the game's
  objects. `StratagemBallManager` keeps each stratagem ball's stratagem with its row in the player's stratagem list,
  and `ShipInventoryManager` holds lists of stratagem types that the in-mission list checks before it lets one be
  used. `InputState` says whether the player last used a mouse or a gamepad. Two functions set a ball's stratagem and
  tell whether a ball holds a row of a player's list. They are for calling, not hooking
  ([SDK reference](docs/sdk-reference.md#globals)) (#637).
- **A mod's own shop can charge the player, or pay a reward (SDK 115).** `spend_currency` and `grant_currency` take or
  add medals, requisition, samples or Forge Credits on the ship: the session's backend changes the saved profile, then
  the game shows the new balance at once. `currency_balance` reads what the player has. Super Credits are never
  among them ([spending and granting the player's currency](docs/modding/currency.md), #526, #527).

### For launcher developers

- **Calls to the running session need its key.** Send `"key"` from the session's `ready.json` as `X-HellForge-Key` to
  every `/hellforge/` route ([the lobby browser API](docs/external-launchers.md#the-lobby-browser-api)). `mod-add` now
  reports a `caution` for a mod that runs code HellForge has not checked.
- **Builds check every package they fetch.** The .NET packages have lock files, and the GitHub actions are fixed to a
  commit.
- **`mods` lists each mod's dependency problems.** `dependencyProblems` gives each unmet `requires`, `loadAfter` or
  `loadBefore` with its kind, the other mods, the page's text and a `fixOrder` for `mod-order`
  ([external launchers](docs/external-launchers.md#mod-dependencies)) (#632).
- `mods-stage` reports launch-only Lua skips in `compatibilitySkips` and dependency warnings in `notices`.
  It moves declared Bingus and HD2Runtime dependencies ahead of their add-ons without changing saved order (#628, #664).
- **result.json says how much of the shader cache a sandboxed session dropped.** `sandboxShaderCacheDiscardedBytes`
  is the size of the verified duplicate of `pipeline_library.cache` removed after a normal exit and a successful
  copy-back; it is absent otherwise ([external launchers](docs/external-launchers.md)) (#587).
- **A mod's `premium` requirement in `mods` can be an `any:` list.** `requirement` may read
  `any:item:<mixId>,item:<mixId>`, owned when one of them is; its `name` reads like "item 1 or item 2"
  ([external launchers](docs/external-launchers.md)) (#635).
- **Presets and mod lists from the CLI.** `mod-presets` lists the presets with what switching to each would change.
  `mod-preset --name <name>` saves, switches to, renames or deletes one. `mod-list` exports the enabled mods or imports
  a list as a preset ([external launchers](docs/external-launchers.md#presets-and-mod-lists)) (#633).

## 0.5.0-beta (2026-11-18)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.5.0-beta). Engine 0.1.58, mod SDK 20.

Room for about 1,000 enemies, with each difficulty's enemy limits in the editor, and missions that run faster with
many enemies and on large maps. Explosions no longer knock you down through cover, and level-11 drops that never
landed are fixed. The editor gains enemy combat and spawning, missile spread, stratagem input codes and many missing
fields. Mods can add enemies, explosions, sprays, attachments, patterns, warbonds, screens in the game's own UI, and
weapons from models, textures, animations and sounds of their own (SDK 17 to 20).

The HellForge war is the new default: one galactic war shared by every HellForge player. Settings adds language
packs, and the launcher says when a newer HellForge is out.

### Added

- **Colour curves of any colour.** A particle copy's `curves` takes `"match": "any"` to recolour every key at least 2
  bright, not only the warm ones: a green gas cloud can become an icy mist.
- **The wheel over a click box.** A screen that is not modal gets the mouse wheel over its `take_clicks` boxes, and the
  game does not ([overlay.md](docs/modding/overlay.md#click-boxes)).
- **The Armory's SKINS page (SDK 45).** `add_armory_tab(mod, HF_ARMORY_TABS_SKINS, ...)` puts a mod's tab on a SKINS
  page that HellForge adds to the Armory's categories, so skin tabs leave the weapons bar ([ui.md](docs/modding/ui.md#the-skins-page-sdk-45)).
- **A transport Pelican that leaves no wake (SDK 52).** `HfBehaviour.depart = HF_DEPART_REMOVE` removes a transport
  Pelican as it lets its cargo go, so a cargo larger than the Pelican is not shoved by it climbing out ([content.md](docs/modding/content.md#behaviours)).
- **Loading screen tips and game texts (SDK 51).** `add_tip` adds a tip to the transition screens, gives a vanilla tip
  new text or takes one out; `set_text` gives any game text id a mod's own text ([ui.md](docs/modding/ui.md#game-texts-and-loading-screen-tips)).
- **Search lists by trait (SDK 50).** A list filter that starts with `@` matches the trait lines a row's card shows,
  such as `"@cryo"`, and `HfListRow.traits` gives them ([lists.md](docs/modding/lists.md#filter-by-name)).
- **Search lists by category (SDK 44).** A list filter that starts with `#` matches the heading a row is listed under,
  a mod's stratagem heading included, and `HfListRow.category` gives it ([lists.md](docs/modding/lists.md#filter-by-name)).
- **WEAPONRY boxes (SDK 42).** `add_loadout_box` adds a box of a mod's own after THROWABLE on ARMORY > WEAPONRY that
  opens its armory tab; `set_loadout_layout` sets the boxes' sizes and a second row ([ui.md](docs/modding/ui.md)).
- **Vehicle Customization categories (SDK 41).** `add_hangar_category` shows a mod's cards in a 6th category of Ship
  Management > Vehicle Customization, with the game's EQUIP; the mod keeps the pick ([ui.md](docs/modding/ui.md)).
- **XAML inserts.** A data spec's `xaml` edit puts text into one of the game's views after an anchor that occurs once,
  such as a tab added to the Vehicle Customization tabs ([data.md](docs/modding/data.md#edit)).
- **Turrets that face away from the thrower (SDK 41).** `HfTurretDef.face = HF_FACE_AWAY` turns a thrown turret away
  from the Helldiver who called it in once it lands. Each spawn of a turret is logged ([Turrets](docs/modding/turrets.md)).
- **Item icons.** `EncyclopediaEntry.icon` sets the grey HUD silhouette of a weapon, tool or backpack, and a data
  spec `icon` may now be wide (power-of-two sides, 32 to 1024). The loader takes only icons a data spec builds or the
  game has, since a missing one crashes the game ([Item icons](docs/modding/icons.md)).
- **List bands (SDK 40).** `set_list_band` moves the heading and rows of the Armory's weapon grids or the stratagem
  picker down, so a mod can draw a search box above them; `list_state` gives its place ([Item lists](docs/modding/lists.md)).
- **Paints on throwable copies (SDK 40).** `HfWeapon.paints = 1` gives a grenade copy the game's paints, the patterns
  and CUSTOMIZE on its armory card; the mod paints its units from the pick ([Patterns](docs/modding/patterns.md#where-it-shows)).
- **Item lists (SDK 38).** `add_list_rule` and `set_list_filter` narrow the Armory's weapon grids and the stratagem
  picker per row or by name; HellForge owns both builders, so mods no longer hook them ([Item lists](docs/modding/lists.md)).
- **Turrets (SDK 37).** `add_turret` sets a turret's turn speeds, traverse limits, sight ranges, aim, fire rate and
  magazine, and can put it on a mover's or object's mount slot. The game's turret AI aims it, or the AI is off for a
  seat or the mod ([Turrets](docs/modding/turrets.md)).
- **Fighting movers (SDK 37).** `ai_drive` takes an engage range, a distance to keep, a leash and a reaction time. It
  retreats below a health share, running or backing off while firing, and takes whose orders and a spacing from other
  units ([Movers](docs/modding/movers.md#let-it-fight)).
- **Seats drive every mover.** A player in a mover's driver's seat drives it in any mode, not only a hover or flier
  ([movers.md](docs/modding/movers.md#drive-it-from-code)).
- **Seat lift keys.** A seated driver raises a hover or flier with Space and lowers it with Control, and dives a sub
  ([Movers](docs/modding/movers.md#drive-it-from-code)).
- **Tracked vehicles (SDK 43).** `HF_MOVE_TRACKS` drives on all its weight with `grip` 1, pivots on the spot and slows
  in hard turns ([Movers](docs/modding/movers.md#drivetrains-and-your-own-drive-code)).
- **Rail vehicles (SDK 43).** `add_rail` gives a line, and `HF_MOVE_RAIL` locks a mover to it: throttle moves it along,
  and a line's end stops it ([Movers](docs/modding/movers.md); rails retired in SDK 62).
- **Boats and submarines (SDK 43).** `add_mover` takes `HF_MOVE_BOAT` and `HF_MOVE_SUB`. They float at their draft,
  steer by a rudder and sit aground in shallows; a sub dives to `dive_depth` ([Movers](docs/modding/movers.md#boats)).
- **Helicopters and planes (SDK 43).** `add_mover` takes `HF_MOVE_HELI` and `HF_MOVE_PLANE`. They take off once
  driven, land when nobody drives them, and fly up to 500 m over the ground. A plane needs `stall_speed` and banks to
  turn ([Movers](docs/modding/movers.md#helicopters-and-planes)).
- **Mover slopes read over distance.** A walker or driver standing a little off the ground no longer reads a steep
  slope from its first millimetre of movement and stays stuck ([Movers](docs/modding/movers.md)).
- **Simpler mover options (SDK 39).** `HfMoverDef` is reordered. Hover fields move into a `hover` block and the drive
  modes carry the drivetrain (`HF_MOVE_DRIVE_FWD`, `_RWD`, `_4WD`). Water is `WADE`, `DRY`, `FLOAT` or `SINK`.
  `turn_radius` 0 turns on the spot and `reverse_speed` 0 can't reverse ([Movers](docs/modding/movers.md)).
- **Simpler turret options (SDK 39).** `HfTurretDef` takes one `aimer`: AI, a seat's player, both or the mod's code.
  Limits need no flags (both 0 keep the game's), and side and rear sight are only shorter. `projectile` takes a vanilla
  or `add_projectile` type. SDK 37 turret mods must be rebuilt ([Turrets](docs/modding/turrets.md)).
- **Mover slopes, tilt, flying heights, boost, strafe and sounds (SDK 37).** `add_mover` takes `max_slope`,
  `tilt_limit`, hover fly heights and `climb_rate`, `boost_speed`, `strafe_speed` and six sound slots. `mover_input`
  gives `strafe`, `lift` and `boost` ([Movers](docs/modding/movers.md)).
- **Hover movers, brakes, water and drivetrains (SDK 36).** `add_mover` takes `HF_MOVE_HOVER` for a physics vehicle
  that holds a height over ground and water, driven from its seat. Every mover gets `brake`, water wading or crossing,
  drive modes FWD, RWD and 4WD with tyre grip, and a mod's own push in any mode ([Movers](docs/modding/movers.md)).
- **Movers (SDK 35).** `add_mover` makes HellForge move an entity's units itself: walk or drive, speed, turning on the
  spot or like a vehicle, step heights. `mover_input` drives one from code, and `ai_drive` hands it to the custom AI
  ([Movers](docs/modding/movers.md)).
- **Item traits (SDK 34).** `set_item_traits` sets a primary's, secondary's, throwable's or loadout item's trait
  slots; `set_stratagem_traits` gives any stratagem card up to 4 lines in the mod's order, the mod's own labels
  included. `hellforge_traits.h` names the game's labels ([Item traits](docs/modding/traits.md)).
- **HellForge's own MODS tab.** The escape menu gets a MODS tab after OPTIONS with every mod's `add_option` rows, without
  the Vanilla Plus Megapack. With the Megapack's menu on, HellForge leaves the tab to it ([ui](docs/modding/ui.md#settings-in-the-mods-menu)).
- **Navmesh routes for any walker (SDK 32).** `nav_route_open`, `nav_route_ask` and `nav_route_read` give a mod a
  path agent of its own, so units with none, such as sentries a mod walks, can go round buildings
  ([Navmesh routes](docs/modding/ai.md#navmesh-routes-for-any-walker)).
- **Orders for units with no path agent.** `ai_obey` also takes sentries a mod walks: HellForge keeps their orders and
  routes them, and `ai_state` gives the next corner to walk to ([AI orders](docs/modding/ai.md#walk-a-unit-with-no-path-agent)).
- **Orders for AI units (SDK 31).** `ai_obey` makes a mod's AI units obey the comms wheel's Follow me and Hold
  position. `ai_order` sends one to follow, hold or go to a point through the game's own pathing, with detours when a
  point can't be reached. `hf_on_order` hears the wheel on every machine. `HfFaction` puts an entity copy on the
  players' side from its spawn ([AI orders](docs/modding/ai.md)).
- **Material looks for status effects (SDK 33).** A look row with texture slot 0 swaps the unit's material slot to a
  material resource of the mod's own per level. Enemies of one kind are drawn in one batch with one enemy's material.
  A texture set on one bug showed on others and flickered; a material of its own keeps the look on that enemy
  ([status effects](docs/modding/status-effects.md#give-each-level-a-look)). Going back sets the slot's own
  resource again: the engine's reset drew an empty, purple see-through material.

- **Mod settings in OPTIONS > MODS (SDK 30).** `add_option` gives a code mod toggles, choices and sliders in the
  escape menu's MODS tab, through the bundled HellForge Mod Options and the Vanilla Plus Megapack's menu. HellForge
  saves the values; `get_option` and `set_option` read and change them ([ui](docs/modding/ui.md#settings-in-the-mods-menu)).
- **Status effects of a mod's own (SDK 29).** `add_status_effect` gives each entity a build-up meter that vanilla
  statuses or the mod fill, with a hold and a linear or half-life decay. Its levels swap textures, scale the damage
  taken and call the mod back, and can show on the other players' games too ([status effects](docs/modding/status-effects.md)).
- **A new version keeps your mods on.** After an update the new version starts with a copy of the earlier version's mod
  list instead of an empty one; from then on each version's list is its own. `versions-keep` starts it empty with
  `--fresh-mods yes` ([going back](docs/README.md#going-back-to-an-earlier-version)).
- **Line of sight, projectiles, sides and joint poses (SDK 28).** `line_of_sight` casts the engine's physics ray.
  `find_projectiles` and `set_projectile` list and move shots in flight. `faction_of`, `side_of` and `find_entities`
  tell friend from foe as the game's AI does. `on_render`, `pose_joint` and `joint_pose` pose joints just before a
  frame renders ([world](docs/modding/world.md#line-of-sight)).
- **Data specs edit other mods' resources.** An `edit` with `"source": {"mod": "<id>"}` changes a model or texture
  another installed mod ships, without changing that mod. It is built from that mod's own files, staged right after
  them, and built again when that mod updates; without it, only that patch is left out ([data](docs/modding/data.md#edits-of-another-mods-resources)).
- **Tabs on the game's other tab bars (SDK 27).** `add_menu_tab` puts a mod's label on the Loadout's, the Democracy
  Space Station's, the weapon customize screen's and the Info Terminal's tab bars too, and on the Armory's as
  `add_armory_tab` does ([ui](docs/modding/ui.md#tabs-on-the-games-tab-bars)).
- **Tabs on the Armory's tab bar (SDK 26).** `add_armory_tab` puts a mod's label on the Armory's own tab bar: the
  overview's categories, the weapons page, the armour page or the third category's page. Clicks and Q/E reach it as
  the game's tabs, and the mod is called back when it is picked and left ([ui](docs/modding/ui.md#tabs-on-the-games-tab-bars)).
- **Vanilla rounds only ammunition loads.** Mods can now name 65 rounds that no weapon fires, such as the 15x100mm
  High Explosive rocket or the Halt's stun pellets. They work in a projectile edit, an `add_projectile` base or an
  ammunition copy's `set`, where HellForge used to refuse them. Each one loads the packages its effects need
  ([content](docs/modding/content.md#ammunition-of-your-own)).
- **Ammunition types of your own (SDK 25).** An attachment's new `set` gives it values of its own, so a copy of a
  vanilla ammunition item can load a mod's projectile, magazine size or rate. `HfWeapon.ammunition` gives a weapon a
  default ammunition and opens the slot. `set_weapon_pick` and `weapon_pick` pick an item in a weapon's slot through
  the game's own call, so the pick is saved and reaches friends with the loadout
  (#30, [content](docs/modding/content.md#ammunition-of-your-own)).
- **Feed belts and hoses of your own.** A data spec's `model` takes `ragdoll`, a game unit whose ragdoll profile the
  model gets under its own name, so a backpack's chain unit can be a model ([models](docs/modding/models.md)). Its
  `cullMargin` grows the model's cull boxes, so a belt stretched to the weapon stays drawn with the pack out of view.
- **Paints on secondaries.** Every secondary, the game's and mods' copies of them, has a customize screen with the
  game's 12 paints, and takes mods' weapon patterns ([patterns](docs/modding/patterns.md#where-it-shows)). Its
  package offers the Default paint as a free unlockable, because the Armory shows CUSTOMIZE only for a package with
  one. The Armory still offers the button on primaries alone; a mod can lift that check.
- **Paints on support weapons.** Support weapons, the game's and mods' copies of them, get the same paint package as
  secondaries. The Armory lists no support weapons, so a mod must show them for the customize screen to be reached (#24).
- **Mods' patterns on support weapons.** A weapon pattern goes on support weapons too, after their paints, and is held
  with the stratagem (#36, [patterns](docs/modding/patterns.md#where-it-shows)).
- **Paints on mods' support weapons.** A stratagem's weapon made with `add_entity` and `own_all` gets the customize
  screen with the game's paints and mods' patterns, as a vanilla support weapon has (#38, [patterns](docs/modding/patterns.md#where-it-shows)).
- **Paints on more weapon bodies.** A unit `edit` with `slots` renames a game unit's material slots, so a support
  weapon whose body has a slot of its own, such as the Stalwart, takes the game's paints on `m_weapon`
  ([data](docs/modding/data.md#edit)).
- **Vehicles with a model of their own.** A unit copy's `mesh` takes `"parts": true`: each object of the OBJ rides the
  unit joint it is named after, so a vehicle's wheels steer and turn under a body of the mod's own. The copy keeps its
  base's joints, so seats, damage zones and the gun mount still fit. The `vehicle-model` example is an M-102 under a
  body of boxes ([new vehicles](docs/modding/vehicles.md)).
- **Fewer seats or no gun on a vehicle copy.** `Interactable` is mapped: set a seat's interact zone type and radius to 0
  to close it (the FRV's roof seat is zone 2), and `Mount.slot0_entity` to 0 to take its gun off
  ([new vehicles](docs/modding/vehicles.md)).
- **Vehicles with physics of their own, and seats that move.** A unit copy's `physics` takes a physics file from the
  mod folder or byte edits on its base's, and its `joints` moves seats, interact points and other joints, with what
  rides them. `Vehicle` maps which joints each physics wheel turns, and `Interactable` each zone's joint and offset
  ([new vehicles](docs/modding/vehicles.md#physics-of-its-own)).
- **A moved joint can change parent.** A joint given as `{"at": [x, y, z], "parent": "boss"}` keeps its world
  rotation under its new parent. The game animates a vehicle's bones from its base's poses, so a wheel moved under its
  suspension arms is drawn where the base's was. Hung from the body, it stays where it was put.
- **BC7 textures.** A data spec texture can be `"format": "bc7"`, the game's own format for a weapon's `base_data`.
  It keeps a normal map about twice as close to the PNG as `bc3`, at a quarter of `rgba8`'s size
  (#12, [textures](docs/modding/textures.md#formats)).
- **Buttons over game menus.** A screen that is not modal can take the mouse's clicks inside its own boxes with the
  new `HfDraw.take_clicks`, so a mod's button can sit on the armory. The game gets neither the press nor its release;
  everything else still reaches it (#2, [overlay](docs/modding/overlay.md#click-boxes)).
- **Skinned models bend.** A mod model's skinned glTF mesh keeps up to four weighted joints per vertex, in the
  game's own skinned layout, so belts, straps and cables bend between joints as clips move them
  (#3, [models](docs/modding/models.md#meshes-lods-and-shadows)). Models without weights build as before.
- **Custom planets: a war where you pick each planet's enemy, subfactions and surges.** The launcher's new Galactic war
  page holds the war choices that were in Settings, and a galaxy map. Custom planets starts as All planets open: click
  a planet on the map to give it to an enemy and pick its subfactions (the Jet Brigade, Predator Strain...). Enemy groups can surge or be left out (a Hulk
  surge, no Bile Titans). A change reaches the game within a minute, and everyone in your lobby plays with your
  planets ([custom planets](docs/planet-modifiers.md)).
- **Enemy limits on Mission Difficulty.** Each difficulty has the counts the game keeps in its code as fields:
  - the patrol gate (100 living enemies) and the roaming gate for spawners, travellers and stragglers (70);
  - the gate on every other spawn (448);
  - the despawning that recycles about one far enemy a second once 100 are alive: on or off, where it starts, how
    far is far.

  They keep the game's values until changed and apply at once; in co-op the host's count
  ([stats mods](docs/modding/stats-mods.md#enemy-limits)). With the room for about 1,000
  enemies (under Fixed), they can go that high.
- **Patrol caps past 128.** Up to 1000 per faction. The game's patrol gate still stops patrols at 100 living
  enemies unless the difficulty's Enemy limits raise it (above).
- **Patrols under a second.** The patrol interval goes down to 0.1 s; the 1 s floor was the editor's.
- **Travellers and stragglers on Mission Difficulty.** Per faction, the seconds between travellers (Shriekers,
  Gunships, War Striders) and how many roam at once. Stragglers top up the map's guards: their interval, batch and the
  cap on guards and stragglers together.
- **Enemy combat in the editor.** Enemy pages get new sections:
  - Movement: each behaviour's move speed, the charge's speed, steering and tracking angle, turn speed.
  - Detection: how far it sees ahead, to the sides and behind.
  - Melee attacks with their damage and AP. Hunters and Pouncers had no Attacks before.
  - Damage Taken: fire, arc, gas and other element multipliers.
  - Status Effects: the buildup each status needs, its damage and duration, and a status it is immune to added, such
    as stun on a Bile Titan.
- **Enemy armour and AP to 1000.** Above 10 no vanilla weapon hurts that part. Enemies are the host's in co-op, so the
  host's values apply to everyone.
- **Enemies' death explosions in the editor.** A Hulk's burst and final blast, a Rocket Devastator's backpack, the
  turrets', tanks', Factory Striders' and spore and bile bugs' death explosions are on their enemy pages. Pick another
  explosion (a mod's too) or none, for that enemy only. Stats mods take them as well, and in co-op the host's choice is
  what everyone sees ([stats mods](docs/modding/stats-mods.md#death-explosions), #525).
- **What summoning enemies summon.** The Impaler's page has Summons: tentacles and the Alpha Commander's Summons:
  warriors: which Terminid family they call up and how many a call (0 to 16). The host's choice decides, as with all
  spawning ([stats mods](docs/modding/stats-mods.md#spawning)).
- **Spawn compositions say what they are.** Each one is named by its role (Patrol, Map guard, Reinforcement,
  Traveller, Straggler, Convoy, Air support, Guard post) and the enemies it draws, "Patrol: Hunter, Scavenger", with
  its faction, family and row under the name. Each group picks the enemy family it draws from, and the first empty
  group adds enemies to the composition.
- **Rosters and compositions by difficulty.** Spawn Rosters and Spawn Compositions have D1 to D11 chips: a roster
  row shows where its weight is above 0, a composition where its tech levels reach. Compositions filter by faction too.
- **Missile spread in the editor.** Every seeking missile's page has a Spread group: whether its missiles veer off
  their launch line, how far and which way, the curve they fly after, and how fast they swing back onto the target.
  The W.A.S.P., the Missile Pistol and the Warrant have it on; the Spear, the Commando and the others can turn it on.
  Mods reach it as `missile.spread.*` and `function_missile.spread.*`.
- **Stratagems that rearm.** Every stratagem but the Eagles has "Rearms after uses" beside its mission uses. Ticked,
  its uses go with no cooldown between them, the cooldown starts once they are spent, and they come back when it ends;
  the HUD shows the uses left counting down and refilling ([stats mods](docs/modding/stats-mods.md#rearms-after-uses)).
- **RESET ALL in the editor's Errors list.** Two clicks stage a reset of every refused field, as each row's RESET does.
- **Stratagem input codes in the editor.** Every stratagem's call-in section has Input code, shown as arrows and typed
  as U, R, D and L, 1 to 10 directions. It applies at once, the HUD's arrows too, and each player's code is their own.
  Stats files take it as letters (`"stratagem.input_code": "UULRD"`) ([stats mods](docs/modding/stats-mods.md#stratagem-input-codes)).
- **Impact payloads on stratagem rounds.** The Eagle 110mm Rocket Pods, the Eagle strikes, the orbital shells, the
  sentries and the emplacements get the Impact payload picker the hand-held weapons have.
- **The editor's presets can be saved over again.** Each preset in PRESETS has SAVE OVER beside IMPORT, as HD2R
  Editor had: a second click within a few seconds writes your saved changes into that preset, keeping its name.
- **Heatsink counts on the Sai's Improved Cooldown heatsink.** Its changes left the heatsink counts to the weapon, so
  it always had the Sai's own. The editor now has Starting heatsinks, Heatsinks from supply and Spare heatsinks on it
  (and Heatsinks from supply on Improved Heatcapacity); set, HellForge adds them to the heatsink's changes, and 0 keeps
  the weapon's.
- **Firing ability in the editor.** Every hand-held weapon has the ability each shot starts: its firing motion, the
  Eruptor's bolt cycle, a shotgun's pump, the Variable's stagger. Pick another weapon's to swap the
  motion, or None to drop it; the Variable and Bullet Storm also show their fire-mode-7 one, the W.A.S.P. and Warrant
  their lock-on one.
- **More weapon rows in the editor.** The Stalwart, FLAM-40, Sterilizer, Epoch, W.A.S.P., Meltagun, Cremator and
  Breaching Hammer have a reload duration. Weapons that load round by round (shotguns, the Bushwhacker, the Autocannon,
  revolvers) have Rounds per reload. Support weapons that fire have Suppressed, the BFGL and the Railgun have their
  rate of fire, and the Laser Cannon, Epoch and Meltagun have their third-person reticle. Mods reach rounds per reload
  as `rounds_per_reload` on `WeaponRounds`.
- **Ricochets in the editor.** Every round's flight section has Ricochets, Ricochet angle and Ricochet minimum speed.
  Ricochets 0 keeps a grenade launcher's or grenade pistol's grenade from bouncing off what it hits (they have 1), and
  works on bullets too. Mods reach them as `ricochets`, `ricochet_angle` and `ricochet_min_speed` on a projectile row.
- **Fuses in the editor.** Every round's flight section has Lifetime, Lifetime variance and Arming distance: a grenade
  that hits before it has flown that far bounces instead of going off. Explosion pages show their bomblets' fuse, and
  shrapnel counts go to 512.
- **More of the editor's missing fields.** The FAF-14 Spear, W.A.S.P., Commando, Warrant, Missile Pistol and the seeker
  grenades have their lock-on range, and their missiles their seeker range. The B/MD C4 Pack has its charges from
  supply, the MD-I4 Incendiary Mines a status pick, and the E/GL-21 Grenadier Battlement its gun's handling and
  ammunition. The MS-11 Solo Silo has its remote's handling and its missile's payloads; the Spear an impact payload.
- **Vehicles' durable damage share in the editor.** Every vehicle page has Durable resistance under Health & Armor and
  in each damage zone, the same rows enemy and other entity pages have.
- **The in-game editor in other languages.** The editor shows its text from a word list in its `translations`
  folder, chosen on its settings page or by Windows' display language. Chinese, Japanese and Korean text uses a
  Windows font that has the characters ([translating the editor](docs/editor-translations.md)). The word-list format
  follows YEYINGSHENZI's Chinese localization of the editor (#425, #426).
- **Shields that stop grenades.** The FX-12 Shield Generator Relay, G/SH-39 Shield and SH-32 Shield Generator Pack have
  a **Stops grenades** setting in the editor, off by default. Grenades, throwing knives and self-destruct drones bounce
  off the bubble from outside, and ones thrown from inside still leave. Helldivers, enemies, vehicles and stratagem
  balls pass as before. The setting applies at once, also to a shield already up (#286, #287, #288).
- **Shields that stop enemies.** The FX-12 Shield Generator Relay has a **Stops enemies** setting in the editor, off by
  default. Enemies stop at the bubble and break it with their own attacks, charges end there with their hit reaction,
  and pounces stop on it. Enemies already inside stay inside, and Helldivers pass.
- **Shields past 10,000 health.** A shield set stronger than that keeps its value: the network type that capped it now
  widens to match.
- **Backpack ammo past 1,023.** The editor now takes backpack ammo up to 1,048,575 on any backpack. The HellForge Editor
  widens `deposit_value` to 20 bits for everyone, so it now counts as a shared mod: friends need the same HellForge version.
- **Each player's deployables and orbitals keep their own stats in co-op.** A relay, sentry or orbital a player calls in
  now carries the stats that player set in the editor, on every machine. Before, a friend's Shield Generator Relay or
  Orbital Laser played with your own values on your screen ([deployables in
  co-op](docs/multiplayer-in-game.md#deployables-in-co-op), #431).
- **The HellForge war**, now the default war (04 GALACTIC WAR > HellForge war): one galactic war shared by every
  HellForge player, with its own major orders and dispatches, from HellForge's war server (`https://war.hf-mod.com`).
  The war updates every minute while you play, and your missions count towards it. Without a connection the last war
  fetched is used, and without that the frozen war. Installations that saved their settings before keep the war they
  had. Settings has a War server field for trying a server of your own ([docs/hellforge-war.md](docs/hellforge-war.md)) (#393).
- **War scripts.** A `war-script.json` in your HellForge folder adds your own major orders, dispatches, reward mail and
  planet modifiers (such as an extra stratagem for everyone on a planet) to the war. Edits show in game within a
  minute ([docs/war-script.md](docs/war-script.md)). Mail rewards can be claimed once by every player. The major order,
  dispatch, mailbox and episode screens also get a proper empty answer now, where they got an error before (#393).
- **Weapons level up.** Your primary gains the mission's XP, won or lost, and mod weapons do too. A friend who joins
  your game doesn't earn weapon XP yet (#297).
- **Many more mod weapons.** Mods can go past the old limit of about 20 weapon copies. HellForge moves the game's item
  catalogue at start-up, so it keeps 40,960 items and 1,024 progression packages (#297).
- **Room for 1,024 projectile types and 512 damage types from mods.** Mods with many weapons can add up to 1,024 new
  projectile types between them. Past the 161st, the co-op field that carries a projectile type widens from 9 to 11 bits
  on every machine, so types above 511 reach other players too (#297, #432).
- **Room for 1,024 new stratagems across all mods (was 48).** The loadout picker's frame is sized for every type, and
  past 106 new stratagems the type travels in co-op in 16 bits instead of 8, so every player needs the same mods, as
  before. The picker still shows 256 cards, about 160 of them new ones
  ([limits](docs/modding/content.md#limits); #342).
- **Mods can add attachments to their weapons (SDK 17).** `add_attachment` copies a vanilla magazine, muzzle, optic or
  other item under an id of its own, optionally with the mod's own model, and offers it on weapons mods added. The
  player holds it from the start. Mods have room for 1,024 attachments and weapon patterns between them, each taking a
  catalogue item on each of its weapons; when the catalogue is full, the backend's log names the ones left out. One that
  keeps its base's model loads the base's package ([attachments](docs/modding/content.md#attachments-of-your-own); #319,
  #444).
- **Mods can add enemies of their own (SDK 17).** `add_enemy` gives an entity a roster row with its own spawn group,
  weights, cost and limits, tied to no vanilla enemy. `add_enemy_squad` adds squads that send those groups as patrols,
  guards, stragglers, outpost garrisons, reinforcements, border flyers, convoys or air support. `add_enemy_swap` adds
  a replacement rule. An enemy names the packages its entity needs, and HellForge loads them. No vanilla enemy is
  replaced, and any entity can be an enemy ([new enemies](docs/modding/enemies.md)).
- **Entities built from parts (SDK 17).** `parts` in `register_entity` and `add_entity` takes each component's record
  from an entity of your choice, with or without a base ([an entity from
  parts](docs/modding/enemies.md#an-entity-from-parts)). A component with no records goes by number, such as `"#52"`
  (#339, #340).
- **New explosion, beam and arc types for mods (SDK 17).** `add_explosion`, `add_beam` and `add_arc` copy a vanilla type
  with its own damage, radii, length or chained arc, up to 512 of each across all mods. A projectile names its blasts in
  `impact_explosion` and `expiry_explosion`, and a weapon its `beam` or `arc`
  ([projectiles and damage](docs/modding/projectiles.md)) (#298).
- **295 explosions and 342 damage ids by name.** The catalogue lists them as `HF_EXPLOSION_` and `HF_DAMAGE_` constants
  for mods (#298).
- **A mod weapon's own explosion, beam and arc in the editor.** Its page shows them with the damage they deal, and mods'
  explosions are offered wherever the editor picks an explosion (#298).
- **Mods can make sprays of their own (SDK 20).** `HfWeapon.spray_damage` gives a flamethrower or Sterilizer copy a
  damage of its own, in a spray record of its own, so it burns harder, or with another status, without changing the
  base. The `SprayWeapon` fields are in stats files and the editor shows a copy's own damage
  ([sprays](docs/modding/projectiles.md#sprays)).
- **Mods can add patterns (SDK 18).** `add_pattern` copies a vanilla pattern under an id of its own, with the mod's
  colour and masks in place of the base's. A copy of a weapon paint is in the armory's pattern slot of every weapon that
  offers the base, or of the weapons the mod names. A copy of a Pelican, hellpod or vehicle skin joins the hangar for its
  whole family. The player holds them from the start ([patterns](docs/modding/patterns.md)).
- **48 mod paints a weapon.** A weapon's customize screen lists up to 127 cards instead of 64, so mods' paints go up to
  48 on one weapon instead of 16. Only on game build 25480438; otherwise the limit stays 16 (#498).
- **Camouflage shapes of your own.** A data spec can add layers to one of the game's array textures after its own
  (a texture `edit` with `layers`). A LUT cell takes `[r, g, b, a]`, so a weapon paint can pick any camouflage layer,
  the game's or a mod's ([patterns](docs/modding/patterns.md#camouflage-shapes-on-weapons), #499).
- **Mods can add warbonds.** A mod's `hellforge-warbonds.json` lists warbonds with up to 15 pages of up to 10 items each,
  priced in medals, requisition, samples or Forge Credits, with later pages opened by what was spent
  ([warbonds](docs/modding/warbonds.md)).
  - Pages can sell game items and the mod's own weapons and stratagems, which stay out of the armory until bought.
  - Up to 99 mod warbonds are listed after the game's, where the game lists 32 warbonds in all. Each has its own name,
    look and art (a plain card without any), and its prices and texts show its currency. Past 32 warbonds the column of
    dots beside the cards shows the group of up to 32 the current one is in.
  - Each has its own Helldiver beside its card: a game warbond's background and pose, and the armor, helmet, cape and
    armory weapon the mod names (its own weapons included).
  - A warbond can cost Forge Credits, paid once with the game's warbond button, and an item can have a currency of its
    own, which the claim button names when the player cannot afford it. Only prices in the warbond's own currency count
    as spent on it.
  - An item the player has already, from the game's warbonds or another mod's, shows claimed and is not sold again.
- **Mods can make screens in the game's own UI (SDK 19).** `ui_open` shows a mod's XAML through the game's NoesisGUI,
  with the game's fonts, text styles, colours and controls. A screen is a menu (the cursor shows, the player is held,
  Back closes it) or an overlay on the ship and in missions. `ui_set` changes any property from code, and `ui_on` calls
  the mod when a button is clicked or the screen closes ([screens in the game's own UI](docs/modding/ui.md)).
- **Mods can draw screens over the game (SDK 17).** `add_screen` adds a screen with its own key, such as a map, and
  `screen_show` opens and closes it. A modal screen takes the mouse and keys from the game while it is open. The mouse
  shows as the game's own pointer, except where the screen draws its own cursor (`hide_pointer`, #399). Screens draw
  shapes, text in the game's fonts, pictures and a blurred copy of the game's frame, on Direct3D 11 and 12, in SDR
  and HDR ([screens over the game](docs/modding/overlay.md)).
- **Mods can listen to and send the game's own network messages (SDK 17).** Every RPC of the game has an id, a struct
  of its arguments, a reader and a sender in `hellforge_rpcs.h` (592 in this build). `rpc_listen` runs a mod's code as
  this machine receives one, before the game's, and may stop it. `rpc_send` sends one after checking it against the
  game's declaration, so a wrong one is refused instead of crashing the game ([networking](docs/modding/networking.md),
  [the RPC reference](docs/rpcs.md); #341).
- **Mods can build weapons from their own models.** A data spec's `model` turns a glTF 2.0 file (a `.glb` from Blender)
  into a unit of the mod's own. Every node becomes a joint, every mesh draws rigid on its node, and node names give LODs
  and shadow casters ([models](docs/modding/models.md)). The `model-carbine` example builds a whole weapon this way.
- **Mods can bring their own textures.** A data spec's `texture` builds a texture from PNG files in the mod folder,
  in RGBA8 or BC1, BC3, BC4 or BC5, with its mips and as an array of layers. A material copy's `textures` puts it in a
  slot by name ([textures](docs/modding/textures.md)).
- **Mods can animate their weapons.** A data spec's `animations` names a JSON file with the joints that move, their clips
  and the state machine that plays them on the game's events. HellForge builds the unit copy's own bones, clips and
  state machine from it ([animations](docs/modding/animations.md)). `HellForge.Cli unit-joints` lists a unit's joints,
  and the `animated-liberator` example kicks its bolt back on each shot and drops its magazine on a reload.
- **Sound banks of a mod's own.** A data spec's `sounds` builds a Wwise bank from WAV files, one event each, routed like
  a game bank's mixer. `hf_wwise_id` gives an event's id for the records that play it ([sounds](docs/modding/data.md#sounds)).
- **Mods can have packages of their own.** A data spec patch with `package` becomes a whole archive under the package's
  id. It loads when the game starts, or with `"load": "request"` only through `load_package` (SDK 17), which now takes
  a mod's own packages ([packages of your own](docs/modding/data.md#packages-of-your-own)).
- **A weapon's handling records have named fields.** Equipment, Wieldable, Attachable and WeaponCustomization, all of
  WeaponReload and Unit's `unit` can be set by name, so a weapon can name only assets of its own
  ([a weapon of your own](docs/modding/content.md#a-weapon-of-your-own)).
- **New vehicles as copies of vanilla ones.** The `vehicle-variants` example adds the EXO-45H Heavy Patriot (a quicker
  turn and a 2000-round machine gun) and the M-102R Rally FRV (quicker steering), each called in by a Pelican drop
  stratagem of its own. A ground vehicle ignores `model_from`, since its seats, wheels, tracks and damage zones name
  its own model's parts (#327).
- **A data spec can fix a game shader.** The new `edit` entry changes bytes in one of the game's shader stages; HellForge
  signs the stage again and refuses the edit on a game build whose shader differs
  ([data specs](docs/modding/data.md#edit), #350). It also changes bytes outside the stages, such as which texture a
  stage reads, each only where the game's own bytes are as the spec expects. An edit can pin the whole GPU part by
  size or SHA-256 (#400).
- **516 more game functions and 93 more game globals by name.** `hf_fn_` and `hf_global_` now reach 526 functions and
  108 globals, in game.dll and helldivers2.exe. Each function's first bytes are checked against the game, and its
  arguments come from the code that calls it ([hooking by name](docs/modding/hooks.md#hooking-by-name)). They cover:
  - damage, health and status effects, and weapons with their heat, charge and reloads
  - eagles, jump packs, vehicles, the director's patrols and reinforcements, and the level generator
  - an entity's life on this machine: its components' spawn passes and the entity being switched on and off
  - in the engine: spawning and moving units, animation variables, debug lines, materials, cameras, level volumes and
    network sessions (#335)
- **25 more engine functions for units, each checked in the game.** `hf_fn_` reaches a unit's local and world pose,
  position, rotation and scale, its meshes, nodes by name and scene graph parents. It also counts a unit's lights,
  cameras, terrains and LOD objects, and tells whether it is alive, its animation setup, level, id and resource name. Each
  one's arguments and return value were checked in a mission. Two have a condition, written in their description: the
  animation modes need an animation blender, and `UnitNode` needs a name `UnitHasNode` found (#375).
- **Mod sync from your own game.** A host's mods' game patch files are written from the joiner's own game wherever it
  has the same bytes, and only the rest downloads. The host lists each archive part with its SHA-256 (`mods.parts`),
  and every file is still checked against the host's. **Index my game** on the Mods page finds renamed game files too.
  A recipe mod whose sources the joiner's game lacks (after a game update) takes just those ranges from the host's
  rebuilt files ([mod sync from your own game](docs/multiplayer-mod-sync.md#mod-sync-from-your-own-game)).
- **The asset kit: share mods without Arrowhead's files.** `assets-check` shows which bytes of a mod's game patch files
  are the game's and from which build. `assets-strip`, and `package-mod` by itself, ship the author's own bytes plus a
  recipe. Each player's HellForge rebuilds the files from that recipe, out of their own game, checked by SHA-256. The
  Mods page and every session rebuild such mods before they load; friends and mod sync compare and send the recipe,
  never the game's bytes ([the asset kit](docs/modding/assets.md)).
- **The asset kit: cut content from older builds.** `--history yes` on `assets-check`, `assets-strip` and `package-mod`
  checks what a mod still ships against every build since release. It reads Steam's depot manifests with the author's
  own sign-in, and fingerprints just the resources it proves. A player whose recipe needs such a build gets **GET THEM
  FROM STEAM** on the Mods page (or `assets-rebuild --steam yes`), which fetches only the chunks those pieces sit in.
- **Prepare for sharing.** The Mods page's ⋮ menu item (formerly Zip to share) takes Arrowhead's bytes out of a mod's
  game patch files before it zips it, as `package-mod` does. A card says what is out, with the zip, the asset report
  and **CHECK OLDER BUILDS** for bytes that matched no build on the PC.
- **The asset kit's Steam sign-in is kept.** GET THEM FROM STEAM, CHECK OLDER BUILDS, `--history yes` and
  `assets-rebuild --steam yes` ask for the Steam app's QR code once. The sign-in is then kept for your user only and
  renewed, and the asset migrator's saved sign-in is used too. **Sign out of Steam**, or `steam-signout`, forgets it.
  Setup's download still keeps nothing ([signing in to Steam](docs/modding/assets.md#signing-in-to-steam)).
- **Data specs: resources from past builds.** `"source": {"build": "2024-03-01"}` (a day, or a data manifest) on a
  `copy` or `include` takes the resource from that build. Each player fetches just those resources from Steam once, with
  the same prompt, and the mod ships only its spec ([data specs](docs/modding/data.md#source-a-past-build)).
- **The Linux installer as a zip with no archive inside.** Sites that refuse an archive inside an archive, such as Nexus
  Mods, can offer it. Extract it once and run `HellForge.Launcher`; it installs the same files as the `.tar.gz`
  ([Linux](docs/linux.md#graphical-installer), #381).
- **Languages in Settings.** A Languages card lists the language packs pinned for the build and adds one to the game
  copy. Steam downloads it from the console command the card shows, or on Windows HellForge does after a sign-in in
  the Steam app. Remove takes a pack out again ([troubleshooting](docs/troubleshooting.md#playing-in-a-language-other-than-english),
  #491).
- **Seven more languages.** German, French, Italian, both Spanish packs, Portuguese (Brazil) and Chinese voices can
  be added to the game copy, as Japanese could. The check before a session looks at the voice only: every text
  language plays without a pack (#491).
- **The launcher says when a newer HellForge is out.** On start it checks HellForge's GitHub releases; when one is
  newer, the sidebar shows "HellForge X is out" above the version, and pressing it opens the release page. Nothing is
  downloaded: you still install the new version by hand. Settings, UPDATES has a switch to turn the check off
  ([roadmap](docs/roadmap.md#launcher-updates), #387).
- **Downpatch files, for the day Steam's download stops working.** Settings, Installation has Make a downpatch file:
  it turns the HELLDIVERS 2 build your Steam has into the build HellForge runs, as one file you send a friend yourself.
  Setup's card has a fourth way, Use a downpatch file, which installs from it with no download. It works only on the
  Steam build it was made from, and every file is checked against Steam's hashes. HellForge doesn't host these; you
  make one and share it yourself. The CLI has `downpatch-create` and `downpatch-apply`
  ([downpatch files](docs/local-downpatch.md), #521).
- **Your installation keeps its own installer.** Setup copies itself into the installation's `installer` folder on
  every install and update, replacing the older copy, with its SHA-256 beside it; the Linux installer keeps its
  package. Settings, Installation has Copy the installer, which puts it on a USB stick or shared folder and checks the
  copy against that hash. With a downpatch file beside it, a friend or a laptop needs nothing from the releases page.
  Installations from before keep one after their next update. The CLI has `installer` and `installer-copy`
  ([installing on another PC](docs/offline-kit.md), #530).
- **Go back to the version before an update.** An update on Windows keeps the version it replaces (the last two;
  Settings sets 1 to 5), each with its HellForge data: profiles, account-sync snapshots, catalogue, launcher settings.
  Pick one from the version in the launcher's corner to play with it. Your mods and the game
  copy stay, and each version has its own mod list: a mod added under another version is off until you turn it on.
  From a version without the list (0.4), the newest Setup offers Switch to buttons
  ([going back](docs/README.md#going-back-to-an-earlier-version), #531).
- **Switching versions is one click, and each version has its own mod list.** Picking a version in the launcher's
  corner switches at once, with no confirmation: nothing is lost. After an update the new version's mod list starts
  empty, and its Mods page offers Import all mods from `<version>`: on and off, order and trust choices. Profiles,
  settings, syncs and the catalogue still carry over. `versions-keep` takes `--fresh-mods no`
  ([going back](docs/README.md#going-back-to-an-earlier-version), #532).
- **One launcher plays every kept version, without a restart.** Pick a version in the launcher's corner and the open
  launcher plays with it: that version's programs and data are swapped in within about a second. PLAY starts its own
  session runner with the command line it takes ([going back](docs/README.md#going-back-to-an-earlier-version)).
  - It plays 0.4.0-beta and 0.3.0-beta. Their sessions have no HellForge war, so a saved one plays the frozen war.
    Inventory sync, account import, Check and repair and making a downpatch file wait for the installed version.
  - The Mods page names the mods the version played with can't load.
  - An update or Setup's Switch to first plays with the installed version again. Where an earlier test build switched
    the whole app, it puts the newest launcher back.
  - Setup's switch leaves its outcome for the launcher, so the note under the dropdown no longer names the previous
    switch. A refusal names programs as a player knows them ("another HellForge window"), and the import note names
    the commit (#534).
- **The version in the launcher's corner is a dropdown** once an update has kept a version: the running one, then the
  kept ones with their commit and date. Picking one switches; while the game runs it is greyed and says why (#533).

### Changed

- **Up to 256 packages.** HellForge holds up to 256 packages a session instead of 64, so mods with many packages are
  no longer refused while the game has room. Friends' packages leave 64 of them for your own (#13).

- **Big enemy counts run faster.** With 950 to 1,100 enemies alive, a mission ran at 34.5 fps instead of 27.0, and the
  slowest frames improved as much. Below about 400 enemies nothing visible changes
  ([performance fixes](docs/performance-enemies.md#motion-grid)).
  - The grids that moving enemies use to steer around each other were full past 256 enemies; they now hold 1,152.
  - The AI's raycast and navmesh queries are shared out in small chunks, and the game thread helps instead of waiting.
  - The navmesh edge queries are waited for only where they are read.
  - Enemies over 100 m from every Helldiver steer every third frame.
- **Corpses at rest leave the physics world.** Up to 32 corpses on each machine kept their ragdoll bodies in the
  physics step until newer deaths pushed them out. Once they settle, they are frozen as the game freezes a sinking
  corpse, so they no longer react to hits ([performance fixes](docs/performance.md#corpse-freeze)).
- **Direct3D 12 gives back the render jobs' table copies.** Each job copies the renderer's whole resource-version
  table, and the game kept every copy in a pool of hundreds. A copy now goes when its job is recorded; on a 16 km
  city map that was up to 930 MB at a peak ([performance fixes](docs/performance.md#render-job-copies)).
- **HellForge reads game memory without a system call.** Its own readers and every mod's `read` copy up to 256 bytes
  in place, which cut the living world's tick on a 16 km map from 1.8 to 0.5 ms. `HELLFORGE_PERF_OFF` turns any
  performance fix off ([performance fixes](docs/performance.md)).
- **Forests cost the renderer less near the world origin.** Forest cells with no trees stay out of every view. On a
  16 km map that removed the render thread's waits over 3 ms; on a normal-size map the gain is about 0.04 ms a frame
  ([performance fixes](docs/performance.md#speedtree-empty-cells)).
- **Destructible lookups no longer walk a long run of the game's map.** Its destruction-record map spreads its keys,
  which cut a miss on a 16 km map from 2,316 probes to 11 ([performance fixes](docs/performance.md#record-hash)).
- **The game thread waits less for enemies' path searches.** The AI's path threads get 0.5 ms a step instead of 2 ms,
  and 2 ms again while requests wait over 500 ms. A 16 km fight's wait fell from about 1.2 to 0.3 ms a frame
  ([performance fixes](docs/performance.md#ai-path-budget)).
- **The Direct3D 12 renderer stops copying empty table space every frame.** A level load left its resource-version
  tables far too large, and every recording job copied them whole. They are now rehashed short: 79 to 116 fps on a
  16 km map ([performance fixes](docs/performance.md#render-version-rehash)).
- **Enemies near vehicles cost less to move.** Each vehicle's box is computed once per motion and steering pass and
  copied for the other enemies, which cut the motion pass on a 16 km map from 6.8 to 0.6 ms
  ([performance fixes](docs/performance.md#vehicle-box)).
- **The game gives back memory it freed during a load.** When a load ends on the ship or a mission, HellForge empties
  the game's allocator caches once more; the game itself does so only as a load starts
  ([performance fixes](docs/performance.md#heap-trim)).
- **A generating level fills less scatter it never draws.** The water and fog cameras are left out of the engine's
  scatter update. On a 16 km map that saved 4,205 MB; a normal-size map should save tens of MB
  ([performance fixes](docs/performance-loading.md#scatter-cameras)).
- **Missions with the Hive Lord generate faster.** Its movement graph links its points through a grid instead of trying
  every pair, with the same result. A 4 km map's pass fell from 1,447 to 24 ms
  ([performance fixes](docs/performance-loading.md#knn-grid)).
- **Map generation sorts its location candidates in half the time.** The game's own sort runs with its comparison
  inlined, so the map comes out byte for byte the same. The gain is small on a normal-size map
  ([performance fixes](docs/performance-loading.md#spread-sort)).
- **Trees keep their view cut after one is destroyed.** The game stopped cutting each view's walk to the cells with
  trees for the rest of the level. On a 16 km map, that walk falls from up to 325,000 cells to about 20,000
  ([performance fixes](docs/performance.md#tree-cell-limits)).
- **Missions load their props sooner.** A mission's stamp packages are requested during its stamp planning, before
  the load step that waits for them. On a 16 km map that wait was about 13 s
  ([performance fixes](docs/performance-loading.md#early-stamp-packages)).
- **Mission generation tests stamps only against their neighbours.** Stamp placement finds the records near each
  candidate on a grid. On a 16 km map a test visits 8.2 records instead of 136.7; a normal-size map is not measured
  ([performance fixes](docs/performance-loading.md#overlap-grid)).
- **Memory that other threads freed goes back into use when a load ends.** Full allocator spans held by one live block
  return to their thread's heap. On a 16 km map one pass gave back 355 MB
  ([performance fixes](docs/performance.md#span-rescue)).
- **The armory holds 256 cards of each type,** vanilla weapons counted. That leaves room for 199 new primaries, 229
  secondaries and 81 throwables, and about 100 copies each of lasers, shotguns, plasma and melee weapons. A weapon past
  that is refused by name in the mod's log, so a vanilla weapon never falls off the list (#297).
- **Every mod weapon has its own level, XP and attachments,** starting at the lowest level, instead of copying its
  base's. Attachments can be bought on a mod weapon's page, and the Weapon levels card lists mod weapons. A removed mod
  leaves your vanilla progress as it was, and adding it back brings its progress back (#297).
- **No fixed limit on mods' entities and weapons.** Mods together could register 64 entity blocks and 512 entities and
  weapons. HellForge now takes as many as the game's own tables hold (its entity map has room for about 2,187 more),
  at boot and in live changes. A strat pack and a compendium together no longer run out (#307).
- **New profiles start live-like.** The new `live-like` template is a starter profile until you run Sync Inventory. The
  sync then brings in everything it can from your live account: level, unlocks, ship modules, medals and samples, the
  ship's name and the tutorial progress. The premium warbonds you own open without a purchase in Forge Credits. It is
  the first profile of a new installation and the launcher's first choice. Existing profiles keep their template, and
  `starter` stays for earning everything again (#282, #262).
- **Sync Inventory only listens.** It keeps what the normal game itself receives after logging in (your progression and
  inventory) and no longer asks Arrowhead's API for them a second time, so a sync adds no requests of its own.
- **The game's catalogues come from your own sync.** HellForge no longer ships the item catalogue, item and progression
  packages, level table or warbond list. Sync Inventory copies them from what the normal game receives when it logs in,
  cut to what the supported build knows. A new installation plays before its first sync, with 0.4's catalogue built
  in. The warbond pages and the requisition store, which the normal game doesn't read at login, still ship (#296).
- **Which items are paid comes from a list compiled into HellForge.** An edited catalogue or profile no longer makes a
  premium warbond, Superstore or Steam DLC item free. The local backend serves the catalogue's paid entries from the
  list, in its order, as the game reads ownership from them. It checks every reply that gives an item last: the
  inventory, purchases (mod warbonds' too), warbond pages, mastery and mission rewards (#386).
- **A premium weapon's mastery levels and attachments need the weapon.** They were sold and earned without it (#386).
- **A synced snapshot is signed by your PC on Windows.** Only administrator code holds the signing key, in Windows'
  key storage (the TPM where there is one). The capture signs only what Arrowhead's API sent. Sync once after updating
  to keep premium content; the seal then holds until your next sync replaces it. A HellForge you build yourself signs
  the same way. Linux keeps 0.4's seal, bound to the machine id: the backend runs under Wine there, and Wine cannot
  check the signer's key ([the snapshot seal](docs/linux-account-sync.md#the-snapshot-seal)) (#404, #446, #500, #542).
- **Mods' registered items can no longer name paid items.** An entry whose id, or a child's id, is the game's or a paid
  item's is refused, and the backend's log names the mod. Copies of premium patterns and attachments are locked like
  weapons, and a copy of another mod's weapon follows its original, up to 8 copies deep (#386).
- **Mods added while you play own new items again, and copies only with their original.** Live changes owned nothing
  after the game's catalogue had moved. A copy of premium content the player lacks now stays locked there too (#386).
- **A difficulty's mission stratagem can't be a paid one.** Every player got it in every mission, owned or not. The
  mod loader now grants none and logs why. How a joiner's game handles a changed host's mission group is not
  traced (#386).
- **A backend swapped on its own is refused.** A session carries its backend's digest and does not start another
  backend. These checks run on the player's PC; a changed session gets past them (#386).
- **Mods load as you download them.** A zip may hold the mod in folders, beside a readme, or in a zip inside it, as
  mod sites ship them. A folder unpacked into the mods folder works the same way, and a folder of several mods loads
  each one. A zip with several mods is refused, and Mod notices names them: one zip is one mod, as friends compare it
  ([using mods](docs/mods.md#where-the-mod-may-sit), #451).
- **Mods take far less disk space.** PLAY no longer puts a second copy of every mod's patches into the game's data
  folder. On Windows they are links to the mod's own files; on Linux the files HellForge keeps itself are linked and
  mod folders still copied ([disk space](docs/mods.md#disk-space)). While the game runs on Windows, a mod's patch files
  cannot be saved over, as game files cannot. A staged patch written over in the game's data folder is found at the
  next session start (#306).
- **Zipped cosmetic packs are kept as folders.** A zip next to its unpacked copy held the pack twice. Add mods puts a
  zipped pack in as a folder, and one already in the mods folder becomes one, with its options and place kept. A
  `.rar`, `.7z` or zipped pack dropped into the mods folder whose files the installed mod already has is removed as a
  second copy (#306).
- **A mod download from a host no longer stops at 10 minutes.** The grant now stays on while the download goes on
  (2 minutes past each request, at most 6 hours), so a large mod over a slow link finishes; one left idle still ends.
  The host keeps the player expected back while they download, so the rejoin after a long download is still let in
  ([mod sync](docs/multiplayer-mod-sync.md#mod-sync-speed)).
- **Public lobbies of a mod's larger squad are listed.** The lobby directory took a squad as 4 players and refused
  listings of more than 8 places, so a public lobby of a mod with eight players never showed. A lobby's squad is now
  its places less the game's 4 spare ones. HellForge versions before this one still leave such lobbies out (#351).
- **The Steam bridge makes lobbies of up to eight.** `CreateLobby` took four members at most. A code mod that raises
  the game's player limit now gets the lobby the game asks for (#347).

### Fixed

- **Clicks after a modal screen.** A modal overlay screen no longer leaves the game's clicks and wheel dead until
  alt-tab. The game still gets key and button releases while the screen is open, so the key that opened it is not held.
- **Last row under a list band.** A list with a band, the Armory's or the stratagem picker's, scrolls to its last
  row after a search or filter rebuilds it.
- **Boats float in deep water.** A boat read the water's surface as its bed and sat aground; it now reads the bed
  under the surface. A tracked vehicle on a wheeled body pivots on the spot against its tyres' grip.
- **Mouse free after a modal screen.** Closing a modal overlay screen gives back the cursor clip the game asked for, so
  the cursor stays in the game window again.
- **Walkers and drivers in co-op.** The other players now see a walker or driver where the host moves it, and its
  `mover_state` there has the host's speed and turning ([movers.md](docs/modding/movers.md#read-how-it-moves)).
- **Driven vehicles no longer crash on a removed unit.** A mover's ground ray that hits a unit the game has just removed
  now passes it instead of reading its missing record ([movers.md](docs/modding/movers.md)).
- **Fast planes get a default strafe speed they may have.** `strafe_speed` defaults to half of `speed`, at most 40 m/s. A plane above 80 m/s was refused unless its mod set it.
- **A mover takes up to 24 damage zones.** It was 8, too few for armour plates, wheels and rotors on one vehicle.
- **Very large vehicles no longer crash the game as they land.** More than 64 contact points in a tick overflowed a list in game.dll; HellForge drops the extra ones ([crash-guards.md](docs/crash-guards.md)).
- **An effect on a unit with no pose is refused, not a crash.** `play_effect` on a node whose unit has no pose says so in the log.
- **`ai_obey` works after an `HF_ON_ORDER` listener.** A mod that listened for orders first no longer kept later `ai_obey` rules from seeing spawns.
- **A second `set_text` on one id wins**, in lists and cards as in the game's own texts.
- **`@` trait search finds stratagems' game lines** without a mod calling `set_stratagem_traits` first.
- **Co-op orders reach `HF_OWNER_CALLER` units.** A Follow or Hold sent from another machine now names its caller, so units that obey only their caller follow remote players too.
- **A hover craft's lift keys stop when its driver leaves.** Space or Ctrl on foot near a craft just driven no longer keeps lifting it.
- **Rotors no longer strike co-op passengers.** Helldivers riding the craft are skipped like its driver.
- **A transport removed on release is removed even when it releases in the hold's last update.**
- **`add_mover` and `add_turret` are safe from any thread.** A reader could see a mover counted before it was written.
- **Bad numbers are refused.** `add_effect_buildup` refuses Inf and the no-entity id, `line_of_sight` says unknown for NaN ends, and a peer's NaN mover pose is dropped. Shared effect looks send nothing in solo.
- **Normal-map colours where channels move apart keep their gradient.** BC7 blocks whose red rises while green falls no longer collapse to one colour.
- **A paint package only for a weapon with paints.** A weapon whose paints found no catalogue place no longer gets an empty paint package.
- **Building a mod's data no longer deletes another build's work in progress**, a modpack name is checked before its file is deleted, and the C mod template asks for SDK 53.
- **Mods' packages are no longer dropped past 256.** The plan's own and patched packages had to share 256 places, so a big data mod left others' packages unknown. They now have 2,048, and a full table is logged as an error.
- **Slow ground movers are no longer refused.** `add_mover` checks `stall_speed` only for planes, so a mover under 2.2 m/s, such as a crawler, is accepted.
- **Paints for an `add_weapon` copy of a support weapon.** The copy now gets a catalogue item of its own with its paints after it, so its CUSTOMIZE opens (Support Paint Bodies' Jump Pack card). It had none, as its base's entry is its stratagem's child. The backend log now also says when a weapon gets no paints, or a mod's item is not held, and why.
- **`add_hangar_category` retired.** It and `set_hangar_equipped` now refuse; their `HfApi` places stay. The hangar hooks and the one-time hangar probe log are gone.
- **A xaml edit starts from the view in its own archive.** Packages carry their own copies of a view, and the first in name order can be an older one. The edited Ship Management view had old resource keys, so the screen lost its icons.
- **Copies of support weapons are held.** An `add_weapon` copy of a support weapon now has its paints and CUSTOMIZE. It was left out of the inventory, since its base's catalogue item is its stratagem's.
- **Follow me after a death.** A unit that followed a Helldiver who died no longer holds for good. It follows that player's next Helldiver, or the nearest one standing ([AI orders](docs/modding/ai.md)).
- **No nameless items in the armory.** The game ships a few unfinished items with no name: a secondary with the
  Solo Silo remote's model and three throwables. The game's own armory list has them, so SECONDARY showed a nameless
  pistol you could equip. The armory now leaves out game items with no text at all, and modloader.log names each one.
- **No crash at the title screen with copied entities.** The loader points a copy's id at its model on the game
  thread now. From its own thread it could fault while the game loaded the loadout's packages.
- **Copied entities find all their model's resources by their id.** Where the game finds a resource by an entity's
  id, a copy's id now names its unit's physics, state machine, bones, effects, materials and sounds too, not only the
  unit.
- **Copied mines show their model.** A minefield spawns its mines' models by the mine entity's id, so a mod's copy of a
  mine drew the purple question mark and vanished. Each copied entity's id now finds the model its unit record names.
- **A mod can load the game packages it patches.** `load_package` takes a package a session mod's data spec names in
  `archives`, not only the catalogue's. A copied effect in such a package can then be made resident
  ([SDK reference](docs/sdk-reference.md)).
- **Support weapons' paints had no catalogue items.** A support weapon is its stratagem's child, so its paint
  package rewarded items the catalogue lacked and its customize screen had empty cards. Its paints now follow it in
  the catalogue and are held with its stratagem. A support weapon its stratagem lists more items after, such as the
  APW-1, moves behind them first.
- **A crash reopening a support weapon's customize screen.** Mods' patterns were rewards of support weapons' paint
  packages, but the catalogue has no place for their items there, so each left an empty card. The card kept the last
  build's item, freed by then, and about the third reopening crashed. Support weapons now take no mods' patterns, and
  each build of a customize screen starts with an empty card list.
- **A crash opening a weapon's customize screen.** A card left with no item or type, as can happen right after the
  Armory unloads packages, is skipped where it is drawn and sorted last, instead of crashing the game (#27).
- **Copies of a secondary share one paint record.** Several mods' copies of one secondary, such as three of the P-11,
  each get a customization record of their own. They shared the base's record and its package, and lost CUSTOMIZE (#24).
- **An open modal screen draws over every other mod's screens.** A button another mod added later drew over an open
  picker.
- **Every mapped function resolves by name.** The loader kept only the first 512 of the 559 functions mapped for
  game build 25480438, so `function` and `hook_function` answered "not a mapped function" for the rest, `UnitWorldPose`,
  `UnitNode` and `LightSetEnabled` among them. It now has room for 1,024, and a mappings update that outgrows that fails
  the build, for mapped globals too (#10, #604).
- **A sandboxed game with DLSS on closes at the first ALT-F4.**
  NVIDIA's telemetry service `NvTelemetryAPI64.dll` could not succeed inside a low integrity session and would continuously
  retry a connection during play which caused an infinite hang on ALT-F4. HellForge now refuses offending DLL allowing for clean exits
  and shaders to be saved cleanly. DLSS retains functionality. (#477, #478)
- **No idle kick.** Alone on the ship, 15 minutes without touching the controls no longer sends you back to the title
  screen, and the countdown warning before it is gone (#304).
- **A new HellForge logo.** The launcher, its window and desktop icon, the installer and the in-game editor show the
  crown in its frame (#299).
- **Vehicle damage zones have their names.** The editor's vehicle pages showed most zones as "Zone 0", "Zone 1" and
  so on. Every zone on all 11 vehicles now has the game's own name. The Bastion has its hull front, ammo boxes and side
  and track panels; the FRVs have their doors, hatches, lights and tyres. The exosuits' cockpit fronts and the GATER
  rig's wheels are named too. Stats files keep their keys (`zone_3.armor`) (#329).
- **Explosions have readable names.** 310 of the game's 422 explosion types now have a plain name, such as "Hulk and
  turret death blast" or "Rocket Devastator backpack explosion". Many showed a code name, a wrong owner or a number
  before. The names show in the editor's pickers and pages, stats files and the SDK's comments. Each comes from what
  fires that explosion. Old labels still work in stats files, and the SDK's constants keep their names (#524).
- **Hellpod / Call-in opens every stratagem's page in the editor.** Support weapons had it last, under all of the
  weapon's own sections; now it comes first, as on every other stratagem (#473).
- **A sandboxed game that crashes as it starts names the program known to cause it.** Nahimic's audio overlay, which
  comes with MSI, Dell, Lenovo and ASUS audio drivers, crashes a sandboxed game at start, and the launcher only said
  "Press PLAY to try again". It now names Nahimic and says how to turn it off, or to turn the sandbox off. Another crash
  at start suggests one start with the sandbox off, to test whether a program on the PC breaks in the sandbox (#369,
  #383).
- **The game offers only the voices in the game copy.** Steam answered the game for the player's own install, so a voice
  whose pack the copy lacked was offered and crashed the game. HellForge now answers from the copy
  ([Steam Cloud](docs/steam-cloud.md#the-stand-in), #493).

- **Room for about 1,000 enemies.** A world now holds 4,096 entities instead of 2,048. The AI avoidance holds
  2,048 enemies instead of 512, and the ragdolls 2,048. Past about 540 and 650 live enemies, the game used to crash.
  A host with this change refuses an older HellForge's join, as that game would crash with so many entities
  ([performance fixes](docs/performance.md#entity-table)).
- **No more crash at about 400 enemies alive.** The AI's navmesh edge queries ran out of their 256 places and
  overwrote the HUD, which crashed the game at `game.dll+0x1449D76`. They now have room for 4,096 moving enemies, and
  the game ran past 550 alive ([performance fixes](docs/performance.md#edge-batch)).
- **Level 11 no longer hangs in the drop when a mod is slow to start.** Level 11 enlarged the game's map buffers only
  after every mod had set itself up, so a slow mod could let the game make them first. A level-11 map then ran over
  them, the hellpod never landed, and players in one lobby could get different maps. HellForge now enlarges them before
  any mod's set-up. If the game still made them first, level 11 is off for that start and the log says why (#422, #469, #470).
- **Level 11's Launch ICBM shows the whole launch code.** A mixed mission's SSSD hard drives (from uplinks, collected
  data or SE equipment) counted as parts of the code, so after retrieving the codes it often showed one digit and
  question marks. The code now counts only the Launch Codes
  ([Difficulty 11](docs/internals-difficulty.md#second-primary), #480).
- **A crash in missions with edited spawn weights (`game.dll+0x9530F5`).** A roster weight of 0 that left an enemy
  with no weight at a level, such as Scavengers at difficulty 10, made bug holes spawn a null enemy. Such an edit is now
  refused, also when only planets with a given tag lose it. For writes that bypass the check, the spawn and bug-hole
  queues skip a null enemy, and the game's other unchecked picks take a row of weight 0
  ([live editing](docs/internals-live.md#spawning)).
- **Direct3D 11 crashes in the Armory and at mission start.** Browsing armour crashed the game at
  `helldivers2.exe+0x732040`, and a slow PC could crash at `+0x626296` as a mission loaded. A freed texture is now bound
  empty instead of read, and a full job pool is waited out while jobs finish
  ([crash guards](docs/crash-guards.md)).
- **Quitting after a mission no longer crashes at `helldivers2.exe+0x626296`.** As the game quits, its job workers can
  stop while the job pool is full, and the game crashed as it tried to queue one more job. When the game was told to
  quit, HellForge now ends it there with exit code 0, so the session ends as a normal quit ([crash
  guards](docs/crash-guards.md), #332, #458).
- **A language the game copy lacks no longer crashes every start.** Switching the game's voice or text language to one
  whose language pack is not in the copy, such as Japanese, crashed the game, and every start after it. Before each
  session HellForge now sets such a language back to English and says how to add its pack (#343).
- **No more crash at start with Engine log on and a PC name outside A-Z.** The game puts the PC's name in its own
  log's file name and misreads letters such as Japanese or Chinese ones, then crashed at `helldivers2.exe+0x5ce339`
  before it connected. On such a PC the session now starts the game without its log and says why. Should the crash
  come another way, the launcher and the crash report name the setting and say to turn it off (#423, #424, #263).
- **A copy with records of its own no longer crashes the game when it spawns.** The game reads past a record into the
  next one, and HellForge's copy of a component table ended right after the newest record. Calling in a vehicle copy
  whose Health record was the last one crashed at its beacon (#327).
- **Mod stratagems no longer read past the loadout's level choices.** Six places in the game read a per-type choice
  that has only 150 entries for every stratagem, mod ones included, and two more could write there; they now see no
  choice for a mod stratagem. When the game loaded its stratagem settings again, the count of stratagems went back to
  the vanilla 149 while mod stratagems stayed, and it now stays at the full list (#342).
- **40,960 catalogue items again.** The larger entity table made the game state's arrays stay in place, so the game
  kept 4,096 catalogue items and the backend refused mod paints past them. Both now grow the same block together (#497).
- **Explosions no longer knock you down through cover.** Behind a rock or a wall, a blast's damage already stopped,
  but its knockback still threw the Helldiver: the game checks the line of sight only for the damage. The knockback
  now waits for the same check and comes only when the damage does. Close blasts the game does not check keep
  knocking you down, as before ([why](docs/gameplay-fixes.md#explosion-knockback-and-cover)).
- **Mod support weapons from a broken hellpod can be picked up.** When a pod broke with a mod's launcher still on its
  rack (the Stratagem Compendium's Expendables, Beelzebub's Strat Pack and other packs' pods), the launcher fell
  without a pickup and could never be taken. The game picks a dropped item's pickup by its armory list, and these
  launchers were in none. They are now in their base weapon's list, so they drop as it does.
- **A Pelican drop loads its cargo's package.** A stratagem without a package of its own took the payload's last
  entity's first, so a vehicle drop loaded the Pelican's package instead of the vehicle's (#327).
- **Silent explosions on copied rounds.** A round that explodes, copied from a weapon not in the loadout, blew up without
  a sound, because the sound comes with that weapon's package. HellForge now loads the package (#298).
- **The Eagle 110mm Rocket Pods' attack duration goes above 1.6 seconds.** The editor capped it there, under the pods'
  own 2 seconds. The pods fire one rocket per target they find, spread over this time, so more time adds no rockets.
- **A field's default always fits its range in the editor.** The SH-51 Directional Shield's shield radius took 0.1 to
  100, so its default 0 could not be typed back after an edit. 0 is the barrier's own shape; a radius above 0 makes
  it a sphere of that radius, and 0.1 left the shield with no hitbox. Every field's range now includes its default,
  the radius takes 0, and its note says what a radius does (#529).
- **Spore Burst Strain planets show it on the war table.** "All planets open" dealt the Spore Burst Strain like the other
  subfactions, but without its war-table flag, so no planet showed it and only the others seemed to be there. Its flag
  (effect 1386) is served and dealt with it now.
- **Ship navigation after a larger map.** The ship's obstacles were filed while the navigation grid still had a
  larger map's 256 m tiles, so the ship's navmesh could miss them or cut them in the wrong place. A grid change now
  files every obstacle again under the new grid (#378).
- **Windows: a session cut short no longer sends you back to first-time setup.** After a restart, a crash or a game
  that would not close, HellForge's stand-ins for three game DLLs stayed in `gamein`. The launcher took that copy for
  an unfinished setup, which then downloaded the build from Steam again. The originals now go back when the launcher
  opens, as on Linux. A copy still not complete opens Check and repair with the file named, and a copy that verifies
  needs nothing from Steam (#374).
- **Windows, sandbox on: alt-tab no longer shows "OpenMem failed. Err=5".** The box came from a tablet driver's
  `Wintab32.dll`, which the game loads and which, in the sandbox, is refused its own shared memory. A sandboxed game is
  now kept from the tablet driver, as on a PC without one: the game has no use for it, and a pen still moves the mouse (#376).
- **A sandboxed game with DLSS on closes at the first ALT-F4.** NVIDIA's telemetry DLL `NvTelemetryAPI64.dll`
  cannot connect inside a low-integrity session and kept retrying during play, so ALT-F4 hung the game. HellForge
  now keeps that DLL out of the sandboxed game: the game exits cleanly and saves its shaders, and DLSS still works
  (#477, #478).
- **Playing with no internet connection on Windows.** With Wi-Fi off or the cable out, Play stopped at the network
  block with "not stopping the game's connections to the internet (error 10065)", asked for administrator consent and
  failed again. It still did on a PC that keeps a network route while offline. Offline, the block is now proved by
  the PC having no route out, or by its refusing a UDP datagram to the internet. While the game runs it is checked
  again every 10 seconds, and HellForge stops the game if it does not hold (#300, #317).
- **Windows: HellForge started from Steam as a non-Steam game finds Steam.** Steam gives such a shortcut an app id of
  its own, and the Steam check and the game inherited it, so they asked Steam about the shortcut instead of
  HELLDIVERS 2. The launcher and the CLI now drop the shortcut's ids as they start (#434, #455).
- **Setup says which link in the game's Steam folder stops it.** A mod manager that links mods into HELLDIVERS 2's
  folder in Steam stopped setup at "Linked/reparse paths are not supported". Setup now names the file and says to
  remove those mods or verify the game's files in Steam (#373).
- **Setup finds the Steam app's download in any Steam library.** With HELLDIVERS 2 in another library than Steam
  itself (`E:\SteamLibrary` with Steam on C:), Steam can put the download in that library's `steamapps/content`, and
  setup only watched Steam's own folder. It now looks in every library, names the game's library on the card, and checks
  the free space on the drive Steam really downloads to ([Steam download](docs/steam-download.md), #476).
- **The launcher says why a session stopped before it started.** "The session runner exited before starting" now shows
  the runner's own reason, which was only in `logs/session-runner.log`. PLAY in an installation that was never synced
  says to run Sync Inventory first, before a session is started ([troubleshooting](docs/troubleshooting.md)) (#360).
- **Save logs to Desktop works after a start that failed.** With no session yet it said "No session logs yet", though
  the reason was in `logs/session-runner.log`. The zip now has a `start` folder with that log and the Linux wrapper's
  logs, with or without a session ([session logs](docs/troubleshooting.md)) (#361).
- **The Mods page no longer freezes the launcher when it opens.** With many mods, each click on 03 MODS froze the
  window for about half a second while the page read the mods folder and drew every row again. It now reads in the
  background, shows the page as it was at once, and redraws only what changed, a few rows at a time.
- **A kept Steam sign-in works more than once.** The Mods page keeps the Steam app sign-in so the next fetch needs no
  phone. Logging on with it told Steam not to remember it, so Steam revoked it and every fetch asked for the QR code (#492).
- **No more `.partial` files piling up in `mods/.unpacked`.** When another program held a zipped mods' cache file
  while the mods were listed, each listing left a `.zip-hashes.json.<id>.partial` behind: a launcher listing them every
  5 seconds left 11,405. Such a write now removes its partial, and the next start removes ones left before (#331).
- **Code mods stuck on "did not compile" after the mod tools were damaged.** An antivirus that removed files from
  HellForge's Zig made every source mod fail in Zig's own libraries ("sub-compilation of libzigc failed"). That failure
  was kept as the mod's, so restoring Zig or running Check and repair changed nothing. HellForge now notices a damaged
  Zig, unpacks it again from its download and builds the mod. Only a mod's own errors are kept, and Build now always
  compiles again (#301).
- **Profiles from an older launcher with capitals in their folder name show again.** Such a folder (`profiles\Avaleine`)
  was hidden from the list, and on Windows it blocked making a profile of that name. It is now renamed to its lowercase
  name, and the selected profile follows it (#260, #323).
- **Syncing a profile again keeps its Forge Credits.** A sync from the live account that kept everything else set the
  profile's Forge Credits to 0. The account's Super Credits are still never taken (#380).
- **Items the live game gave you alone are yours in HellForge too.** An item of a premium warbond held without the
  warbond itself, such as the Killzone weapons some players got for free, was locked with the rest of its warbond.
  Once synced it is served on every profile; only that item, never the rest of the warbond
  ([premium content](docs/troubleshooting.md#premium-content-is-locked), #368, #461).
- **A synced starter profile says why its warbonds are locked.** Some profiles buy the premium warbonds you own with
  Forge Credits: starter, and the first profile of older installations. There the card beside PLAY said "Profile
  synced" while those warbonds stayed locked, and players took it for a sync that failed. It now says they open once
  bought with Forge Credits, and that a new live-like profile has them open at once (#262, #282, #467).
- **A sync that reads nothing says why.** It said "pass the title screen" after ten minutes for every stall. The
  launcher reads the capture's log while the game runs and says within seconds where the login stopped. The game
  never reached the sync (a VPN or DNS tool), or the sync could not reach the servers (a firewall, a proxy). Or
  something showed its own certificate (an antivirus's HTTPS scanning), the game refused the sync's certificate, or the
  servers refused the login ([troubleshooting](docs/troubleshooting.md)). The Linux launcher's port check no longer
  shows in the log as a failed TLS handshake (#464).
- **Sync Inventory says at once when Windows ignores its hosts line.** A VPN, DNS changer or ad blocker that answers
  name lookups itself sent the game straight to its servers. The sync saw nothing for ten minutes, and the launcher
  asked to pass the title screen. The capture now checks that the API's name leads to it before the game
  opens; when it does not, it stops and says what to turn off ([troubleshooting](docs/troubleshooting.md), #463).
- **Sync Inventory with a Windows system proxy on.** With a proxy set in Windows' Internet Settings (a proxy app on
  `127.0.0.1:7897`, say), the game never got past its first request: the capture sent the proxy's CONNECT to
  Arrowhead's API, which answered 400. The capture now always goes straight to the API (#346, #453).
- **A capture that crashes as it starts says why.** It wrote nothing when it crashed before it was listening; its
  `proxy.log` now has the error (#436, #453).
- **Forge Credits no longer show in Super Credits' colours on some starts.** The mod loader could start before the game
  had finished unpacking itself, and its start-up passes then found the game's code still packed. The credits kept the
  Super Credits cyan, and the larger item catalogue for big weapon packs could be refused for the session. HellForge now
  waits until the game is unpacked to the top, and holds the game's set-up until the catalogue has moved (#377, #382).
- **Decal shaders stay on screen far away.** A mod's `decal` shader vanished once the player was about 90 m from it,
  however large its box was: the game judges draw distance by the box's unscaled 1 m size. The decal host's unit now
  counts as 128 m across, so a decal shows as far as the player can see it ([shaders](docs/modding/shaders.md)).
- **A mod's own weapon mesh in the right place on every LOD and its shadow.** A data spec's `mesh` put the shadow 20 cm
  off the gun on an Adjudicator copy (4.5 cm on a Liberator), and hung a Liberator copy's LOD2 on its fire selector. Each
  render and shadow mesh now holds the geometry where the first render mesh does, on the weapon's main bone. With the new
  `"unitSpace": true` the OBJ keeps its own coordinates, the frame the weapon's attachment points are in
  ([data specs](docs/modding/data.md)).
- **SteamOS: Sync Inventory no longer stops at "Wine could not confirm the capture CA".** With Proton Experimental,
  Wine's `reg export` failed after the certificate was in place, and the sync stopped before the game opened. The
  prefix's `system.reg`, which the game loads, is now the proof; a failed export is logged
  ([the certificate check](docs/linux-account-sync.md), #465).
- **Linux: premium content unlocks again.** Test builds since the snapshot signer unlocked none on Linux and the Steam
  Deck: every session said "The snapshot signer's public key cannot be read (Unknown error (0x80090029))". The
  backend runs under Wine, whose crypto cannot import that key. Linux snapshots now use 0.4's seal again, bound to the
  machine id ([the snapshot seal](docs/linux-account-sync.md#the-snapshot-seal), #500, #542).
  - It needs no systemd service, SELinux labels or key in `/var/lib/hellforge`.
  - A snapshot a test build signed says "Sync once more": sync once. That sync installs the updated helper, which
    removes what the signer left.
  - A seal check that fails on the PC's side says so instead of asking for another sync.
  - A Linux session's log names the Proton Sync Inventory uses beside its own.
- **Steam Deck: Sync Inventory with steamapps on the microSD card.** A `steamapps` folder linked to the card's library
  crashed the launcher with "Linked/reparse paths are not supported". HellForge now follows that link and still
  refuses a link at the game folder or inside it. A Steam library HellForge cannot read stops the sync with a message
  ([HellForge on Linux](docs/linux.md)).
- **Sync Inventory on SteamOS no longer stops at "sudo: a password is required".** SteamOS's own sudoers files were read
  after HellForge's rule and asked for a password. The rule is now `/etc/sudoers.d/zz-hellforge-capture`, read last. A
  sync checks sudo first and offers the helper install again, which moves an earlier rule ([the root-owned
  helper](docs/linux-account-sync.md#the-root-owned-helper)) (#356).
- **Sync Inventory's helper installs on SteamOS.** The install stopped at "Read-only file system", because `/usr/local`
  is on SteamOS's read-only image. The helper now goes to `/opt/hellforge` there, and to the next folder that only root
  can change wherever `/usr/local` cannot be used. On SteamOS the installer also lists its sudoers rule for system
  updates to keep ([the sync helper on SteamOS](docs/linux-steamos.md#the-sync-helper-on-steamos)) (#357).
- **Linux: a prefix inside Steam's `steamapps` no longer leaves a launcher that crashes at start.** The installer
  refuses such a prefix folder, a Proton version's own folder included, before it prepares anything. A launcher already
  unpacked there opens a window that says so and what to do ([installing on another
  drive](docs/linux.md#installing-on-another-drive)) (#358).
- **Linux setup gets the supported build with a QR code or SteamCMD, as on Windows.** It offered only the Steam app,
  whose download goes onto the drive that holds Steam: too small on a Steam Deck with HellForge on a microSD card. The
  QR code and SteamCMD download straight into the installation; SteamCMD opens in a terminal window. The Steam app's
  card now says when its drive is too full ([on Linux](docs/steam-download.md#on-linux)) (#365).
- **Linux setup names the folder Steam really downloads into.** The "Use the Steam app" card named
  `<Steam>/steamapps/content`, but the Linux Steam client often downloads under `<Steam>/ubuntu12_32`, as on a Steam
  Deck. The card now names both, and the folder it found once Steam has written to it ([Steam's
  download](docs/linux.md#steams-download-of-the-supported-build)) (#359).

### For mod makers

- **SDK 24: other mods' stratagems under your headings.** `place_mod_stratagem` lists another mod's stratagem, by
  its name, under a heading of yours, where that mod left it in a vanilla section
  ([vanilla stratagems under your headings](docs/modding/content.md#vanilla-stratagems-under-your-headings)).
- **SDK 23: the whole stratagem selection screen.** `place_stratagem` lists a vanilla stratagem under a mod's
  heading, in any order, and a vanilla heading left empty is hidden, so a mod can replace Offensive, Supply and
  Defensive with headings of its own. `set_stratagem_icon` gives a vanilla stratagem a mod's icon without replacing
  the game's icon textures ([vanilla stratagems under your headings](docs/modding/content.md#vanilla-stratagems-under-your-headings)).
  The launcher now accepts mods that need SDK 22 and 23.
- **SDK 22: texts of a mod's own.** `add_text` gives a string a text id the game's text lookup answers, for the game's
  widgets that take an id, such as a tab bar's labels ([texts](docs/modding/ui.md#texts-for-the-games-own-widgets)).
- **`content()` lists weapon patterns.** Mods' `add_pattern` paints come last as `HF_KIND_WEAPON_PATTERN`, with their
  paint item, base, name and swatch, so a mod can offer them in a picker of its own
  ([finding content](docs/modding/content.md)).
- **SDK 21: effects on entities, enemies near a point and the armory's weapon.** `play_effect` hangs particles on
  an entity's node, and with `HF_EFFECT_SHARED` every machine of the lobby plays them too, as a Coolant Pack's steam.
  `find_enemies` lists the living enemies within a radius, nearest first, with health and faction. `armory_weapon`
  gives the weapon selected in the Armory or shown on the customize screen ([world calls](docs/modding/world.md)) (#4).
- **An added weapon's armory traits can be set.** `hf_record` and `hf_set` on `LoadoutEntry` reach the weapon's own
  loadout entry, so its trait labels (armour penetration, Explosive, Stun...) change for that weapon only. Before, both
  found no record ([what it shares](docs/modding/content.md#what-it-shares)) (#1).
- **Stats mods can edit content that code mods added, by name.** In `hellforge-stats.json`, a mod's projectile, damage
  type or explosion goes by `"<mod id>:<name>"`, as a target and as a reference's value
  (`"damage": "you.mod:plasma_burn"`). Explosions also go by type, 1 to 422. A name no loaded mod added is refused, with
  the reason in the mod's log ([mods' content by name](docs/modding/stats-mods.md#mods-content-by-name), #471).
- **`hf_global_EngineApi`'s fields say what they are.** `table` is now `application` and `scene_graph` is now `unit`:
  the engine's C API keeps one table per domain, and these two are the Application and Unit functions. A mod that
  read either field by its old name needs the new one; the offsets are unchanged (#335).
- **`modloader.log` follows edits that wait for their tables.** The "deferred edits" line names the tables the waiting
  edits wait for, and a later line says when they apply. The count waiting at first differs between PCs, as the tables
  load at different times. Before, nothing said that they applied later (#352).
- **A mod can ask for more room on level-11 maps (SDK 17).** `generation_capacity` enlarges the map generator's lists
  of locations, minimap shapes, mission stamps and objective places for the largest request among the installed mods.
  The mod need not be the one that added the level. Without a request nothing changes
  ([room in the map generator](docs/modding/hooks.md#room-in-the-map-generator)) (#364).
- **More lists a mod can enlarge on level-11 maps.** `generation_capacity` also takes the important locations
  (objectives, outposts, points of interest and their satellites) and the linked locations, up to 1024 each. They stay
  as the game has them unless a mod asks, and mods built before these fields keep working (#366).
- **Room for a larger route graph.** `generation_capacity` takes the route graph's nodes (up to 2304), edges (up to
  3456) and road points (up to 65520). The game adds nodes and edges without a check, so a map with more route cells
  than the game's needs them. Unasked, the graph stays as the game has it (#366).
- **Where the map generator's arrays are.** `generation_capacity` also fills in each array's offset in the generator's
  block and the elements it holds (`regions`, by `HF_GEN_...` name), so a mod reads them instead of keeping offsets (#366).
- **Your own pixel shaders in data mods.** A data spec's `shader` resource puts a compiled shader in one of three hosts,
  `decal`, `transparent` or `refract`, and HellForge builds the materials and a unit for it. A shader that does not fit
  its host is refused with the reason, shader headers name what each host can read, and a mod with a shader counts as
  unchecked for mod sync ([shaders](docs/modding/shaders.md)) (#265).
- **HellForge follows per-player lists a code mod moved.** A mod that moves the player, customization, avatar or score
  manager's lists and rewrites the game's instructions for them keeps HellForge's events, actions, armor passives and
  perks. HellForge reads each offset from those instructions ([hooks](docs/modding/hooks.md#fields-a-mod-moved)) (#348).
- **HellForge follows entity records a code mod moved.** A mod that makes room for more entities moves the entity
  manager's records and rewrites the game's instructions for them. HellForge's player, heal, stats and weapon events
  and its actions then read the records where those instructions address them
  ([hooks](docs/modding/hooks.md#fields-a-mod-moved)) (#362).
- **Mods cannot hand out paid items.** The loader refuses a mod's hook or write on the game's ownership checks and
  paid purchases, and takes back any paid item the session's backend says the player does not own. `HasCatalogueItem`
  is call only ([premium content](docs/modding/concepts.md#premium-content)) (#403).
- **A mod's `write` over code HellForge checks turns that feature off.** Such a write used to pass as one of
  HellForge's own rewrites. The offsets and capacities of the moved lists above are the exception (#348).

### For launcher developers

- **Custom planets from the CLI.** `play` and `settings` take `--war custom`, and `planets` prints the installation's
  planet modifiers and changes a planet's enemy, subfactions and enemy groups (`--planet`, `--faction`, `--subfactions`,
  `--enemies`, `--reset`, `--reset-all`); `--catalogue yes` lists the keys
  ([external launchers](docs/external-launchers.md#planet-modifiers)).
- **A new installation plays before its first Sync Inventory.** HellForge no longer ships the game's catalogues
  (under Changed). Until a sync, which runs in HellForge.exe, sessions use the built-in catalogue (0.4's, in
  `app\catalogue-default`) ([step by step](docs/external-launchers.md#a-launcher-of-your-own-step-by-step), #296).
- **`play` says why a session stopped before it started.** "The session runner exited before starting" now ends with the
  runner's own reason from `logs\session-runner.log`. `play` first puts back the SDK stand-ins a session cut short left
  in the game copy, as HellForge.exe does when it opens. A copy still not complete names the first file that is wrong or
  missing ([sessions](docs/external-launchers.md#sessions), #360, #374).
- **`mods` lists mods in folders around them.** Such a mod's `folder` is its own folder inside the one in the mods
  folder. `mod-remove` deletes the outermost folder that holds only that mod, and `removed` names it
  ([external launchers](docs/external-launchers.md), #451).
- **Several mods in one CLI call.** `mod-remove --ids a,b,c` and `mod-switch --ids a,b,c --on yes|no` change a list
  of mods, and `mod-add` takes `--file` more than once. The mods folder is read once for the whole list instead of once
  per mod, so a launcher sending 30 mods no longer waits for 30 reads. Every id is checked first: one unknown or refused
  id changes nothing. The answer counts `done` and `failed` and lists each mod. `mod-order` no longer reads the folder
  twice ([external launchers](docs/external-launchers.md), #389).
- **`mods` shows what the Mods page shows.** Each mod now has `unsupported`, `premium` (the premium items it was built
  on), `url` and `icon`. A source mod also has its `build`: built, failed to compile (with the compiler's message) or
  due at the next session. The tags add `native`, `premium` and `unsupported`
  ([source mod builds](docs/external-launchers.md#source-mod-builds), #390).
- **`logs --export` works with no session yet.** It zips the logs of a start that failed, in a `start` folder with
  `session-runner.log` (and the Linux wrapper's logs), and prints `"run": null`
  ([logs](docs/external-launchers.md#logs), #361).
- **Commands for mod authors.** `assets-check`, `assets-strip`, `assets-rebuild`, `steam-signout` and `unit-joints` are
  new, and `package-mod` takes Arrowhead's bytes out first and prints `assets` ([mod tools](docs/modding/tools.md)). The
  `problems` of `mods` also name a mod's patch file that was written over through its staged link (#306).
- **The HellForge war from the CLI.** `play`, `settings` and `fetch-war` take `--war hellforge` (the default for new
  installations) and `--war-server <url>`; `settings` prints `warServer`, and `HELLFORGE_WAR_SERVER` overrides it.
  `fetch-war` fetches the HellForge war unless the saved war is the live one, and prints `war` and `server`
  ([docs/external-launchers.md](docs/external-launchers.md)) (#393).
- **The CLI reaches the war options and mod sync.** `settings` takes `--deal-subfactions`, `--deal-seaf` and
  `--war-seed`, and the Sharing card's switches `--share-mods`, `--list-public`, `--show-edited-stats` and
  `--host-stats`. The new `mod-sync` lists the trusted, blocked and downloaded mods, and untrusts, blocks, unblocks or
  deletes the downloads. Both check every option before they change anything, so a refused call has changed
  nothing ([profiles and settings](docs/external-launchers.md#profiles-and-settings),
  [mod sync lists](docs/external-launchers.md#mod-sync-lists), #391).
- **The CLI reaches weapon levels and the MOD SYNC prompt.** `weapon-levels` reads and sets a profile's weapon mastery
  levels between sessions, as the profile page does. `mod-sync-offer` shows the running session's MOD SYNC offer, with
  each mod's TRUST warning and the answers that apply to it, and sends the player's answer, as the Play page's card
  does. It is cheap to poll, shows only the running session's offer, and leaves the answer to the game when the game
  shows the prompt itself
  ([weapon levels](docs/external-launchers.md#weapon-levels), [the MOD SYNC prompt](docs/external-launchers.md#the-mod-sync-prompt), #392).
- **Downpatch files from the CLI.** `downpatch-create` makes a downpatch file from the Steam build, and
  `downpatch-apply` installs from one ([docs/external-launchers.md](docs/external-launchers.md), #521).
- **The kept installer from the CLI.** `installer` prints the installer an installation keeps (`kept`, `kind`, `file`,
  `version`, `bytes`, `sha256`, `notKept`), and `installer-copy --out <folder>` copies it with the same checks as
  Settings ([external launchers](docs/external-launchers.md), #530).
- **`versions-switch` picks the version sessions play with.** The installed launcher stays; the version's programs go
  into `app\` but `app\launcher\`, and the installed version's wait in `app-versions\.installed\`. While one is played
  with, `app\cli\` is that version's CLI. `versions` prints `playing` and `supported`, each kept version's `playing`, and
  `problem` for playing with it. `versions-keep` puts the installed version back first, and fails if it can't
  ([external launchers](docs/external-launchers.md#kept-versions), #534).
- **Kept versions from the CLI.** `versions` lists the versions an update kept. `versions-switch --to <name>` swaps
  one in from a copy in `temp` once the CLI and `--wait-pid` processes end, and writes `logs/version-switch.json`.
  `versions --keep <1-5>` sets how many updates keep, `versions-keep` is the keep step for a launcher that installs
  updates itself, and `HellForge-Setup.exe --switch <installation> <name>` switches without the CLI
  ([external launchers](docs/external-launchers.md#kept-versions), #531). `versions-keep --fresh-mods no` carries the mod
  list over instead of starting it empty (#532).

### For contributors

- **Nightlies have a Linux installer:** `HellForge-Nightly-Linux-Installer.tar.gz`, once this workflow is on `main`
  (#309).
- `tests/HellForge.LocalBackend.Tests` needs the game's catalogues: `HELLFORGE_TEST_CATALOGUE` names a folder with
  `progression-data.json` and `item-catalog.json` (an installation's `catalogue` folder after a sync). Without one the
  suite is skipped with a warning. CI takes them from a private test-data repository
  ([CONTRIBUTING.md](CONTRIBUTING.md#building-and-testing)) (#296).
- A "Docs lint" CI job keeps docs and code comments readable. It checks page types, paragraph, sentence and page
  sizes, Markdown structure, links and filler words, plus code comment blocks of over 10 lines. Existing text is in a
  baseline, and a pull request sees what it adds ([CONTRIBUTING.md](CONTRIBUTING.md#writing-docs-and-comments))
  (#277).

## 0.4.0-beta (2026-11-05)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.4.0-beta). Engine 0.1.47, mod SDK 16.

### Added

- **Experimental: change mods without restarting** (Settings > Experimental, off by default). Stats mods, data mods
  and code mods that declare `"live": true` switch while the game runs, on the Mods page and when you join a friend
  with other mods (APPLY AND JOIN). Whatever cannot change live waits for a restart, as before. Mod SDK 16:
  `hellforge_mod_unload`, `load_phase`, `unhook` and `HF_EVENT_MODS_CHANGED` ([live mods](docs/modding/live.md)) (#65).
- **Experimental native Linux launcher and setup.** The launcher runs natively while the game stays under Proton in
  HellForge's offline network namespace. Setup confirms Steam ownership before copying the game and fetching the
  mod tools; Settings can remove the HellForge installation and its desktop shortcut without deleting the
  Proton prefix (#90).
- The Mods page shows what a code mod says it is doing ("In game: ..." during a session, "Last session: ..." after it),
  for mods that tell it (SDK 16) (#84).

### Changed

- **Linux: co-op over Steam relays is on by default.** Without it a Linux session finds lobbies but every join times
  out. It now starts on for everyone (an earlier "off" that was only the old default is not kept), and turning it off
  in Settings > Multiplayer is still your choice. While it is off, or could not open (no `pasta` or `python3`: the
  session now starts without co-op instead of refusing), the lobby browser says so on each lobby and asks before a
  join; yes turns it on in the running game, through the launcher, and keeps it on for later sessions. Your own Public
  lobby is not listed while nobody could join it.
- **Public lobbies open up: you decide which mods you trust.** With your game sandboxed, a stranger's lobby running mods
  that run code or carry unchecked data is no longer out of reach: MOD SYNC asks you to TRUST each one, after a warning
  of what the sandbox doesn't stop. A mod you trust is stamped with its content hash and downloads without asking from
  any lobby after that, so Quick Play can take you straight in. Your trusted list lives with your mods, so updating
  HellForge leaves it alone, and the Mods page takes a trust back. Without the sandbox, a stranger's such mods are still
  yours to install. HellForge's verified list is now just its own mods, built into each release; nothing is fetched
  for it any more. Hosting, the mods you share reach anyone who joins and trusts them, so turn sharing off before
  hosting with something you haven't released.
- **A trust given in a sandboxed game holds only in the sandbox, a Steam friend's mod too.** Any mod in the game can
  answer the MOD SYNC prompt as you would, so a TRUST from inside a sandboxed game no longer lets a mod run unsandboxed
  later; the warning and the Mods page say so. Trust it again outside the sandbox (unsandboxed, or on the launcher's
  prompt) to play it there. Trusting a mod again never narrows a trust you already gave it.
- **Quick Play and SOS go to a lobby you can join first.** The game's own search leaves out a stranger's lobby whose
  mods wait for your trust while other lobbies need none, so Quick Play doesn't stop at a TRUST prompt; when it is the
  only one, it is still found. The lobby browser lists them all, as before.
- **A new look for the lobby browser.** The terminal's lobby browser is now laid out like the game's own Social
  menu, in HellForge red: lobby cards two by two in pages, each with a coloured edge for what joining it takes, the
  filters on the left, QUICK PLAY on the right and the game's hint strip along the bottom. Clicking a card (or Enter)
  opens the lobby's pop-up with its squad, what joining changes and JOIN; Space is Quick Play (#245).
- **The lobby browser shows what you can join first.** Lobbies you can join are at the top, and lobbies no setting can
  let you into are hidden while there are others; Show can't join (or H) shows them. Each row says in a word or two what
  keeps you out ("Needs sandbox", "Host must update", "Needs mods") instead of a sentence cut short. A lobby's details
  list every mod in the way that fits, and say how many more there are instead of cutting names off. When no lobby
  can be joined, the browser says so, names the mods most of them need, and suggests hosting a Public lobby.
- The lobby browser API lists the mods that keep the most
  lobbies out (`needed`) and gives lobbies you can join first.
- After a crash the Play page says "The game crashed." with the game's exit code and what it means, instead of
  "Session ended.", and offers Save logs to Desktop beside Save crash report (#84).
- Sessions that ended in a crash keep their logs past the newest ten, the five newest of them, so a crash report can
  still be made a few sessions later (#84).
- A crash leaves a small dump in the session's logs (the game's threads and the memory they point to, not all of
  it), also without the Crash dump setting, which now only makes it a full memory dump. Save logs to Desktop includes
  it (#84).

### For mod makers

- SDK 16: `set_status`, a mod's line for the player, which the Mods page shows on its row (and `mod-status.tsv` in the
  session's logs); and `HF_EVENT_SESSION_END`, the session's end, when the launcher stops it (the session runner waits
  up to 2 seconds for the mods) or the game quits normally (#84).
- `modloader.log` gives each code mod's version and its DLL's SHA-256, and, for a DLL that does not load, Windows'
  error ("error 126: The specified module could not be found.") (#84).
- `modloader.log`, each mod's log, `steam-cloud.log`, `session.log` and `backend/multiplayer.log` start with the local
  date and time they were opened and the offset from UTC: their lines give only a time of day (#84).
- The crash note in `modloader.log` also covers heap corruption, stack overflows and integer divide by zero, and notes
  the first four faults of each kind instead of the first four in all (#84).

<!-- markdownlint-disable-next-line MD024 -->
### Added

- **Medals and spending what you earn.** A won mission now pays medals (2 at Trivial up to 10 at Super Helldive), and
  the operation's card on the war table shows what its missions pay. Medals unlock warbond pages and items, requisition
  buys stratagems and store items, samples buy ship module upgrades, and requisition buys weapon attachments. Each
  purchase is saved to your profile. Before, claiming a warbond item failed with an error and medals could only come
  from the map. Premium warbonds still need to be owned in the normal game (#232).
- Mod weapons get a page in the in-game editor, in their base weapon's section. Setting `own_all = 1` on the weapon
  (`HfWeapon`) gives it its own copy of every record its base has, so the page shows everything the editor can change
  while the game runs. Without it, the page shows only what the weapon owns, and a weapon that owns nothing gets no
  page. Editing a mod weapon's page never changes the weapon it copies. (#177)
- With the sandbox on, the session log now names what the sandbox refused the game, by the overlay or module that
  asked (Steam's, NVIDIA's, Discord's, RivaTuner's overlays and others), and `result.json` lists each object. This is
  what tells which overlays can be given what they need.
- The ship's information terminal, across from the Armory, now opens a lobby browser instead of an error about
  Arrowhead's news service. It lists every HellForge lobby on any planet and difficulty, with what joining each takes
  (ready, a download, your trust, or why you can't), filters for joinable, friends' and difficulty, and joins with the
  lobby's invitation. Using the terminal, the camera glides up to its screen and the browser fills it. Ctrl+L in the
  in-game editor opens it too. QUICK PLAY joins the best lobby you can join, a friend's first. Lobbies a setting
  hides (strangers' with Play with strangers off, or ones with host-enforced stat changes) are listed with the setting
  that lets them in, which you can turn on from the browser for that session.
- The Play page says when your premium content (warbonds, Superstore items, DLC gear you bought) isn't in the profile
  because it was never synced, or its sync was for another Steam account, and syncs it from there. A synced profile
  gets an "Update profile sync" button beside PLAY for after you buy or unlock something new (#206).
- Premium warbonds you don't own look locked in Acquisitions: their art is darkened, with a padlock in the middle and
  lines in from the corners, and their pages show nothing bought (an unlock-all profile showed every item there as
  bought). Ownership follows your profile's sync, the same as what the game lets you use, so a warbond unlocks there
  once you buy it in the live game and sync again. HellForge draws this from your own game copy when a session starts
  (#206).
- Super Credits become Forge Credits, HellForge's own currency: the pickup on the map shows the Forge Credit card and
  the currency icon is the Forge Credit's. HellForge draws them from your own game copy when a session starts (#224).
- Forge Credits are earned: a pile picked up on a mission pays everyone in the squad the same amount, as Super Credits
  do in the live game, and the Super Credits on warbond pages pay Forge Credits. Your balance shows where Super Credits
  did. On every profile but unlock-all, a premium warbond you own in the live game now opens once you buy it with Forge
  Credits (its Super Credits price); a warbond you don't own still can't be bought. Unlock-all profiles open your owned
  warbonds as before (#225).
- Medals and requisition slips picked up on a mission now pay out the same way, with the card on the right, for everyone
  in the squad. Every player keeps their share, not only the one who picked it up, and a pile pays once, also after a
  restart. Premium warbonds your profile's sync shows you don't own show WARBOND LOCKED instead of a buy button
  (#224, #225).

- Difficulty 11's SEAF Artillery side objective now has only Explosive, High-Yield Explosive and Mini Nuke shells,
  and a quarter of them are nukes. Napalm, Smoke and Static Field shells don't spawn there
  (`HF_DIFFICULTY_HEAVY_ARTILLERY`, on in the Hell Forge difficulty).

- **Nightly builds** for testers: each night that the `dev` branch changed, an untested build of it is published on
  GitHub as the Nightly pre-release (`HellForge-Nightly-Setup.exe`). Its version, as the launcher shows it, reads
  `-nightly.<date>` (`0.4.0-nightly.20261102`), so it is never taken for a release. Releases stay the builds to play
  on ([CONTRIBUTING.md](CONTRIBUTING.md#nightly-builds)) (#211).

<!-- markdownlint-disable-next-line MD024 -->
### Changed

- The in-game editor says when a stratagem change takes effect, as the game reads it: cooldown and call-in time from
  the next call, the Orbital Laser's tracking speed, search radius and re-search interval at once (also on a laser
  already firing), its duration from the next call-in, and uses from the next mission. It said "next mission" for all of
  them (#234).
- A lobby that refuses you for another HellForge version now says whose HellForge is older: the host needs to update,
  or you do.
- Difficulty 11 pays 50% more XP and medals than Super Helldive: 2250 XP (was 1800) and 15 medals per won mission (#232).
- The Mods page's second group is called CLIENT ONLY instead of COSMETIC: besides cosmetic packs it holds Lua mods,
  which aren't cosmetic. Nothing about these mods changed; friends still don't need the same ones (#180).
- **Setup gets the supported game build from Steam itself.** When Steam has another HELLDIVERS 2 build, setup offers
  three ways to get the build HellForge runs for your own account. Scan a QR code with the Steam app on your phone
  (the default): setup downloads the build from Steam's servers and copies whatever your Steam install already has.
  With no phone, sign in with SteamCMD: setup gets Valve's own SteamCMD and opens it with everything filled in, and you
  type your password into SteamCMD's window, never into HellForge. Or use the Steam app on your PC, which downloads
  it through its console. Every file is checked against Steam's hashes, and nothing of a sign-in is kept: SteamCMD's
  remembered sign-in is removed after it runs, and SteamCMD itself once the build is in place. Setup also finds the
  Steam app's download in the Linux client's `steamrt64` folder. HellForge no longer downloads build patches from
  files.hf-mod.com, so it hosts no game files. When Steam won't allow the download (a game borrowed through Family
  Sharing), when SteamCMD can't be set up, or on Linux, setup shows the Steam console commands (#205).
- **Modded co-op is much easier to get into.** Only mods that change what every player's game needs must still match:
  - Stats-only mods, and mods whose patches change only textures, materials, sounds, fonts or text, are now each
    player's own ("PER PLAYER" on the Mods page). Joining a host who runs different ones works, and a short note
    names them. A mod's author can set this with the manifest's new `"coop"` field.
  - HellForge's bundled mods count by their co-op level, not their files, so most HellForge updates no longer split
    players.
  - **Play with strangers is now on by default while your game is sandboxed**, and off otherwise. A choice you make in
    Settings > MULTIPLAYER still wins, and "Use default" goes back to it. A setting an older HellForge saved is kept
    (they saved off unless you turned it on): "Use default" switches to the new default. The first time the default
    applies, the launcher shows the stranger warning once.
  - **Players on HellForge 0.3 still play with you.** Their lobbies show on the Galactic Map and in the lobby browser,
    yours show in theirs, and joins work both ways, MOD SYNC included. A lobby with Hell Forge's difficulty or Vanilla
    Plus on is not listed for 0.3 players, though 0.3 friends who run the same mod still join it. Versions before 0.3
    can't join you, and you can't join them.
  - A mod's author can give it a `"coopLevel"` in its manifest: players whose copies have the same level play together,
    whatever version of the mod each has, so a fix release no longer splits them.
  - With more than 50 HellForge lobbies listed (the most Steam returns in one search), lobbies you can join right away,
    with your mods or after a download, are searched for and shown first.
- A code or raw-data mod that mod sync downloaded now plays only while HellForge's verified list names it or you trust
  it: one taken off the list, or one you untrusted, waits for your trust again.
- Mods on HellForge's verified list download from any host, not just Steam friends.
- `.rar` and `.7z` mods work everywhere: HellForge unpacks them itself, where it used Windows' `tar`, which could only
  on Windows 11. A `.rar` or `.7z` dropped straight into the mods folder is unpacked into a folder too, instead of being
  ignored.
- Sessions start a few seconds sooner: the in-game editor's catalogue is built once instead of on every check (#147,
  #149).
- The in-game editor's catalogue is split into a file per category. As one file it had reached 48 MB of the 64 MB the
  editor reads, and it grows with every category the editor gains. If a catalogue file can't be read, the editor now
  names the file and says why (missing, too large, or from another HellForge), instead of always saying it's missing. (#176)
- Mods together can add 512 weapons and entities, up from 192. Past 2,048 network types, HellForge widens the game's
  network type index from 11 to 12 bits for that session, and only then, so smaller mod sets play exactly as before.
  Weapons still run out sooner (the game keeps 4,096 catalogue items), and an entity whose base uses a small game table
  can still be refused; each refusal is in the mod's log.
- The game tables weapons and stratagems use grow when mods would fill them: HellForge builds a full table again with
  twice the slots its rows need and rewrites the game's code that reads it, so large weapon packs are no longer refused
  for want of rows (the loadout index alone stopped at 193 more weapons; 300 copies of a weapon grow 13 tables). Other
  tables still refuse what does not fit.

### Fixed

- **Linux: controllers work in a sandboxed game.** The sandbox's device folder held no input device at all, so no
  controller of any kind reached the game, only keyboard and mouse. It now holds the game controllers connected when the
  session starts (wired or Bluetooth), and still no keyboard, mouse or virtual input device: those stay out, so code in
  the game can't read what you type elsewhere. A controller connected while the game runs needs the next session
  (#254).
- **Linux: after MOD SYNC's Restart, a sandboxed game starts again.** The game closed and the launcher never started it
  with the host's mods: the sandbox stopped the game before the session noted why it stopped, so the launcher did not
  know to restart it. The session now notes it either way. The game ending because HellForge stopped it (STOP, or a mod
  sync) is no longer reported as a crash.
- **Linux: joining a host whose mods include a source mod no longer loops.** After MOD SYNC downloaded the host's mods
  and restarted the session, a source mod among them was never compiled (Linux builds source mods before the session,
  and only the player's own were built), so the session left it off, the host refused the join again, and MOD SYNC
  asked for another restart. The build before the session now builds the host's mods too.
- If your game was launched straight into a lobby, weapons other players' mods added could stay dead on your screen for the
  whole session. They now work however you joined.
- With the sandbox on, the game could freeze for 30 seconds as it started, and sometimes crash (0xC0000005 in dbgcore.dll), on
  a PC with a tablet driver: its Wintab32.dll faults as it loads, and the session's crash dump waited for it (#235).
- On Linux, Sync Inventory said "Sign in to Steam first" whenever its Steam check failed for any reason, and left no
  log. It now gives the check's own reason, keeps the last refusal in `logs/sync-refused.txt`, and won't start while a
  HellForge session that the launcher didn't start itself is still running (#112).
- On Linux, a session's sandbox check could test a different Steam Linux Runtime layering from the one the session
  runs, and then said "the self-test ran in host mode" even when only the runtime differed. The check now tests the
  session's own choice, names both runtimes when they differ, and keeps the self-test's full output in
  `logs/sandbox-self-test.txt` (the launcher's own output goes to `logs/sandbox-readiness.txt`) (#112).
- On Linux, a game that crashes as its window opens because Proton's Wine lacks a text-input function the game needs
  (seen with a Wine 10 Proton) now says so after the crash, and that Proton 11 or Proton Experimental fixes it (#112).
- Linux: on a new Proton prefix the sandbox self-test failed during setup and was never run again, so sessions ran
  unsandboxed with "the self-test did not report its runtime mode". It now runs after the prefix is made
  case-sensitive, a failure says its real reason, and Check and repair tests it again (#112).
- On Linux, with HellForge Difficulty on, the game crashed when a mission was selected, at the hellpod, or when the
  ship started moving to another system (#21, #166). A diagnostic of HellForge's own, which watches each new map with
  the processor's debug registers, did not recognise its own traps under Proton and handed them to the game, which
  ended. The diagnostic is now off unless it is turned on (`HELLFORGE_DIFFICULTY_FIELDWATCH=1`), which also ends the
  short freezes at Esc and mission select. When on, it recognises its own traps under Proton, turns itself off once it
  has what it needs, and stays off on a PC where the self-test it runs first fails (#124, #127, #197).
- Sync Inventory's "The capture could not start: see proxy.log" now says why and what to do: a security program
  blocking or stopping the capture (named, with the exact file to add to its exclusions), another program on port 443
  (named), the certificate refused, no internet, or the administrator prompt declined; a hosts file problem (below)
  also names the security program to allow. A capture slow to start is reported after a minute. An
  earlier sync's capture still running is stopped by the next sync, so restarting the PC is no longer needed for it
  (#160).
- In a sandboxed session the in-game editor dropped the EDITED mark from your saved changes once you closed and opened
  it again, as if they were gone. They were kept, and they now show as saved (#234).
- The lobby browser and Quick Play no longer offer a full squad of 4 as joinable ("4 / 8"): the game's lobby has 8
  places, a squad 4. A full squad's listing now has no free slot.
- Armory icons that go blank (the FAQ's known issue): with `--toaster_mode` in Settings > Launch options they never
  appear, because it turns the game's texture streaming off and the game draws its Armory icons only once their
  textures have loaded. The launcher now says so under the box and when the session starts. For every other case,
  `modloader.log` now names the icons the game stopped drawing, so a Save logs zip shows what they wait for.
- A mission whose report listed heavy loot got a reply the game refuses, so that mission's rewards screen could come
  up empty. Heavy loot is still added to your profile (#232).
- A mission is paid once. If the game sent the end of a mission again (its reply lost), it paid the XP, requisition,
  medals and samples a second time. Thanks to diemitze, whose PR #27 found it (#232).
- Acquisitions lists the warbonds newest first, as the live game does. It listed them oldest first, with Helldivers
  Mobilize at the top (#206).
- On Windows 10 21H1 and older or unpatched Windows 10 PCs, HellForge Setup closed without a word, leaving ".NET
  Runtime" and "Application Error" entries (0x80131506) in the event log. On a newer processor HellForge's programs need
  Windows updates from October 2024 or later. Setup now starts on such a PC and says which Windows it has and what to
  update to, and can open Windows Update (#14).
- HD2R Editor (HD2Runtime's own in-game editor) doesn't work on HellForge, but HellForge loaded it anyway, on the same
  F8 key as its own editor, with nothing to say why. The Mods page now marks it UNSUPPORTED and keeps it switched off,
  so it can't take F8 or slow the game down, and says to use HellForge's own editor (F8 in game) instead. HD2Runtime
  and the Lua mods made for it still run.
- Big frame drops with a Difficulty 11 mod on: HellForge left a developer's diagnostic for the war table's map
  previews running, which interrupted the game each time it read the map's size. It is off now, so Difficulty 11
  mods don't need to be switched off any more.
- A mod stratagem's page in the in-game editor could edit the vanilla stratagem's entity or projectile: it showed the
  fields of records the mod's entity still shared with its base, and of a vanilla projectile the entity fired. The page
  now shows only what the mod owns. (#177)
- A mod entity with `own_all = 1` (`HfEntity`) refused live edits (`set_live`, the in-game editor's saved values) of
  any record it hadn't also named in `own_components`, saying it had no record of its own when it had one. (#177)
- New profiles (Starter) had difficulty 1 locked: no level-1 missions showed on the war table, and the difficulty
  bar jumped to the highest level when you left a planet. Every profile now has it unlocked (#230).
- New profiles (Starter) had an empty Ship Module page ("under construction"). Every profile now has the six ship
  module tracks (#233).
- On some PCs every session stopped at Launching with "The game could not be prepared for the local backend", while
  the normal game started fine: the game got past the point where HellForge edits it before HellForge froze it. HellForge
  now checks for that point more often and freezes the whole game in one step, rather than one thread at a time after
  listing them.
- With the sandbox on, the game could stop at STEAM NOT DETECTED while HellForge said the session was running. The
  game reaches Steam through HellForge's Steam broker, which was started after the game and could be late, for example
  while an antivirus checked it, or could fail to reach Steam. The game now starts only once the broker has Steam
  (the launcher shows "Waiting for Steam..." meanwhile, and Stop ends the wait). If
  the broker can't reach Steam, PLAY stops and says why (Steam not running or signed in, or running as administrator),
  and the session log says if the broker stops during play.
- The network census in every session wiped the game's error code after each call it watches (connections, name
  lookups, programs started): a failed connection read back as no error.
- A game that crashed while starting showed "The game could not be connected to the local backend.", as if HellForge's
  backend were the problem (#203, #212). It now says the game closed while starting, with its exit code and, when
  Windows recorded the crash, the file the game crashed in. When that file belongs to another program that puts itself
  into games (an overlay, a recorder, RGB or security software), the message names it as the one to close. The crash
  report carries Windows' record too, also for crashes later in a session.
- When Windows 11's Smart App Control blocked HellForge, the launcher showed only Windows' "An Application Control
  policy has blocked this file". It now says which file Windows blocked, that it is because HellForge's files aren't
  signed yet, and what you can do, including that Windows may not let you turn Smart App Control back on once it is
  off. Setup and the launcher warn before you install or play while Smart App Control is on, a mod whose DLL Windows
  blocked says so in its log, and the session log says whether Smart App Control was on.
- With the sandbox on (Settings > Sandbox), a Steam Controller and other controllers that work only through Steam
  Input did nothing in the game, and nothing said why (#94, #204): Steam Input can't reach a sandboxed game yet. While
  the game runs, the launcher now names the controller Steam Input is handling and says it won't work, and that Steam
  may send its desktop keys instead (A presses Enter, which opens the chat). Xbox controllers work. Settings > Sandbox
  says so too.
- The game sometimes closed its window but kept running, and had to be ended in Task Manager. If the game is still
  running 30 seconds after its window closes, HellForge now ends it and finishes the session as STOP does, so your
  settings and saves are still kept. Ending the session runner from Task Manager no longer leaves HellForge's backend or
  Steam helper behind, and Save logs to Desktop lists which of the session's programs were still running.
- "The game needs a Microsoft runtime this PC does not have" (the game's MSVCR110.dll, from the Visual C++ 2012
  Redistributable): setup and PLAY now download Microsoft's installer and install it themselves, after Windows asks for
  permission. You only get the download link when that fails, with the reason. This also covers installations set up
  with 0.2, a runtime Windows lists as installed whose DLL is gone (it's repaired), a 32-bit copy of the DLL put in
  System32 by hand, and the newer runtime's VCRUNTIME140_1.dll, which an older 2015-2019 install doesn't have.
- Every start sat on a black screen for minutes if you ended your sessions with STOP or by closing the launcher: the
  game saves its shader cache only when it closes by itself, and STOP ended it without asking. STOP now asks the game
  to close and waits up to 30 seconds for it before ending it (#194).
- The first start of a new installation built the shader cache from nothing even when the normal game already had
  one. A new installation now starts from the normal game's shader cache. While the game builds one, the launcher says
  "Building the shader cache (first start only, this can take a few minutes)..." instead of "Running" (#194).
- Premium warbond stratagems could be used without owning their warbond, for example from an unlock-all profile. A
  stratagem's loadout entry was served on its own, without the warbond's token, and the game took it as the stratagem.
  It now follows the stratagem, and the same goes for a premium weapon's attachments.
- Sync Inventory failed with "progression.location.warId must be an integer from 0 to 4294967295" when the ship
  wasn't at a planet in the normal game. The import now takes the ship's name, and the profile keeps its own location.
- On a standard (non-administrator) Windows account, Sync Inventory never opened the game, or said "The capture
  finished without an inventory" after a capture that worked, until the launcher was run as administrator. The capture
  runs as the administrator who answers the prompt and kept its folder to that account; it now shares it with yours.
  A sync that ends without an inventory now also says whether the game never started, closed before logging in, or
  ran without reaching the title screen, and says so while the sync still waits.
- Sync Inventory failed at once when Windows' hosts file was read-only, missing, or held open for a moment by another
  program such as an antivirus scan (#160). The sync now writes a read-only hosts file and sets it read-only again
  straight after, so it stays read-only even if the sync crashes; creates a missing one and deletes it afterwards; and
  waits a few seconds for a file another program holds. When the change still can't be made, the sync says why: which
  program holds the file, or that security software (Microsoft Defender's SettingsModifier:Win32/HostsFileHijack)
  blocked or undid it. Clean up says the same instead of asking you to edit the hosts file.
- During Sync Inventory the normal game showed "Could not connect to Easy Anti Cheat network" after the login and
  closed itself, and you had to close it when it stayed open. HellForge now closes the game itself as soon as your
  inventory is in, says so, and removes the sync's hosts line and certificate right away. If it can't close the game,
  the launcher tells you to close it; your sync is already saved.
- A modpack with many new weapons lost every mod stratagem, and could lose difficulty 11 or leave a weapon with only
  some of its attachments: the game keeps only 4,096 items, and each weapon brings all of its base's attachments (57 for
  a Liberator copy). Difficulty 11 and stratagems now go in first, then each weapon whole, and what does not fit is left
  out with a line in the log.
- With more than about 150 mod weapons, the rest and every mod stratagem never reached your inventory: the list of
  them HellForge hands its backend was cut off at a fixed size. A quote in a mod weapon's name also broke that list.
- Past 64 mod weapons and entities with models of their own, the rest were not set up for destruction.
- A large weapon pack used up the room for mod text, so mod stratagems showed their base's names.
- A copy of an entity with a decoration, encounter or ship prop visibility component could be written past its table,
  into the game's records: HellForge had those tables' sizes wrong.
- On difficulty 11's larger maps every base, outpost and objective sat in a ring near the edge around an empty middle.
  The game puts all its location clusters on one circle at 60-80 % of the map's radius, and the locations stay as
  many and as far apart as on a level-10 map. Every other cluster now goes on an inner circle at level 10's distance,
  so the middle has bases again. Every player still generates the same map from the same seed.
- City buildings on difficulty 11's larger maps may now stand up to the border, not only inside the level's playable
  radius, as the enemies there already spawn (`HELLFORGE_D11_TOWN_BORDER=0` keeps the old radius, for comparing).
- Small towns on difficulty 11's larger maps came out as scattered flat pieces at different heights instead of one
  flat town. Two causes, both from a larger map's cells being further apart. The game picks a map's town cells from a
  noise pattern measured in metres, so each town broke into single cells; on larger maps the pattern is now read at
  level 10's spacing, so a town keeps level 10's cells, each larger. And the ring of cells the game puts around each
  town cell still used level 10's size, so two other cells sat between every pair of town cells and each was
  flattened on its own; the ring now uses the larger cells' size, so a town's cells touch and form one flat area
  (`HELLFORGE_D11_TOWN_NOISE=0` and `HELLFORGE_D11_TOWN_RING=0` keep the old behaviour, for comparing).
- On the war table, a difficulty 11 map's low ground sank into the table at the drop zone view and showed black until
  zoomed in: the hologram lifts the terrain by its scale, a formula made for level 10's scales only. It now reads the
  scale a level-10 map would have, so every map sits above the table as at level 10.
- Small towns on difficulty 11's larger maps lost most of their outer walls: a wall piece is placed only where a town
  edge lies within 25 m, sized for level 10's smaller cells. On larger maps the reach grows with the cells
  (`HELLFORGE_D11_TOWN_WALLS=0` keeps 25 m); the session log counts the wall pieces tried and refused.
- Mega cities on difficulty 11's larger maps had streets with bare road and lone junction pieces, especially toward the
  edge. The game dresses a street (the pieces that finish its ends, and its props) only up to 30 m past the playable
  radius, where level 10 stops building; on difficulty 11 buildings stand all the way to the border, so their streets
  are now dressed that far too (`HELLFORGE_D11_TOWN_BORDER=0` keeps the old radius). Streets are also 1.5x longer
  there but kept level 10's number of props per street; they now get 1.5x as many (`HELLFORGE_D11_STREET_PROPS=0`
  keeps level 10's).
- Mega cities on difficulty 11 needed more destructible records than the world's map of them holds (about 33,300 of
  32,768), and the ones registered last were left without one. On larger maps the map now has 65,536; the session log
  shows how many a mission used.
- On difficulty 11's larger maps the ICBM silo's lower platform, where you raise the manual locks, could sit under the
  map's water, and other sunken objectives could too. The game shapes each patch of ground by its distance from the
  nearest road, reaching its lowest point 64 m out. Larger maps keep level 10's number of patches spread wider, so
  far more ground reached the bottom, including under objectives. That 64 m now grows with the patches
  (`HELLFORGE_D11_TERRAIN_RAMP=0` keeps 64 m, for comparing), which also takes away the flat terraces between roads.
  The ground within an objective's footprint also never goes below 0 m, above every planet's water
  (`HELLFORGE_D11_DRY_OBJECTIVES=0` turns that off); the session log counts the heights raised.
- A difficulty 11 mission could crash while loading when its map had more than 512 mines: the game copies every mine
  into a list of 512 without checking, and the 513th overwrote the list's count. Mines past the 512th are now left out
  (no mine there), and the session log counts them, as it already did for the enemy director's 128 spawners.
- The SEAF Artillery side objective's shells fell short of far targets on difficulty 11's larger maps: they reach
  about 710 m, enough for a level-10 map but not for one twice as wide. In difficulty 11 missions the shells now fly
  faster with less drag, so their whole arc grows with the map (about 1,420 m on a 2x map), and the gun aims for it as
  it already did. Other levels keep the game's shells.
- A difficulty 11 city map could still crash when the game's 32,768 destruction records were full: a second,
  separate registration wrote through a null slot. It now leaves that destructible without a record, as the first fix
  does, and the session log counts them.
- With the sandbox on (Settings > Sandbox), a player who joined a squad could reach only the host's game, never the
  other players who joined: the sandbox let the game's Steam connection through to the host alone. In a squad of three
  or four, each player's game now reaches every other player in the lobby too. This is a likely cause of the known
  issue where a third player joining a lobby of two pushed the second player out (#202). Every sandboxed player in the
  squad needs this version: on 0.3.0-beta, the sandbox still lets that player's game reach only the host.

<!-- markdownlint-disable-next-line MD024 -->
### For mod makers

- SDK 16: game functions by name. `HF_HOOK(mod, SpawnEntity, detour, &original)` hooks a game function HellForge has
  mapped (`mappings/functions.json`, generated into `hellforge_functions.h`), and `hf_fn_<Name>(mod)` gives one to
  call. The compiler checks the detour against the function's signature, IDEs complete the names, and HellForge keeps
  the addresses and checks, so a game update doesn't mean rebuilding the mod. A hook can be asked for from
  `hellforge_mod_init`; HellForge puts it in once the game's code is ready. The first ten names: the damage consumer,
  kill dispatch, beacon activation, entity spawner and explosion request to hook or call, and five functions behind
  the SDK's actions to call ([docs/modding/hooks.md](docs/modding/hooks.md#hooking-by-name)). `hook`, `hook_ex` and
  `find_pattern` work as before (#179).
- Game globals by name: `hf_global_ExplosionQueue(mod)` gives one of the game's objects (its managers and queues,
  what the functions above take) as a struct with its named fields, so `queue->count` instead of an offset. 15 to
  start (the players, the local user, the game mode, entities, health, motion, explosion, projectile and combat queues,
  scores, wielders, inventories, destructibles), each checked against an instruction of the game's code that loads it
  ([docs/modding/hooks.md](docs/modding/hooks.md#game-globals), #179).
- Typed events: `hf_on_spawn(mod, listener, user, priority)` and one call per event, whose listener takes the event's
  own struct (`const HfSpawnEvent*`), so there is nothing to cast and a listener for the wrong event doesn't compile.
  Only `hf_on_damage_pre`'s struct is writable. The load events are under the same prefix (`hf_on_game_loaded` and the
  rest), and so is the game thread: `hf_on_game_thread`, which answers 0 when it runs, as every `hf_on_` call does.
  They come with SDK 16's header and run on any HellForge from SDK 7 on; `subscribe` and `on` work as before
  ([docs/modding/runtime.md](docs/modding/runtime.md#game-events), #179).
- A renamed game function or global keeps its old name as an alias, so mods written or built with it keep working (#179).
- `HfSyncMod.flags` (the field that was `reserved`): `HF_SYNC_FLAG_STRANGER` marks a mod whose host is not the player's
  Steam friend, so an editor can warn harder before `HF_SYNC_TRUST`; `HF_SYNC_FLAG_SANDBOX_ONLY` marks every mod of an
  offer to a sandboxed game, where a trust answered with `sync_answer` counts only in sandboxed sessions.
- SDK 16: the lobby browser. `browse_state`, `browse_lobby` and `browse_ask` give a mod the list of every HellForge
  lobby with what joining each takes, and join one; `HfBrowseState.terminal` counts the times the ship's information
  terminal opened the browser, and `HfBrowseState.camera` where the terminal's camera is (`HF_BROWSE_SHOWN` and
  `HF_BROWSE_HIDDEN` keep it on the screen while a browser shows). `HF_BROWSE_QUICK` joins the best lobby, and
  `HfBrowseLobby.fix` names the setting that would let a lobby in (`HF_BROWSE_ALLOW_STRANGERS`,
  `HF_BROWSE_SHOW_EDITED_STATS`, which hold for the session and are never saved; show the player the launcher's warning
  before turning strangers on). A mod that draws a browser of its own asks `HF_BROWSE_CLAIM`, and HellForge's in-game
  editor then shows none (`HfBrowseState.owner`). How to build one: [docs/lobby-browser.md](docs/lobby-browser.md).

### For launcher developers

- `HellForge.Cli steam-download --out <folder>` downloads the supported build from Steam's servers for the account
  that signs in with a QR code (on standard error), as setup does; `--file` fetches one file of the build and
  `--dry-run yes` prints the plan only. `--sign-in steamcmd` lets Valve's SteamCMD download it instead (into
  `--steamcmd`, default `<out>-steamcmd`), which asks for the password itself (#205).
- A session's `result.json` can have `stuckQuitting` (the game closed its window and was ended 30 s later), `gameHung`
  (its window stopped responding for 15 s) and `gameAtStop` (STOP on a game without a window or with a hung one): each
  the game's threads by start address and state, and the Windows Error Reporting or crash reporter processes holding it.
  `jobActiveAtStop` counts what was still in the game's job when the session ended it. The logs zip has
  `<run>/processes-now.txt`.
- A session's `result.json` has `shaderCache` (`atStart` and `atEnd`: files, bytes and the newest write; `written`;
  `seededFromGame` when a new installation took the normal game's), `firstBackendRequestSeconds` (from the game's start
  to its first backend request) and, after a stop asked for, `gameClose` (`outcome`, `windows`, `closedByItself`,
  `seconds`). A stop asked for (`HellForge.Cli stop`, the stop signal) now gives the game up to 30 seconds to close by
  itself, unless it has no window or a hung one; `stop --now yes` (signal text `stop-now`) ends it at once.
- `HellForge.Cli mods-stage --sync` loads a synced code or raw-data mod only while it is verified or trusted;
  `--sandbox yes|no` says whether the session is sandboxed, which a trust marked `"stranger": true` needs.
- The backend's `mod-sync.json` offer has `"stranger"`, and a trusted entry in `hellforge-mods.json` can have
  `"stranger": true`.
- `HellForge.Cli mods` and each session's `mods-stage` unpack a `.rar` or `.7z` dropped into the mods folder into a
  folder first. One they can't add is listed in `problems` and stays where it is. `mod-add` no longer needs Windows'
  `tar` for them.
- A session's `result.json` has `prepare` and `connect`, how the two launch edits ended (`outcome`, the wait, and when
  `game.dll` appeared), and `windowsCrash`: Windows' record of a game crash (`module`, `offset`, `code`, `modulePath`,
  `owner`), or `none` (#203, #212).
- A sandboxed session's `result.json` has `steamInput` once the Steam broker has asked Steam: `controllers` (names),
  `types` (Steam's `ESteamInputType`) and `note` (what to tell the player, or null). `HellForge.Cli play` writes a
  `steam-input` event with the note when it changes; `SteamInputNote.Of` reads it.

## 0.3.0-beta (2026-10-26)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.3.0-beta). Engine 0.1.41, mod SDK 15.

### Added

- **Public lobbies on the Galactic Map.** Other HellForge players' Public lobbies show on the map, and you can join one
  from its squad marker. They are listed on Steam's lobby service, and only HellForge players see them. "List my
  Public lobbies on the Galactic Map" on the Mods page keeps yours off it (#3, #17, #24).
- **Play with strangers** (Settings > MULTIPLAYER), off by default. Off, only your Steam friends can join you, you can
  only join friends, and your Public lobby is not listed (#24).
- **Lobby privacy decides who joins:** Public lets in any HellForge player (with Play with strangers on), Friends only
  your Steam friends, and Invite only the people you invite. In-game invites and kicking work (#17).
- **Mod sync.** A join refused because your mods differ from the host's now shows a MOD SYNC prompt with each of the
  host's mods. DOWNLOAD AND RESTART fetches what it can, restarts with the host's mods, and the host invites you back.
  Your own Mods page is not changed. Mods HellForge can check itself download from any host. Mods that run code or
  carry unchecked data download when they are on HellForge's verified list, or from a Steam friend once you TRUST them
  past a warning. A stranger's you install yourself, and GET IT opens the mod's web page (#17, 15e54f1, 30bae0e).
- Mod sync downloads at several MB/s: 38 MB takes about 10 seconds instead of about 3 minutes (5fb79fe).
- A MOD SYNC card on the Mods page: share your gameplay mods with players who join, the mods you blocked, and the mods
  you downloaded (#17, #31).
- **Editor changes in co-op.** Every player keeps their own in-game editor changes, and joiners can edit too. Each
  machine loads what the others' changes need, so a friend's swapped vehicle weapon or hellpod payload shows instead of
  a purple question mark. "Everyone plays with my editor changes" on the Mods page (off by default) makes everyone play
  with the host's (0df8add).
- **Projectile swaps for every hand-held weapon's round:** ammunition options, charge and heat levels, magazine
  patterns and rounds feeds. In co-op a player's swapped or edited rounds fly and hit as theirs on every screen, armour
  penetration and damage included (#37, 6171237, 60dfddc, 63b66cc).
- **The game runs sandboxed** (Settings > Sandbox, on by default on Windows): at low integrity, with Steam reached
  through a broker. An installation with the old Windows Firewall rules gets the newer network block on its first
  sandboxed session, after one Windows prompt (#24, #31, #48).
- **In-game editor:** the HD2R Editor's Enemies pages (Terminids, Automatons, Illuminate, Structures, Other Entities:
  health, armor, damage zones, attacks and more for about 1,170 entities), its Spawning pages (difficulty, spawn
  rosters and compositions, each enemy's weight at level 11) and Demolition Templates, the Helldiver's main health and
  the Solo Silo's health (06a44ec, 73baf5b, c40cc6c, af1ad77).
- Editor: faction emblems on enemies, structures and other entities, difficulty icons ("D10 · Super Helldive"), and
  HD2R-style roster rows (#31, #32).
- Editor: the GL-15 Evictor, M90A, P-11, P-4, P-69, R-6 and SG-97 get their Projectile row, and so do the One-Two's and
  Arbitrator's underbarrels (2732b17).
- Editor: giving a weapon a second or third rate of fire binds a free input to Rate of fire, so the added rates can be
  picked in game. The Left and Right weapon function rows are gone (#37, #39).
- **All planets open: subfactions.** Planets get the war's subfactions (Predator Strain, Jet Brigade, the Illuminate's
  and the rest), with their flags on the war table. They are dealt planet by planet from a seed you type or roll in the
  launcher's GALACTIC WAR card: half of each enemy's planets get none, and SEAF allies fight on about one planet in
  eight. Each deal has a switch. Cyberstan and Oshaune keep their own (ea63b33, 1440557, #35, #38, #46).
- All planets open: Cyberstan's Megafactory missions, difficulties 4 to 11 (9adf5b1, #46).
- All planets open: missions on Meridia, Ivis, Moradesh, Calypso, Penta and Angel's Venture (#46).
- Setup and every session check for the Visual C++ 2012 and 2015-2022 x64 runtimes, and name Microsoft's download for
  the one missing (8b4985e).
- Editor: with HDR on in the game, the in-game editor draws in HDR too (HDR10 and scRGB), at the brightness Windows
  gives SDR content, instead of looking washed out (#53).
- Language packs: Japanese can be added to the game copy, so the game runs in Japanese instead of crashing when Steam
  is set to it. For now through the command line, `HellForge.Cli language-add --name japanese` (#73).
- **Sync Inventory** (Profile > Account sync) brings your own HELLDIVERS 2 account's inventory and progression into a
  profile, after one Windows prompt. A review then shows each category (level and XP, medals, requisition and samples,
  warbond and armory items, ship modules, weapon levels, ship name, tutorial) side by side, and nothing changes until
  Apply. Warbond unlocks come as on your account, every item of the warbonds you own, or none; which warbonds you own
  always follows the sync. Your choices are kept per profile. The game stays connected until you close it, and a sync
  that cannot read your progression fails and keeps the last complete snapshot (#45). Experimental: during a sync the
  normal game shows "Could not connect to Easy Anti Cheat network" after the login and closes itself; the sync is
  complete by then.
- Profile backups: every import or restore first saves the profile, the newest 10 are kept, and Profile lists them with
  Restore backup (#45).
- Crash reports: after a session ends in a crash, the Play page offers Save crash report, a zip for a GitHub issue with
  the versions, Windows, GPU, settings and mods, the crash note and the logs, scrubbed of Steam ids, names and paths
  (a crash dump only if you say yes). Every `session.log` now starts with those facts (#70).

### Changed

- Multiplayer needs Local PlayFab (#17).
- Local Stats (your in-game editor changes) is no longer listed on the Mods page and is always on. Friends never had to
  match it (#36).
- During a session the mods folder and HellForge's app folder are read-only, and the game cannot start other programs.
  A file that appears in a mod during play is listed at the end and that mod switched off (#24).
- The network block lets the game reach only HellForge's local backend, on one port. An older block is placed again on
  the next session, with one Windows prompt (#24, #31).
- A host's "X couldn't join" is a short note in the top right corner. The player who couldn't join still gets the full
  panel with the mod list (#34).
- The in-game editor shows the values on screen first, before it works out which mod holds each one (#34).
- Save logs to Desktop from a sandboxed session leaves out the game's AppData copy, saves and shader cache (#40).
- The launcher says HellForge runs the game locally with co-op over Steam, not "offline", and its tagline is "Local
  HELLDIVERS 2" (e224491, #31).
- Play asks Steam whether you own the game only when no check passed in the last 7 days on the same installation,
  Steam account and game build, so HELLDIVERS 2 no longer flashes as running in Steam at every launch. Setup and Check
  and repair always ask (#43, #69).
- Premium content (premium warbonds, Superstore items bought with Super Credits, and the Steam DLCs' gear) is in a
  profile only when your last Sync Inventory, for the Steam account signed in now, shows you own it. The unlock-all
  template no longer includes it (#45).
- Super Credits can't be earned, found on a map, imported or edited into a profile (#45).
- A new installation's first profile starts from the starter template instead of unlock-all (#45).
- Mods that recreate premium content follow your Sync Inventory: their weapons and stratagems are locked, and a
  cosmetic one isn't loaded, unless you own the original. The Mods page tags them PREMIUM or PREMIUM: LOCKED and says
  what is missing (#45).

### Fixed

- The F8 editor didn't show with RivaTuner, MSI Afterburner or another overlay running (#5, #44; c15be21, 32c1047).
- `IO_SharingViolation_File` on `steam_appid.txt` after a crash or hard reset blocked every later session (#6; c15be21).
- ReShade couldn't save presets or find its shaders and textures, and DLSS, XeSS or FSR libraries of another version
  stopped the game. Sessions now hold only the game's own files (#13; c15be21).
- A file in a mod's folder open in another program (an Excel sheet) blanked the Mods page and crashed the launcher
  (#18; c15be21).
- Linux: mods that build from source failed with "Access denied. (ziglang.org:443)". `hellforge-linux.sh` now fetches
  Zig before the network namespace starts (#20; c15be21).
- Resets in Local Stats were lost when another program held the file (32c1047).
- A "Network Error" after a start-up dialog stayed open for more than 3 minutes (#34).
- Difficulty 11: big city maps crashed the game as the mission launched (#51).
- The Steam ownership check failed in an installation folder with `[` or `]` in its name (#50).
- "Network block was not installed: Linked target path." didn't say which path. It names the link now (#50).
- Setup on a full drive blamed Steam's files instead of asking for space (e9e1d63).
- Rejoining could fail when the host answered before the join started (821aa23).
- The game crashed as it quit with a mod's added weapon, such as the R-40 Sightliner (#64).
- Mods together could add only 64 weapons and entities: in a large modpack the last ones were left out, such as a
  stratagem missing from the stratagem select. Now 192, the most the game's network allows (#79).
- "Required loopback/egress controls failed." stopped every session on some installations outside drive C: (or moved to
  another folder), where the network block had stopped holding after a restart. The session now places the block again
  by itself, with one Windows prompt, and a failed check says which part failed (#75).

### For mod makers

- SDK 14: `sync_state`, `sync_mod` and `sync_answer`, the MOD SYNC prompt's calls (#17).
- SDK 15: `stats_source`, whether the lobby plays with the host's stats or each player's own (0df8add).
- `HF_NOTICE_BRIEF` shows a notice as a short corner note (#34).
- A mod's manifest can give its web page as `"url"`, which MOD SYNC shows as GET IT (15e54f1).
- `HellForge.Cli mod-hash --mod <folder or zip>` prints a mod's content hash, as mod sync and the verified list use it
  (9f09153).
- Premium content: a weapon or stratagem a mod makes as a copy of a premium one is locked for players who don't own the
  original, and a manifest's `"premium"` list (`warbond:<id>`, `dlc:<name>`, `item:<mixId>`) declares other content a mod
  recreates or builds on ([docs/modding/concepts.md](docs/modding/concepts.md#premium-content), #45).

### For launcher developers

See [docs/external-launchers.md](docs/external-launchers.md).

- `play` and `settings` take `--sandbox yes|no`. It defaults to yes where the sandbox can run (Windows, with an engine
  built with the Steam bridge); elsewhere `play` runs unsandboxed even when `settings` prints `"sandbox": true` (#31,
  #48).
- `settings --strangers yes|no` turns Play with strangers on or off. It is saved in `mods\hellforge-mods.json`, and
  `play` has no option for it (#24, #31).
- `settings` prints `sandbox`, `steamBridge` and `playWithStrangers` (#31).
- `mods\hellforge-mods.json` gains `blocked`, `share`, `showEditedStats` and `listPublic` (#17, #24).
- `mods` still lists Local Stats (tag `local-stats`), and `mod-switch --id zz.local.stats --on no` is refused (#36).
- `launcher-settings.json` gains `subfactionSeed`, `dealSubfactions` and `dealSeaf`, which `play --war open` uses
  (1440557, #38).
- `play --full-ownership-check yes` asks Steam for this session even when a recent check holds. `result.json` gains
  `ownershipCheck` (`full` or `recent`) and, for a reused check, `ownershipConfirmedUtc` (#69).
- `languages` lists the language packs pinned for the supported build, and `language-add --name <language>` copies one
  from Steam's download into the game copy. `status` prints `languages`, the packs in the copy (#73).
- `logs --crash-report <file.zip> [--dump yes|no]` makes the crash report of a session that crashed, and `result.json`
  gains `report`, the opening facts of `session.log` (#70).

### For contributors

- CI runs `scripts/Test.ps1` on every pull request into `dev` or `main`, and `main` changes only by a release from
  `dev` (#29).
- A structure lint in CI, `py -3 scripts/lint/lint.py check` (#30).
- `HELLFORGE_MULTI_INSTANCE=1` runs two HellForge installations on one PC as two players, for co-op tests
  ([docs/multi-instance.md](docs/multi-instance.md), #24).
- The structure lint's known violations are fixed everywhere, so its baseline is empty: the mod loader, editor, Core
  and CLI, backend, session runner, launcher, generator, Steam bridge and stand-ins, with no change in behaviour (#54,
  #55, #56, #57, #58, #60).
- CI builds and tests the native code (`Build-Engine.ps1 -NoSteamApi`, `Build-Editor.ps1 -Test -SkipOverlayTest`), and
  an "Engine version" job warns when a pull request changes the engine and fails a release that ships it without an
  `EngineVersion` bump (#66, #68).
- Tests no longer use fixed ports, pipe names or sleeps, so two runs at once don't collide (#59, #71).
- This changelog, and a Changelog checkbox in the pull request template (#67).

## 0.2.0-beta (2026-10-22)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.2.0-beta)

### Added

- HellForge is open source under the GPL-3.0, with the engine's source in this repository. Mods made for HellForge may
  use any licence; the mod SDK, template and example mods are MIT-0.
- Setup works with the current Steam build: it downloads a patch (about 1.7 GB) that turns your own Steam copy into the
  build HellForge runs, and checks every file against Steam's hashes. If the patch fails or there is none yet, it falls
  back to Steam's own download of the supported build.
- Linux (experimental): setup runs under Proton. `hellforge-linux.sh` checks the programs it needs, finds Steam and the
  Proton prefix, and moves Steam's download of the game into the prefix ([docs/linux.md](docs/linux.md), #11).

### Changed

- Logs and the launcher's messages say `%USERPROFILE%` and `PC` instead of your Windows user folder and computer name.
- Save logs to Desktop scrubs every text file it packs, mods' and the game's logs included, and no longer packs Steam's
  `steam_api64.dll`.
- The launcher calls HellForge's block a network block, and no longer ends every session with "Firewall rules removed:
  unconfirmed".
- The Steam ownership check needs Steam to confirm the game. A check that failed to run used to pass. It runs on Linux
  too.

### Fixed

- New profiles didn't own the Orbital Precision Strike and the MG-43 Machine Gun, so buying them failed. Existing
  profiles get them too.
- Weapon levels on the profile page reset within a second of typing.
- The Discord button opened the old server.
- An installation folder with non-English characters in its name got no network block on some Windows languages.
- Linux: Steam's downloads under `ubuntu12_32`, `ubuntu12_64` or `steamrt64` weren't found.

### For mod makers

- Mod SDK 13: several mods (and HellForge) can hook the same game function, in order (`hook_ex`, `code_matches`,
  `read_code`).
- A mod guide, from a first mod to hooks ([docs/modding](docs/modding/README.md)).

### For launcher developers

- `HellForge.Cli` covers what a launcher needs with HellForge.exe closed: sessions, mods and cosmetic packs, profiles,
  settings and session logs ([docs/external-launchers.md](docs/external-launchers.md)).

## 0.1.13-beta (2026-10-21)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.13-beta)

### Added

- Mod-added content syncs between players: custom stratagems, barrages, support weapons, Pelicans and missiles get
  their state on every machine like the game's own.
- A refused join says why in game: a different HellForge version, or which mods differ.
- A friend whose game crashed mid-mission can join it again.
- Linux (experimental): HellForge runs under Proton, with the game kept off the internet by a network namespace. Setup
  still runs on Windows ([docs/linux.md](docs/linux.md), #1).
- `coop-diagnostics.log` in each session's logs records what this machine saw of mod-added content. Save logs to
  Desktop also packs the game's console log, and a crash note names the module the crash came from.

### Changed

- Silo missiles launch once, from the machine that owns the silo, and everyone sees the flight and the blast.
- Session start no longer rewrites unchanged mods or re-reads mod zips.
- The Mods page names HD2Runtime's mod template as a template instead of "no hellforge-mod.json".

### Fixed

- Mods that write files into their own folder made friends' modlists differ.
- A crash when a missile hit with its remote lying on the ground.
- Difficulty 11 was missing on some PCs (when Windows placed the game high in memory).
- The Integrated Extinguishers booster was missing from unlock-all profiles.

### For mod makers

- SDK 12: `notice`, a message the in-game editor shows the player.

## 0.1.8-beta (2026-10-21)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.8-beta)

### Added

- Lua mods through HD2Runtime: install Bingus Shared Loader and HD2Runtime 0.50.0 like any other mod, then the Lua mods
  made for them. HellForge makes every change, so the F8 editor shows what each Lua mod changed. HD2Runtime's custom
  stratagems and enemy controls don't run on HellForge. Lua mods are client-only.
- The Mods page warns when a Lua mod needs Bingus Shared Loader or HD2Runtime and it is missing, or HD2Runtime is too
  old.
- A MODS page in the F8 editor: HellForge mods and Lua mods, each with the values it changed. Values a mod set are
  marked blue (HellForge mods) or purple (Lua mods), and Reset goes back to the mod's value.
- Galactic War "All planets open": the frozen war with every planet open for a liberation, one faction per sector.

### Changed

- Setup finds the patch more reliably: it reads every Steam library, accepts a game with a Steam update queued or
  paused, and says so when Steam is busy with the game or the game is running.

### For mod makers

- SDK 11: events for heals, mission stats, weapon switches, explosions, bug holes and damage before it applies, and
  actions (heal, limbs, statuses, velocity, the Supply Pack, explosions, projectiles, the Pelican, kill credit, the
  mission timer, shot rules). SDK 10: `mods` lists the session's mods.

## 0.1.7-beta (2026-10-20)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.7-beta)

### Added

- Setup works with the current Steam version (build 25988413): it downloads a patch pack (about 1.7 GB) and patches
  your own Steam files into HellForge's game copy, instead of a 24 GB depot download. Your Steam installation is only
  read. Other game versions still use Steam's console download.

### Changed

- The game copy leaves out 19 depot files HellForge never uses (135 files instead of 154).

### Fixed

- Editor: weapons that fire an entity (the Breacher's charge, the Maelstrom's rockets) edited rows the weapon doesn't
  use. They now edit that entity's explosive, explosion and damage rows.

## 0.1.6-beta (2026-10-19)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.6-beta)

### Added

- Editor: many more fields, close to the HD2R Editor's set: underbarrel weapons, the K-9's rate of fire, plasma
  charge, sway and recoil for exosuit arms, emplacements and vehicle guns, explosion damage on damage zones, the
  armory's armor penetration, the Epoch's and Railgun's overcharge explosion and the Urchin's pulse.
- Editor: hellpod payloads, what a call-in's pod drops and how many.
- In co-op a joiner's editor shows the host's changes, read-only. The joiner's own changes come back after.
- Import settings from HELLDIVERS 2 (Profile page): your options and, if you like, your key bindings. Undo import takes
  it back.
- Vanilla Plus is bundled, on by default: beacons stick where they land, hellpods steer over any ground,
  reinforcements land at their beacon.

### Changed

- Attachment changes reach the running game (respawn or re-equip to see them).
- Presets carry pod slots, arm swaps and armory labels.
- The editor is easier to read: fire modes and rates sit together, choice popups' scrollbars show, and notes explain
  special values.
- Updating replaces older copies of the bundled mods. Old copies move to `mods-retired`, with their settings.

### Fixed

- F8 did nothing for some players with an overlay (Discord, RivaTuner, Overwolf, NVIDIA).
- Difficulty 11 could pick an Eradicate mission as its second mission.

### For mod makers

- SDK 9: `set_stat` and `copy_row`.

## 0.1.5-beta (2026-10-19)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.5-beta)

### Changed

- Windows Firewall is no longer needed. The network block lives in the Windows Filtering Platform and holds whether the
  firewall is on or off, so security suites and VPN kill switches no longer break it.
- Setup places the block and proves the game copy can't reach the internet before it finishes.
- Uninstall HellForge (Settings > Installation) removes the block, its shortcuts and the folder.
- Existing installations keep their firewall rules until Settings > Installation > Check and repair.

## 0.1.4-beta (2026-10-19)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.4-beta)

### Changed

- Editor: weapon reticles are picked by style, named with the weapons that have it, instead of Yes/No.

### Fixed

- Difficulty 11: opening the map crashed the game on missions with many objectives and a route.
- Editor: typing a number into a list of choices crashed the game.

## 0.1.3-beta (2026-10-18)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.3-beta)

### Changed

- Friends on different HellForge versions are told so and can't join each other.
- The launcher keeps the newest 10 sessions' logs.

### Fixed

- Co-op: a host could crash when a friend launched the Shredder Silo.
- Co-op: custom Pelican stratagems sat on the ground for the other players.
- Co-op: friends who ordered the same mods differently could get each other's stratagems, weapons and Pelicans.

## 0.1.2-beta (2026-10-18)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.2-beta)

### Added

- Steam Family Sharing: setup and sessions accept a game shared through Steam Family Sharing.
- The in-game editor works with DirectX 11 (`--use-d3d11`).

### Fixed

- Co-op: a friend's Shredder Silo missile and blast didn't show on the other screens.
- Co-op: a player whose game crashed couldn't join the lobby again until the host restarted.
- The Mods page counted Local Stats among the gameplay mods friends need.

## 0.1.1-beta (2026-10-18)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.1-beta)

### Added

- Launch options (Settings > Launch options), as in Steam: `--use-d3d11` starts the game with DirectX 11.
- Add mods... takes `.7z` as well as `.zip` and `.rar`.

### Fixed

- Co-op: a game crashed when a friend's Shredder Silo missile landed.
- Co-op: joiners kept their own values for mod stratagems instead of the host's.
- Co-op: friends with the same gameplay mods in a different order were refused.
- Cosmetic packs with a "VANILLA" or "Default" choice were refused.
- The in-game editor's category list didn't scroll when it didn't fit.

## 0.1.0-beta (2026-10-18)

[Release](https://github.com/SkyeShade/HellForge/releases/tag/v0.1.0-beta)

The first public beta: a local copy of HELLDIVERS 2 that runs against a local backend on your PC, co-op with Steam
friends, the in-game editor (F8), the Hell Forge difficulty (level 11), a Mods page, and a C mod SDK with docs and
examples.
