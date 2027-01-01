/* SDK 87: a fixed gun's lock-on (hellforge_move.h HfGunLock; docs/modding/movers.md "Lock-on"). The machine whose
 * Helldiver sits in the gun's seat picks the target from its own camera; a joiner tells the host with its trigger
 * (KitAskHost), and the host's rounds steer (SkGuide). Included by movers_kit.c. */

#define LK_SCAN_S 0.1f  /* seconds between looks at the targets */
#define LK_LOST_S 0.5f  /* out of the cone or out of sight this long lets go */
#define LK_KEEP_DEG 1.0f /* an unlocked target gives way only to one this much nearer the crosshair */
#define LK_FOUND 256    /* nearest first, so a swarm can't push a far target off the list */
#define LK_RAYS 4       /* sight rays a look may cast */
#define LK_AIR_M 3.0f

static int SkAim(uintptr_t game, uint32_t target, uint32_t pick, const float from[3], float aim[3]); /* seeking.c */

static HfFoundEnemy g_lkFound[LK_FOUND]; /* g_mvLock held */
static float g_lkOff[LK_FOUND];          /* degrees off the crosshair; past the cone: not a candidate */

typedef struct LkEye { float view[16], from[3]; uint32_t unit; const HfGunLock* lock; } LkEye;

static void LkAimPoint(const HfFoundEnemy* f, const float from[3], float at[3])
{
    if (SkAim(ApiModuleBase("game.dll", NULL), f->entity, 0, from, at)) return;
    memcpy(at, f->position, 12);
    at[2] += 1.0f;
}

/* The angle between the camera's forward and a point, degrees. */
static float LkOff(const float view[16], const float at[3])
{
    const float d[3] = {at[0] - view[12], at[1] - view[13], at[2] - view[14]};
    const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) * sqrtf(view[4] * view[4] + view[5] * view[5] + view[6] * view[6]);
    if (!(l > 1e-4f)) return 180;
    return acosf(MvClamp((d[0] * view[4] + d[1] * view[5] + d[2] * view[6]) / l, -1, 1)) * MV_RAD;
}

static int LkFlies(const HfFoundEnemy* f)
{
    const float top[3] = {f->position[0], f->position[1], f->position[2] + 0.5f}, low[3] = {f->position[0], f->position[1], f->position[2] - LK_AIR_M};
    const HfSight how = {sizeof how, {f->unit, 0, 0, 0}, 0, 0};
    HfSightHit hit = {0};
    return ApiLineOfSight(&g_mvMod, top, low, &how, &hit) == HF_SIGHT_CLEAR;
}

/* Whether the gun can lock it: of the kind asked for, with nothing between the muzzle and it. */
static int LkOpen(const LkEye* e, const HfFoundEnemy* f)
{
    float at[3];
    if (e->lock->targets != HF_LOCK_ANY && LkFlies(f) != (e->lock->targets == HF_LOCK_AIR)) return 0;
    LkAimPoint(f, e->from, at);
    const HfSight how = {sizeof how, {e->unit, f->unit, 0, 0}, 0.5f, 0.5f};
    HfSightHit hit = {0};
    return ApiLineOfSight(&g_mvMod, e->from, at, &how, &hit) == HF_SIGHT_CLEAR;
}

/* The open target nearest the crosshair among the n found, or -1. */
static int LkBest(const LkEye* e, uint32_t n)
{
    for (int ray = 0; ray < LK_RAYS; ray++)
    {
        int best = -1;
        for (uint32_t i = 0; i < n; i++) if (g_lkOff[i] <= e->lock->cone && (best < 0 || g_lkOff[i] < g_lkOff[best])) best = (int)i;
        if (best < 0 || LkOpen(e, &g_lkFound[best])) return best;
        g_lkOff[best] = 360;
    }
    return -1;
}

/* Its target, `held` among those found (-1: not there), looked at again: let go once lost too long. 1 while it is locked. */
static int LkKeep(MvGunLock* l, const LkEye* e, int held)
{
    if (!l->target) return 0;
    const int seen = held >= 0 && g_lkOff[held] <= e->lock->cone && LkOpen(e, &g_lkFound[held]);
    l->lost = seen ? 0 : l->lost + LK_SCAN_S;
    if (held < 0 || l->lost > LK_LOST_S) l->target = 0;
    return l->target && l->held >= e->lock->time;
}

/* Its own craft, or a Helldiver in it: a lock on friends passes them. */
static int LkOwn(const LkEye* e, const HfFoundEnemy* f)
{
    uint32_t node, unit = 0, network;
    const uint32_t craft = KitSeated(ApiModuleBase("game.dll", NULL), f->entity, &node);
    return f->unit == e->unit || (craft && WcEntity(craft, &unit, &network) && unit == e->unit);
}

static void LkLook(MvGunLock* l, const LkEye* e)
{
    const HfFind q = {sizeof q, e->lock->sides ? e->lock->sides : HF_FIND_HOSTILE, 0, 0, {e->from[0], e->from[1], e->from[2]}, e->lock->range, 0, 0};
    uint32_t n = ApiFindEntities(&g_mvMod, &q, g_lkFound, LK_FOUND);
    if (n > LK_FOUND) n = LK_FOUND;
    int held = -1;
    for (uint32_t i = 0; i < n; i++)
    {
        float at[3];
        LkAimPoint(&g_lkFound[i], e->from, at);
        g_lkOff[i] = e->lock->sides && LkOwn(e, &g_lkFound[i]) ? 360 : LkOff(e->view, at);
        if (g_lkFound[i].entity == l->target) held = (int)i;
    }
    const float off = held >= 0 ? g_lkOff[held] : 360;
    if (LkKeep(l, e, held)) return; /* locked: kept until it is lost */
    const int best = LkBest(e, n);
    if (best < 0 || g_lkFound[best].entity == l->target || (l->target && g_lkOff[best] > off - LK_KEEP_DEG)) return;
    l->target = g_lkFound[best].entity;
    l->held = l->lost = 0;
}

/* This machine's seat on the gun, each update: what it locks. Its locked target, or 0. */
static uint32_t LkTick(MvUnit* m, const KitGun* g, const float w[16], float dt, int mine)
{
    MvGunLock* l = &m->gunLockOn[g->slot];
    const HfGunLock* d = &g->def.lock;
    if (d->range <= 0) return 0;
    LkEye e = {{0}, {0}, m->unit, d};
    if (!mine || !TcamView(e.view)) { memset(l, 0, sizeof *l); return 0; }
    if (l->target) l->held += dt;
    if ((l->scan -= dt) <= 0)
    {
        l->scan = LK_SCAN_S;
        KitToWorld(w, g->def.muzzle, 1, e.from);
        LkLook(l, &e);
    }
    if (l->target && !EvpAlive(l->target)) l->target = 0;
    return l->target && l->held >= d->time ? l->target : 0;
}

/* add_fixed_gun: the lock's defaults, and why it is refused, or NULL. */
static const char* LkRefusal(HfGunLock* d)
{
    if (d->range == 0) { memset(d, 0, sizeof *d); return NULL; }
    if (d->cone == 0) d->cone = 10;
    if (d->time == 0) d->time = 1.5f;
    if (!AiIn(d->range, 10, 600) || !AiIn(d->cone, 1, 60) || !AiIn(d->time, 0.1f, 30) || !AiIn(d->turn_rate, 0, 1440) ||
        !AiIn(d->arm_distance, 0, 100) || d->targets > HF_LOCK_AIR || d->required > 1 || d->sides & ~(HF_FIND_HOSTILE | HF_FIND_FRIENDLY | HF_FIND_NEUTRAL))
        return "lock: range 10 .. 600, cone 1 .. 60, time 0.1 .. 30, turn_rate 0 .. 1440, arm_distance 0 .. 100, targets ANY, GROUND or AIR, required 0 or 1, sides HF_FIND_HOSTILE, _FRIENDLY or _NEUTRAL";
    return NULL;
}
