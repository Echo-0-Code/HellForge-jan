/* SDK 128, mover_struts: a body carried by many wheels on struts with a limited push (docs/modding/struts.md). The unit's own
 * physics wheels are four at most, on stiff springs: a hill under one of them lifts that whole corner. A strut's push
 * rises over `soft` metres to twice its share of the weight and then stays (a relief valve, as on a heavy transporter's
 * linked axles), so one wheel on a hill goes up alone and the others keep the body where it was. HellForge reads the
 * ground under each wheel, pushes the body, and slackens the unit's own springs meanwhile. Included by movers.c. */

#define ST_DEFS 8
#define ST_UNITS 8
#define ST_AT_ONCE 3u      /* wheels whose ground is read in one update, ST_FEELS rays each */
#define ST_FEELS 7u
#define ST_STOP 20.0f      /* times as stiff as its soft part, past the end of its stroke */
#define ST_DAMPED 0.8f     /* of critical */
#define ST_SLACK_S 1.0f    /* seconds over which the unit's own springs hand the body over */
#define ST_CUT 2.0f        /* m those are shortened meanwhile, so that they lose the ground */
#define ST_TRY_S 5.0f      /* seconds without its springs, and it stays on them for good */
#define ST_DRAWN 6.0f      /* m/s a wheel is shown to move at most */
#define ST_NO_GROUND -1e8f

typedef struct StDef { HfMod* mod; uint64_t entity; HfStruts def; } StDef;
typedef struct StUnit
{
    uint32_t entity, next, read, told;
    float ground[HF_STRUTS_MAX];               /* world height of a wheel's middle when it rests on the ground here */
    float in[HF_STRUTS_MAX];                   /* m its ground pushes it up from its place at rest (-: it hangs) */
    float travel[HF_STRUTS_MAX];               /* that within its stroke, eased, for who draws it */
    float share;                               /* of the body its struts carry, 0 .. 1 */
} StUnit;

static StDef g_stDefs[ST_DEFS];   /* both under g_mvLock */
static StUnit g_stUnits[ST_UNITS];

static const StDef* StDefOf(const MvUnit* m)
{
    const uint64_t entity = MV_CONF(m)->entity;
    for (int i = 0; i < ST_DEFS; i++) if (g_stDefs[i].mod != NULL && g_stDefs[i].entity == entity) return &g_stDefs[i];
    return NULL;
}

static StUnit* StUnitOf(uint32_t entity)
{
    for (int i = 0; i < ST_UNITS; i++) if (entity && g_stUnits[i].entity == entity) return &g_stUnits[i];
    return NULL;
}

/* Its row, or a free one, or one whose unit is gone. */
static StUnit* StRoom(uint32_t entity)
{
    StUnit* s = StUnitOf(entity);
    for (int i = 0; s == NULL && i < ST_UNITS; i++)
        if (!g_stUnits[i].entity || MvUnitOf(g_stUnits[i].entity) == NULL) { s = &g_stUnits[i]; memset(s, 0, sizeof *s); s->entity = entity; }
    return s;
}

/* A point of the body (its root's axes) in the world. */
static void StPoint(const float w[16], const float at[3], float out[3])
{
    for (int i = 0; i < 3; i++) out[i] = w[12 + i] + at[0] * w[i] + at[1] * w[4 + i] + at[2] * w[8 + i];
}

/* How high the middle of a wheel stands on the ground under c: on the highest of ST_FEELS points, as far as its round
 * reaches down there. Rays start inside the body, which they pass; a hill higher than that has met its keel. */
static float StGround(const MvUnit* m, const HfStruts* d, const float c[3])
{
    static const float kFeel[ST_FEELS][2] = {{0, 0}, {0, 0.28f}, {0, -0.28f}, {0, 0.56f}, {0, -0.56f}, {0.17f, 0}, {-0.17f, 0}}; /* of its radius: aside, ahead */
    const float R = d->radius, ax = -sinf(m->yaw), ay = cosf(m->yaw);
    float best = ST_NO_GROUND;
    for (uint32_t k = 0; k < ST_FEELS; k++)
    {
        const float x = kFeel[k][0] * R, y = kFeel[k][1] * R, reach = sqrtf(R * R - x * x - y * y);
        const float from[3] = {c[0] + ay * x + ax * y, c[1] - ax * x + ay * y, c[2] + 0.9f * R}, to[3] = {from[0], from[1], c[2] - reach - d->down - 1.0f};
        float z;
        if (MvRay(m, from, to, &z)) best = fmaxf(best, z + reach);
    }
    return best;
}

/* Each update, on every machine: its wheels' ground, a few at a time, and how far each has moved. */
static void StTick(MvUnit* m, float dt)
{
    const StDef* g = m->unit ? StDefOf(m) : NULL;
    StUnit* s = g != NULL ? StRoom(m->entity) : NULL;
    float w[16];
    if (s == NULL || !ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12] + w[13] + w[14]) || w[10] < 0.3f) return;
    const HfStruts* d = &g->def;
    const int feet = m->feet;
    const float yaw = m->yaw;
    m->feet = 1; /* its rays pass what walks (MvSolid) */
    m->yaw = atan2f(-w[4], w[5]);
    for (uint32_t k = 0; k < (s->read ? ST_AT_ONCE : d->count); k++, s->next = (s->next + 1) % d->count)
    {
        float c[3];
        StPoint(w, d->at[s->next], c);
        s->ground[s->next] = StGround(m, d, c);
    }
    m->feet = feet; m->yaw = yaw;
    for (uint32_t i = 0; i < d->count; i++)
    {
        float c[3];
        StPoint(w, d->at[i], c);
        s->in[i] = s->ground[i] > ST_NO_GROUND ? (s->ground[i] - c[2]) / w[10] : -2.0f * d->down;
        const float to = MvClamp(s->in[i], -d->down, d->up);
        s->travel[i] = s->read ? MvToward(s->travel[i], to, ST_DRAWN * dt) : to;
    }
    s->read = 1;
}

/* The unit's own springs slackened as far as its struts carry it. 0 when they can't be: it stays on them. */
static int StSprings(MvUnit* m, const MvDef* def, StUnit* s, int carry, float dt)
{
    m->springs.struts = 1;
    s->share = MvToward(s->share, carry && !m->springs.off ? 1.0f : 0, dt / ST_SLACK_S);
    if (s->share <= 0 && m->springs.slack <= 0) return 0;
    m->springs.slack = s->share; m->springs.cut = ST_CUT * s->share;
    const int read = WhSprings(m, m->springs.cut, m->springs.slack);
    m->springs.tried = read ? 0 : m->springs.tried + dt;
    if (!m->springs.off && m->springs.tried > ST_TRY_S)
    {
        m->springs.off = 1;
        ApiLog(def->mod, "mover: unit %u: its wheels' springs don't read as reviewed (%s): it rests on them, not on its struts", m->entity, m->springs.fault);
    }
    return read;
}

/* One strut's push at `in`, in shares of its part of the weight, and its stiffness there (shares a metre). 0 past its reach. */
static float StPush(const HfStruts* d, float in, float* stiff)
{
    *stiff = 0;
    if (in <= -d->down) return 0;
    if (fabsf(in) < d->soft) *stiff = 1.0f / d->soft;
    float push = 1.0f + MvClamp(in / d->soft, -1, 1);
    if (in > d->up) { *stiff = ST_STOP / d->soft; push += (in - d->up) * *stiff; }
    return push;
}

/* Solves the symmetric a x = b of three. */
static void StSolve(float a[3][3], float b[3])
{
    for (int i = 0; i < 3; i++)
        for (int r = i + 1; r < 3; r++)
        {
            const float f = a[r][i] / a[i][i];
            for (int c = i; c < 3; c++) a[r][c] -= f * a[i][c];
            b[r] -= f * b[i];
        }
    for (int i = 2; i >= 0; i--)
    {
        for (int c = i + 1; c < 3; c++) b[i] -= a[i][c] * b[c];
        b[i] /= a[i][i];
    }
}

/* The struts' push f on the rise, pitch and roll (per kg), its stiffness k, and the inertia they turn (arm). 1 when any
 * stands on the ground. */
static int StSum(const HfStruts* d, const float in[HF_STRUTS_MAX], float k[3][3], float f[3], float arm[3])
{
    const float part = MV_G / (float)d->count;
    int stands = 0;
    for (uint32_t i = 0; i < d->count; i++)
    {
        const float at[3] = {1, d->at[i][1] - d->balance[1], d->balance[0] - d->at[i][0]}; /* how fast each of the three lifts it */
        float stiff;
        const float push = StPush(d, in[i], &stiff);
        stands |= push > 0;
        for (int a = 0; a < 3; a++)
        {
            f[a] += part * push * at[a];
            arm[a] += at[a] * at[a] / (float)d->count;
            for (int b = 0; b < 3; b++) k[a][b] += part * stiff * at[a] * at[b];
        }
    }
    return stands;
}

/* What a whole update of its struts does to the body's rise, pitch rate and roll rate (u, per kg), gravity in it: taken
 * implicitly, as the stops are too stiff for an update of 1/15 s. ease: the rise of a body that goes along its own deck,
 * which is not damped. 0 when it stands on none. */
static int StMotion(const HfStruts* d, const float in[HF_STRUTS_MAX], const float unit[3], float ease, float dt, float u[3])
{
    float k[3][3] = {{0}}, f[3] = {-MV_G, 0, 0}, arm[3] = {0, 0, 0};
    if (!StSum(d, in, k, f, arm)) return 0;
    for (int a = 0; a < 3; a++)
    {
        const float c = 2 * ST_DAMPED * sqrtf(MV_G / d->soft * arm[a] / unit[a]) * unit[a];
        f[a] = unit[a] * u[a] + dt * (f[a] + (a ? 0 : c * ease));
        for (int b = 0; b < 3; b++) k[a][b] *= dt * dt;
        k[a][a] += unit[a] + dt * c;
    }
    StSolve(k, f);
    memcpy(u, f, 3 * sizeof *u);
    return 1;
}

/* Its struts' push and turn on the body, `share` of them. 0: it stands on none. */
static int StPushBody(MvUnit* m, const MvConf* c, const HfStruts* d, const StUnit* s, const StBody* b)
{
    const float* w = b->w, mass = b->mass, dt = b->dt;
    const float unit[3] = {1, c->unit_inertia[2] > 0 ? c->unit_inertia[2] : 2.0f, c->unit_inertia[1] > 0 ? c->unit_inertia[1] : 2.0f};
    const float was[3] = {b->v[2], DkDot(b->om, w), DkDot(b->om, w + 4)}, ease = -(w[8] * b->v[0] + w[9] * b->v[1]) / w[10];
    float u[3] = {was[0], was[1], was[2]}, t[3];
    if (!StMotion(d, s->in, unit, ease, dt, u)) return 0;
    const float up = fmaxf(u[0] - was[0] + MV_G * dt, 0); /* struts push, they don't pull */
    const float j[3] = {0, 0, up * mass}, pitch = (u[1] - was[1]) * unit[1] * mass, roll = (u[2] - was[2]) * unit[2] * mass;
    for (int i = 0; i < 3; i++) t[i] = w[i] * pitch + w[4 + i] * roll;
    HvPush(m, j, NULL);
    g_hvAngular(m->body, t);
    return 1;
}

/* MvBodyTick's: where this machine moves it. carry 0 while entity_set_down holds its pose. */
static void StCarry(MvUnit* m, const MvDef* def, const StBody* b, int carry)
{
    const StDef* g = StDefOf(m);
    StUnit* s = StUnitOf(m->entity);
    if (s == NULL || (g == NULL && !m->springs.struts)) return;
    if (!StSprings(m, def, s, carry && g != NULL && s->read, b->dt) || g == NULL || s->share <= 0) return;
    if (!StPushBody(m, &def->def, &g->def, s, b) || s->share < 1 || s->told++) return;
    ApiLog(def->mod, "mover: unit %u rides on %u struts, its own springs are slack", m->entity, g->def.count);
}

/* ---- the call ---- */

static int StNear(const float at[3]) { return AiIn(at[0], -200, 200) && AiIn(at[1], -200, 200) && AiIn(at[2], -200, 200); }

static const char* StRefusal(const HfStruts* d)
{
    if (d->count < 3 || d->count > HF_STRUTS_MAX) return "count 3 .. 16";
    if (!AiIn(d->radius, 0.2f, 20)) return "radius 0.2 .. 20 m";
    if (!AiIn(d->up, 0.05f, 20) || !AiIn(d->down, 0.05f, 20)) return "up and down 0.05 .. 20 m";
    if (!AiIn(d->soft, 0.02f, fminf(d->up, d->down))) return "soft 0.02 m .. the shorter of up and down";
    int within = StNear(d->balance);
    for (uint32_t i = 0; i < d->count; i++) within &= StNear(d->at[i]);
    return within ? NULL : "balance and every wheel within 200 m of the root";
}

/* NULL when `mod` may give `entity` struts: it has the mover now, or once the one that waits to replace it does. */
static const char* StMay(const HfMod* mod, uint64_t entity)
{
    const LONG slot = MvSlotOf(entity, g_mvDefCount);
    const MvDef* def = slot >= 0 ? &g_mvDefs[slot] : NULL;
    if (def == NULL || def->gone || (def->mod != mod && (def->next == NULL || def->next->mod != mod))) return "add_mover it first, from the same mod";
    return def->def.mode == HF_MOVE_WALK || def->def.mode == HF_MOVE_DRIVE ? NULL : "for HF_MOVE_WALK, HF_MOVE_DRIVE and HF_MOVE_TRACKS";
}

/* The entity's row, or a free one. NULL: none left. */
static StDef* StDefRoom(uint64_t entity)
{
    StDef* room = NULL;
    for (int i = 0; i < ST_DEFS; i++)
    {
        if (g_stDefs[i].mod != NULL && g_stDefs[i].entity == entity) return &g_stDefs[i];
        if (g_stDefs[i].mod == NULL && room == NULL) room = &g_stDefs[i];
    }
    return room;
}

/* mover_struts' work under g_mvLock. d NULL takes them off. */
static const char* StSet(HfMod* mod, uint64_t entity, const HfStruts* d)
{
    const char* why = StMay(mod, entity);
    StDef* row = StDefRoom(entity);
    if (why) return why;
    if (d == NULL) { if (row != NULL) memset(row, 0, sizeof *row); return NULL; }
    if (row == NULL) return "8 vehicles have struts already";
    *row = (StDef){mod, entity, *d};
    return NULL;
}

/* SDK 128. 0 done, 1 refused. */
static int ApiMoverStruts(HfMod* mod, uint64_t entity, const HfStruts* in)
{
    HfStruts d;
    memset(&d, 0, sizeof d);
    const char* why = in != NULL && in->size < sizeof d ? "its size" : NULL;
    if (in != NULL && !why)
    {
        memcpy(&d, in, sizeof d);
        if (d.soft == 0) d.soft = fminf(0.3f, 0.5f * fminf(d.up, d.down));
        why = StRefusal(&d);
    }
    AcquireSRWLockExclusive(&g_mvLock);
    if (!why) why = StSet(mod, entity, in != NULL ? &d : NULL);
    ReleaseSRWLockExclusive(&g_mvLock);
    if (why) ApiLog(mod, "mover_struts(%016llx): refused: %s", (unsigned long long)entity, why);
    else if (in != NULL) ApiLog(mod, "mover_struts(%016llx): %u wheels, %.1f m up and %.1f m down", (unsigned long long)entity, d.count, (double)d.up, (double)d.down);
    return why != NULL;
}

/* mover_get's HF_MOVER_STRUT: wheel `part`, from 1. Under g_mvLock. */
static int StTravel(const MvUnit* m, uint32_t part, float* value)
{
    const StDef* g = StDefOf(m);
    const StUnit* s = StUnitOf(m->entity);
    if (g == NULL || s == NULL || !s->read || part == 0 || part > g->def.count) return 0;
    *value = s->travel[part - 1];
    return 1;
}

/* A mod taken out live: its vehicles go back on their own springs. Under g_mvLock. */
static void StForget(const HfMod* mod) { for (int i = 0; i < ST_DEFS; i++) if (g_stDefs[i].mod == mod) memset(&g_stDefs[i], 0, sizeof g_stDefs[i]); }
