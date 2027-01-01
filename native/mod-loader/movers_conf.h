/* SDK 62: the movers' internal config. add_mover's public HfMoverDef (hellforge_move.h) is a compact layout of shared
 * blocks and one block per type; HellForge translates it into this flat MvConf (MvFromDef, movers.c), which the mode
 * code reads. Field names follow the pre-SDK 62 HfMoverDef so the mode code stays as it was; the values that used to be
 * fixed in code are fields here now. Not part of the SDK. */
#ifndef MOVERS_CONF_H
#define MOVERS_CONF_H

/* SDK 36's drivetrains: HF_MOVE_DRIVE with HfMoverGround.drivetrain becomes one of these internally */
#define HF_MOVE_DRIVE_FWD 4u
#define HF_MOVE_DRIVE_RWD 5u
#define HF_MOVE_DRIVE_4WD 6u

typedef struct MvHover
{
    float height, height_min, height_max, climb_rate;
    float carried;        /* HfMoverBody.buoyancy */
    float mass, stiffness, damping, side_drag;
    float climb_max, sink_max; /* hover: HfMoverHover.climb_max, sink_max */
} MvHover;

typedef struct MvConf
{
    uint32_t mode;
    uint64_t entity;
    float speed, reverse_speed, acceleration, turn_rate, turn_radius, step_up, step_down, reach, start_delay;
    float brake;
    uint32_t water;
    float wade_depth, grip;
    HfMoverDriveFn drive;
    void* drive_user;
    float max_slope, tilt_limit, boost_speed, boost_time, strafe_speed;
    HfMoverSounds sounds;
    MvHover hover;
    float stall_speed, bank_max, thrust_max;
    uint32_t mouse_steer;
    float side_grip, vent_tilt, turn_rate_top, nose_follow; /* nose_follow: SDK 67, radians */
    float rest_height, rest_friction; /* SDK 92: HfMoverHover */
    float half_width;                 /* SDK 94: HfMoverHover */
    HfMoverWheels wheels;
    float unit_inertia[3];
    /* SDK 62: values that were fixed in code */
    float auto_land_s, land_rate, roll_rate, view_turn_gain, view_turn_max; /* control */
    float cam_back, cam_up; /* SDK 64: camera */
    uint32_t cam_seats;     /* SDK 88: camera.seats */
    float takeoff_speed, landing_speed, wheel_brake, air_brake, climb_max, pull_up, push_down, alpha_max, path_gain, glide; /* plane (angles in radians) */
    float spool_time;     /* heli */
    uint32_t heli_pitch;  /* SDK 64: heli.mouse_pitch */
    float level_zone;     /* SDK 64: heli.level_zone, radians */
    float keel;           /* boat */
    float takeoff_run, landing_run; /* plane: only for the defaults above */
    /* SDK 63: tracks (HfMoverTracks) */
    float tread, contact, side_mu, power, crr;
    /* SDK 72: ride (HfMoverRide), a root-writing mover's height over its ground */
    float ride_height, ride_climb, ride_sink;
    float walk_lateral, walk_lever; /* SDK 79 and 110: HfMoverWalk.lateral, turn_lever */
    uint32_t walk_stands;
    HfMoverLaunch launch; /* SDK 86: plane */
    HfMoverVtol vtol;
} MvConf;

/* SDK 87: what a body lately lost of its speed (movers_crash.c). */
#define CR_SAMPLES 32
typedef struct MvCrashKept { float v[3], dt; } MvCrashKept;
typedef struct MvCrash
{
    uint32_t armed, told; /* it has had a driver; logged that it has no body */
    float push[3];        /* newton seconds this update's own pushes gave it (HvPush) */
    float v[3];           /* its velocity at the last update */
    uint32_t at;          /* the newest of kept: what the last updates left unexplained */
    MvCrashKept kept[CR_SAMPLES];
    float hit[3], window; /* the impact being summed, and the seconds it still may last */
    float quiet;          /* seconds until the next impact counts */
} MvCrash;
/* SDK 90: a helicopter flown in to where it was called (movers_arrive.c). phase 0: it isn't. */
typedef struct MvArrive
{
    uint32_t phase, pushed;     /* FA_...; pushed: it has the speed it arrives with */
    float spot[3], cruise;      /* the ground it lands on, and the height it comes in at (world z) */
    float down[2];              /* lowering: over this, its spot unless it couldn't get there */
    float speed, sink;          /* m/s it comes in at, and touches down at */
    float age, limit;           /* seconds under way, and after which it lands where it is */
    float ahead, look;          /* the highest ground from under it to FA_AHEAD_S ahead (world z), and when to look again */
    float still, away;          /* seconds it rests on something, and another machine moves it */
} MvArrive;
/* SDK 93: a vehicle on its way down from orbit (movers_drop.c). phase: HF_DROP_..., 0 it isn't. */
typedef struct MvDrop
{
    uint32_t phase, row;          /* row: its add_orbital_drop */
    uint32_t placed, pushed;      /* placed: called in here, to `spot`; pushed: it has the speed it falls with */
    uint32_t mine, seen;          /* this machine moves it; its pose has been read */
    float spot[3], age;
    float height, speed, burn;    /* metres its feet are up, m/s down, its rockets' share */
    float still, lastZ;           /* seconds it no longer sinks */
    float given;                  /* m/s down HellForge has started it with */
} MvDrop;
/* SDK 91: what a helicopter's line does to it (movers_sling.c) */
typedef struct MvSlung
{
    float pull;    /* m/s2 its line pulls it down by, eased: its rotor carries that too */
    float share;   /* its load's mass over the sling's max_mass, 0 with none */
    float climb;   /* m/s it climbs at with a full load */
    float line;    /* newton, the line's pull in the last update */
    float hook[3]; /* where its hook was in the last update, on a machine that only shows it */
    uint32_t hookOk;
} MvSlung;
/* SDK 87: a gun's lock-on on this machine (movers_lock.c): what its crosshair holds, for how long, and out of sight how
 * long; on: the locked target its next round flies to (the host's also a joiner's) */
typedef struct MvGunLock { uint32_t target, on; float held, lost, scan; } MvGunLock;

/* SDK 86: one plane's launch sled, nozzles and nose snap (movers_jet.c). */
typedef struct MvJet
{
    uint32_t launch, ready, asked; /* HF_LAUNCH_..; ready: the nozzles' start values are in; asked: an angle was */
    float railAt[3], railYaw, burn;
    uint32_t looked;           /* headings its sled has looked along for the longest clear line (JtTurn) */
    float worth, clear, turnBy, turnLeft; /* the best one's: metres less the turn's cost, metres, radians; seconds */
    float nozzle, want, water, brakeLeft; /* degrees now and asked; seconds */
    float told; uint32_t braked; /* the angle mover_nozzles last asked; its braking time is used up */
    ULONGLONG toldAt;          /* when that was last sent */
    float hover;               /* 0 .. 1: how much of its control is a hover's */
    float hoverCut, speedCut;  /* mover_hover_thrust's and mover_speed's lost share (speedCut: any mover) */
    float v[3];                /* its velocity this update */
    float ask, engine;         /* m/s2: the lift its path asks (FlWings), its engine's push (FlPlaneDrive) */
    float steer, trim;         /* its pilot's last bank and level lift over V^2, which it coasts with (JtCoasts) */
    float turn;                /* the turn its wings can hold, g sideways (FlLoad) */
    float noseLeft, noseAsk[2], nose[2], noseBrake; /* mover_nose: seconds; pitch and yaw, radians */
} MvJet;

/* How a mode moves: HellForge writes its root (feet, wheels), pushes its physics body (hover, fliers, boats), or the
 * game's own wheels or code move it. Everything but MV_BODY_ROOT is replicated by the engine. */
#define MV_BODY_ROOT 0u
#define MV_BODY_PUSHED 1u
#define MV_BODY_WHEELS 2u
#define MV_BODY_GAME 3u

/* One row per mode number. A new mode is a row here plus its own tick; shared code reads the row, not the number.
 * taken: add_mover accepts it from a mod (0 is WALK). kind: its row of kMvKind. axles: a drivetrain mode becomes
 * HF_MOVE_DRIVE with these driven axles. */
typedef struct MvMode
{
    const char* log; /* add_mover's log verb */
    uint8_t taken, kind, body, flier, vessel;
    uint32_t axles;
} MvMode;

#define MV_MODE_LAST 14u /* HF_MOVE_GAME */
static const MvMode kMvModes[MV_MODE_LAST + 1] = {
    {"", 1, 0, MV_BODY_ROOT, 0, 0, 0},
    {"walks", 1, 0, MV_BODY_ROOT, 0, 0, 0},
    {"drives", 1, 1, MV_BODY_ROOT, 0, 0, 0},
    {"hovers", 1, 2, MV_BODY_PUSHED, 0, 0, 0},
    {"drives (FWD)", 0, 1, MV_BODY_ROOT, 0, 0, HF_AXLE_FRONT},
    {"drives (RWD)", 0, 1, MV_BODY_ROOT, 0, 0, HF_AXLE_REAR},
    {"drives (4WD)", 0, 1, MV_BODY_ROOT, 0, 0, HF_AXLE_FRONT | HF_AXLE_REAR},
    {"flies (helicopter)", 1, 3, MV_BODY_PUSHED, 1, 0, 0},
    {"flies (plane)", 1, 4, MV_BODY_PUSHED, 1, 0, 0},
    {"sails (boat)", 1, 5, MV_BODY_PUSHED, 0, 1, 0},
    {"", 0, 0, MV_BODY_ROOT, 0, 0, 0}, /* 10, submarine: gone in SDK 62 */
    {"", 0, 0, MV_BODY_ROOT, 0, 0, 0}, /* 11, rail: gone in SDK 62 */
    {"drives (tracks)", 1, 6, MV_BODY_ROOT, 0, 0, HF_AXLE_FRONT | HF_AXLE_REAR},
    {"drives (the game's wheels)", 1, 7, MV_BODY_WHEELS, 0, 0, 0},
    {"is moved by the game (fixed guns and zones only)", 1, 0, MV_BODY_GAME, 0, 0, 0},
};

static const MvMode* MvModeOf(uint32_t mode) { return &kMvModes[mode <= MV_MODE_LAST ? mode : 0]; }
static int MvFlier(uint32_t mode) { return MvModeOf(mode)->flier; }
static int MvVessel(uint32_t mode) { return MvModeOf(mode)->vessel; }
/* Not moved by writing its root: the engine replicates it, and movers_sync.c passes it. */
static int MvPhysical(uint32_t mode) { return MvModeOf(mode)->body != MV_BODY_ROOT; }

#define WH_WHEELS_MAX 16u
/* SDK 102: how much shorter (m) and weaker (slack, 0 .. 1) HellForge makes a unit's wheel springs now, their own lengths and
 * strengths and the vehicle those are of (WhSprings); off: they haven't read for `tried` seconds, `fault` says what didn't. */
typedef struct MvSprings { float cut, slack, tried, length[WH_WHEELS_MAX], strength[WH_WHEELS_MAX]; uint32_t of, off, told, struts; const char* fault; } MvSprings; /* struts: movers_struts.c has them, not its feet */
/* A tracked vehicle coming to rest: seconds since its drive, the sums of its pose, seconds the hold carried it (RsStand). */
typedef struct MvStand { uint32_t own; float age, time, hung, from[3], off[3], ahead[3], up[3]; } MvStand;
/* A craft and the deck under it (movers_deck.c). share: how far it goes with it; gap: its root over it; at, yaw, spot: in the
 * deck's joint's axes; air, airTurn: its own speeds in the world; to..: where deck_place wants it (placed: 1 asked, 2 there). */
typedef struct MvDeck
{
    uint32_t carrier, index, keeps, held, placed, toCarrier, toIndex;
    float share, gap, at[2], yaw, up[3], spot[2], spotYaw, air[3], airTurn[3], to[2], toYaw, speed;
} MvDeck;
/* A plane on a carrier's catapult (movers_catapult.c). state: HF_LAUNCH_..; run: seconds since its last state; quiet: its pilot
 * had the throttle closed since it was hooked. */
typedef struct MvThrow { uint32_t state, quiet; HfDeckLaunch on; float speed, accel, run, along; } MvThrow;

#endif
