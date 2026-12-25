/* Where a grounded walker's feet can go (HfLegsDef.ground_up, docs/modding/legs.md "Walls and tall rocks"). A thing higher than a
 * leg can step up is no ground: a foot goes round it, or shorter, and with no foothold ahead the walker stops, as at a wall.
 * Rays, so the game thread (LgFeel, MvBodyTick). Included by movers_legs.c. */

#define LG_ROOM 1.0f     /* m beyond its next step a foot must have room, so it stops before its feet are at the wall */
#define LG_FOOT 0.5f     /* m, half the width of the way a foot needs */
#define LG_ROOM_S 0.1f   /* s between two looks for that room */
#define LG_ASIDE 0.4f    /* of its walking speed: how fast it steps aside to turn (LgAside) */
#define LG_STOP 3.0f     /* times its brake it stops with there */
#define LG_AWAY 2.0f     /* m from where it was barred: a new place (LgBoxed) */
#define LG_OUT 15.0f     /* m a boxed in one may push through from there */
#define LG_PICKED 0.85f  /* of the swing: from here on a foot comes down where it is going */

static int (*g_lgRay)(const MvUnit* m, const float from[3], const float to[3], float* z) = MvRay; /* the fixtures put a made-up ground here */

/* Who looks for a foothold: the unit whose legs d stand at `root`. */
typedef struct LgLook { const MvUnit* m; const HfLegsDef* d; const float* root; } LgLook;

#include "movers_legs_crush.c" /* SDK 106: feet that go through what they break (LgThrough, LgCrushFeet) */

/* What a foot's way meets: the first solid thing, past what its walker crushes. */
static int LgRay(const LgLook* k, const float from[3], const float to[3], float* z)
{
    return k->d->crush ? LgThrough(k->m, k->d->crush, from, to, z, NULL) : g_lgRay(k->m, from, to, z);
}

/* The most a leg steps up: the body rises with its feet, so a little over ground_up. */
static float LgStepUp(const HfLegsDef* d) { return fmaxf(1.25f * d->ground_up, 0.3f); }

#include "movers_legs_belly.c" /* SDK 112: a low hull over high ground (LgBelly, LgBellyBars) */

/* The ground's world height at a foot's place p (root frame): 1 found, -1 it is higher than a step, 0 none within reach (*z: the
 * ground deeper down, -INFINITY without). The ray starts at the hip's height, so it meets the roof of a low building too. A step
 * counts from its level place, or from the ground at `from` it stands on, up to ground_up higher and ground_down lower: on a slope
 * the body leans less than the ground, and it comes down after its feet. */
static int LgFind(const LgLook* k, uint32_t i, const float p[3], float from, float* z)
{
    const HfLegsDef* d = k->d;
    const float base = ((d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot)[2];
    const float level[3] = {p[0], p[1], base};
    float at[3];
    LgWorld(d, k->root, level, at);
    const float up = fmaxf(d->legs[i].hip[2] - base, d->ground_up + 0.5f);
    const float top[3] = {at[0], at[1], at[2] + up}, low[3] = {at[0], at[1], at[2] - 2 * d->ground_down - 1.0f};
    if (!LgRay(k, top, low, z)) { *z = -INFINITY; return 0; }
    if (*z < fminf(at[2], fmaxf(from, at[2] - d->ground_down)) - d->ground_down - 1.0f) return 0;
    return *z > fmaxf(at[2], fminf(from, at[2] + d->ground_up)) + LgStepUp(d) ? -1 : 1;
}

/* Nothing stands `over` metres above the ground between two places (root frame, ground at world heights za and zb), as wide as a
 * foot. */
static int LgClear(const LgLook* k, const float a[3], float za, const float b[3], float zb, float over)
{
    const float x = b[0] - a[0], y = b[1] - a[1], l = hypotf(x, y);
    if (l < 0.05f) return 1;
    for (int side = -1; side <= 1; side++)
    {
        const float c = (float)side * LG_FOOT / l;
        const float p[3] = {a[0] - y * c, a[1] + x * c, a[2]}, q[3] = {b[0] - y * c, b[1] + x * c, b[2]};
        float from[3], to[3], z;
        LgWorld(k->d, k->root, p, from); LgWorld(k->d, k->root, q, to);
        from[2] = za + over; to[2] = zb + over;
        if (LgRay(k, from, to, &z)) return 0;
    }
    return 1;
}

/* A foot on ground at height zf can step from there to p: no wall between, and what is there is no higher than a step: 1, or 2
 * with no ground in its reach there. *z: its ground. */
static int LgHolds(const LgLook* k, uint32_t i, const float from[3], float zf, const float p[3], float* z)
{
    const int found = LgFind(k, i, p, zf, z);
    if (found < 0) return 0;
    if (!found) *z = zf;
    return LgClear(k, from, zf, p, *z, LgStepUp(k->d)) ? found ? 1 : 2 : 0;
}

/* The way a foot's step goes from its standing point, as a unit vector in the root frame; its length returned, m. */
static float LgStepWay(const HfLegsDef* d, const float way[3], const float base[3], float out[2])
{
    LgSweep(way, d, base, out);
    const float l = hypotf(out[0], out[1]);
    if (l < 1e-3f) { out[0] = 0; out[1] = 1; return 0; }
    out[0] /= l; out[1] /= l;
    return 0.5f * d->stride * l;
}

/* The place a swinging foot is about to come down on, `there` in the root frame, kept as one in the world until u, its swing, is
 * at LG_PICKED. */
static void LgAim(const LgLook* k, LgUnit* s, uint32_t i, const float there[3], float u)
{
    float at[3];
    if (u <= 0 || u > LG_PICKED) return;
    LgWorld(k->d, k->root, there, at);
    memcpy(s->aim[i], at, sizeof s->aim[i]);
    s->aimed |= 1u << i;
}

/* A foot on its way down keeps to its aim as the body turns or speeds up: `there` is where it would come down now. */
static void LgHome(const LgLook* k, LgUnit* s, uint32_t i, const float there[3])
{
    float at[3];
    if (!((s->aimed >> i) & 1)) return;
    LgWorld(k->d, k->root, there, at);
    const float x = s->aim[i][0] - at[0], y = s->aim[i][1] - at[1], *w = k->root;
    const float right = x * w[0] + y * w[1], ahead = x * w[4] + y * w[5];
    const int fwd = (k->d->flags & HF_LEGS_X_FORWARD) != 0;
    s->dodgeTo[i][0] += fwd ? ahead : right; s->dodgeTo[i][1] += fwd ? -right : ahead;
}

/* Ground at world height z is too deep for foot i while the hull stands as high as its keel needs (LgBelly): it would hang there. */
static int LgDeep(const LgLook* k, const LgUnit* s, uint32_t i, float z)
{
    const HfLegsDef* d = k->d;
    if (!(d->belly_over > 0) || !isfinite(s->belly)) return 0;
    return z < s->belly + ((d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot)[2] * k->root[10] - LG_BELLY_REACH * d->ground_down;
}

/* Where a swinging foot comes down: on its step's spot if that holds it, else the nearest beside it or short of it that does,
 * else back at its standing point. A spot too deep for it (LgDeep) is taken only with no higher one near. */
static void LgPick(const LgLook* k, LgUnit* s, uint32_t i)
{
    const HfLegsDef* d = k->d;
    static const float kTry[][2] = {{0, 0.25f}, {0, -0.25f}, {0, 0.5f}, {0, -0.5f}, {-0.35f, 0.5f}, {-0.35f, -0.5f}, {-0.35f, 0.25f}, {-0.35f, -0.25f},
                                    {-0.7f, 0.5f}, {-0.7f, -0.5f}, {-0.35f, 0}, {-0.7f, 0}}; /* ahead, across; strides */
    const float* base = (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot;
    float foot[3], there[3], way[2], u, z;
    if (!LgSwings(s, d, i, &u)) { s->picking &= ~(1u << i); return; }
    if (!((s->picking >> i) & 1)) { s->picking |= 1u << i; s->aimed &= ~(1u << i); s->dodgeTo[i][0] = s->dodgeTo[i][1] = 0; } /* a new step: straight on, if it can */
    if (s->miss[i] >= LG_MISS_S) return;
    LgFoot(s, d, i, foot); LgLanding(s, d, i, foot, there);
    if (u > LG_PICKED) { LgHome(k, s, i, there); return; }
    const int holds = LgHolds(k, i, foot, s->under[i], there, &z) == 1;
    if (holds && !LgDeep(k, s, i, z)) return;
    LgStepWay(d, s->way, base, way);
    const float straight[2] = {there[0] - s->dodgeTo[i][0], there[1] - s->dodgeTo[i][1]};
    for (size_t t = 0; t < sizeof kTry / sizeof *kTry; t++)
    {
        const float a = kTry[t][0] * d->stride, c = kTry[t][1] * d->stride, by[2] = {way[0] * a - way[1] * c, way[1] * a + way[0] * c};
        const float p[3] = {straight[0] + by[0], straight[1] + by[1], there[2]};
        if (LgHolds(k, i, foot, s->under[i], p, &z) != 1 || (holds && LgDeep(k, s, i, z))) continue;
        s->dodgeTo[i][0] = by[0]; s->dodgeTo[i][1] = by[1];
        return;
    }
    if (holds) return; /* it is as deep all round */
    s->dodgeTo[i][0] = base[0] - straight[0]; s->dodgeTo[i][1] = base[1] - straight[1];
}

/* The highest ground a swinging foot still passes on its way to where it lands (LgWants lifts it over). */
static float LgAhead(const LgLook* k, uint32_t i, const float foot[3], const float there[3], float under)
{
    float high = under, z;
    for (int part = 1; part <= 3; part++)
    {
        const float f = 0.25f * (float)part, p[3] = {foot[0] + (there[0] - foot[0]) * f, foot[1] + (there[1] - foot[1]) * f, foot[2]};
        if (LgFind(k, i, p, under, &z) > 0) high = fmaxf(high, z);
    }
    return high;
}

/* A foot that stands has something on its spot up to height z, as the last ray found: noted for the log (LgFeel). */
static void LgInside(const LgLook* k, LgUnit* s, uint32_t i, const float foot[3], float z)
{
    float at[3], u;
    if (LgSwings(s, k->d, i, &u)) return;
    LgWorld(k->d, k->root, foot, at);
    s->inLeg = i + 1; s->inUnit = k->m->lastHit; s->inOver = z - s->under[i];
    memcpy(s->inAt, at, sizeof s->inAt);
}

/* LgFind gave nothing to use: no ground at any depth, or a step too high with no height to keep */
static int LgNoGround(int found, float under, int known) { return (!found && !isfinite(under)) || (found < 0 && !known); }

/* LgFeel's look at the ground under each foot of a walker whose root stands at `root`, and where a swinging one comes down. */
static void LgFeet(const MvUnit* m, LgUnit* s, const HfLegsDef* d, const float* root, float dt)
{
    const LgLook k = {m, d, root};
    LgBelly(&k, s, dt);
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        float foot[3], there[3], under, land, u;
        const int known = s->rayed && s->miss[i] < LG_MISS_S;
        LgFoot(s, d, i, foot);
        const int found = LgFind(&k, i, foot, known ? s->under[i] : -INFINITY, &under);
        /* ground deeper than its reach still counts: the body comes down and leans for it (LgRideOff, LgLean), or the foot would hang */
        if (LgNoGround(found, under, known)) continue;
        if (found < 0) /* no ground for it: it keeps the height it had */
        {
            LgInside(&k, s, i, foot, under);
            under = s->under[i];
        }
        s->under[i] = under; s->miss[i] = 0;
        LgPick(&k, s, i);
        LgLanding(s, d, i, foot, there);
        const int swings = LgSwings(s, d, i, &u);
        LgAim(&k, s, i, there, u);
        s->land[i] = swings && LgFind(&k, i, there, under, &land) > 0 ? land : under;
        s->ahead[i] = swings ? LgAhead(&k, i, foot, there, under) : under;
    }
    s->rayed = 1;
}

/* Whether a foot at its standing point, on ground at height zb, can go `gone` metres along e: straight, or in a lane beside it. */
static int LgLane(const LgLook* k, uint32_t i, const float base[3], float zb, const float e[2], float gone)
{
    static const float kAcross[] = {0, 0.25f, -0.25f, 0.5f, -0.5f};
    for (size_t t = 0; t < sizeof kAcross / sizeof *kAcross; t++)
    {
        const float c = kAcross[t] * k->d->stride;
        const float p[3] = {base[0] - e[1] * c, base[1] + e[0] * c, base[2]}, q[3] = {p[0] + e[0] * gone, p[1] + e[1] * gone, base[2]};
        float z;
        if (LgHolds(k, i, base, zb, p, &z) == 1 && LgHolds(k, i, p, z, q, &z) == 1) return 1;
    }
    return 0;
}

/* Whether every foot can take its next step on this way (ahead, right, turn: m/s, rad/s) and has LG_ROOM and `more` left. A leg
 * that stands in something already doesn't count, or it would never get out. */
static int LgRoomAhead(const LgLook* k, const LgUnit* s, const float way[3], float more, uint32_t* leg)
{
    const HfLegsDef* d = k->d;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        const float* base = (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot;
        float foot[3], e[2], zb;
        if (s->miss[i] >= LG_MISS_S || ((s->disabled >> i) & 1)) continue;
        const float step = LgStepWay(d, way, base, e);
        LgFoot(s, d, i, foot);
        if (step < 0.05f * d->stride || LgHolds(k, i, foot, s->under[i], base, &zb) != 1) continue;
        if (!LgLane(k, i, base, zb, e, step + LG_ROOM + more)) { *leg = i; return 0; }
    }
    return 1;
}

/* A walker that found no way out since it last got LG_AWAY from there is boxed in: 1, and it may push through, its feet in what
 * stands there. s->boxed: the eighths of the compass it was barred in, ahead or back, and, for the heading it has, the turns. No
 * way out: all eight, or ahead, back and both turns. bar: LgBarred's, for the way `sign`. */
static int LgBoxed(LgUnit* s, const float w[16], const int sign[3], int bar)
{
    const float yaw = atan2f(-w[4], w[5]);
    const uint32_t front = (uint32_t)floorf(yaw / (0.25f * MV_PI) + 8.5f) & 7, rear = (front + 4) & 7;
    const int through = (s->boxed & 0x400) != 0;
    if (hypotf(w[12] - s->boxAt[0], w[13] - s->boxAt[1]) > (through ? LG_OUT : LG_AWAY)) { s->boxAt[0] = w[12]; s->boxAt[1] = w[13]; s->boxed = 0; }
    if (fabsf(LgWrap(yaw - s->boxAt[2])) > 0.25f * MV_PI) { s->boxAt[2] = yaw; s->boxed &= 0x4FF; }
    if ((bar & 1) && sign[0]) s->boxed |= 1u << (sign[0] > 0 ? front : rear);
    if (bar & 2) s->boxed |= sign[2] > 0 ? 0x100 : 0x200;
    const uint32_t here = 0x300 | 1u << front | 1u << rear;
    if ((s->boxed & 0xFF) == 0xFF || (s->boxed & here) == here) s->boxed |= 0x400;
    return (s->boxed & 0x400) != 0;
}

/* The ways a walker at root w has no foothold on, looked for every LG_ROOM_S and whenever its way changes: 1 where it goes
 * (ahead, right: m/s), 2 where it turns (rad/s). brake: m/s2. */
static int LgBarred(const MvUnit* m, LgUnit* s, const HfLegsDef* d, const float w[16], const float go[3], float brake, float dt)
{
    int sign[3];
    for (int k = 0; k < 3; k++) sign[k] = (go[k] > 1e-3f) - (go[k] < -1e-3f);
    if ((s->barAge -= dt) > 0 && !memcmp(sign, s->barSign, sizeof sign)) return s->bar;
    const LgLook look = {m, d, w};
    const float going = hypotf(go[0], go[1]), full = d->speed / fmaxf(going, 1e-3f);
    const float way[3] = {go[0] * full, go[1] * full, 0}, turn[3] = {0, 0, (float)sign[2] * d->speed / fmaxf(d->turn_reach, 0.5f)};
    const float more = brake > 0 ? going * going / (2 * (LG_STOP - 1) * brake) : 0;
    s->barAge = LG_ROOM_S; memcpy(s->barSign, sign, sizeof sign);
    s->bar = (sign[0] || sign[1]) && !LgRoomAhead(&look, s, way, more, &s->barLeg) ? 1 : 0;
    s->barHull = !s->bar && (sign[0] || sign[1]) && LgBellyBars(&look, s, (const float[3]){go[0] * fmaxf(full, 1), go[1] * fmaxf(full, 1), 0});
    if (s->barHull) s->bar = 1;
    if (sign[2] && !LgRoomAhead(&look, s, turn, 0, &s->barLeg)) s->bar |= 2;
    if (LgBoxed(s, w, sign, s->bar)) s->bar = 0;
    return s->bar;
}

/* The way out[2] (ahead, right: m/s) off what bars its turn (barSign) for the leg barLeg: straight away from it, else at 60
 * degrees to that; 0 with no room there either. */
static void LgAsideWay(const LgLook* k, LgUnit* s, float out[2])
{
    static const float kTurn[][2] = {{-1, 0}, {-0.5f, 0.866f}, {-0.5f, -0.866f}};
    const float turn[3] = {0, 0, (float)s->barSign[2]}, pace = LG_ASIDE * k->d->speed;
    float e[2];
    uint32_t leg;
    LgStepWay(k->d, turn, (k->d->flags & HF_LEGS_STANCES) ? k->d->stance[s->barLeg] : k->d->legs[s->barLeg].foot, e);
    for (size_t t = 0; t < sizeof kTurn / sizeof *kTurn; t++)
    {
        const float way[3] = {(e[1] * kTurn[t][0] + e[0] * kTurn[t][1]) * pace, (e[0] * kTurn[t][0] - e[1] * kTurn[t][1]) * pace, 0};
        if (LgRoomAhead(k, s, way, 0, &leg)) { memcpy(out, way, 8); return; }
    }
    out[0] = out[1] = 0;
}

/* A walker barred from its turn (bar 2) steps aside until it can turn on, and slows down as it does. asked: its driver has it go
 * somewhere. go: its speed ahead and to its right, m/s, changed by `rate` m/s2. */
static void LgAside(const LgLook* k, LgUnit* s, int asked, float rate, float dt, float go[2])
{
    const float now = hypotf(s->aside[0], s->aside[1]);
    const int starts = (!asked || (s->bar & 1)) && hypotf(go[0], go[1]) < 0.1f, yields = (s->bar & 2) && (now > 0 || starts);
    if (!yields) s->asideTo[0] = s->asideTo[1] = 0;
    else if (s->barAge == LG_ROOM_S) LgAsideWay(k, s, s->asideTo); /* LgBarred just looked */
    for (int q = 0; q < 2; q++) s->aside[q] = MvToward(s->aside[q], s->asideTo[q], rate * dt);
    if (yields || (!asked && now > 0)) memcpy(go, s->aside, 8);
}

/* MvBodyTick: a walker whose feet find no foothold ahead stops, and turns no further into it, but steps aside to turn on. The way
 * back stays open. 1 while it is stopped. */
static int LgBar(MvUnit* m, const MvDef* def, const float w[16], float dt)
{
    const MvConf* c = &def->def;
    const LgDef* g = g_lgDefCount ? LgDefOfUnit(m) : NULL;
    if (g == NULL || !(g->def.ground_up > 0)) return 0;
    const float brake = c->brake > 0 ? c->brake : c->acceleration, go[3] = {m->speed, m->side, m->turning};
    AcquireSRWLockExclusive(&g_lgLock);
    LgUnit* s = LgUnitAt((int)(m - g_mvUnits), m, g);
    const int was = s->bar, bar = LgBarred(m, s, &g->def, w, go, brake, dt), told = bar && !was && s->barTold++ < 8;
    const uint32_t leg = s->barLeg, hull = s->barHull;
    const float at[3] = {s->barAt[0], s->barAt[1], s->barAt[2]};
    float way[2] = {m->speed, m->side};
    if (bar & 1)
    {
        const float less = (LG_STOP * brake + c->acceleration) * dt; /* it sped up by its acceleration just before */
        for (int k = 0; k < 2; k++) way[k] = MvToward(way[k], 0, less);
    }
    const LgLook look = {m, &g->def, w};
    LgAside(&look, s, fabsf(m->throttle) > 0.02f || fabsf(m->strafe) > 0.02f, bar & 1 ? LG_STOP * brake : c->acceleration, dt, way);
    ReleaseSRWLockExclusive(&g_lgLock);
    m->speed = way[0]; m->side = way[1];
    if (told && hull) ApiLog(def->mod, "legs: unit %u stops at %.1f %.1f %.1f: its hull can't rise over what stands at %.1f %.1f %.1f", m->entity,
        (double)w[12], (double)w[13], (double)w[14], (double)at[0], (double)at[1], (double)at[2]);
    else if (told) ApiLog(def->mod, "legs: unit %u stops at %.1f %.1f %.1f: no foothold ahead for leg %u (a wall, a drop or a step over %.1f m)", m->entity,
        (double)w[12], (double)w[13], (double)w[14], leg, (double)LgStepUp(&g->def));
    if (bar & 2) m->turning = 0;
    return bar != 0;
}
