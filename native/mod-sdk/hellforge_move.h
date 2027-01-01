/* HellForge mod SDK: movers, units HellForge moves itself (docs/modding/movers.md). Included by hellforge_mod.h.
 * add_mover gives every unit of an entity a way to move: walk, drive, hover, fly or float, a top speed, a turning style,
 * its body. HellForge moves it from the inputs throttle, steer, strafe and lift: a mod gives them with mover_input,
 * ai_drive hands them to the custom AI (hellforge_ai.h), and a seated driver gives them too. Walkers and drivers are
 * moved by their root (the game's physics no longer move them); hovers, fliers and boats stay physics bodies HellForge
 * pushes; wheeled vehicles run on the game's own vehicle physics.
 * SDK 62 replaced HfMoverDef with a compact layout (a clean break: older layouts are refused). Every vehicle's values
 * are in it: shared blocks (body, drive, turn, ground, control) and one block for its type (plane, heli, hover, boat).
 * A zero field takes the default, derived from the vehicle's other values or the type's real-world anchor. */
#ifndef HELLFORGE_MOVE_H
#define HELLFORGE_MOVE_H

#include <stddef.h>
#include <stdint.h>
#include "hellforge_turret.h" /* SDK 37: turrets, which movers carry */
#include "hellforge_flight.h" /* SDK 88: ejecting, and past the mission border */

/* HfMoverDef.mode. 4-6 (SDK 36's drivetrain modes: HfMoverGround.drivetrain now), 10 (submarine) and 11 (rail) were
 * removed in SDK 62 and are refused. */
#define HF_MOVE_WALK 1u   /* feet: may step to either side of a block to get round it */
#define HF_MOVE_DRIVE 2u  /* wheels moved by their root: goes only where it faces; a block stops it (ground.drivetrain) */
#define HF_MOVE_HOVER 3u  /* a physics body held hover.height over ground or water by pushes */
#define HF_MOVE_HELI 7u   /* rotor or VTOL: hovers in place, tilts toward the way it speeds up, turns on the spot. A lift
                           * craft (airship) is a heli whose body.buoyancy carries most of its weight */
#define HF_MOVE_PLANE 8u  /* fixed wing: flies on its wings' lift, which grows with airspeed squared; banks to turn */
#define HF_MOVE_BOAT 9u   /* on the water's surface, boat.draft deep, steered by its rudder: it turns only while moving */
#define HF_MOVE_TRACKS 12u /* tracks: every wheel driven, it pivots on the spot, and a hard turn slows it */
/* the game's own wheeled vehicle physics (a vehicle copy whose unit physics holds a VR block: wheel rays, suspension,
 * tyres, engine and gearbox; game-code/VEHICLE-PHYSICS.md). HellForge adds no pushes: it gives the driver's inputs and
 * the aids of HfMoverDef.wheels, and reads the state. The game reads inputs only while a Helldiver sits in the driver's
 * seat, so ai_drive refuses this mode. */
#define HF_MOVE_WHEELS 13u
/* SDK 64: the game moves it (a vanilla vehicle copy, as it drives); HellForge only runs its fixed guns and damage zones.
 * Only entity is read: its other blocks may stay zero. */
#define HF_MOVE_GAME 14u

/* HfMoverGround.water: what a walker or driver does in water. Hovers, fliers and boats always cross it. */
#define HF_WATER_WADE 1u  /* it wades water up to wade_depth and stops at deeper water (default) */
#define HF_WATER_DRY 2u   /* it stays out of water */
#define HF_WATER_FLOAT 3u /* it floats across deep water, wade_depth under the surface */
#define HF_WATER_SINK 4u  /* it goes along the bottom, however deep */

/* HfMoverGround.drivetrain (HF_MOVE_DRIVE): which axles push. With one, its tyres' grip caps how hard it speeds up and
 * brakes, and a grade moves its weight between the axles. 0: neither, no grip limit. */
#define HF_AXLE_FRONT 1u
#define HF_AXLE_REAR 2u
#define HF_AXLE_BOTH 3u

/* Every mode: its physics body and how it settles. */
typedef struct HfMoverBody
{
    float mass;           /* kg (default: walker or driver 3000, hover 3000, heli 2500, plane 1100, boat 4000) */
    float unit_inertia[3]; /* physics data's chassis unit inertia, m2 per kg, yaw / roll / pitch (VRD words 12-14); it
                            * turns and rights with these times mass. 0: the M-102 FRV's 1 / 0.8 / 1 (a walker's or
                            * driver's body: yaw 2) */
    float buoyancy;       /* the share of its weight held up by something else, 0 .. 0.99: a lift craft's gas, or a
                           * physics file's extraGravity (VRA). Its rotor, wings or cushion carry the rest (default 0) */
    float stiffness;      /* Hz: how fast it settles to its height and attitude (a hover's cushion, a boat's float, a
                           * flier rolling into a bank) and, walker or driver, its body's tilt to the ground under it
                           * (default: hover 1.2, boat 0.6, flier 1.2, ground 3) */
    float damping;        /* share of critical damping of that settling: under 1 it sways, 1 none (default 0.7, ground 1) */
    float side_drag;      /* 1/s: how fast a sideways slide dies (default: hover 0.5, heli 0.8, plane 3, boat 2) */
    float side_grip;      /* hover, flier or boat: the most its skirt or hull holds sideways, in g; past it it slides
                           * (0: side_drag alone, no cap) */
    float tilt_limit;     /* degrees it pitches and rolls with the ground (walker, driver), or a heli's most tilt to
                           * speed up (default 30); 0 stays upright on the ground */
} HfMoverBody;

/* Every mode: how fast it goes. */
typedef struct HfMoverDrive
{
    float speed;          /* top speed forward, m/s (default walk 4, drive 4, hover 22, heli 40, plane 60, boat 12,
                           * tracks 10; at most 40, a flier 200: the game's physics stop a body there). HF_MOVE_WHEELS: a governor (0: the engine's own) */
    float reverse_speed;  /* top speed backward, m/s; negative: a share of speed (-0.5 half); 0: it can't reverse */
    float acceleration;   /* m/s2 speeding up (default per mode; a plane's from plane.takeoff_run) */
    float brake;          /* m/s2 slowing down or turning about (default acceleration) */
    float boost_speed;    /* top speed while boosting, m/s (0: no boost) */
    float boost_time;     /* seconds a full boost lasts; it refills in twice that (default 3) */
    float strafe_speed;   /* walk or hover: top speed sideways at full strafe, m/s (default half of speed; hover 5, heli 10) */
} HfMoverDrive;

/* Every mode but WHEELS: how it turns. */
typedef struct HfMoverTurn
{
    float rate;           /* its fastest turn, degrees a second (default walk 120, hover 57, heli 45, plane 30 on its
                           * gear, boat 20, tracks 40) */
    float rate_top;       /* hover, flier or boat: its turn at full steer at top speed; it blends from rate (default rate) */
    float radius;         /* its tightest circle, metres: it turns only while moving (wheels, rudder; plane 8, boat 12);
                           * 0 turns on the spot */
} HfMoverTurn;

/* Walkers, drivers and tracks: the ground they cross. */
typedef struct HfMoverGround
{
    float step_up;        /* the highest step it climbs, metres (default 0.5) */
    float step_down;      /* the deepest drop it steps down, metres (default 1) */
    float reach;          /* how far ahead of its root its body reaches, metres: walls closer block it (default 0.6); a hover's hull reach ahead and to each side for its path plan */
    float max_slope;      /* the steepest incline it climbs, degrees (default: step_up risen over 1 m, 27 for 0.5 m) */
    uint32_t water;       /* HF_WATER_WADE (default), _DRY, _FLOAT or _SINK */
    float wade_depth;     /* the deepest water it wades, or its depth afloat, metres (default walk 0.8, drive 0.5,
                           * tracks 1.2) */
    float grip;           /* friction on the ground with a drivetrain, tracks' and walk.turn_lever's (default 0.7, dirt and gravel; tracks 1) */
    uint32_t drivetrain;  /* HF_MOVE_DRIVE: HF_AXLE_ bits of its driven axles (0: no grip limit) */
} HfMoverGround;

/* HfMoverDef.control.drive: the mod's own push for one update, in place of HellForge's from the inputs. */
typedef struct HfMoverPush
{
    uint32_t size;   /* sizeof(HfMoverPush) */
    float forward;   /* m/s2 along its heading (negative backward) */
    float side;      /* m/s2 to its left: a walker or hover */
    float turn;      /* the turn it wants, radians a second (positive left) */
} HfMoverPush;

struct HfMoverState;
/* Called on the host's game thread each update, before HellForge moves the unit. Don't call mover_* or legs_* from it. */
typedef void (*HfMoverDriveFn)(HfMod* mod, uint32_t entity, const struct HfMoverState* state, float dt, HfMoverPush* push, void* user);

/* Every mode: who drives it and how. */
typedef struct HfMoverControl
{
    uint32_t mouse_steer; /* 1: a seated driver flies or steers it with the mouse: it turns (and a flier climbs) toward
                           * where the camera looks, A/D steer by hand while held, W/S move a throttle lever that stays
                           * where it is left. SDK 67, HF_MOUSE_STEER_KEYS (2): the mouse always steers, W/S drive
                           * while held as a car's do, A/D strafe (a hover or walker). 0: the keys drive it (default).
                           * Not HF_MOVE_WHEELS */
    float start_delay;    /* seconds after its spawn before HellForge moves it (a hellpod's landing; default 0) */
    float auto_land_s;    /* flier: seconds with nobody flying it (its crew dead or gone) before it comes down
                           * (default 3; negative: never. A plane then flies on with its throttle closed and its stick
                           * centred, slower and slower, until it hits the ground: SDK 86) */
    float land_rate;      /* heli: m/s it sinks coming down on its own (default half its climb_rate; an airship ~1) */
    float roll_rate;      /* plane: its fastest roll, degrees a second (default 90, a light jet's) */
    float view_turn_gain; /* mouse_steer plane: turn rate asked, rad/s, per radian between its heading and the view's
                           * (default 0.5) */
    float view_turn_max;  /* mouse_steer plane: the fastest turn the view asks, rad/s (default 0.6; bank_max caps it) */
    HfMoverDriveFn drive; /* the mod's own push each update instead of HellForge's (NULL: HellForge's; not WHEELS) */
    void* drive_user;     /* passed to drive */
} HfMoverControl;
#define HF_MOUSE_STEER_LEVER 1u
#define HF_MOUSE_STEER_KEYS 2u /* SDK 67 */

/* SDK 64: the seated driver's camera. The game's vehicle camera orbits about 4 m around a fixed point near the
 * vehicle's front seats, sized for the FRV: a big craft's driver looks from inside its hull. HellForge moves that
 * camera back along its view and up, every frame, while this machine's Helldiver sits in the driver's seat (its
 * attach_driver joint; mouse_steer or not), stopping short of the ground and walls between. 0 leaves the game's. */
typedef struct HfMoverCamera
{
    float back;           /* metres further back than the game's camera, along the view (0 .. 60) */
    float up;             /* metres higher (-5 .. 30) */
    uint32_t seats;       /* SDK 88: bit N set: it applies in seat N, 0 the driver's (default 0: the driver's alone) */
    float reserved;       /* 0 */
} HfMoverCamera;

/* Sounds a mover posts on its unit as its state changes: Wwise event ids (hf_wwise_id), 0 none. A loop the moving or
 * idle event starts is the mod's bank's to end, on the next start or stop event. */
typedef struct HfMoverSounds
{
    uint32_t idle;        /* it comes to rest (with stop), and at its start: an idle loop */
    uint32_t moving;      /* it sets off (with start): a moving loop */
    uint32_t start;       /* it sets off */
    uint32_t stop;        /* it comes to rest */
    uint32_t boost;       /* a boost begins */
    uint32_t blocked;     /* a step, wall, slope or water stops it */
} HfMoverSounds;

/* SDK 86, HfMoverPlane.launch: a rocket booster on a rail, for a take-off with no runway. Once it has sat down, HellForge
 * turns the plane to the longest clear line round it (HF_LAUNCH_NONE until then), a few seconds at most. It then rides
 * `height` up on its rail with its nose at `pitch` and waits. Its pilot's first throttle over half lights the booster,
 * once a craft. HfMoverState.launch tells the mod when to show and drop the sled. */
typedef struct HfMoverLaunch
{
    float accel;          /* m/s2 it gains along the rail, its weight already carried (0: no sled) */
    float time;           /* seconds the booster burns (default 3) */
    float pitch;          /* degrees the rail points up, 0 .. 60 (default 20) */
    float height;         /* metres its root waits over the ground (default gear_height) */
} HfMoverLaunch;
#define HF_LAUNCH_NONE 0u
#define HF_LAUNCH_RAIL 1u
#define HF_LAUNCH_BURN 2u
#define HF_LAUNCH_DONE 3u

/* SDK 86, HfMoverPlane.vtol: a plane whose jet nozzles swivel. At 0 degrees they push it forward, at 90 they carry it.
 * It spawns with them at 90. What its wings can't lift the nozzles carry, as far as their angle and thrust allow. Slow
 * and with the nozzles down, its pilot has hover controls: lift moves its height, throttle its speed, steer turns it
 * on the spot. They fade into a plane's as its wings take its weight. */
typedef struct HfMoverVtol
{
    float thrust;         /* the nozzles' most lift over its weight (0: no nozzles), at most 3 */
    float thrust_dry;     /* the same once its water is used up (default thrust) */
    float water_time;     /* seconds of nozzle lift on full water; it refills as fast on its wings or gear (0: no limit) */
    float nozzle_rate;    /* degrees a second they swivel (default 90) */
    float nozzle_max;     /* degrees, 90 .. 120: past 90 they brake (default 98.5) */
    float brake;          /* m/s2 they brake with at nozzle_max (default: thrust's own backward part) */
    float brake_time;     /* seconds past 90 before they swing back (default 2) */
    float hover_speed;    /* m/s in the hover, at most 40 (default 20) */
    float climb_rate;     /* m/s in the hover (default 3) */
    float ceiling;        /* metres over the ground in the hover (default 40) */
} HfMoverVtol;

/* HF_MOVE_PLANE. It flies on its wings: lift carries its weight at stall_speed and grows with airspeed squared, the
 * pilot asks for a climb angle and the wings turn the flight path onto it. Nothing lifts it off its gear but its wings:
 * it rolls until the pilot pulls up at takeoff_speed or faster. Four values describe most planes: drive.speed,
 * stall_speed, takeoff_run and landing_run; the rest default from them. */
typedef struct HfMoverPlane
{
    float stall_speed;    /* m/s where its wings, at their most lift, just carry its weight (default 0.45 x speed) */
    float takeoff_speed;  /* m/s: on its gear, a pull-up counts only from here (rotation; default 1.15 x stall_speed) */
    float landing_speed;  /* m/s it approaches at when it comes down on its own (default 1.3 x stall_speed) */
    float takeoff_run;    /* metres from a standstill to takeoff_speed at full throttle; sets drive.acceleration when that
                           * is 0 (a = takeoff_speed^2 / 2 run). 0: from drive.acceleration (default 4 m/s2) */
    float landing_run;    /* metres from landing_speed to a stop on its wheel brakes; sets wheel_brake when that is 0
                           * (d = landing_speed^2 / 2 run). 0: wheel_brake (default drive.brake) */
    float wheel_brake;    /* m/s2 its wheel brakes stop it on its gear (default from landing_run, else drive.brake) */
    float air_brake;      /* m/s2 throttle back slows it aloft (default drive.brake) */
    float climb_rate;     /* m/s its spare thrust holds in a climb at top speed (default 8); faster climbs cost speed */
    float climb_max;      /* degrees: the steepest climb or dive the pilot can ask (default 30) */
    float bank_max;       /* degrees: its steepest bank at full steer; the bank sets its turn (default 40, at most 85) */
    float pull_up;        /* the most load its wings take, pulling up and turning together, in g (default 4; a light
                           * attack jet's limit ~6) */
    float push_down;      /* the most they push the other way, in g (default 1) */
    float alpha_max;      /* degrees: the wing's angle of attack at its most lift, the nose over the path (default 14) */
    float path_gain;      /* 1/s: how fast the flight path turns onto the asked climb (default 1.5) */
    float glide;          /* degrees: the glide it takes with nobody flying it (default 3) */
    float gear_height;    /* metres: its root over the ground sitting on its gear (default 1) */
    float ceiling;        /* metres over where it first sat: the pilot can't climb past it (default 160, at most 500) */
    HfMoverLaunch launch; /* SDK 86 */
    HfMoverVtol vtol;     /* SDK 86 */
} HfMoverPlane;

/* HF_MOVE_HELI. A collective: lift moves the altitude where its thrust equals its weight, and it holds there. Thrust
 * thins with altitude so that at `ceiling` it carries only its weight. */
typedef struct HfMoverHeli
{
    float thrust_max;     /* its rotor's most thrust over its weight, 1.05 .. 3 (default 1.3, a utility helicopter's) */
    float ceiling;        /* metres over where it first sat (default 40, at most 500) */
    float climb_rate;     /* m/s at full lift (default 5) */
    float gear_height;    /* metres: its root over the ground sitting on its gear (default 1) */
    float spool_time;     /* seconds its blades take between flat on its gear and flying pitch (default 1) */
    uint32_t mouse_pitch; /* SDK 64, with control.mouse_steer: what the view's pitch moves. HF_HELI_PITCH_COLLECTIVE
                           * (default): its height. HF_HELI_PITCH_NOSE: its nose, as a pilot's cyclic does: the nose
                           * points at the crosshair's point (at most body.tilt_limit, default 30), and its rotor's tilt
                           * speeds it that way: nose down flies forward, nose up backs off. Space/Control (and W/S)
                           * move its height, which it holds */
    float level_zone;     /* SDK 64, HF_HELI_PITCH_NOSE: degrees of view pitch either side of level that hover: it
                           * holds still, easing out of any drift (default 3; negative: none) */
} HfMoverHeli;
#define HF_HELI_PITCH_COLLECTIVE 0u
#define HF_HELI_PITCH_NOSE 1u

/* HF_MOVE_HOVER: a cushion or fans. */
typedef struct HfMoverHover
{
    float height;         /* its root over the ground or water, metres (default 1.5) */
    float height_min;     /* the lowest lift takes it (default height) */
    float height_max;     /* the highest, at most 25 (default height: lift does nothing) */
    float climb_rate;     /* m/s at full lift (default 2) */
    float climb_max;      /* m/s: it never pushes up while climbing faster (default 2) */
    float sink_max;       /* m/s: the fastest it lets itself sink to a surface far below, off a ledge (default 4) */
    float vent_tilt;      /* a skirted cushion: it lifts square to its hull, so it drifts down slopes, and tilted this
                           * many degrees off the surface it vents (no lift, no righting). 0: straight up, never vents */
    float nose_follow;    /* SDK 67, with control.mouse_steer: degrees its nose tips up or down toward the crosshair's
                           * point, so a gun fixed to the nose aims a little up and down (0: it stays level), 0 .. 30 */
    float rest_height;    /* SDK 92, a skirt or skids: its root over the ground with its fans off, 0.02 .. height. With nobody in
                           * the driver's seat (and no mod or AI driving) it sets down and friction holds it. 0: it hovers on */
    float rest_friction;  /* SDK 92: the friction of the skirt it rests on, 0.05 .. 2 (default 0.6, rubber on dirt: it holds
                           * slopes up to about 27 degrees) */
    float half_width;     /* SDK 94, a long hull: metres from its middle to its side, with ground.reach its half length. It then
                           * climbs only for what its hull passes over, and lies over the ground under its bow, stern and
                           * sides. It rides over steps up to ground.step_up; a higher rock or a wall stops it. 0: it climbs for
                           * anything within ground.reach on every side */
} HfMoverHover;

/* HF_MOVE_BOAT */
typedef struct HfMoverBoat
{
    float draft;          /* metres its root sits under the water's surface (default 0.5) */
    float keel;           /* metres of water it needs under its draft; shallower, it sits aground (default 0.2) */
} HfMoverBoat;

/* HF_MOVE_TRACKS (SDK 63): skid steering and engine power. A tracked vehicle turns by driving one track faster than the
 * other, so the tracks slew sideways along their whole ground length: a long, narrow one turns hardest, and on the spot
 * hardest of all. Its turn costs power that its speed then lacks, and a slope takes more. With tread 0 it keeps the simple
 * model: turn.rate at any speed, half speed at full steer. */
typedef struct HfMoverTracks
{
    float tread;          /* metres between the left and right tracks' centres (0: the simple model) */
    float contact;        /* metres of one track on the ground (default 1.5 x tread) */
    float side_friction;  /* the tracks' sideways friction as they slew, at a pivot (default 0.5, dirt); it falls as the turn
                           * widens (Steeds: / (0.925 + 0.15 radius / tread)) */
    float power;          /* watts at the sprockets: the turn's slew and the climb share it, and it caps both (0: no cap) */
    float rolling;        /* rolling resistance, a share of its weight (default 0.05, steel tracks on firm ground) */
} HfMoverTracks;

/* HF_MOVE_WHEELS: driver aids and live tyre values. Zero fields leave the game's own behaviour. */
typedef struct HfMoverWheels
{
    float wheelbase;      /* metres between the front and rear axles (corner_g needs it) */
    float steer_lock;     /* degrees: its physics data's steering lock, VRS maxSteeringAngle (default 40, the FRV's) */
    float corner_g;       /* the most sideways g a full steer asks for: above the speed where full lock asks for more, the
                           * steering input is cut to atan(corner_g g wheelbase / v^2) + slip_margin (0: no cut). Keep it
                           * under the tyres' friction and the vehicle's half track / centre-of-mass height */
    float slip_margin;    /* degrees added to the cut lock (default: the front tyres' slip angle, else 4) */
    float friction;       /* every tyre's friction, VRW word 13, set live (0: the physics file's) */
    float max_friction;   /* VRW word 14, its friction when sliding fast (0: the physics file's) */
    float slip_angle;     /* VRW word 16, degrees (0: the physics file's) */
    float front_friction; /* the front axle's tyres (axle 1, VRW word 20) instead of friction. Below the rear's, the
                           * front lets go first and it pushes wide instead of spinning */
    float front_max_friction; /* the front axle's max_friction */
    float governor_fade;  /* m/s under a governor's speed over which the throttle fades out (default 1) */
} HfMoverWheels;

/* SDK 79, WALK (HfMoverDef's union): a walker that must slow for a sharp turn, as a tall narrow stance does. Speed x
 * turn rate stays at most `lateral`: asked for a tighter turn, it brakes first and turns as tight as its speed allows. */
typedef struct HfMoverWalk
{
    float lateral;        /* m/s2, the sideways acceleration its stance carries (0: no limit), at most 100 */
    float turn_lever;     /* SDK 110: metres from its middle to its wheels or feet, at most 200. A turn then pushes with up to
                           * ground.grip x weight on this lever, so a long body lifts its wheels out of dips and turns on
                           * uneven ground; give body.unit_inertia its real yaw value (0: a soft push only) */
    uint32_t stands;      /* SDK 124: 1: moved through its physics body and standing, it keeps its resting pose until it is
                           * driven, as tracks do, instead of rocking on its springs (0: it doesn't) */
    float reserved;       /* 0 */
} HfMoverWalk;

/* SDK 72: a walker's, driver's or tracks' root held over the ground it travels on: a drone that flies low over its path
 * (an ornithopter, a quadcopter) with a walker's moves (its steps, routes and walls stay the ground's). Its root, and so
 * its position, collision and line of sight, is `height` up; it climbs to a new height at climb_rate and sinks at
 * sink_rate, never under its path's ground, so it eases over rises instead of stepping. mover_height sets one unit's. */
typedef struct HfMoverRide
{
    float height;         /* metres over the ground (0: on it, the default), at most 25 */
    float climb_rate;     /* m/s it climbs to a higher ground or height (default 3) */
    float sink_rate;      /* m/s it sinks (default climb_rate) */
    float reserved;       /* 0 */
} HfMoverRide;

/* One entity's way of moving (add_mover). Zero-initialize it, set size, mode and entity, and the fields you need. */
typedef struct HfMoverDef
{
    uint32_t size;        /* sizeof(HfMoverDef) */
    uint32_t mode;        /* HF_MOVE_WALK (default), _DRIVE, _TRACKS, _HOVER, _HELI, _PLANE, _BOAT or _WHEELS */
    uint64_t entity;      /* the entity resource its units are */
    HfMoverBody body;
    HfMoverDrive drive;
    HfMoverTurn turn;
    HfMoverGround ground; /* WALK, DRIVE, TRACKS */
    HfMoverControl control;
    HfMoverSounds sounds;
    HfMoverWheels wheels; /* WHEELS */
    union                 /* the block for its mode; the others are ignored */
    {
        HfMoverPlane plane;
        HfMoverHeli heli;
        HfMoverHover hover;
        HfMoverBoat boat;
        HfMoverTracks tracks; /* SDK 63 */
        HfMoverWalk walk;     /* SDK 79 */
        float type_reserved[32]; /* 0: room for later fields */
    };
    HfMoverCamera camera; /* SDK 64: in what was reserved room */
    HfMoverRide ride;     /* SDK 72, WALK / DRIVE / TRACKS: in what was reserved room (0: on the ground) */
} HfMoverDef;

/* SDK 68, add_legs (docs/modding/movers.md "Legs"): a mover's leg joints posed from its own movement. Each leg is a
 * femur and a tibia, both children of the body joint (SDK 83: or a coxa/femur/tibia chain); points are in the model
 * frame (x right, y forward, z up), metres. Every machine poses its own copy, so nothing is sent. */
#define HF_LEGS_MAX 8
#define HF_LEGS_WALK 0u  /* legs_pose: the gait */
#define HF_LEGS_BRACE 1u /* legs_pose: body lowered by brace_drop, feet out by brace_widen */
#define HF_LEGS_FOLD 2u  /* SDK 83 legs_pose: feet at HfLegsDef.fold (HF_LEGS_FOLDS) */
/* SDK 83 HfLegsDef.flags */
#define HF_LEGS_X_FORWARD 1u /* the body joint's frame has x forward, y left (default x right, y forward) */
#define HF_LEGS_CHAINED 2u   /* femur is the coxa's child (else the body's), tibia the femur's (else the body's) */
#define HF_LEGS_COXAE 4u     /* each leg has a coxa (HfLegsDef.coxa) that yaws about z toward its foot */
#define HF_LEGS_STANCES 8u   /* HfLegsDef.stance: standing feet, for a model whose rest pose isn't standing */
#define HF_LEGS_FOLDS 16u    /* HfLegsDef.fold: feet for legs_pose HF_LEGS_FOLD (folded in a pod) */
#define HF_LEGS_CARRIES 32u  /* SDK 93: its add_fixed_gun guns and add_damage_zone zones go down with the braced body */
typedef struct HfLegCoxa
{
    const char* name;      /* joint name, a child of the body */
    float at[3];           /* its rest pivot */
    float axes[9];         /* its rest local axes, as HfLeg's */
} HfLegCoxa;
typedef struct HfLegsGait
{
    float from_speed;      /* m/s: this gait above it, the first below (0.2 m/s either way before it switches) */
    float duty, lift, bob; /* as HfLegsDef's, for this gait */
    float phase[HF_LEGS_MAX]; /* each leg's phase in this gait; a leg moves to it as it steps, up to 1.8 times its pace */
} HfLegsGait;
typedef struct HfLeg
{
    const char* femur;     /* joint names (hf_node_id is taken of them) */
    const char* tibia;
    float hip[3];          /* rest points: the femur's pivot, the knee (the tibia's pivot), the foot's tip */
    float knee[3];
    float foot[3];
    float femur_axes[9];   /* the joints' rest local axes (3 rows), as joint_pose HF_POSE_LOCAL gives them */
    float tibia_axes[9];
    float phase;           /* 0 .. 1: when in the cycle its stance starts; legs with one phase step together */
} HfLeg;
/* SDK 114, HfLegsDef.on_leg: one leg as HellForge is about to pose it, `leg` its place in legs[]. femur and tibia are local poses;
 * change them to correct the leg. On the game's thread, inside the scene update: only work the poses out and keep what you need
 * (in on_pose, for rams and feet on other units), and call nothing of HfApi. */
typedef void (*HfLegCallback)(HfMod* mod, uint32_t unit, uint32_t leg, HfJointPose* femur, HfJointPose* tibia, void* user);

typedef struct HfLegsDef
{
    uint32_t size;         /* sizeof(HfLegsDef) */
    uint32_t entity;       /* the entity resource given to add_mover (HfMoverDef.entity), its low 32 bits */
    const char* body;      /* the joint the legs hang from; it bobs with the gait */
    float body_at[3];      /* its rest point */
    uint32_t leg_count;    /* 1 .. HF_LEGS_MAX */
    HfLeg legs[HF_LEGS_MAX];
    float stride;          /* m a foot sweeps while planted */
    float speed;           /* m/s of the full gait; slower walking takes a shorter step */
    float lift;            /* m a swinging foot rises */
    float bob;             /* m the body rises between footfalls */
    float turn_reach;      /* m: turning on the spot steps as fast as a foot this far out moves (0: 8) */
    float duty;            /* the planted share of a cycle, 0.05 .. 0.95: 0.5 for tripods, 0.75 for a four-beat crawl */
    float brace_drop;      /* HF_LEGS_BRACE: m the body lowers */
    float brace_widen;     /* HF_LEGS_BRACE: m each foot moves out from the body */
    /* SDK 83 (all 0: as SDK 68; an SDK 68 size still works). Points are in the body joint's frame. */
    uint32_t flags;        /* HF_LEGS_* above */
    HfLegCoxa coxa[HF_LEGS_MAX];      /* HF_LEGS_COXAE */
    float stance[HF_LEGS_MAX][3];     /* HF_LEGS_STANCES: each foot's standing point (else its rest foot) */
    float fold[HF_LEGS_MAX][3];       /* HF_LEGS_FOLDS: each foot's folded point */
    HfLegsGait gait2;      /* duty 0: one gait; else a second gait at speed */
    const char* rise;      /* a joint whose height over rise_z lifts the body (a deploy clip raising it out of a pod) */
    float rise_z;
    /* SDK 99: a leg lost to legs_disable hangs where it plainly is no step. It gets there, and back, in 0.5 s. */
    float lost_lift;       /* m its foot is held over its standing point (0: lift, as high as a step) */
    float lost_out;        /* m its foot moves out from the body (negative: in, which tips the thigh over the hull) */
    /* SDK 101: feet that find the ground. Each foot is set on the terrain, rock or wreck under it and swings to the height
     * of the spot it steps to, instead of standing level with the root. Its points must be in the unit's root frame. */
    float ground_up;       /* m a foot steps up over its standing height, 0 .. 20 (this and ground_down 0: off) */
    float ground_down;     /* m it reaches down under it, 0 .. 20: keep both within what the leg can bend */
    float level;           /* degrees, 0 .. 30: a walker moved through its physics body holds that body upright on ground
                            * that slopes up to this under its feet, and leans by what is over it (0: it lies as its body
                            * rests on the ground). Needs ground_up or ground_down */
    /* SDK 102: a walker moved through its physics body rides on its feet: HellForge carries the body at its standing height
     * over the mean ground under them, and the unit's wheels are only a net under it. Needs ground_up or ground_down. */
    float body_sink;       /* m, 0 .. 20: how far the body may be under that height before its wheels carry it, so how far a
                            * rock may stand over the mean ground and not lift it (0: off, it rests on its wheels) */
    float body_over;       /* m, -10 .. 10: it stands this much over its modelled height (negative: under) */
    /* SDK 103: a leg that breaks off (legs_disable with HF_LEG_OFF_KNEE or HF_LEG_OFF_HIP). */
    float break_lie;       /* s the part that came off lies on the ground before it sinks in, up to 600 (0: 20) */
    float break_radius;    /* m, half its thickness: it lies this high (0: 0.3) */
    float break_fling;     /* m/s its broken end is thrown outward (0: just enough to fall away from the body) */
    float stump_sag;       /* degrees, 0 .. 60, the thigh that stays hangs lower than it stood */
    /* SDK 106: feet that crush. What the level has that can be destroyed, and that this force destroys, no longer stops a foot
     * or carries it: the foot goes through and breaks it, for every player. Entities (bunkers, Fabricators, objectives) stay. */
    uint32_t crush;        /* the feet's demolition force, 0 .. 255 (0: off; the game's: an Exosuit 30, a Charger 41, a Factory
                            * Strider 50). Needs ground_up or ground_down */
    float crush_reach;     /* m, half a foot's width, 0 .. 5 (0: 0.5) */
    /* SDK 112: a low hull. A body that rides on its feet (body_sink) also rises over ground and rocks under its hull that no foot
     * stands on, as far as ground_down lets its legs reach, and stops before what it can't clear. The hull's underside is a box
     * in the unit's root frame. */
    float belly_wide;      /* m, half the hull's width, 0 .. 50 */
    float belly_rear, belly_front; /* m ahead of the root its underside begins and ends, -100 .. 100 */
    float belly_z;         /* m its underside is over the root when it stands on level ground, 0 .. 50 */
    float belly_over;      /* m of room it keeps under it, 0 .. 10 (0: off) */
    /* SDK 114: a leg corrected before it is posed. A joint of the vehicle's own skeleton that is posed differently in on_pose can
     * be drawn either way, so it flickers. Called for whole legs, once a frame each. */
    HfLegCallback on_leg;  /* NULL: the legs stay as HellForge solves them */
    void* on_leg_user;
} HfLegsDef;

/* legs_disable's `disabled` */
#define HF_LEG_WALKS 0u
#define HF_LEG_LIFTED 1u   /* held up off the ground */
#define HF_LEG_OFF_KNEE 2u /* SDK 103: its tibia breaks off, falls and lies there; the femur stays as a stump */
#define HF_LEG_OFF_HIP 3u  /* SDK 103: femur and tibia break off together */

/* SDK 124, legs_state: one leg of a unit with legs as it is now. Set size. */
typedef struct HfLegState
{
    uint32_t size;        /* sizeof(HfLegState) */
    uint32_t planted;     /* 1: its foot stands; 0: it swings, or the leg is lost. 0 to 1 is a footfall */
    float foot[3];        /* its foot, world */
    uint32_t ground_unit; /* with ground feet: the unit a planted foot was last found to stand on (0: the ground, or not known) */
    uint32_t cut;         /* HF_LEG_OFF_KNEE or _HIP once it broke off, else 0 */
    uint32_t disabled;    /* 1: legs_disable holds it up */
    uint32_t barred;      /* 1: this foot finds no foothold on the way the walker wants to go, so it waits */
} HfLegState;
/* HfZoneState.half */
#define HF_LEG_UPPER 1u /* hip to knee */
#define HF_LEG_LOWER 2u /* knee to foot */

#define HF_MOVER_DEF_SIZE_62 ((uint32_t)sizeof(HfMoverDef))
_Static_assert(sizeof(HfMoverDef) == 400, "HfMoverDef keeps its SDK 62 size: new fields go in a block's spare room");

/* SDK 47: fixed forward weapons a mover's driver fires (add_fixed_gun): gun pods and rocket pods locked to the nose,
 * aimed by pointing the vehicle. They fire on the host, while this machine's Helldiver sits in the driver's seat
 * (in the mover, within 1.2 m of `seat`) and holds the trigger; each round is spawn_projectile's, credited to that Helldiver. */
#define HF_TRIGGER_FIRE 1u /* the fire button (left mouse) */
#define HF_TRIGGER_ALT 2u  /* the aim button (right mouse) */

#define HF_GUN_FALLBACK_SEATS 3u /* SDK 53: HfFixedGunDef.fallback_seats */

/* SDK 87: a gun's lock-on (HfFixedGunDef.lock). The seat that fires it locks the hostile nearest its crosshair, in the
 * open: a target behind a wall or the ground is never locked, and is let go after half a second out of the cone or out of
 * sight. fixed_gun_state's lock_target and lock_progress show it. */
#define HF_LOCK_ANY 0u    /* HfGunLock.targets */
#define HF_LOCK_GROUND 1u /* only those with ground less than 3 m under them */
#define HF_LOCK_AIR 2u    /* only the others */
typedef struct HfGunLock
{
    float range;          /* metres it reaches, 10 .. 600 (0: no lock-on) */
    float cone;           /* degrees either side of the crosshair, 1 .. 60 (default 10) */
    float time;           /* seconds a target is held before it is locked, 0.1 .. 30 (default 1.5) */
    float turn_rate;      /* degrees a second a round fired at a locked target steers, up to 1440 (0: it flies straight).
                           * It steers on the host; the other machines see it fly straight */
    float arm_distance;   /* metres a round flies before it steers, 0 .. 100 */
    uint32_t targets;     /* HF_LOCK_ANY, HF_LOCK_GROUND or HF_LOCK_AIR */
    uint32_t required;    /* 1: it only fires with a target locked */
    uint32_t sides;       /* SDK 124: HF_FIND_HOSTILE, _FRIENDLY and _NEUTRAL bits it locks (0: hostile only), such as a
                           * friend for a supply dart; never its own craft or who sits in it */
} HfGunLock;

typedef struct HfFixedGunDef
{
    uint32_t size;        /* sizeof(HfFixedGunDef) */
    uint32_t trigger;     /* HF_TRIGGER_FIRE (default) or HF_TRIGGER_ALT */
    uint64_t entity;      /* the mover entity carrying it (add_mover it first) */
    uint32_t projectile;  /* what it fires: a vanilla HF_PROJECTILE_ or add_projectile's type */
    uint32_t rounds;      /* rounds it holds when full (default 100); fixed_gun_refill tops it up */
    float fire_rate;      /* rounds a minute (default 600) */
    uint32_t burst;       /* rounds one press fires (0: as long as the trigger is held) */
    float muzzle[3];      /* where a round starts, metres in the mover's frame (x right, y forward, z up) */
    float seat[3];        /* the driver's seat in the mover's frame: the trigger counts only for a Helldiver who
                           * sits in the mover, within 1.2 m of it */
    float spread;         /* degrees: the cone its rounds scatter in (0: none) */
    float converge;       /* metres ahead where its line crosses the mover's centre line (0: parallel to the nose) */
    float recoil;         /* newtons each shot pushes back at the muzzle, held for 60 / fire_rate s (0: none) */
    /* SDK 53: more seats that may fire it, after `seat` in priority order. Only the highest one with a Helldiver in it
     * fires it: with `seat` a gunner's and fallback_seats[0] the driver's, the driver fires it alone and a gunner who
     * climbs in takes it over. One gun, one rate and one magazine whichever seat fires it. Any player, host or not. */
    float fallback_seats[HF_GUN_FALLBACK_SEATS][3];
    uint32_t fallback_count; /* how many of fallback_seats are used, 0 .. HF_GUN_FALLBACK_SEATS */
    /* SDK 56 (an SDK 53 size moves with the fields above) */
    float spool;          /* seconds a rotary gun's barrels take from still to fire_rate; it fires as they speed up, slows
                           * down as fast when let go, and fixed_gun_state's spin shows them (0: full rate at once) */
    uint32_t aim;         /* HF_GUN_AIM_NOSE (default) or HF_GUN_AIM_VIEW: a chin turret that turns toward what the
                           * firing seat's camera looks at, within the arc below */
    float aim_yaw;        /* HF_GUN_AIM_VIEW: degrees it turns either side of the nose, 0 .. 180 */
    float aim_pitch_min, aim_pitch_max; /* HF_GUN_AIM_VIEW: degrees down (negative) and up, -90 .. 90 */
    float aim_speed;      /* HF_GUN_AIM_VIEW: degrees a second it slews, both axes (default 120) */
    float pivot[3];       /* HF_GUN_AIM_VIEW: the turret's pivot in the mover's frame; the muzzle swings round it */
    /* SDK 64: the game seat that fires it, as its seat map's node + 1 (a seat library's node numbers; the FRV's roof
     * gunner is node 4, so 5). The game's own seater record decides who sits there, so two seats a few cm apart don't
     * mix. 0: `seat` and fallback_seats, by distance, as before. */
    uint32_t game_seat;
    /* SDK 72, HF_GUN_AIM_VIEW: degrees right of the nose that its arc centres on, -180 .. 180 (a left broadside gun -90,
     * a tail gun 180); aim_yaw is then either side of this. It rests here until a seat turns it. 0: the nose */
    float aim_center;
    /* SDK 80: magazines. `rounds` is all it carries; `magazine` of them are loaded at a time, and an empty magazine
     * takes `reload` seconds to change while rounds are left (fixed_gun_state: magazine_rounds, reload_left). 0: no
     * magazines, every round fires without a pause */
    uint32_t magazine;
    float reload;         /* seconds a magazine change takes (default 5 with a magazine) */
    /* SDK 80: fire sounds, Wwise events posted on the mover wherever its rounds are counted: when it starts firing,
     * when it stops, and each round. 0: sounds_of's (a weapon entity with ProjectileWeapon: its fire_loop_start,
     * fire_loop_stop and fire_single audio events), else none */
    uint32_t sound_start, sound_stop, sound_shot;
    uint64_t sounds_of;
    /* SDK 86: newton seconds each round kicks back at the muzzle, all at once: a slow heavy gun rocks a light body.
     * `recoil` spreads its push over the time between rounds instead (0: none) */
    float recoil_impulse;
    float reserved_86;    /* 0 */
    HfGunLock lock;       /* SDK 87 (an SDK 86 size gets none) */
} HfFixedGunDef;

#define HF_GUN_AIM_NOSE 0u /* SDK 56: HfFixedGunDef.aim: along the nose (converge, as before) */
#define HF_GUN_AIM_VIEW 1u /* SDK 56: toward the firing seat's camera, within aim_yaw and aim_pitch_min .. max */
#define HF_FIXED_GUN_DEF_SIZE_53 ((uint32_t)offsetof(HfFixedGunDef, spool))
#define HF_FIXED_GUN_DEF_SIZE_56 ((uint32_t)offsetof(HfFixedGunDef, game_seat))
#define HF_FIXED_GUN_DEF_SIZE_64 ((uint32_t)offsetof(HfFixedGunDef, aim_center))
#define HF_FIXED_GUN_DEF_SIZE_72 ((uint32_t)offsetof(HfFixedGunDef, magazine))
#define HF_FIXED_GUN_DEF_SIZE_86 ((uint32_t)offsetof(HfFixedGunDef, lock))

/* fixed_gun_state's answer: one gun on one unit */
typedef struct HfFixedGunState
{
    uint32_t size;        /* sizeof(HfFixedGunState) */
    uint32_t rounds;      /* rounds left */
    uint32_t capacity;    /* rounds when full */
    uint32_t firing;      /* 1 while it fires */
    uint32_t seated;      /* 1 while a Helldiver sits in a seat that fires it (the host sees joiners' too) */
    uint32_t seat;        /* SDK 53: the seat that fires it now: 1 `seat`, 2 .. fallback_seats[0 ..], 0 none */
    /* SDK 56 (an SDK 53 size gets the fields above) */
    float spin;           /* the barrels' speed, 0 still .. 1 at fire_rate (1 without spool while it fires) */
    float aim_yaw, aim_pitch; /* HF_GUN_AIM_VIEW: degrees it points now, right and up of the nose (0 for NOSE): pose
                           * the turret's joints with them. This machine's: its own seat's camera, the host also a joiner's */
    /* SDK 80 */
    uint32_t magazine_rounds; /* rounds in the loaded magazine (with no magazines: rounds) */
    float reload_left;    /* seconds until the magazine change ends (0: none running) */
    /* SDK 87, a gun with a lock: what its seat's crosshair holds (this machine's seat; the host also a joiner's, locked) */
    uint32_t lock_target; /* the entity being locked, or locked (0: none) */
    float lock_progress;  /* 0 .. 1; 1 is locked */
} HfFixedGunState;

/* SDK 124, fixed_gun_set: what changes on one unit's gun from now on. Only the values `what` names are read. */
typedef struct HfFixedGunSet
{
    uint32_t size;        /* sizeof(HfFixedGunSet) */
    uint32_t what;        /* HF_GUN_SET_ bits */
    uint32_t rounds;      /* _ROUNDS: rounds left, at most its def's */
    uint32_t locked;      /* _LOCKED: 1 ignores the trigger, 0 frees it */
    float rate;           /* _RATE: rounds a minute, 1 .. 6000 (0: the gun's own) */
    float spread;         /* _SPREAD: the cone, 0 .. 30 degrees (negative: the gun's own) */
    uint32_t projectile;  /* _PROJECTILE: a projectile type, such as add_projectile's (0: the gun's own) */
    uint32_t sound_shot;  /* _SOUND: each round's sound event (0: the gun's own). Call it on every machine for this one */
} HfFixedGunSet;
#define HF_GUN_SET_ROUNDS 1u
#define HF_GUN_SET_LOCKED 2u
#define HF_GUN_SET_RATE 4u
#define HF_GUN_SET_SPREAD 8u
#define HF_GUN_SET_PROJECTILE 16u
#define HF_GUN_SET_SOUND 32u

/* SDK 126, mover_set and mover_get: one unit's values. Shares are 0 .. 1; the rest are in HfMoverDef's units. */
#define HF_MOVER_OWN -1e30f /* as the value: what the unit has without mover_set */
#define HF_MOVER_HOLD 1u    /* 1 keeps it where it is, as mover_hold */
#define HF_MOVER_HEIGHT 2u  /* as mover_height */
#define HF_MOVER_NOZZLES 3u /* as mover_nozzles */
#define HF_MOVER_THRUST_SHARE 4u       /* as mover_thrust */
#define HF_MOVER_SPEED_SHARE 5u        /* as mover_speed */
#define HF_MOVER_HOVER_THRUST_SHARE 6u /* as mover_hover_thrust */
/* its def's values, for the mod that added the mover; add_mover's ranges hold */
#define HF_MOVER_SPEED 16u         /* drive.speed */
#define HF_MOVER_REVERSE_SPEED 17u /* drive.reverse_speed, m/s */
#define HF_MOVER_STRAFE_SPEED 18u  /* drive.strafe_speed: a walker or hover */
#define HF_MOVER_ACCELERATION 19u  /* drive.acceleration; not HF_MOVE_WHEELS */
#define HF_MOVER_BRAKE 20u         /* drive.brake; not HF_MOVE_WHEELS or a plane */
#define HF_MOVER_TURN_RATE 21u     /* turn.rate (turn.rate_top goes with it); not HF_MOVE_WHEELS */
#define HF_MOVER_CAMERA_BACK 22u   /* camera.back */
#define HF_MOVER_CAMERA_UP 23u     /* camera.up */
/* its guns' (part: the gun), as fixed_gun_set */
#define HF_MOVER_GUN_ROUNDS 32u
#define HF_MOVER_GUN_LOCKED 33u
#define HF_MOVER_GUN_RATE 34u
#define HF_MOVER_GUN_SPREAD 35u
/* SDK 128, only read */
#define HF_MOVER_STRUT 48u    /* wheel `part` (from 1) of mover_struts: metres up (+) or down from its rest. On every machine */
#define HF_MOVER_CATAPULT 49u /* deck_launch's HF_LAUNCH_..., on the machine that moves the plane */

#define HF_FIXED_GUN_STATE_SIZE_53 ((uint32_t)offsetof(HfFixedGunState, spin))
#define HF_FIXED_GUN_STATE_SIZE_56 ((uint32_t)offsetof(HfFixedGunState, magazine_rounds))
#define HF_FIXED_GUN_STATE_SIZE_80 ((uint32_t)offsetof(HfFixedGunState, lock_target))

/* SDK 47: damage zones on a mover's units (add_damage_zone): spheres in its frame that take the hits landing in them
 * (HF_ON_DAMAGE_PRE's position and amount) and break, with an effect. Host. */
#define HF_ZONE_PLAIN 0u   /* breaks with no effect (armour that soaks hits) */
#define HF_ZONE_ENGINE 1u  /* broken: a flier loses power and comes down at `sink` (a helicopter autorotates) */
#define HF_ZONE_CONTROL 2u /* broken: it spins at `spin` and comes down at `sink` (a helicopter's tail rotor) */
#define HF_ZONE_SLOW 3u    /* SDK 87, broken: it loses the share `slow` of its speed (a track, a wheel); two multiply */
#define HF_ZONE_FIRE 4u    /* SDK 87, broken: the vehicle takes `burn` damage a second until repair_zones */
#define HF_ZONE_GUN_OUT 5u /* SDK 87, broken: the fixed guns in `guns` don't fire until repair_zones */

typedef struct HfDamageZoneDef
{
    uint32_t size;        /* sizeof(HfDamageZoneDef) */
    uint32_t effect;      /* HF_ZONE_PLAIN, _ENGINE, _CONTROL, _SLOW, _FIRE or _GUN_OUT */
    uint64_t entity;      /* the mover entity (add_mover it first) */
    float center[3];      /* metres in the mover's frame (x right, y forward, z up) */
    float radius;         /* hits within this many metres of center land in it (a rotor: of its disc, 0.2 m thick; default 0.5) */
    int32_t health;       /* damage it takes before it breaks: what the vehicle's armour lets through, or see armor (default 500) */
    float scale;          /* x the damage the vehicle itself takes from a hit in it (default 1; negative: none) */
    float sink;           /* _ENGINE, _CONTROL: m/s it comes down at once broken (default 5) */
    float spin;           /* _CONTROL: degrees a second it spins once broken, positive left (default 60) */
    /* SDK 47, rotor strikes: the zone is a disc swept against the scenery every 0.1 s */
    float strike_damage;  /* share of its health a strike takes, 0 .. 1, once a contact and each second it lasts (0: no
                           * sweep; Jan's open rotors 0.6). The ground and static objects (trees) strike */
    float disc[3];        /* the disc's axis in the mover's frame; its radius is `radius` (0, 0, 0: straight up) */
    float strike_speed;   /* a unit it touches (a building): moving toward it slower than this, m/s, it is pushed back
                           * unharmed; faster, the zone breaks at once (0: units strike like trees) */
    uint32_t strike_explosion; /* the explosion such a fast hit sets off where it touches, to wreck the building (0: none) */
    /* SDK 87 (an SDK 86 size gets the fields above). They work on the machine that moves the unit */
    float slow;           /* _SLOW: the share of its top speed it loses, 0 .. 1 (default 0.4). Not for HF_MOVE_WHEELS and _GAME */
    float burn;           /* _FIRE: damage a second the vehicle takes, 1 .. 100000 (default 50) */
    uint32_t guns;        /* _GUN_OUT: bit N: add_fixed_gun's gun N + 1 (0: every gun) */
    uint32_t armor;       /* SDK 95: its own armour class against rounds, 1 .. 10 (2 light, 3 medium, 4 heavy), such as a rubber skirt on
                           * an armoured hull. A round above it does all its damage, at it 0.65, below none. 0: the class of the
                           * vehicle's part it hit, whose armour a weak round doesn't pass */
    /* SDK 97: a zone that moves with a part (an SDK 96 size gets the fields above). Neither: it stays in the mover's frame */
    uint32_t leg;         /* add_legs' leg, 1 and up: hits within `radius` of the line hip - knee - foot, where the leg stands now
                           * (center unused) */
    const char* joint;    /* a joint's name, or "#" and its id in 8 hex digits: center is in that joint's frame, such as a turret's */
    /* SDK 124: a zone once broken (an SDK 97 size gets the fields above). A hit in it lands in a whole zone behind it first */
    float broken_scale;   /* `scale` from then on, such as 1 under a plate that held all of it off (0: `scale` stays) */
    uint32_t break_explosion; /* the explosion that goes off where the last hit landed, such as its ammunition (0: none) */
} HfDamageZoneDef;
#define HF_DAMAGE_ZONE_DEF_SIZE_86 ((uint32_t)offsetof(HfDamageZoneDef, slow))

/* SDK 87: add_mover_crash: a mover pushed through its body (HOVER, HELI, PLANE, BOAT) takes damage when it hits something.
 * The impact is the speed it loses at once, beyond what its engine, wings and weight explain. */
typedef struct HfMoverCrashDef
{
    uint32_t size;        /* sizeof(HfMoverCrashDef) */
    uint32_t explosion;   /* the explosion a wreck sets off, HF_EXPLOSION_.. or add_explosion's (0: none) */
    uint64_t entity;      /* the mover entity (add_mover it first) */
    float safe_speed;     /* m/s: an impact up to this does nothing, 1 .. 100 */
    float wreck_speed;    /* m/s: from this one it is destroyed, more than safe_speed and up to 200. Between them it takes
                           * its max health x (v2 - safe2) / (wreck2 - safe2), as the energy of the impact grows */
} HfMoverCrashDef;

/* zone_state's answer: one zone on one unit */
typedef struct HfZoneState
{
    uint32_t size;        /* sizeof(HfZoneState) */
    int32_t health;       /* damage left before it breaks (0: broken) */
    int32_t max_health;   /* its health whole */
    uint32_t broken;      /* 1 once broken, until repair_zones */
    uint32_t half;        /* SDK 103, a zone on a `leg`: the half that took more of the damage, HF_LEG_UPPER or HF_LEG_LOWER (0: none yet) */
} HfZoneState;
#define HF_ZONE_STATE_SIZE_47 ((uint32_t)offsetof(HfZoneState, half))


/* mover_input: what a driver asks of it now. It holds for half a second; call it every update while driving. */
typedef struct HfMoverInput
{
    uint32_t size;        /* sizeof(HfMoverInput) */
    float throttle;       /* -1 full reverse .. 1 full ahead */
    float steer;          /* -1 full right .. 1 full left */
    /* SDK 37 (an SDK 35 size drives with the two above) */
    float strafe;         /* -1 full right .. 1 full left: a walker or hover slides sideways at strafe_speed */
    float lift;           /* -1 down .. 1 up: a hover's height or a heli's collective moves at its climb_rate; a plane's climb angle (plane.climb_max) */
    float boost;          /* 1 boosts, while its boost lasts (boost_speed); 0 not */
} HfMoverInput;

#define HF_MOVER_INPUT_SIZE_35 ((uint32_t)offsetof(HfMoverInput, strafe))

/* HfMoverState.status (mover_state's answer) */
#define HF_MOVER_NONE 0u     /* not a mover's unit, or gone */
#define HF_MOVER_WAITING 1u  /* its start_delay, or its root not read yet */
#define HF_MOVER_MOVING 2u   /* HellForge moves it (standing still when nothing drives it) */
#define HF_MOVER_BLOCKED 3u  /* the way it drives is a step it can't take, or a wall */
#define HF_MOVER_REMOTE 4u   /* another machine moves it (it is the host's) */

/* HfMoverState.driver */
#define HF_DRIVER_NONE 0u
#define HF_DRIVER_MOD 1u     /* mover_input in the last half second */
#define HF_DRIVER_AI 2u      /* ai_drive */
#define HF_DRIVER_ARRIVE 4u  /* SDK 90, add_fly_in: HellForge flies it in, until it lands or a player takes its seat */
#define HF_DRIVER_SEAT 3u    /* SDK 36, hover or flier: the player in its driver seat (throttle or steer in the last 2 s) */

typedef struct HfMoverState
{
    uint32_t size;        /* sizeof(HfMoverState) */
    uint32_t status;      /* HF_MOVER_... */
    uint32_t driver;      /* HF_DRIVER_... */
    float position[3];    /* its root in the world */
    float yaw;            /* its heading, radians, counter-clockwise from the world's +Y */
    float speed;          /* m/s along its heading (negative backward) */
    float turning;        /* radians a second (positive left) */
    float throttle, steer; /* the inputs it moves by now */
    /* SDK 36 (an SDK 35 size gets the fields above) */
    float height;         /* hover or flier: its root over the ground or water, metres; walkers and drivers 0 */
    float water_depth;    /* water over the ground where it is, metres (0: dry) */
    float grade;          /* the slope it climbs, rise per metre along its heading (negative downhill) */
    uint32_t driven;      /* HF_AXLE_FRONT / _REAR bits of the axles pushing now, for wheel animation */
    /* SDK 37 */
    float pitch, roll;    /* radians, nose up and right side down (tilt_limit, or a hover's body) */
    float boost_left;     /* seconds of boost left */
    uint32_t boosting;    /* 1 while it boosts */
    float strafe, lift;   /* the inputs it moves by now */
    /* SDK 56 (an SDK 37 size gets the fields above) */
    float thrust;         /* a flier: a helicopter's thrust over its weight now (0 .. thrust_max: 1 holds its height),
                           * a plane's wing lift over its weight; 0 for the rest. Another machine's copy reads it from
                           * how it climbs, smoothed: drive a wing beat or rotor sound with it on every machine */
    float vertical_speed; /* m/s up (negative down) */
    /* SDK 86 (an SDK 56 size gets the fields above): a plane's launch sled and nozzles */
    uint32_t launch;      /* HF_LAUNCH_..., on the machine that moves it */
    float nozzles;        /* degrees its nozzles point now, 0 aft .. 90 down */
    float water_left;     /* seconds of nozzle lift its water still gives (0 without a limit), on the machine that moves it */
} HfMoverState;
#define HF_MOVER_STATE_SIZE_56 ((uint32_t)offsetof(HfMoverState, launch))

/* SDK 86, mover_nose: a plane's nose swung off its flight path, a short post-stall snap to point its guns. */
typedef struct HfMoverNose
{
    uint32_t size;        /* sizeof(HfMoverNose) */
    float pitch;          /* degrees up from its flight path, -60 .. 60 */
    float yaw;            /* degrees left of it, -60 .. 60 */
    float time;           /* seconds it is held, 0 .. 5; then the nose swings back */
    float brake;          /* m/s2 of speed it costs meanwhile, 0 .. 100 */
} HfMoverNose;

#define HF_MOVER_STATE_SIZE_37 ((uint32_t)offsetof(HfMoverState, thrust))

#define HF_MOVER_STATE_SIZE_36 ((uint32_t)offsetof(HfMoverState, pitch))

#define HF_MOVER_STATE_SIZE_35 ((uint32_t)offsetof(HfMoverState, height))

/* SDK 107, deck_set: the flat top of a moving vehicle (docs/modding/decks.md). Lengths in metres, in the joint's axes: x right,
 * y ahead, z up. */
#define HF_DECKS 16u      /* decks on one carrier */
typedef struct HfDeck
{
    uint32_t size;        /* sizeof(HfDeck) */
    uint32_t index;       /* 0 .. 15: which of the carrier's decks */
    uint32_t joint;       /* the joint it is fixed to: 0 the root, else hf_node_id of its name */
    uint32_t on;          /* 1; 0 takes it away */
    float centre[3];      /* the middle of its top */
    float half[2];        /* half its width (x) and half its length (y), 0.5 .. 500 */
} HfDeck;

/* deck_state's answer. */
typedef struct HfDeckState
{
    uint32_t size;        /* sizeof(HfDeckState) */
    uint32_t carrier;     /* the entity it stands on, */
    uint32_t index;       /* and which deck */
    uint32_t held;        /* 1 while HellForge holds it to its spot: braked, or empty. Only where the craft is moved */
    float x, y;           /* its root in the axes of the deck's joint, metres */
    float yaw;            /* its heading from the joint's +Y, radians, counter-clockwise */
    float height;         /* its root over the deck */
    float speed;          /* m/s over the deck */
} HfDeckState;

/* SDK 128, deck_launch: a catapult on a deck of a moving vehicle (docs/modding/decks.md "Catapult"). In the deck's joint's axes. */
typedef struct HfDeckLaunch
{
    uint32_t size;        /* sizeof(HfDeckLaunch) */
    uint32_t carrier;     /* the entity with the deck, */
    uint32_t index;       /* and which deck */
    float at[2];          /* where the plane's root starts, metres */
    float yaw;            /* the track's heading from the joint's +Y, radians, counter-clockwise */
    float stroke;         /* metres of track, 5 .. 200 */
    float speed;          /* m/s over the deck at its end, 5 .. 120. 0: 1.5 x the plane's stall speed */
} HfDeckLaunch;

/* SDK 128, mover_struts: wheels on struts with a limited push (docs/modding/struts.md). Lengths in metres, in the root's axes:
 * x right, y ahead, z up. */
#define HF_STRUTS_MAX 16u
typedef struct HfStruts
{
    uint32_t size;        /* sizeof(HfStruts) */
    uint32_t count;       /* wheels, 3 .. 16 */
    float radius;         /* of each, 0.2 .. 20 */
    float up, down;       /* how far a wheel goes up and down from where it is at rest, 0.05 .. 20 */
    float soft;           /* metres over which its push rises from its share of the weight to twice that. 0: 0.3 */
    float balance[3];     /* the body's balance point */
    float at[HF_STRUTS_MAX][3]; /* the middle of each wheel at rest */
} HfStruts;

/* ai_drive: the custom AI drives a mover's units (add_mover first). The orders are hellforge_ai.h's: Follow me and Hold
 * position from the comms wheel or ai_order, with routes round what is in the way. Zero fields take the defaults. */
typedef struct HfAiDrive
{
    uint32_t size;            /* sizeof(HfAiDrive) */
    uint32_t start_order;     /* HF_ORDER_NONE, or HF_ORDER_FOLLOW (the nearest Helldiver when it spawns) */
    float range;              /* it obeys a speaker within this many metres (default 60) */
    float follow_distance;    /* Follow me keeps it this far from the speaker (default 6) */
    float hold_radius;        /* it may stray this far from its hold point (default 3) */
    uint32_t nav_preset;      /* the size its routes are found for: HF_NAV_TROOPER (default), HF_NAV_VEHICLE, HF_NAV_VEHICLE_WIDE */
    float arrive_distance;    /* it slows down within this many metres of where it goes (default 3) */
    /* SDK 37, fighting. An SDK 35 HfAiDrive ends before these and keeps SDK 35's behaviour: it never moves to fight. */
    float engage_range;       /* it moves onto enemies within this many metres (0: it fires only from where it goes) */
    float keep_distance;      /* engaging: it stands this far from its target (default 12) */
    float leash;              /* fighting: it strays at most this far from whom it follows or its hold point (default 25) */
    float react_time;         /* seconds an enemy stays in range before it moves to engage (default 0.5) */
    float retreat_health;     /* below this share of its health, 0 .. 1, it retreats from enemies near it (0: never) */
    uint32_t retreat_style;   /* HF_RETREAT_RUN (default) or HF_RETREAT_FIGHT */
    uint32_t owner;           /* whose wheel orders it takes: HF_OWNER_ANY (default), HF_OWNER_CALLER or HF_OWNER_CODE */
    float spacing;            /* it keeps this far from other friendly units, Helldivers aside (0: none) */
} HfAiDrive;

/* HfAiDrive.retreat_style */
#define HF_RETREAT_RUN 0u   /* turns away and drives back to whom it follows (or its hold point) */
#define HF_RETREAT_FIGHT 1u /* backs off the same way facing the enemy, so its turret keeps firing */

/* HfAiDrive.owner: `range` is how near a speaker must be */
#define HF_OWNER_ANY 0u     /* any Helldiver's Follow me and Hold position */
#define HF_OWNER_CALLER 1u  /* only its caller's: the Helldiver nearest it when it lands */
#define HF_OWNER_CODE 2u    /* no wheel orders: only ai_order from the mod */

/* SDK 93, add_orbital_drop: a ground vehicle called in without a transport. Its stratagem's payload is {vehicle, 0}, and
 * HellForge drops it from orbit onto level ground and brakes it (docs/modding/orbital-drop.md). */
#define HF_DROP_APPROACH 1 /* HfOrbitalDropDef.approach_height exists */
typedef struct HfOrbitalDropDef
{
    uint32_t size;        /* sizeof(HfOrbitalDropDef) */
    uint32_t explosion;   /* the explosion as it lands (HF_EXPLOSION_... or add_explosion's); 0: none. It hits the vehicle too */
    uint64_t entity;      /* the vehicle: this mod's own add_mover, registered first, with its body.mass */
    float from_height;    /* metres over its spot it starts, 100 .. 1500; 0 = 800 */
    float speed;          /* m/s it falls at, 20 .. 95; 0 = 90 */
    float brake;          /* m/s2 its rockets slow it by, 5 .. 60; 0 = 18 */
    float land_speed;     /* m/s it touches down at, 0.5 .. 8; 0 = 3 */
    float stand;          /* metres its root is over the ground when it stands, -2 .. 20 */
    float radius;         /* metres round its middle that must be level, 2 .. 30; 0 = 8 */
    float uneven;         /* metres of height difference allowed in there, 0.2 .. 10; 0 = a quarter of radius */
    float search;         /* metres from the beacon's spot it may land to find such a place, 1 .. 100; 0 = 40 */
    /* A slow last stretch (HF_DROP_APPROACH). An HfOrbitalDropDef that ends before these brakes straight to land_speed. */
    float approach_height; /* metres over the ground from which it comes down slowly, 5 .. 100; 0: no such stretch */
    float approach_speed;  /* m/s down there, easing evenly to land_speed, land_speed .. speed; 0 = 5 */
} HfOrbitalDropDef;

/* HfDropState.phase */
#define HF_DROP_NONE 0u     /* it never fell: delivered or spawned some other way */
#define HF_DROP_FALLING 1u
#define HF_DROP_BRAKING 2u  /* its rockets burn */
#define HF_DROP_DOWN 3u     /* it has landed */

typedef struct HfDropState
{
    uint32_t size;        /* sizeof(HfDropState), set by the caller */
    uint32_t phase;       /* HF_DROP_... */
    float height;         /* metres from its feet to the ground */
    float speed;          /* m/s down */
    float burn;           /* its rockets' share of full thrust, 0 .. 1: how long to draw the flames */
    float age;            /* seconds since it appeared */
} HfDropState;

/* SDK 96 entity_set_down: where and how a unit stands (docs/modding/world.md "Set a vehicle down"). */
typedef struct HfSetDown
{
    uint32_t size;            /* sizeof(HfSetDown) */
    float position[3];        /* its root */
    float ahead[3], up[3];    /* its axes; made square to each other, any length */
    float balance[3];         /* from the root to its body's centre of mass, right, ahead and up, metres */
    float unit_inertia[3];    /* its body's yaw, roll and pitch inertia, m2 per kg, as body.unit_inertia; 0: that turn isn't held */
} HfSetDown;

#endif
