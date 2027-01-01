/* SDK 90, add_fly_in: HellForge flies a helicopter from where it starts (movers_fly_in.c) to its landing spot. It comes
 * in level, slows so that it stops over the spot, and sinks onto it. FaStep holds the flying and reads no game state.
 * Included by movers_fly.c before FlControl. */

#define FA_COMING 1u
#define FA_LOWERING 2u
#define FA_SINK_MOST 6.0f  /* m/s down while still high */
#define FA_OVER 5.0f       /* metres over its gear it stops at before it lowers itself */
#define FA_GLIDE 0.36f     /* its way down to there, metres a metre: 20 degrees */
#define FA_CLEAR 15.0f     /* metres kept over the ground on its way, less near the spot */
#define FA_AHEAD_S 2.0f
#define FA_LOOK_S 0.1f
#define FA_BRAKE 0.6f      /* the share of its brake the way in counts on */
#define FA_TOUCH 0.3f      /* metres over its gear that count as down */
#define FA_AWAY_S 2.0f
#define FA_RAY 600.0f

typedef struct FaNow { float p[3], v[3], yaw, gap; } FaNow;
typedef struct FaPush { float a[3], yawRate; } FaPush; /* m/s2, its whole lift in a[2] */

static float FaTiltPush(const MvConf* d) { return MV_G * tanf(d->tilt_limit > 0 ? fminf(d->tilt_limit * MV_DEG, 1.2f) : FL_TILT_MAX); }

/* The speed from which it still stops within `dist`. */
static float FaPace(const MvArrive* s, const MvConf* d, float dist)
{
    const float brake = FA_BRAKE * fminf(d->brake, FaTiltPush(d));
    return fminf(s->speed, fminf(sqrtf(2 * brake * dist), 0.8f * dist));
}

/* The world height it wants on its way in: down along its glide, never lower than the ground ahead allows. */
static float FaHeight(const MvArrive* s, const MvConf* d, float dist)
{
    const float glide = fminf(s->cruise, s->spot[2] + d->hover.height_min + fmaxf(FA_OVER, FA_GLIDE * dist));
    return fmaxf(glide, s->ahead + d->hover.height_min + fminf(FA_CLEAR, 4 + 0.1f * dist));
}

/* The horizontal push toward the velocity it wants, no harder than its brake or its engine. */
static void FaSteer(const MvConf* d, const float want[2], const float v[3], float a[3])
{
    for (int k = 0; k < 2; k++) a[k] = 2.5f * (want[k] - v[k]);
    const float most = fminf(a[0] * v[0] + a[1] * v[1] < 0 ? d->brake : d->acceleration, FaTiltPush(d)), all = hypotf(a[0], a[1]);
    if (all > most) { a[0] *= most / all; a[1] *= most / all; }
}

/* Coming in: how fast up, *pace its speed. Once it hovers over its spot it lowers itself; out of time, where it is. */
static float FaCome(MvArrive* s, const MvConf* d, const FaNow* now, float dist, float* pace)
{
    const float up = FaHeight(s, d, dist) - now->p[2];
    *pace = FaPace(s, d, dist);
    if (up > 8) *pace = fminf(*pace, 10); /* it climbs over what is ahead first */
    if (dist < 1.5f && hypotf(now->v[0], now->v[1]) < 1) s->phase = FA_LOWERING;
    if (s->age > s->limit) { s->phase = FA_LOWERING; memcpy(s->down, now->p, 8); }
    return MvClamp(0.8f * up, -FA_SINK_MOST, d->hover.climb_rate);
}

/* One update of the way in. most: its rotor's most thrust over its weight. 1 once it is down. */
static int FaStep(MvArrive* s, const MvConf* d, const FaNow* now, float most, float dt, FaPush* out)
{
    s->age += dt;
    if (s->phase == FA_COMING) memcpy(s->down, s->spot, 8);
    const float to[2] = {s->down[0] - now->p[0], s->down[1] - now->p[1]}, dist = hypotf(to[0], to[1]), over = now->gap - d->hover.height_min;
    float pace = FaPace(s, d, dist), rise = -MvClamp(0.5f * over, s->sink, FA_SINK_MOST);
    if (s->phase == FA_COMING) rise = FaCome(s, d, now, dist, &pace);
    const float per = pace / fmaxf(dist, 0.01f), want[2] = {to[0] * per, to[1] * per}, turn = d->turn_rate * MV_DEG;
    FaSteer(d, want, now->v, out->a);
    out->a[2] = MvClamp(MV_G + 2 * (rise - now->v[2]), 0.3f * MV_G, most * MV_G);
    out->yawRate = dist > 10 ? MvClamp(1.5f * MvWrap(atan2f(-to[0], to[1]) - now->yaw), -turn, turn) : 0;
    if (s->phase != FA_LOWERING) return 0;
    s->still = fabsf(now->v[2]) < 0.2f ? s->still + dt : 0; /* it rests on something its ray down misses */
    return over < FA_TOUCH || s->still > 1;
}

/* It ends in the air: the craft goes on as a flying one, at the height it has. */
static void FaRelease(MvUnit* m)
{
    m->arrive.phase = 0;
    m->flDatum = m->arrive.spot[2];
    m->flWant = m->pos[2] - m->flDatum;
    m->flPitch = 1;
    m->flIdle = 0;
}

/* Who flies it: HellForge, until a player at its controls or a mod's mover_input takes over. 1: they just did. */
static int FaDriver(MvUnit* m)
{
    if (m->driver != HF_DRIVER_SEAT && m->driver != HF_DRIVER_MOD) { m->driver = HF_DRIVER_ARRIVE; return 0; }
    FaRelease(m);
    return 1;
}

static void FaTick(MvUnit* m, const MvDef* def)
{
    m->engaged = 1; /* in the air from the start */
    if (FaDriver(m)) ApiLog(def->mod, "fly-in: unit %u is flown by its %s now", m->entity, m->driver == HF_DRIVER_SEAT ? "driver" : "mod");
}

/* The highest ground under it and ahead on its way, no further than its spot. */
static void FaLook(MvUnit* m, const float p[3], const float v[3], float gap, float dt)
{
    MvArrive* s = &m->arrive;
    if ((s->look -= dt) > 0) return;
    s->look = FA_LOOK_S;
    s->ahead = p[2] - gap;
    const float speed = hypotf(v[0], v[1]), dist = hypotf(s->spot[0] - p[0], s->spot[1] - p[1]);
    if (speed < 1) return;
    const float reach = fminf(FA_AHEAD_S, dist / speed);
    for (int k = 1; k <= 2; k++)
    {
        const float x = p[0] + v[0] * reach * 0.5f * (float)k, y = p[1] + v[1] * reach * 0.5f * (float)k;
        const float from[3] = {x, y, p[2] + 0.5f * FA_RAY}, to[3] = {x, y, p[2] - 0.5f * FA_RAY};
        HfSight how = {sizeof how, {m->unit, 0, 0, 0}, 0, 0};
        float z;
        if (HvFirstSurface(&how, from, to, &z)) s->ahead = fmaxf(s->ahead, z);
    }
}

/* Down: it sits on its gear with its blades flattening, parked until someone flies it. */
static void FaLanded(MvUnit* m, const MvDef* def, const float p[3], float gap)
{
    const MvArrive* s = &m->arrive;
    ApiLog(def->mod, "fly-in: unit %u landed %.1f m from its spot after %.0f s", m->entity, (double)hypotf(s->spot[0] - p[0], s->spot[1] - p[1]), (double)s->age);
    m->arrive.phase = 0;
    m->driver = HF_DRIVER_NONE;
    m->throttle = m->steer = m->lift = 0;
    m->flDatum = p[2] - gap;
    m->flWant = -2.0f;
    m->flParked = 1;
}

/* One update on its way in. 0: it ended before it was down (a broken engine or tail), and the craft flies on as usual. */
static int FaControl(MvUnit* m, const MvDef* def, const float w[16], const float v[3], const float om[3], float gap, float dt)
{
    const MvConf* d = &def->def;
    MvArrive* s = &m->arrive;
    if (m->znSink > 0) { FaRelease(m); return 0; }
    s->away = 0;
    const float mass = d->hover.mass;
    if (!s->pushed)
    {
        const float to[2] = {s->spot[0] - w[12], s->spot[1] - w[13]}, dist = hypotf(to[0], to[1]), pace = dist > 1 ? FaPace(s, d, dist) / dist : 0;
        const float start[3] = {(to[0] * pace - v[0]) * mass, (to[1] * pace - v[1]) * mass, 0};
        s->pushed = 1;
        HvPush(m, start, NULL);
        ApiLog(def->mod, "fly-in: unit %u starts at %.1f %.1f %.1f, %.0f m from its spot", m->entity, (double)w[12], (double)w[13], (double)w[14], (double)dist);
        return 1;
    }
    FaLook(m, w + 12, v, gap, dt);
    const FaNow now = {{w[12], w[13], w[14]}, {v[0], v[1], v[2]}, m->yaw, gap};
    FaPush push;
    const int jet = JtVtol(d);
    if (jet) { if (!m->jet.ready) JtReady(m, d); m->jet.want = m->jet.nozzle = 90; m->jet.hover = 1; }
    const int landed = FaStep(s, d, &now, (jet ? d->vtol.thrust : d->thrust_max) * (1.0f - m->flThrustCut), dt, &push);
    const float j[3] = {push.a[0] * mass * dt, push.a[1] * mass * dt, (push.a[2] - d->hover.carried * MV_G) * mass * dt};
    HvPush(m, j, NULL);
    /* its rotor also holds it against the air: nose down at speed */
    const float drag = d->acceleration / (d->speed * d->speed) * hypotf(v[0], v[1]), lean[2] = {push.a[0] + drag * v[0], push.a[1] + drag * v[1]};
    const float fl[2] = {-sinf(m->yaw), cosf(m->yaw)};
    float n[3];
    FlUp(m, d, fl, v, lean, push.yawRate, n);
    HvAttitude(m, d, w, om, n, push.yawRate, dt);
    m->status = HF_MOVER_MOVING;
    m->speed = v[0] * fl[0] + v[1] * fl[1];
    m->turning = om[2];
    m->throttle = MvClamp(m->speed / d->speed, 0, 1);
    m->steer = push.yawRate / (d->turn_rate * MV_DEG);
    m->lift = MvClamp(v[2] / d->hover.climb_rate, -1, 1);
    m->flPitch = 1;
    m->flThrust = push.a[2] / MV_G;
    m->targetHeight = gap;
    if (landed) FaLanded(m, def, w + 12, gap);
    return 1;
}

static int FiFliesIn(uint64_t resource); /* movers_fly_in.c */
/* The machine that flew it in has left: this one, which had its copy, lands it where it is, unless a pilot has it. */
static void FaTakeOver(MvUnit* m, const MvDef* def, float gap)
{
    if (!m->zSeenOk || FlCrewed(m) || !FiFliesIn(def->def.entity) || MvCarried(m->entity) || gap > FlReach(&def->def)) return;
    m->zSeenOk = 0;
    m->arrive = (MvArrive){.phase = FA_LOWERING, .pushed = 1, .spot = {m->pos[0], m->pos[1], m->pos[2] - gap}, .down = {m->pos[0], m->pos[1]}, .speed = 5, .sink = 1.5f};
    m->engaged = 1;
    ApiLog(def->mod, "fly-in: unit %u is this machine's now, %.0f m up: it lands there", m->entity, (double)gap);
}

/* 1: this update is its way in, all of it. */
static int FaFlies(MvUnit* m, const MvDef* def, const float w[16], const float v[3], const float om[3], float gap, float dt)
{
    if (!m->engaged) FaTakeOver(m, def, gap);
    return m->arrive.phase && FaControl(m, def, w, v, om, gap, dt);
}
