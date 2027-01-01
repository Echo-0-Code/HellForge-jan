/* SDK 86: a plane's launch sled, swivelling nozzles and nose snap, and the load its wings share between a pull and a
 * turn (docs/modding/movers.md "Fly"). Included by movers_fly.c; the calls are in movers_jet_api.c. */

#define JT_HOLD_A 25.0f   /* m/s2: the most the rail pulls it back to its spot */
#define JT_HOVER_A 2.5f   /* m/s2: nozzle trim and a slight lean speed a hovering jet up by about a quarter g */
#define JT_HOVER_PITCH 0.1745f /* radians: a hovering jet's nose follows the view 10 degrees either way */
#define JT_SETTLE 0.3f    /* metres over its gear: a height asked below this lets the engine idle, and it sits */
#define JT_NOSE_RATE 2.0f /* rad/s: how fast mover_nose swings the nose */
#define JT_LOOK_M 300.0f    /* metres of its rail's line it looks along */
#define JT_LOOK_LOW 0.0873f /* radians: a flatter rail's line is looked along at 5 degrees */
#define JT_LOOK_SIDE 8.0f   /* metres either side of that line its wings need clear */
#define JT_LOOK_WAYS 36u    /* headings, one an update */
#define JT_TURN_RATE 0.6f   /* rad/s its sled turns it at */
#define JT_TURN_COST 5.0f   /* metres of clear line that one more radian of turning must win */
#define JT_TURN_NEAR 0.0087f /* radians off the way it wants that count as there */
#define JT_TURN_LATE 3.0f   /* seconds over its time a turn, or its rise onto the rail, may take: blocked, it launches as it then is */
#define JT_STALL_TURN 1.15f /* g: at a stall its wings still bank it this much, so it isn't left without a turn */

static int JtVtol(const MvConf* d) { return d->mode == HF_MOVE_PLANE && d->vtol.thrust > 0; }

/* How far its nozzles are down, 0 .. 1: under 30 degrees not, from 60 fully. A plane without them: 0. */
static float JtDown(const MvUnit* m) { return MvClamp((m->jet.nozzle - 30.0f) / 30.0f, 0, 1); }

#define JT_LEFT_S 0.25    /* s without its pilot's input: the seat is empty, whatever seatLocal last said */

/* 1 when the pilot of a plane that coasts is out of the seat. The two seconds a seat's last input holds (HV_SEAT_S) would
 * fly it on at that throttle and, without the pilot's view, level. On its rail and its gear nothing coasts. */
static int JtLeft(const MvUnit* m, const MvConf* d)
{
    if (d->mode != HF_MOVE_PLANE || d->auto_land_s >= 0 || !d->mouse_steer || m->jet.launch == HF_LAUNCH_RAIL) return 0;
    return !m->seatLocal || m->seatAge > JT_LEFT_S;
}

/* A plane nobody flies whose auto_land_s is negative coasts, throttle closed and stick centred: its wings keep the angle
 * and bank they flew level flight with, so their lift fades with its speed squared and its path falls away. */
static int JtCoasts(MvUnit* m, const MvConf* d, int onGround)
{
    if (m->driver != HF_DRIVER_NONE || d->auto_land_s >= 0 || onGround) return 0;
    m->steer = m->jet.steer;
    return 1;
}

/* While flown: the bank, and the lift a centred stick gives, level load (its weight along the path) over V^2. */
static void JtTrim(MvUnit* m, float V, float level)
{
    if (m->driver == HF_DRIVER_NONE) return;
    m->jet.steer = m->steer;
    m->jet.trim = level / fmaxf(V * V, 1.0f);
}

/* The wings' pull in g: what the pilot asks (`asked`), or what coasting leaves of it. */
static float JtPull(MvUnit* m, const MvConf* d, float V, float level, float asked, int onGround)
{
    if (JtCoasts(m, d, onGround)) return m->jet.trim * V * V;
    JtTrim(m, V, level);
    return asked;
}

/* The wings carry a pull and a turn together: the load is sqrt(n^2 + turn^2) g. Its weight comes first, then what is
 * left goes to the pull (n) and the turn in the shares asked. The most: pull_up, or what the airspeed (and nozzles) lift. */
static float FlLoad(MvUnit* m, const MvConf* d, float n, float level, float lift, float turn)
{
    const float lim = fminf(d->pull_up, fmaxf(lift, JT_STALL_TURN)), base = fminf(level, lim), e = n - base;
    const float a = e * e + turn * turn, b = 2 * base * e, c = base * base - lim * lim;
    const float s = a > 1e-6f ? MvClamp((-b + sqrtf(fmaxf(b * b - 4 * a * c, 0))) / (2 * a), 0, 1) : 1.0f;
    m->jet.turn = s * turn;
    return base + s * e;
}

static void JtSend(uint32_t entity, float degrees, uint32_t launched); /* movers_jet_api.c */

static float FiRoom(const float p[3], const float way[2]); /* movers_fly_in.c */

/* Metres of the rail's line at `yaw`, from its root at `at`, with nothing solid on it and inside the mission border. */
static float JtClear(const MvUnit* m, const float at[3], float yaw, float pitch)
{
    const float up = fmaxf(pitch, JT_LOOK_LOW), way[2] = {-sinf(yaw), cosf(yaw)}, level = JT_LOOK_M * cosf(up);
    float clear = fminf(JT_LOOK_M, FiRoom(at, way));
    for (int side = -1; side <= 1; side++)
    {
        const float from[3] = {at[0] + side * JT_LOOK_SIDE * way[1], at[1] - side * JT_LOOK_SIDE * way[0], at[2]};
        const float to[3] = {from[0] + level * way[0], from[1] + level * way[1], from[2] + JT_LOOK_M * sinf(up)};
        float z;
        if (MvRay(m, from, to, &z)) clear = fminf(clear, fmaxf(0, z - from[2]) / sinf(up));
    }
    return clear;
}

/* A Pelican sets a plane down facing any way (it flies in from a random side), so its sled first turns it to the
 * longest clear line, on its gear. 1 while it looks or turns. A pilot's throttle waits for the rail. */
static int JtTurn(MvUnit* m, const MvDef* def, float dt, float* yawRate)
{
    MvJet* j = &m->jet;
    if (j->looked < JT_LOOK_WAYS)
    {
        const HfMoverLaunch* s = &def->def.launch;
        const float at[3] = {j->railAt[0], j->railAt[1], m->lastSurface + s->height}, turn = MvWrap((float)j->looked * MV_TAU / JT_LOOK_WAYS);
        const float clear = JtClear(m, at, j->railYaw + turn, s->pitch * MV_DEG), worth = clear - JT_TURN_COST * fabsf(turn);
        if (j->looked++ == 0 || worth > j->worth) { j->worth = worth; j->clear = clear; j->turnBy = turn; }
        j->turnLeft = fabsf(j->turnBy) / JT_TURN_RATE + JT_TURN_LATE;
        *yawRate = 4 * MvWrap(j->railYaw - m->yaw);
        return 1;
    }
    const float left = MvWrap(j->railYaw + j->turnBy - m->yaw);
    if (fabsf(left) > JT_TURN_NEAR && (j->turnLeft -= dt) > 0) { *yawRate = MvClamp(2 * left, -JT_TURN_RATE, JT_TURN_RATE); return 1; }
    ApiLog(def->mod, "mover: unit %u turned its launch rail %.0f of %.0f degrees, %.0f m clear ahead", m->entity,
        (double)(MvWrap(m->yaw - j->railYaw) / MV_DEG), (double)(j->turnBy / MV_DEG), (double)j->clear);
    j->railYaw = j->turnLeft > 0 ? j->railYaw + j->turnBy : m->yaw;
    return 0;
}

/* The push that holds it at its spot on the sled, its weight not counted. */
static void JtHold(const MvJet* j, const float p[3], float a[3])
{
    for (int k = 0; k < 3; k++) a[k] = MvClamp((MvClamp(4 * (j->railAt[k] - p[k]), -3, 3) - j->v[k]) / 0.1f, -JT_HOLD_A, JT_HOLD_A);
}

/* Before its rail: 1 while the plane w stands on its gear and its sled looks or turns, with its push, turn and up. */
static int JtStands(MvUnit* m, const MvDef* def, const float w[16], float dt, float a[3], float* yawRate, float n[3])
{
    const MvConf* d = &def->def;
    MvJet* j = &m->jet;
    if (j->looked == 0)
    {
        j->railYaw = m->yaw;
        j->railAt[0] = w[12]; j->railAt[1] = w[13]; j->railAt[2] = m->lastSurface + d->hover.height_min;
        /* nose up already, it stood on its rail on another machine: it stays as it is */
        const float up = sinf(d->launch.pitch * MV_DEG);
        if (up > 0 && w[6] > 0.8f * up && m->height > 0.5f * (d->hover.height_min + d->launch.height)) return 0;
    }
    if (!JtTurn(m, def, dt, yawRate)) return 0;
    JtHold(j, w + 12, a);
    HvTargetUp(m, d, w, n);
    return 1;
}

/* On its rail: the pilot's throttle lights the booster, once the plane has risen. */
static void JtLight(MvUnit* m, const MvDef* def, const float w[16], float dt)
{
    const HfMoverLaunch* s = &def->def.launch;
    MvJet* j = &m->jet;
    const int risen = w[14] > j->railAt[2] - 0.2f && w[6] > 0.9f * sinf(s->pitch * MV_DEG) - 0.02f;
    j->turnLeft = risen ? 0 : j->turnLeft - dt;
    if (j->turnLeft > 0 || m->driver == HF_DRIVER_NONE || m->throttle <= 0.5f) return;
    j->launch = HF_LAUNCH_BURN;
    MvSound(m->entity, def->def.sounds.boost);
    JtSend(m->entity, 0, 1);
    ApiLog(def->mod, "mover: unit %u leaves its launch rail (%.1f m/s2 for %.1f s)", m->entity, (double)s->accel, (double)s->time);
}

/* 1 while the sled holds or pushes the plane at the pose w: a[0..2] is its whole push, m/s2, and n the up it rights
 * itself to. */
static int JtLaunch(MvUnit* m, const MvDef* def, const float w[16], float dt, float a[3], float* yawRate, float n[3])
{
    const MvConf* d = &def->def;
    const HfMoverLaunch* s = &d->launch;
    MvJet* j = &m->jet;
    if (d->mode != HF_MOVE_PLANE || s->accel <= 0 || j->launch == HF_LAUNCH_DONE) return 0;
    if (j->launch == HF_LAUNCH_NONE && DkOn(m, d)) { j->launch = HF_LAUNCH_DONE; return 0; } /* its rail stands on the ground */
    const float weight = MV_G * (1.0f - d->hover.carried), up = s->pitch * MV_DEG, * v = j->v;
    m->flThrust = 1.0f - d->hover.carried; m->flAoa = 0; m->targetHeight = m->height;
    m->flIdle = m->driver != HF_DRIVER_NONE ? 0 : m->flIdle + dt;
    if (j->launch == HF_LAUNCH_NONE)
    {
        if (JtStands(m, def, w, dt, a, yawRate, n)) { a[2] += weight; return 1; }
        j->launch = HF_LAUNCH_RAIL; j->burn = s->time; j->turnLeft = JT_TURN_LATE;
        j->railAt[2] = m->lastSurface + s->height;
    }
    if (j->launch == HF_LAUNCH_RAIL) JtLight(m, def, w, dt);
    const float dir[3] = {-sinf(j->railYaw) * cosf(up), cosf(j->railYaw) * cosf(up), sinf(up)};
    if (j->launch == HF_LAUNCH_RAIL) JtHold(j, w + 12, a);
    else
    {
        const float along = v[0] * dir[0] + v[1] * dir[1] + v[2] * dir[2];
        for (int k = 0; k < 3; k++) a[k] = s->accel * dir[k] - 4 * (v[k] - along * dir[k]); /* nothing off the rail's line */
        if ((j->burn -= dt) <= 0) j->launch = HF_LAUNCH_DONE;
    }
    a[2] += weight;
    *yawRate = 4 * MvWrap(j->railYaw - m->yaw);
    n[0] = -dir[0] * tanf(up); n[1] = -dir[1] * tanf(up); n[2] = cosf(up);
    return 1;
}

/* It spawns with its nozzles down and its water full; an angle asked before that (mover_nozzles) stays. */
static void JtReady(MvUnit* m, const MvConf* d)
{
    MvJet* j = &m->jet;
    j->ready = 1; j->nozzle = 90; j->water = d->vtol.water_time; j->brakeLeft = d->vtol.brake_time;
    if (!j->asked) j->want = 90;
}

/* Its nozzles toward the angle asked (straight down with nobody flying), and how much of its control is a hover's:
 * all of it with them past 60 degrees and no airspeed, none under 30 or at stall_speed. */
static void JtNozzles(MvUnit* m, const MvConf* d, float V, float dt)
{
    const HfMoverVtol* s = &d->vtol;
    MvJet* j = &m->jet;
    if (!j->ready) JtReady(m, d);
    const float share = fminf(1.0f, V * V / (d->stall_speed * d->stall_speed));
    if (FlUnmanned(m, d)) j->want = 90;
    j->brakeLeft = j->nozzle > 90.5f ? j->brakeLeft - dt : fminf(s->brake_time, j->brakeLeft + 0.5f * dt);
    /* used up, they stay down until something asks for 90 or less: an ask held past it would swing them back and forth */
    if (j->brakeLeft <= 0) j->braked = 1;
    if (j->want <= 90) j->braked = 0;
    j->nozzle = MvToward(j->nozzle, MvClamp(j->braked ? 90 : j->want, 0, s->nozzle_max), s->nozzle_rate * dt);
    j->hover = JtDown(m) * (1.0f - share);
}

/* The up push, m/s2 with its weight, that holds or moves its height in the hover: flWant, from flDatum, as a
 * helicopter's collective. It stays within 3 m of the craft, so a jet out of thrust doesn't build up an ask. */
static float JtHeave(MvUnit* m, const MvConf* d, const float v[3], int onGround, float dt)
{
    const HfMoverVtol* s = &d->vtol;
    const float alt = m->pos[2] - m->flDatum, ground = alt - m->height, sits = ground + d->hover.height_min;
    if (m->jet.hover <= 0 && !onGround) m->flWant = alt + 0.5f * v[2];
    if (fabsf(m->lift) > 0.02f) m->flAskOn = 0;
    const float rate = m->flAskOn && dt > 0 ? MvClamp((m->flAsk - m->flWant) / dt, -s->climb_rate, s->climb_rate)
                     : FlUnmanned(m, d) ? -fminf(d->land_rate, s->climb_rate) : m->lift * s->climb_rate;
    m->flWant = MvClamp(m->flWant + rate * dt, fmaxf(sits - 1.0f, alt - 3.0f), fmaxf(sits, fminf(ground + s->ceiling, alt + 3.0f)));
    m->targetHeight = m->flWant - ground;
    if (onGround && m->flWant < sits + JT_SETTLE) return 0;
    const float flare = -fmaxf(0.6f, m->height - d->hover.height_min); /* it touches down at a walking pace */
    const float want = MvClamp(m->flWant - alt, fmaxf(-s->climb_rate, flare), s->climb_rate);
    return MV_G * (1.0f - d->hover.carried) + MvClamp(2.5f * (want - v[2]), -6, 6);
}

/* The nozzles' part of a jet's push. fl: its heading; wings: the most its wings lift, up, m/s2. a, yawRate: a plane's
 * horizontal push and turn so far, drag and the engine's push (m->jet.engine, aft nozzles assumed) included. */
static float JtPush(MvUnit* m, const MvConf* d, const float fl[2], float wings, float dt, float a[2], float* yawRate)
{
    const HfMoverVtol* s = &d->vtol;
    MvJet* j = &m->jet;
    const float* v = j->v;
    const int onGround = m->height < d->hover.height_min + FL_GEAR;
    const float h = j->hover, left = 1.0f - m->flThrustCut, sn = sinf(j->nozzle * MV_DEG), cs = cosf(j->nozzle * MV_DEG);
    const float vf = v[0] * fl[0] + v[1] * fl[1], side = -fl[1] * v[0] + fl[0] * v[1];
    const float most = (j->water > 0 || s->water_time <= 0 ? s->thrust : s->thrust_dry) * left * (1.0f - j->hoverCut) * MV_G * fmaxf(sn, 0);
    const float az = fminf((1.0f - h) * j->ask + h * JtHeave(m, d, v, onGround, dt), wings + most), lift = fmaxf(az - fmaxf(wings, 0), 0);
    j->water = MvClamp(j->water + (lift > 0.3f * MV_G ? -dt : lift <= 0 ? dt : 0), 0, s->water_time);
    const float aft = j->engine * (fmaxf(cs, 0) - 1.0f); /* swung down, they push it forward less */
    float push = aft;
    if (j->nozzle > 90 && vf > 0) push -= fminf(s->brake * left * (j->nozzle - 90) / fmaxf(s->nozzle_max - 90, 1), vf / dt);
    /* hovering, it leans and trims its nozzles for speed: only as well as they carry it */
    const float grip = lift > 0.5f * MV_G ? JT_HOVER_A : 0;
    const float ahead = MvClamp(m->throttle * s->hover_speed - vf, -grip, grip), across = MvClamp(m->strafe * s->hover_speed - side, -grip, grip);
    for (int k = 0; k < 2; k++)
    {
        const float left_k = k ? fl[0] : -fl[1];
        a[k] = (1.0f - h) * (a[k] + push * fl[k]) + (onGround && grip == 0 ? h * a[k] : h * (ahead * fl[k] + across * left_k));
    }
    *yawRate = (1.0f - h) * *yawRate + h * (onGround ? 0 : m->steer * d->turn_rate * MV_DEG);
    m->flThrust = az / MV_G;
    return az;
}

static void JtCopy(MvUnit* m, const MvConf* d, float dt); /* movers_jet_api.c */

/* mover_nose: 1 while the nose is off its path. Heading and wings then follow the path (fl), and the nose swings. */
static int JtNose(MvUnit* m, const MvConf* d, const float v[3], float dt, float fl[2], float a[2], float* yawRate)
{
    MvJet* j = &m->jet;
    const float vh = sqrtf(v[0] * v[0] + v[1] * v[1]);
    if (d->mode != HF_MOVE_PLANE || (j->noseLeft <= 0 && fabsf(j->nose[0]) + fabsf(j->nose[1]) < 0.03f) || vh < 5.0f)
    { j->noseLeft = j->nose[0] = j->nose[1] = 0; return 0; }
    j->noseLeft -= dt;
    for (int k = 0; k < 2; k++) j->nose[k] = MvToward(j->nose[k], j->noseLeft > 0 ? j->noseAsk[k] : 0, JT_NOSE_RATE * dt);
    fl[0] = v[0] / vh; fl[1] = v[1] / vh;
    const float brake = j->noseLeft > 0 ? fminf(j->noseBrake, vh / dt) : 0;
    a[0] -= brake * fl[0]; a[1] -= brake * fl[1];
    *yawRate = MvClamp(6 * MvWrap(atan2f(-v[0], v[1]) + j->nose[1] - m->yaw), -3, 3);
    return 1;
}
