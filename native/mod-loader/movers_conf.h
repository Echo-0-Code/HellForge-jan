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
    HfMoverWheels wheels;
    float unit_inertia[3];
    /* SDK 62: values that were fixed in code */
    float auto_land_s, land_rate, roll_rate, view_turn_gain, view_turn_max; /* control */
    float cam_back, cam_up; /* SDK 64: camera */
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
    float walk_lateral; /* SDK 79: HfMoverWalk.lateral */
} MvConf;

#endif
