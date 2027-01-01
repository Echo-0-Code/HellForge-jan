/* SDK 91, add_sling: a load on a helicopter's line (docs/modding/jets.md "Carrying cargo"). Where the game simulates the
 * load's body (a loose box) HellForge pushes that; a load the game holds still (a supply rack: keyframed, no mass) is a
 * point HellForge swings itself and places. The line only pulls: an impulse, not a spring, so it holds at any frame
 * rate. Registering, finding cargo and co-op: movers_sling_api.c. Included by movers_fly.c. */

#define SL_LOADS 16
#define SL_FIX 0.2f     /* the share of a line's stretch taken back each update, */
#define SL_FIX_MAX 1.0f /* at no more than this, m/s */
#define SL_REEL 1.0f    /* m/s a line longer than its def's is reeled in at: a load taken up from further away */
#define SL_CALM 0.35f   /* 1/s the swing dies by (air, line and the pilot's hand): to a twentieth in about 16 s */
#define SL_EASE 0.15f   /* seconds the rotor takes to carry a changed load */
#define SL_RUB 0.6f     /* friction of a load dragged over the ground */
#define SL_SIDE 0.6f    /* metres a load keeps from a wall */
#define SL_GIRTH 1.0f   /* metres from its middle to what still stands on it */
#define SL_REST_V 0.2f  /* m/s under which it lies still, */
#define SL_REST_S 0.3f  /* for this long, and it has come down */
#define SL_LOST_S 20.0f /* seconds it falls at most */
#define SL_AIR 1.2f     /* kg/m3 */
#define SL_CLEAR 2.5f   /* metres beside the hook a load keeps as its craft comes down on it: half the hull and half the load */
#define SL_ALONG 4.0f   /* metres ahead of and behind the hook the hull reaches */
#define SL_HIGH 5.0f    /* the hook this far over where it holds the load: not moved aside yet, */
#define SL_LOW 1.5f     /* this far: all of SL_CLEAR */
#define SL_GAIN 6.0f    /* 1/s it closes on that place, */
#define SL_SHOVE 8.0f   /* at no more than this, m/s */

/* A load on a line, or falling after it. cargo 0: free. p: where the line holds it, `top` over its root. */
typedef struct SlLoad
{
    uint32_t cargo, craft, unit; /* craft 0: let go */
    uint32_t body;               /* its simulated actor; 0: HellForge places it */
    HfSlingCargo kind;
    float line, want;            /* metres of line out, and its def's */
    float p[3], v[3];
    float par[4][3];             /* its root's parent frame: moves are written in it */
    float still, falling;
    uint32_t mine;               /* this machine moves its craft, or did when it let go: its word on where it lies counts */
    uint64_t from;               /* else the player whose machine said it took it, or let it go: theirs counts */
} SlLoad;

static SlLoad g_slLoads[SL_LOADS];

static SlLoad* SlLoadOf(uint32_t craft)
{
    for (int i = 0; i < SL_LOADS; i++) if (craft && g_slLoads[i].cargo && g_slLoads[i].craft == craft) return &g_slLoads[i];
    return NULL;
}

/* The line's pull this update, newton seconds along dir (from the load up to the hook): what keeps both within `line`.
 * craftMass 0: the load can't move the hook (another machine's craft). */
static float SlPull(const float hook[3], const float hv[3], float craftMass, const SlLoad* l, float dt, float dir[3])
{
    float d = 0, apart = 0;
    for (int k = 0; k < 3; k++) { dir[k] = hook[k] - l->p[k]; d += dir[k] * dir[k]; }
    d = sqrtf(d);
    if (d < 1e-3f) return 0;
    for (int k = 0; k < 3; k++) { dir[k] /= d; apart += (hv[k] - l->v[k]) * dir[k]; }
    const float over = d - l->line;
    apart += over > 0 ? fminf(SL_FIX * over / dt, SL_FIX_MAX) : over / dt; /* a slack line lets them part until it is taut */
    return fmaxf(apart, 0) / (1.0f / l->kind.mass + (craftMass > 0 ? 1.0f / craftMass : 0));
}

/* Gravity and air on it for one update. */
static void SlWeigh(SlLoad* l, float dt)
{
    const float speed = sqrtf(l->v[0] * l->v[0] + l->v[1] * l->v[1] + l->v[2] * l->v[2]);
    const float air = 1.0f / (1.0f + 0.5f * SL_AIR * l->kind.drag_area * speed / l->kind.mass * dt);
    for (int k = 0; k < 3; k++) l->v[k] *= air;
    l->v[2] -= MV_G * dt;
}

/* A taut line's swing dies out. */
static void SlCalm(SlLoad* l, const float hv[3], const float dir[3], float dt)
{
    float r[3], along = 0;
    for (int k = 0; k < 3; k++) { r[k] = l->v[k] - hv[k]; along += r[k] * dir[k]; }
    for (int k = 0; k < 3; k++) l->v[k] -= (r[k] - along * dir[k]) * fminf(SL_CALM * dt, 1);
}

/* A placed load moves on by its speed: a wall stops it, the ground carries it. `ground`: under it, -1e9 unread. */
static void SlMove(SlLoad* l, int wall, float ground, float dt)
{
    if (wall) l->v[0] = l->v[1] = 0;
    for (int k = 0; k < 3; k++) l->p[k] += l->v[k] * dt;
    const float low = ground + l->kind.top, speed = hypotf(l->v[0], l->v[1]);
    if (l->p[2] > low) { l->still = 0; return; }
    l->p[2] = low;
    l->v[2] = fmaxf(l->v[2], 0);
    const float keep = speed > 1e-4f ? fmaxf(1 - SL_RUB * MV_G * dt / speed, 0) : 0;
    l->v[0] *= keep; l->v[1] *= keep;
    l->still = speed < SL_REST_V && l->v[2] < SL_REST_V ? l->still + dt : 0;
}

/* A craft that sets down over its load would come down on it, and the game destroys what it lands on: the load goes aside.
 * `w`: the craft's root world pose. 1 when its speed changed. */
static int SlClear(SlLoad* l, const float w[16], const float hook[3], float dt)
{
    const float low = MvClamp((SL_HIGH - (hook[2] - l->p[2])) / (SL_HIGH - SL_LOW), 0, 1), flat = hypotf(w[0], w[1]);
    if (low <= 0 || flat < 0.1f) return 0;
    const float x = w[0] / flat, y = w[1] / flat, dx = l->p[0] - hook[0], dy = l->p[1] - hook[1]; /* x, y: the craft's right */
    const float side = dx * x + dy * y, need = SL_CLEAR * low - fabsf(side);
    if (need <= 0 || fabsf(dy * x - dx * y) > SL_ALONG) return 0;
    const float speed = fminf(need * SL_GAIN, SL_SHOVE) * (side < -0.3f ? -1.0f : 1.0f); /* right under the hook: to the right */
    const float more = speed - (l->v[0] * x + l->v[1] * y);
    l->v[0] += more * x; l->v[1] += more * y;
    return 1;
}

/* Whether a unit with its root at `at` stands on the load. The boxes on a rack are units with bodies of their own: read as
 * ground they would lift it a little each update, read as a wall they would hold it. */
static int SlStandsOn(const SlLoad* l, const float at[3])
{
    const float up = at[2] - (l->p[2] - l->kind.top);
    return hypotf(at[0] - l->p[0], at[1] - l->p[1]) < SL_GIRTH && up > -0.05f && up < l->kind.top + 0.5f;
}

/* The first thing on the ray that can stop it: no character, and nothing that stands on it. */
static int SlFirst(const SlLoad* l, HfSight* how, const float from[3], const float to[3], HfSightHit* hit)
{
    float w[16];
    for (int k = 0; k < 8; k++)
    {
        memset(hit, 0, sizeof *hit);
        if (ApiLineOfSight(&g_mvMod, from, to, how, hit) != HF_SIGHT_BLOCKED || !isfinite(hit->position[2])) return 0;
        if (hit->unit == 0 || (!HvPasses(hit->unit) && !(ApiJointPose(&g_mvMod, hit->unit, 0, HF_POSE_WORLD, w) && SlStandsOn(l, w + 12)))) return 1;
        how->skip_from = hit->distance + 0.01f;
    }
    return 0;
}

/* The ground under it, from half a metre over its root. */
static float SlGround(const SlLoad* l)
{
    HfSight how = {sizeof how, {l->unit, 0, 0, 0}, 0, 0};
    const float z = l->p[2] - l->kind.top, from[3] = {l->p[0], l->p[1], z + 0.5f}, to[3] = {l->p[0], l->p[1], z - HV_REACH};
    HfSightHit hit;
    return SlFirst(l, &how, from, to, &hit) ? hit.position[2] : -1e9f;
}

/* Whether something stands in its way within this update. */
static int SlWall(const SlLoad* l, uint32_t craftUnit, float dt)
{
    const float speed = hypotf(l->v[0], l->v[1]);
    if (speed < SL_REST_V) return 0;
    HfSight how = {sizeof how, {l->unit, craftUnit, 0, 0}, 0, 0};
    const float reach = dt + SL_SIDE / speed, z = l->p[2] - 0.5f * l->kind.top + 0.1f;
    const float from[3] = {l->p[0], l->p[1], z}, to[3] = {l->p[0] + l->v[0] * reach, l->p[1] + l->v[1] * reach, z};
    HfSightHit hit;
    return SlFirst(l, &how, from, to, &hit);
}

static void SlPlace(const SlLoad* l)
{
    const float d[3] = {l->p[0] - l->par[3][0], l->p[1] - l->par[3][1], l->p[2] - l->kind.top - l->par[3][2]};
    float local[3];
    for (int i = 0; i < 3; i++) local[i] = d[0] * l->par[i][0] + d[1] * l->par[i][1] + d[2] * l->par[i][2];
    g_mvPos(l->unit, 0, local);
}

/* Its body's place and speed: taken as they are where this machine simulates it, else drawn to over half a second. */
static int SlReadBody(SlLoad* l, int own, float dt)
{
    float w[16], om[3] = {0};
    if (!ApiJointPose(&g_mvMod, l->unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12])) return 0;
    const float take = own ? 1.0f : fminf(2 * dt, 1);
    for (int k = 0; k < 3; k++) l->p[k] += (w[12 + k] + (k == 2 ? l->kind.top : 0) - l->p[k]) * take;
    if (own) g_hvVelocity(l->body, l->v, om);
    return 1;
}

/* A hanging load's speed after one update: its weight, its line and the air. Returns the line's pull along dir. */
static float SlSwing(SlLoad* l, const float hook[3], const float hv[3], float craftMass, float dt, float dir[3])
{
    SlWeigh(l, dt);
    const float j = SlPull(hook, hv, craftMass, l, dt, dir);
    for (int k = 0; k < 3; k++) l->v[k] += j / l->kind.mass * dir[k];
    if (j > 0) SlCalm(l, hv, dir, dt);
    return j;
}

/* What its real body lacks, newton seconds, to go from `was` to the load's speed: the game adds its gravity itself. */
static void SlBodyPush(const SlLoad* l, const float was[3], float dt, float push[3])
{
    for (int k = 0; k < 3; k++) push[k] = (l->v[k] - was[k] + (k == 2 ? MV_G * dt : 0)) * l->kind.body_mass;
}

typedef struct SlBy { uint32_t unit; const float* w; } SlBy; /* the craft over a load: its unit and root world pose */

/* One update of a load on its line. The pull (newton seconds along dir) is for the caller to give the craft. */
static float SlHang(SlLoad* l, SlBy by, const float hook[3], const float hv[3], float craftMass, float dt, float dir[3])
{
    l->line = fmaxf(l->line - SL_REEL * dt, l->want);
    const int own = l->body && ApiIsAuthority(NULL, l->cargo) == 1;
    dir[0] = dir[1] = 0; dir[2] = 1;
    if (l->body && !SlReadBody(l, own, dt)) return 0;
    float was[3];
    memcpy(was, l->v, sizeof was);
    const float j = SlSwing(l, hook, hv, craftMass, dt, dir);
    const int aside = SlClear(l, by.w, hook, dt);
    if (own)
    {
        float push[3];
        SlBodyPush(l, was, dt, push);
        if (j > 0 || aside) g_hvImpulse(l->body, push, NULL);
    }
    else if (l->body) for (int k = 0; k < 3; k++) l->p[k] += l->v[k] * dt;
    else { SlMove(l, SlWall(l, by.unit, dt), SlGround(l), dt); SlPlace(l); }
    return j;
}

/* Let go: a placed load falls to the ground. 1 once it lies there, or can't. */
static int SlFall(SlLoad* l, float dt)
{
    if (l->body) return 1; /* the game's own */
    SlWeigh(l, dt);
    SlMove(l, SlWall(l, 0, dt), SlGround(l), dt);
    SlPlace(l);
    l->falling += dt;
    return l->still > SL_REST_S || l->falling > SL_LOST_S;
}

/* ---- the craft ---- */

static const HfSlingDef* SlDefOf(const MvUnit* m); /* movers_sling_api.c */

/* Its hook's world place from its root's world pose. */
static void SlHook(const float at[3], const float w[16], float hook[3])
{
    for (int k = 0; k < 3; k++) hook[k] = w[12 + k] + at[0] * w[k] + at[1] * w[4 + k] + at[2] * w[8 + k];
}

/* The machine that flies it: its load hangs on, and its line pulls it. Before FlHeliHeave, which carries the pull. */
static void SlCarry(MvUnit* m, const float w[16], const float v[3], const float om[3], float mass, float dt)
{
    MvSlung* s = &m->slung;
    const HfSlingDef* def = SlDefOf(m);
    SlLoad* l = def != NULL ? SlLoadOf(m->entity) : NULL;
    float up = 0;
    s->line = 0; s->share = 0; s->hookOk = 0;
    if (l != NULL && dt > 0)
    {
        float hook[3], hv[3], r[3], dir[3], push[3];
        SlHook(def->hook, w, hook);
        for (int k = 0; k < 3; k++) r[k] = hook[k] - w[12 + k];
        hv[0] = v[0] + om[1] * r[2] - om[2] * r[1];
        hv[1] = v[1] + om[2] * r[0] - om[0] * r[2];
        hv[2] = v[2] + om[0] * r[1] - om[1] * r[0] + s->pull * dt; /* the lift its rotor adds for the load */
        l->mine = 1;
        const float j = SlHang(l, (SlBy){m->unit, w}, hook, hv, mass, dt, dir);
        for (int k = 0; k < 3; k++) push[k] = -j * dir[k];
        if (j > 0) HvPush(m, push, hook);
        s->line = j / dt;
        s->share = MvClamp(l->kind.mass / def->max_mass, 0, 1);
        s->climb = def->climb_rate;
        up = MvClamp(s->line * dir[2], 0, l->kind.mass * MV_G) / mass;
    }
    s->pull += (up - s->pull) * fminf(dt / SL_EASE, 1);
}

/* Another machine flies it: the same load on the hook as it shows here. */
static void SlFollow(MvUnit* m, float dt)
{
    MvSlung* s = &m->slung;
    const HfSlingDef* def = SlDefOf(m);
    SlLoad* l = def != NULL ? SlLoadOf(m->entity) : NULL;
    float w[16], hook[3], hv[3], dir[3];
    s->line = s->pull = s->share = 0;
    if (l == NULL || !(dt > 0) || !ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12])) { s->hookOk = 0; return; }
    SlHook(def->hook, w, hook);
    for (int k = 0; k < 3; k++) hv[k] = s->hookOk ? (hook[k] - s->hook[k]) / dt : 0;
    memcpy(s->hook, hook, sizeof hook);
    s->hookOk = 1;
    l->mine = 0;
    SlHang(l, (SlBy){m->unit, w}, hook, hv, 0, fminf(dt, HV_STEP_MOST), dir);
}

/* The rate its collective raises it at: a full load leaves little to climb with. */
static float SlClimb(const MvUnit* m, float rate) { return rate + (fminf(m->slung.climb, rate) - rate) * m->slung.share; }

/* Its rotor's push with the load's weight on it, at most `most` in all. */
static float SlLift(const MvUnit* m, float az, float most) { return fmaxf(az, fminf(az + m->slung.pull, most)); }
