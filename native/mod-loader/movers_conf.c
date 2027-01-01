/* add_mover's config (SDK 62): the public HfMoverDef's blocks into the flat MvConf, physics-derived defaults and the
 * checks add_mover refuses on. Part of the movers unity build (movers.c includes it). */

/* Hover defaults are the tested HV-1's: 0.3 g of fan thrust and 22 m/s, a light hovercraft's; reversed fans brake as
 * hard as they push. */
static void MvOr(float* v, float fallback) { if (*v == 0) *v = fallback; }

static void MvHoverDefaults(MvHover* h)
{
    MvOr(&h->height, 1.5f);
    MvOr(&h->height_min, h->height);
    MvOr(&h->height_max, h->height);
    MvOr(&h->climb_rate, 2.0f);
    MvOr(&h->mass, 3000.0f);
    MvOr(&h->stiffness, 1.2f);
    MvOr(&h->damping, 0.7f);
    MvOr(&h->side_drag, 0.5f);
    MvOr(&h->climb_max, 2.0f);  /* it never pushes up climbing faster (a seated crew once read as ground) */
    MvOr(&h->sink_max, 4.0f);   /* the fastest it sinks toward a surface far below (off a ledge) */
}

/* A flier sits height_min up on its gear: 1 m. A helicopter's ceiling 40 m, a plane's 160; a light helicopter's or
 * plane's mass. */
static void MvFlierDefaults(MvHover* h, int plane)
{
    MvOr(&h->height, plane ? 40.0f : 10.0f);
    MvOr(&h->height_min, 1.0f);
    MvOr(&h->height_max, 4.0f * h->height);
    if (h->height > h->height_max) h->height = h->height_max; /* a low ceiling (a damaged craft's) also caps its cruise height */
    MvOr(&h->climb_rate, plane ? 8.0f : 5.0f);
    MvOr(&h->mass, plane ? 1100.0f : 2500.0f);
    MvOr(&h->side_drag, plane ? 3.0f : 0.8f);
}

/* A boat's hull: a patrol boat's mass, a keel against sideways slides, a slow float. */
static void MvVesselDefaults(MvHover* h)
{
    MvOr(&h->mass, 4000.0f);
    MvOr(&h->side_drag, 2.0f);
    MvOr(&h->stiffness, 0.6f);
}

/* Per kind: top speed, acceleration, turn rate, strafe (0: half of speed), wade depth or draft, turn radius. A walker's
 * pace and mid-thigh wading; an SUV's wading depth; HV-1's hovercraft; a utility helicopter's 40 m/s and a light
 * plane's 60 m/s cruise on a nose wheel; a patrol boat's 12 m/s (23 knots) on a rudder. */
static const float kMvKind[][6] = {
    {4.0f, 8.0f, 120.0f, 0, 0.8f, 0},       /* walk */
    {4.0f, 8.0f, 120.0f, 0, 0.5f, 0},       /* drive (and its drivetrains) */
    {22.0f, 3.0f, 57.0f, 5.0f, 0.8f, 0},    /* hover */
    {40.0f, 5.0f, 45.0f, 10.0f, 0.5f, 0},   /* helicopter */
    {60.0f, 4.0f, 30.0f, 0, 0.5f, 8.0f},    /* plane */
    {12.0f, 1.5f, 20.0f, 0, 0.5f, 12.0f},   /* boat */
    {10.0f, 2.0f, 40.0f, 0, 1.2f, 0},      /* tracks: a tank's 36 km/h across country, its 1.2 m fording */
    {40.0f, 8.0f, 120.0f, 0, 0.5f, 0},     /* wheels: the game's engine sets its speed; 40 m/s, the cap, leaves it ungoverned */
};

/* SDK 62: a plane's take-off and landing. Real planes rotate at 1.1 to 1.2 x stall and approach at 1.3 x stall; a run
 * gives the acceleration or braking that covers it, v^2 / 2 run. */
static void MvPlaneDefaults(MvConf* d)
{
    MvOr(&d->stall_speed, 0.45f * d->speed);
    MvOr(&d->takeoff_speed, 1.15f * d->stall_speed);
    MvOr(&d->landing_speed, 1.3f * d->stall_speed);
    if (d->acceleration == 0 && d->takeoff_run > 0) d->acceleration = d->takeoff_speed * d->takeoff_speed / (2.0f * d->takeoff_run);
    if (d->wheel_brake == 0 && d->landing_run > 0) d->wheel_brake = d->landing_speed * d->landing_speed / (2.0f * d->landing_run);
    MvOr(&d->launch.time, 3.0f);
    MvOr(&d->launch.pitch, 20.0f);
    HfMoverVtol* j = &d->vtol;
    MvOr(&j->thrust_dry, j->thrust);
    MvOr(&j->nozzle_rate, 90.0f);
    MvOr(&j->nozzle_max, 98.5f);
    MvOr(&j->brake, j->thrust * MV_G * sinf((j->nozzle_max - 90.0f) * MV_DEG));
    MvOr(&j->brake_time, 2.0f);
    MvOr(&j->hover_speed, 20.0f);
    MvOr(&j->climb_rate, 3.0f);
    MvOr(&j->ceiling, 40.0f);
}

static void MvDefaults(MvConf* d)
{
    const int plane = d->mode == HF_MOVE_PLANE, ground = !MvPhysical(d->mode);
    const float* k = kMvKind[MvModeOf(d->mode)->kind];
    if (!d->water) d->water = HF_WATER_WADE;
    MvOr(&d->speed, k[0]);
    if (d->reverse_speed < 0) d->reverse_speed *= -d->speed; /* a share of its forward speed */
    if (plane) MvPlaneDefaults(d);
    MvOr(&d->acceleration, k[1]);
    MvOr(&d->brake, d->acceleration);
    MvOr(&d->wade_depth, k[4]);
    MvOr(&d->grip, d->mode == HF_MOVE_TRACKS ? 1.0f : 0.7f); /* steel or rubber tracks on dirt */
    MvOr(&d->turn_rate, k[2]);
    MvOr(&d->turn_radius, k[5]);
    MvOr(&d->ride_climb, 3.0f);          /* SDK 72: a small drone's climb */
    MvOr(&d->ride_sink, d->ride_climb);
    MvOr(&d->step_up, 0.5f);
    MvOr(&d->step_down, 1.0f);
    MvOr(&d->reach, 0.6f);
    MvOr(&d->max_slope, atanf(d->step_up) * MV_RAD); /* step_up risen over 1 m */
    MvOr(&d->boost_time, 3.0f);
    MvOr(&d->strafe_speed, k[3] > 0 ? k[3] : fminf(d->speed * 0.5f, 40.0f)); /* the refusal's top: a fast plane's half would be over it */
    MvOr(&d->stall_speed, 0.45f * d->speed);
    MvOr(&d->bank_max, 40.0f);
    MvOr(&d->turn_rate_top, d->turn_rate);
    MvOr(&d->thrust_max, 1.3f); /* a utility helicopter's, its engine's limit */
    if (ground) { MvOr(&d->hover.stiffness, 3.0f); MvOr(&d->hover.damping, 1.0f); } /* the old fixed tilt smoothing's pace */
    if (MvFlier(d->mode)) MvFlierDefaults(&d->hover, plane);
    if (MvVessel(d->mode)) MvVesselDefaults(&d->hover);
    MvHoverDefaults(&d->hover);
    /* SDK 62: what was fixed in code */
    if (plane) MvOr(&d->launch.height, d->hover.height_min);
    MvOr(&d->auto_land_s, 3.0f);
    MvOr(&d->land_rate, 0.5f * d->hover.climb_rate);
    MvOr(&d->roll_rate, 90.0f);
    MvOr(&d->view_turn_gain, 0.5f);
    MvOr(&d->view_turn_max, 0.6f);
    MvOr(&d->wheel_brake, d->brake);
    MvOr(&d->air_brake, d->brake);
    MvOr(&d->climb_max, 30.0f * MV_DEG);
    MvOr(&d->pull_up, 4.0f);
    MvOr(&d->push_down, 1.0f);
    MvOr(&d->alpha_max, 14.0f * MV_DEG);
    MvOr(&d->path_gain, 1.5f);
    MvOr(&d->glide, 3.0f * MV_DEG);
    MvOr(&d->spool_time, 1.0f);
    MvOr(&d->keel, 0.2f);
    MvOr(&d->rest_friction, 0.6f);
    MvOr(&d->wheels.governor_fade, 1.0f);
    if (d->tread > 0)
    {
        MvOr(&d->contact, 1.5f * d->tread); /* most tanks: ground length / tread 1.2 .. 1.8 */
        MvOr(&d->side_mu, 0.5f);
        MvOr(&d->crr, 0.05f);
    }
}

/* SDK 62: add_mover's compact HfMoverDef into the flat MvConf the mode code reads. Angles the public layout gives in
 * degrees and the mode code uses in radians are turned here. */
/* SDK 64: heli.level_zone in radians: 0 is the default 3 degrees, negative none. */
static float MvLevelZone(float deg) { return (deg < 0 ? 0.0f : deg > 0 ? deg : 3.0f) * MV_DEG; }

/* The union's `walk` block, which HF_MOVE_DRIVE reads too, with a drivetrain or without; before SDK 124 it was 0 there. */
static void MvWalkBlock(const HfMoverDef* in, MvConf* d)
{
    if (d->mode != HF_MOVE_WALK && d->mode != HF_MOVE_DRIVE && (d->mode == HF_MOVE_TRACKS || !MvModeOf(d->mode)->axles)) return;
    d->walk_lateral = in->walk.lateral; d->walk_lever = in->walk.turn_lever; d->walk_stands = in->walk.stands;
}

static void MvFromDef(const HfMoverDef* in, MvConf* d)
{
    static const float kRad = MV_DEG;
    memset(d, 0, sizeof *d);
    d->mode = in->mode ? in->mode : HF_MOVE_WALK;
    if (d->mode == HF_MOVE_DRIVE && in->ground.drivetrain)
        d->mode = in->ground.drivetrain == HF_AXLE_FRONT ? HF_MOVE_DRIVE_FWD : in->ground.drivetrain == HF_AXLE_REAR ? HF_MOVE_DRIVE_RWD : HF_MOVE_DRIVE_4WD;
    d->entity = in->entity;
    const HfMoverBody* b = &in->body;
    d->hover.mass = b->mass; memcpy(d->unit_inertia, b->unit_inertia, sizeof d->unit_inertia);
    d->hover.carried = b->buoyancy; d->hover.stiffness = b->stiffness; d->hover.damping = b->damping;
    d->hover.side_drag = b->side_drag; d->side_grip = b->side_grip; d->tilt_limit = b->tilt_limit;
    const HfMoverDrive* v = &in->drive;
    d->speed = v->speed; d->reverse_speed = v->reverse_speed; d->acceleration = v->acceleration; d->brake = v->brake;
    d->boost_speed = v->boost_speed; d->boost_time = v->boost_time; d->strafe_speed = v->strafe_speed;
    d->turn_rate = in->turn.rate; d->turn_rate_top = in->turn.rate_top; d->turn_radius = in->turn.radius;
    const HfMoverGround* g = &in->ground;
    d->step_up = g->step_up; d->step_down = g->step_down; d->reach = g->reach; d->max_slope = g->max_slope;
    d->water = g->water; d->wade_depth = g->wade_depth; d->grip = g->grip;
    const HfMoverControl* c = &in->control;
    d->mouse_steer = c->mouse_steer; d->start_delay = c->start_delay; d->auto_land_s = c->auto_land_s; d->land_rate = c->land_rate;
    d->roll_rate = c->roll_rate; d->view_turn_gain = c->view_turn_gain; d->view_turn_max = c->view_turn_max;
    d->drive = c->drive; d->drive_user = c->drive_user;
    d->cam_back = in->camera.back; d->cam_up = in->camera.up; d->cam_seats = in->camera.seats;
    d->sounds = in->sounds;
    d->wheels = in->wheels;
    if (d->mode == HF_MOVE_PLANE)
    {
        const HfMoverPlane* p = &in->plane;
        d->stall_speed = p->stall_speed; d->takeoff_speed = p->takeoff_speed; d->landing_speed = p->landing_speed;
        d->takeoff_run = p->takeoff_run; d->landing_run = p->landing_run; d->wheel_brake = p->wheel_brake; d->air_brake = p->air_brake;
        d->hover.climb_rate = p->climb_rate; d->climb_max = p->climb_max * kRad; d->bank_max = p->bank_max;
        d->pull_up = p->pull_up; d->push_down = p->push_down; d->alpha_max = p->alpha_max * kRad; d->path_gain = p->path_gain;
        d->launch = p->launch; d->vtol = p->vtol;
        d->glide = p->glide * kRad; d->hover.height_min = p->gear_height; d->hover.height_max = p->ceiling;
    }
    else if (d->mode == HF_MOVE_HELI)
    {
        const HfMoverHeli* h = &in->heli;
        d->thrust_max = h->thrust_max; d->hover.height_max = h->ceiling; d->hover.climb_rate = h->climb_rate;
        d->hover.height_min = h->gear_height; d->spool_time = h->spool_time;
        d->heli_pitch = h->mouse_pitch; d->level_zone = MvLevelZone(h->level_zone);
    }
    else if (d->mode == HF_MOVE_HOVER)
    {
        const HfMoverHover* h = &in->hover;
        d->hover.height = h->height; d->hover.height_min = h->height_min; d->hover.height_max = h->height_max;
        d->hover.climb_rate = h->climb_rate; d->hover.climb_max = h->climb_max; d->hover.sink_max = h->sink_max; d->vent_tilt = h->vent_tilt;
        d->nose_follow = h->nose_follow * MV_DEG;
        d->rest_height = h->rest_height; d->rest_friction = h->rest_friction; d->half_width = h->half_width;
    }
    else if (d->mode == HF_MOVE_BOAT) { d->wade_depth = in->boat.draft; d->keel = in->boat.keel; }
    if (!MvPhysical(d->mode)) { d->ride_height = in->ride.height; d->ride_climb = in->ride.climb_rate; d->ride_sink = in->ride.sink_rate; }
    MvWalkBlock(in, d);
    if (d->mode == HF_MOVE_TRACKS)
    {
        const HfMoverTracks* t = &in->tracks;
        d->tread = t->tread; d->contact = t->contact; d->side_mu = t->side_friction; d->power = t->power; d->crr = t->rolling;
    }
}

static const char* MvHoverRefusal(const MvHover* h, int flier)
{
    const float top = flier ? 500.0f : 25.0f;
    if (!AiIn(h->height_min, 0.2f, top) || !AiIn(h->height_max, h->height_min, top) || !AiIn(h->height, h->height_min, h->height_max) ||
        !AiIn(h->climb_rate, 0.1f, 50) || !AiIn(h->carried, 0, 0.99f) || !AiIn(h->mass, 0.5f, 5000000) || !AiIn(h->stiffness, 0.2f, 10) ||
        !AiIn(h->damping, 0.1f, 2) || !AiIn(h->side_drag, 0, 20) || !AiIn(h->climb_max, 0.1f, 50) || !AiIn(h->sink_max, 0.1f, 50))
        return "heights 0.2 .. 25 (a flier's gear_height and ceiling up to 500), climb_rate 0.1 .. 50, body.buoyancy 0 .. 0.99, "
               "body.mass 0.5 .. 5000000, body.stiffness 0.2 .. 10, body.damping 0.1 .. 2, body.side_drag 0 .. 20, hover.climb_max and sink_max 0.1 .. 50";
    return NULL;
}

/* Havok stops a moving body at 200 m/s (its dynamic motion preset), so a flier can ask no more. */
static float MvSpeedMost(const MvConf* d, float others) { return MvFlier(d->mode) ? 200.0f : others; }

/* stall_speed only matters to a plane: its default, 0.45 x speed, is under 1 for a slow ground mover. */
static int MvSpeedsIn(const MvConf* d)
{
    return AiIn(d->speed, 0.1f, MvSpeedMost(d, 40.0f)) && (d->mode != HF_MOVE_PLANE || AiIn(d->stall_speed, 1, d->speed)) &&
        AiIn(d->bank_max, 5, 85);
}

/* SDK 86: a plane's launch sled and nozzles. */
static const char* MvJetRefusal(const MvConf* d)
{
    const HfMoverLaunch* s = &d->launch;
    const HfMoverVtol* j = &d->vtol;
    if (!AiIn(s->accel, 0, 100) || !AiIn(s->time, 0.1f, 20) || !AiIn(s->pitch, 0, 60) || !AiIn(s->height, 0.2f, 25))
        return "plane.launch: accel 0 .. 100, time 0.1 .. 20, pitch 0 .. 60, height 0.2 .. 25";
    if (j->thrust == 0) return NULL;
    if (s->accel > 0) return "plane: a launch sled or vtol, not both";
    if (!AiIn(j->thrust, 0.1f, 3) || !AiIn(j->thrust_dry, 0.1f, 3) || !AiIn(j->water_time, 0, 3600) || !AiIn(j->nozzle_rate, 5, 720) ||
        !AiIn(j->nozzle_max, 90, 120) || !AiIn(j->brake, 0, 50) || !AiIn(j->brake_time, 0.1f, 600) || !AiIn(j->hover_speed, 1, 40) ||
        !AiIn(j->climb_rate, 0.1f, 20) || !AiIn(j->ceiling, 1, 500))
        return "plane.vtol: thrust and thrust_dry 0.1 .. 3, water_time 0 .. 3600, nozzle_rate 5 .. 720, nozzle_max 90 .. 120, brake 0 .. 50, "
               "brake_time 0.1 .. 600, hover_speed 1 .. 40, climb_rate 0.1 .. 20, ceiling 1 .. 500";
    return NULL;
}

/* A plane's take-off, landing and wings (SDK 62). */
static const char* MvPlaneRefusal(const MvConf* d)
{
    if (d->mode != HF_MOVE_PLANE) return NULL;
    if (!AiIn(d->takeoff_speed, d->stall_speed, d->speed) || !AiIn(d->landing_speed, d->stall_speed, d->speed) ||
        !AiIn(d->takeoff_run, 0, 5000) || !AiIn(d->landing_run, 0, 5000) || !AiIn(d->wheel_brake, 0.1f, 50) || !AiIn(d->air_brake, 0.1f, 50))
        return "plane: takeoff_speed and landing_speed between stall_speed and speed, takeoff_run and landing_run 0 .. 5000, wheel_brake and air_brake 0.1 .. 50";
    if (!AiIn(d->climb_max, 1 * MV_DEG, 60 * MV_DEG) || !AiIn(d->pull_up, 1, 12) || !AiIn(d->push_down, 0.1f, 6) ||
        !AiIn(d->alpha_max, 2 * MV_DEG, 30 * MV_DEG) || !AiIn(d->path_gain, 0.1f, 10) || !AiIn(d->glide, 0.5f * MV_DEG, 20 * MV_DEG) ||
        !AiIn(d->roll_rate, 5, 720))
        return "plane: climb_max 1 .. 60, pull_up 1 .. 12, push_down 0.1 .. 6, alpha_max 2 .. 30, path_gain 0.1 .. 10, glide 0.5 .. 20, control.roll_rate 5 .. 720";
    return MvJetRefusal(d);
}

/* SDK 59's fields, the wheels block, and what a wheeled mover can't take. */
static const char* MvWheelsRefusal(const MvConf* d)
{
    if (!AiIn(d->side_grip, 0, 3) || !AiIn(d->vent_tilt, 0, 90) || !AiIn(d->turn_rate_top, 1, 1440) || !AiIn(d->nose_follow, 0, 0.5236f))
        return "body.side_grip 0 .. 3, hover.vent_tilt 0 .. 90, hover.nose_follow 0 .. 30, turn.rate_top 1 .. 1440";
    for (int i = 0; i < 3; i++)
        if (!AiIn(d->unit_inertia[i], 0, 1e4f)) return "body.unit_inertia 0 .. 10,000 m2 per kg (0: the FRV's)";
    const HfMoverWheels* wh = &d->wheels;
    if (!AiIn(wh->wheelbase, 0, 20) || !AiIn(wh->steer_lock, 0, 80) || !AiIn(wh->corner_g, 0, 3) || !AiIn(wh->slip_margin, 0, 30) ||
        !AiIn(wh->friction, 0, 3) || !AiIn(wh->max_friction, 0, 3) || !AiIn(wh->slip_angle, 0, 60) || (wh->corner_g > 0 && wh->wheelbase <= 0) ||
        !AiIn(wh->front_friction, 0, 3) || !AiIn(wh->front_max_friction, 0, 3) || !AiIn(wh->governor_fade, 0.1f, 20))
        return "wheels: wheelbase 0 .. 20 (needed by corner_g), steer_lock 0 .. 80, corner_g 0 .. 3, slip_margin 0 .. 30, frictions 0 .. 3, slip_angle 0 .. 60, governor_fade 0.1 .. 20";
    if (d->mode == HF_MOVE_WHEELS && (d->mouse_steer || d->drive)) return "WHEELS: no control.mouse_steer or control.drive (the game's wheels move it)";
    return NULL;
}

/* The type-block and shared ranges add_mover checks after its defaults. */
static const char* MvRangeRefusal(const MvConf* d)
{
    if (!AiIn(d->thrust_max, 1.05f, 3) || !AiIn(d->spool_time, 0.05f, 30)) return "heli: thrust_max 1.05 .. 3, spool_time 0.05 .. 30";
    if (d->mouse_steer > HF_MOUSE_STEER_KEYS || !AiIn(d->auto_land_s, -1, 3600) || !AiIn(d->land_rate, 0.05f, 50) || !AiIn(d->view_turn_gain, 0.01f, 10) || !AiIn(d->view_turn_max, 0.01f, 10))
        return "control: mouse_steer 0 .. 2, auto_land_s -1 .. 3600 (negative: never), land_rate 0.05 .. 50, view_turn_gain and view_turn_max 0.01 .. 10";
    if (d->heli_pitch > HF_HELI_PITCH_NOSE || !AiIn(d->level_zone, 0, 15 * MV_DEG)) return "heli: mouse_pitch COLLECTIVE or NOSE, level_zone 0 .. 15";
    if (!AiIn(d->cam_back, 0, 60) || !AiIn(d->cam_up, -5, 30)) return "camera: back 0 .. 60, up -5 .. 30";
    if (!AiIn(d->keel, 0.01f, 20)) return "boat: keel 0.01 .. 20";
    if (!AiIn(d->tread, 0, 40) || !AiIn(d->contact, 0, 80) || !AiIn(d->side_mu, 0, 2) || !AiIn(d->power, 0, 1e9f) || !AiIn(d->crr, 0, 0.5f))
        return "tracks: tread 0 .. 40, contact 0 .. 80, side_friction 0 .. 2, power 0 .. 1e9, rolling 0 .. 0.5";
    if (!AiIn(d->reverse_speed, 0, 40) || !AiIn(d->acceleration, 0.1f, 200) || !AiIn(d->brake, 0.1f, 200) ||
        !AiIn(d->turn_rate, 1, 1440) || !AiIn(d->turn_radius, 0, 100) || !AiIn(d->step_up, 0, 10) || !AiIn(d->step_down, 0, 50) ||
        !AiIn(d->reach, 0, 20) || !AiIn(d->start_delay, 0, 120))
        return "drive.reverse_speed 0 .. 40 (or -1 .. 0 of speed), acceleration and brake 0.1 .. 200, turn.rate 1 .. 1440, turn.radius 0 .. 100, "
               "ground steps 0 .. 10 up and 50 down, ground.reach 0 .. 20, control.start_delay 0 .. 120";
    if (!AiIn(d->wade_depth, 0, 20) || !AiIn(d->grip, 0.05f, 2) || !AiIn(d->max_slope, 1, 90) || !AiIn(d->tilt_limit, 0, 90) ||
        !AiIn(d->boost_speed, 0, MvSpeedMost(d, 60.0f)) || !AiIn(d->boost_time, 0.1f, 600) || !AiIn(d->strafe_speed, 0, 40))
        return "ground.wade_depth or boat.draft 0 .. 20, ground.grip 0.05 .. 2, ground.max_slope 1 .. 90, body.tilt_limit 0 .. 90, drive.boost_speed 0 .. 60 (a flier 200), "
               "boost_time 0.1 .. 600, strafe_speed 0 .. 40";
    return NULL;
}

/* The hover block's heights, then SDK 92's rest. */
static const char* MvRestRefusal(const MvConf* d)
{
    const char* why = MvHoverRefusal(&d->hover, MvFlier(d->mode));
    if (why) return why;
    if (d->rest_height != 0 && !AiIn(d->rest_height, 0.02f, d->hover.height)) return "hover.rest_height 0 (it hovers on) or 0.02 .. hover.height";
    if (!AiIn(d->half_width, 0, d->reach)) return "hover.half_width 0 .. ground.reach";
    return AiIn(d->rest_friction, 0.05f, 2) ? NULL : "hover.rest_friction 0.05 .. 2";
}

/* The ranges of a config with its defaults in it. */
static const char* MvConfRefusal(const MvConf* d)
{
    const char* why = MvWheelsRefusal(d);
    if (why) return why;
    if (!MvSpeedsIn(d)) return "drive.speed 0.1 .. 40 (a flier 200), plane.stall_speed 1 .. speed, plane.bank_max 5 .. 85";
    if ((why = MvPlaneRefusal(d)) != NULL) return why;
    if ((why = MvRangeRefusal(d)) != NULL) return why;
    if (!AiIn(d->ride_height, 0, 25) || !AiIn(d->ride_climb, 0.1f, 50) || !AiIn(d->ride_sink, 0.1f, 50)) return "ride: height 0 .. 25, climb_rate and sink_rate 0.1 .. 50";
    if (!AiIn(d->walk_lateral, 0, 100)) return "walk.lateral 0 .. 100 m/s2";
    if (!AiIn(d->walk_lever, 0, 200)) return "walk.turn_lever 0 .. 200 m";
    if (d->walk_stands > 1) return "walk.stands 0 or 1";
    return MvRestRefusal(d);
}

/* add_mover's checks on the public layout, then its MvConf with the defaults. */
static const char* MvRefusal(const HfMoverDef* in, MvConf* d)
{
    if (in == NULL || in->size < HF_MOVER_DEF_SIZE_62 || in->entity == 0)
        return "no HfMoverDef, its size (SDK 62 replaced the layout: build against SDK 62's header) or its entity";
    const uint32_t mode = in->mode;
    if (mode == HF_MOVE_GAME) /* SDK 64: the game moves it; only its kit is HellForge's */
    {
        memset(d, 0, sizeof *d);
        d->mode = mode;
        d->entity = in->entity;
        return NULL;
    }
    if (mode > HF_MOVE_WHEELS || !MvModeOf(mode)->taken || in->ground.water > HF_WATER_SINK || in->ground.drivetrain > HF_AXLE_BOTH)
        return "mode WALK, DRIVE, TRACKS, HOVER, HELI, PLANE, BOAT, WHEELS or GAME (SDK 62: drivetrains are ground.drivetrain; submarines and rails are gone), "
               "ground.water WADE, DRY, FLOAT or SINK, ground.drivetrain HF_AXLE_ bits";
    MvFromDef(in, d);
    MvDefaults(d);
    return MvConfRefusal(d);
}
