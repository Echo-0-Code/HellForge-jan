/* SDK 36: hover movers (HF_MOVE_HOVER, docs/modding/movers.md "Hover"). A hover vehicle stays the game's physics body, so
 * the engine collides and replicates it and its seats work; HellForge only pushes its chassis, where it is simulated:
 * heave toward hover.height over the ground or water (a spring-damper on the weight its data does not carry), righting
 * roll and pitch, thrust and brake along its level heading, air and sideways drag, and a yaw rate from the steer.
 * The calls are mappings/functions.json's Actor* rows. Included by movers.c after MvDriver. */

#define HV_ENGAGE 2.0f      /* hover heights: it takes hold once the surface is this close (never under the Pelican, ~10 m) */
#define HV_REACH 30.0f      /* metres: the ray down, and the gap beyond which a reading is no good */
#define HV_LOST_S 30.0f     /* no good reading this long and it lets go; until then it holds over the last surface it saw */
/* SDK 62: the fastest climb and sink it pushes for are HfMoverHover.climb_max and sink_max (were 2 and 4 m/s) */
#define HV_LOOK_MAX 4.0f    /* metres over its root the ground ahead may rise and still be read (HvGroundAt from there) */
#define HV_PLAN_S 2.0f      /* seconds of travel ahead its path is read (HvPlan): 0.95 g takes ~1.8 s to 17 m/s up */
#define HV_PLAN_MAX 70.0f   /* metres, at most */
#define HV_NEAR_S 0.6f      /* the first stretch, read densely (rocks) */
#define HV_NEAR_N 16        /* rays over the near stretch */
#define HV_FAR_N 8          /* rays over the rest */
#define HV_PLAN_PAD 0.05f   /* metres over its hover height it plans to clear a rise by (it leans and rolls a little) */
#define HV_PLAN_ACC 0.55f   /* the share of its 0.95 g climb push the plan counts on: the rest is margin */
#define HV_AIR 1.0f         /* metres over its hover height its cushion starts to lose hold of the ground, and as many more it has none */
#define HV_LEVEL 0.2f       /* metres over its hover height a long hull's cushion starts to lose its hold on roll and pitch (HvLevels) */
#define HV_LEVEL_GONE 0.3f  /* and as many more it has none */
#define HV_WALL_M 1.0f      /* metres of its way over which a rise of more than ground.step_up is a wall (HvWalled) */
#define HV_WALL_N 8
#define HV_ENDS 0.85f       /* of ground.reach: where a hull with hover.half_width reads the ground under bow and stern */
#define HV_SKIP 0.5f        /* metres: ray hits nearer its root are its own parts or crew */
#define HV_REST 1.2f        /* metres more, set down: a 35 degree slope rises 1.05 m to the point HvTargetUp reads ahead */
#define HV_DIP 0.25f        /* metres more, not held yet */
/* Seconds: the game's physics (exe 0x79EB10) takes at most 3 steps of 1/60 s a frame and drops the rest of a longer
 * one. A push for the whole frame would outweigh the gravity of those steps, and the craft would climb. */
#define HV_STEP_MOST 0.05f
#define HV_RIGHT_MOST 3.7f  /* 2 x its damping x dt + its stiffness x dt^2: at 4 an update overshoots by all it corrected */
#define HV_EXE_ACTORS 0x27CD910u /* helldivers2.exe: the actor table, whose +0xC0 must hold ActorAddImpulse */
#define HV_EXE_WORLDS 0x27BA8A8u /* the physics worlds, 0xB0 apart: a world's vtable +0x70 gives a body by its id */

typedef void (*HvImpulseFn)(uint32_t actor, const float* impulse, const float* point);
typedef void (*HvAngularFn)(uint32_t actor, const float* impulse);
typedef void (*HvVelocityFn)(uint32_t actor, float* linear, float* angular);
typedef uint64_t (*HvActorsFn)(uint32_t unit, uint32_t mask, uint64_t* out);
typedef uint8_t (*HvResolvesFn)(uint32_t actor);
typedef uint32_t (*HvUnitFn)(uint32_t actor);
typedef const uint8_t* (*HvRecordFn)(uint32_t actor);
typedef const uint8_t* (*HvBodyFn)(void* world, uint32_t body);
typedef void (*HvMotionFn)(void* manager, float dt);

static HvImpulseFn g_hvImpulse;
static HvAngularFn g_hvAngular;
static HvVelocityFn g_hvVelocity;
static HvActorsFn g_hvActors;
static HvResolvesFn g_hvResolves;
static HvUnitFn g_hvUnit;
static HvRecordFn g_hvRecord;
static HvMotionFn g_hvMotionNext;
static int g_hvState; /* 0 not asked yet, 1 ready, -1 off */
static volatile LONG g_hvHooked;

/* Every push HellForge gives a mover's body, newton seconds: crash damage must tell them from an impact (movers_crash.c). */
static void HvPush(MvUnit* m, const float push[3], const float* at)
{
    for (int k = 0; k < 3; k++) m->crash.push[k] += push[k];
    g_hvImpulse(m->body, push, at);
}

/* Every physics call, once the game is loaded: 1 when all read as reviewed and the actor table holds the impulse. */
static int HvReady(void)
{
    if (g_hvState) return g_hvState > 0;
    const uintptr_t exe = (uintptr_t)GetModuleHandleW(NULL);
    g_hvImpulse = (HvImpulseFn)ApiFunction(&g_mvMod, "ActorAddImpulse");
    g_hvAngular = (HvAngularFn)ApiFunction(&g_mvMod, "ActorAddAngularImpulse");
    g_hvVelocity = (HvVelocityFn)ApiFunction(&g_mvMod, "ActorVelocity");
    g_hvActors = (HvActorsFn)ApiFunction(&g_mvMod, "UnitActors");
    g_hvResolves = (HvResolvesFn)ApiFunction(&g_mvMod, "ActorResolves");
    g_hvUnit = (HvUnitFn)ApiFunction(&g_mvMod, "ActorUnit");
    g_hvRecord = (HvRecordFn)ApiFunction(&g_mvMod, "ActorRecord");
    uintptr_t slot = 0;
    const int table = EvpPtr(exe + HV_EXE_ACTORS + 0xC0, &slot) && slot == (uintptr_t)g_hvImpulse;
    g_hvState = g_hvImpulse && g_hvAngular && g_hvVelocity && g_hvActors && g_hvResolves && g_hvUnit && g_hvRecord && table ? 1 : -1;
    Note(g_hvState <= 0 ? "movers: hover off; the physics calls are not the reviewed ones" : g_mvWater ? "movers: hover on, over water too"
        : "movers: hover on, but blind to water (WaterHeight is not the reviewed code)");
    return g_hvState > 0;
}

/* An actor's hknp body, or NULL. */
static const uint8_t* HvBodyAt(uint32_t actor)
{
    const uintptr_t exe = (uintptr_t)GetModuleHandleW(NULL);
    const uint8_t* rec = g_hvRecord(actor);
    uintptr_t world, vtable, fn;
    uint32_t id;
    if (rec == NULL || SafeRead((uintptr_t)rec + 0x14, &id, 4) || !EvpPtr(exe + HV_EXE_WORLDS + 0xB0u * (actor >> 30), &world) ||
        !EvpPtr(world, &vtable) || !EvpPtr(vtable + 0x70, &fn) || fn < exe)
        return NULL;
    return ((HvBodyFn)fn)((void*)world, id);
}

/* The hknp body flags of an actor's body, or -1. */
static int64_t HvBodyFlags(uint32_t actor)
{
    const uint8_t* body = HvBodyAt(actor);
    uint32_t flags;
    return body == NULL || SafeRead((uintptr_t)body + 0x44, &flags, 4) ? -1 : (int64_t)flags;
}

/* The engine's kind of actor, in its handle's bits 28-29: 0 static, 1 keyframed, 2 dynamic, 3 ragdoll. ActorAddImpulse
 * drops a push on any handle without this bit. A keyframed body follows its joint, though hknp flags it as dynamic too. */
#define HV_ACTOR_SIMULATED 0x20000000u

/* The chassis: the unit's own simulated actor whose body takes impulses (hknp flags bit 1). 0 when it has none. */
static uint32_t HvBodyOf(uint32_t unit)
{
    uint64_t out[12] = {0};
    uint32_t count = 0;
    if (g_hvActors(unit, 1, out) == 0xFFFFFFFFull || !out[0]) return 0;
    memcpy(&count, (const uint8_t*)out + 0x38, 4);
    for (uint32_t k = 0; k < count && k < 64; k++)
    {
        uint32_t a;
        if (SafeRead((uintptr_t)out[0] + 4u * k, &a, 4) || a == 0xFFFFFFFFu || !(a & HV_ACTOR_SIMULATED)) continue;
        if (!g_hvResolves(a) || g_hvUnit(a) != unit) continue;
        const int64_t f = HvBodyFlags(a);
        if (f >= 0 && (f & 2)) return a;
    }
    return 0;
}

static uint32_t HvChassis(const MvUnit* m) { return HvBodyOf(m->unit); }

#include "movers_hull.c" /* a hull keeps its file's contact material (HvBodyAt, HvReady) */
#include "movers_deck.c" /* SDK 107: decks of moving vehicles, a surface like the ground (HvBodyOf, HvPush) */

#define HV_PASS_SLOTS 8
#define HV_PASS_MS 2000u /* a unit's verdict holds this long */
static struct { uint32_t unit; int pass; uint64_t at; } g_hvPass[HV_PASS_SLOTS];

/* Whether a ray down passes a unit it hits: 1 for a character (its crew, a Helldiver or an enemy under it: an entity
 * with a faction, or an enemy by its type), 0 for a thing it can rest on (the level's own units, a container, a crate:
 * no faction, or no health record at all).
 * Run 9 (4 Dec): the Eagle sat on a container's roof while the ray, passing every unit, read the terrain 3.2 m down.
 * It never knew it had landed. When the factions don't read, every unit passes, as before. */
static int HvCharacter(uint32_t unit)
{
    if (g_mvFromHandle && g_mvFromHandle(unit) == NULL) return 1;        /* just removed: UnitLevel would read it unchecked */
    if (g_mvFromHandle && g_mvLevel && g_mvLevel(unit) != NULL) return 0; /* the level's own (MvSolid) */
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    WcScan sc;
    if (!game || !WcScanOf(game, &sc) || !sc.factionsOk) return 1;
    for (uint32_t i = 0; i < sc.live; i++)
    {
        uintptr_t descriptor;
        uint8_t d[16];
        uint32_t entity, at;
        uint64_t resource;
        if (!EvpPtr(sc.descriptors + (uintptr_t)i * 8, &descriptor) || SafeRead(descriptor, d, sizeof d)) continue;
        memcpy(&at, d + 12, 4);
        if (at != unit) continue;
        memcpy(&resource, d, 8); memcpy(&entity, d + 8, 4);
        return WcFaction(&sc, entity) != 0 || ActEnemy(resource); /* WsSide's test: a side, or an enemy by its type */
    }
    return 0; /* no health record: a prop */
}

/* HvCharacter, its verdict kept per unit for HV_PASS_MS (a ray down hits the same few units every update). */
static int HvPasses(uint32_t unit)
{
    const uint64_t now = GetTickCount64();
    int slot = 0;
    for (int i = 0; i < HV_PASS_SLOTS; i++)
    {
        if (g_hvPass[i].unit == unit && now - g_hvPass[i].at < HV_PASS_MS) return g_hvPass[i].pass;
        if (g_hvPass[i].at < g_hvPass[slot].at) slot = i;
    }
    int pass = HvCharacter(unit);
    g_hvPass[slot].unit = unit; g_hvPass[slot].pass = pass; g_hvPass[slot].at = now;
    return pass;
}

/* The first thing a ray down from `from` can rest on: the ground, a static object or a unit HvPasses doesn't pass
 * (how->ignore[0] holds the craft itself; up to 3 passed units fill the rest). 1 with *z its height. */
static int HvFirstSurface(HfSight* how, const float from[3], const float to[3], float* z)
{
    for (int k = 1; k <= 4; k++)
    {
        HfSightHit hit;
        memset(&hit, 0, sizeof hit);
        if (ApiLineOfSight(&g_mvMod, from, to, how, &hit) != HF_SIGHT_BLOCKED || !isfinite(hit.position[2])) return 0;
        if (hit.unit == 0 || !HvPasses(hit.unit)) { *z = hit.position[2]; return 1; }
        if (k < 4) how->ignore[k] = hit.unit;
    }
    return 0;
}

/* Metres over its root its rays down start: HV_SKIP, whose skipped stretch ends at the root. Set down (movers_rest.c)
 * its root is at the ground or a little in it, and the slope beside it is higher: then HV_REST more. One that can set
 * down may stand so before HellForge has hold of it (its host just left): HV_DIP more. */
static float HvEye(const MvUnit* m)
{
    if (m->engaged) return HV_SKIP + HV_REST * m->down;
    return HV_SKIP + (m->def && g_mvDefs[m->def - 1].def.rest_height > 0 ? HV_DIP : 0);
}

/* The surface under p: the ground (rays pass characters, its crew among them, not props), a deck or the water over it, the
 * highest. -1e9 none.
 * SDK 64: the ray starts HV_SKIP over p, so its skipped stretch ends at p itself: from p it skipped ground nearer than
 * HV_SKIP, and a craft resting lower than that on its wheels (the AH-4 Eagle's root sits 0.46 m up) read no ground at
 * rest, only the water far under it. It took itself for flying, kept its blades pitched and floated ~0.85 m up. */
static float HvSurface(MvUnit* m, const float p[3], float reach)
{
    HfSight how = {sizeof how, {m->unit, 0, 0, 0}, HV_SKIP, 0};
    const float from[3] = {p[0], p[1], p[2] + HvEye(m)}, to[3] = {p[0], p[1], p[2] - reach};
    float ground = -1e9f;
    HvFirstSurface(&how, from, to, &ground);
    ground = fmaxf(ground, DkSurface(m, p[0], p[1], p[2] + DK_UNDER));
    const float w = MvWaterAt(p[0], p[1], p[2]);
    const int wet = w > -499.0f && w < p[2] + 3.0f && w > ground; /* a craft sunk under the surface still floats up */
    m->waterDepth = wet ? (ground > -1e8f ? w - ground : reach) : 0;
    return wet ? w : ground;
}

/* mover_thrust: the share of a hover's fans or a boat's engines it still has (a helicopter's is its rotor's: FlHeliHeave). */
static float HvFansLeft(const MvUnit* m, const MvConf* d) { return d->mode == HF_MOVE_HOVER || MvVessel(d->mode) ? 1.0f - m->flThrustCut : 1.0f; }

/* The horizontal push it wants, m/s2: thrust or brake along its level heading, or a mod's push; drag on top. */
static void HvDrive(MvUnit* m, const MvDef* def, const float fl[2], const float v[3], float dt, float a[2], float* yawRate)
{
    const MvConf* d = &def->def;
    m->holding = 0;
    const float vf = v[0] * fl[0] + v[1] * fl[1], side = -fl[1] * v[0] + fl[0] * v[1], vh = sqrtf(v[0] * v[0] + v[1] * v[1]);
    float push = 0, sidePush = 0;
    a[0] = a[1] = 0;
    if (d->drive != NULL)
    {
        const HfMoverPush p = MvPush(m, def, dt);
        push = p.forward; sidePush = p.side;
        *yawRate = p.turn;
    }
    else
    {
        const float t = m->throttle, top = MvTop(m, d, dt), share = MvShare(m), back = d->reverse_speed * share;
        /* rudders in the fans' wash turn it slower at speed than puff ports on the spot */
        const float pace = fminf(fabsf(vf) / d->speed, 1.0f);
        *yawRate = m->steer * MvRate(d, vf) * (1.0f + (d->turn_rate_top / d->turn_rate - 1.0f) * pace);
        sidePush = m->strafe * d->hover.side_drag * d->strafe_speed * share; /* the side drag tops a full strafe out at strafe_speed */
        if ((t * vf < 0 && (fabsf(vf) > 0.3f || d->reverse_speed <= 0)) || (fabsf(t) < 0.05f && fabsf(m->strafe) < 0.05f && vh < 1.5f) || (m->lost > 0 && !MvFlier(d->mode)))
        {   /* braking (or holding still): against the whole horizontal speed, no further than to a stop */
            m->holding = 1;
            const float b = vh > 1e-3f ? fminf(d->brake, vh / dt) / vh : 0;
            a[0] = -b * v[0]; a[1] = -b * v[1];
        }
        else if (t > 0) push = t * d->acceleration * (top * top) / (d->speed * d->speed); /* a boost: the fans push harder */
        else push = t * d->acceleration * (back * back) / (d->speed * d->speed); /* top speed backward is reverse_speed */
        push *= HvFansLeft(m, d);
        sidePush *= HvFansLeft(m, d);
    }
    const float cd = d->acceleration / (d->speed * d->speed); /* quadratic air drag: full thrust tops out at speed */
    const float cap = d->side_grip * MV_G; /* a skirt's friction is capped; past it, it slides */
    const float grip = cap > 0 ? MvClamp(d->hover.side_drag * side, -cap, cap) : d->hover.side_drag * side;
    a[0] += push * fl[0] - sidePush * fl[1] - cd * vh * v[0] + grip * fl[1];
    a[1] += push * fl[1] + sidePush * fl[0] - cd * vh * v[1] - grip * fl[0];
}

static float HvGroundAt(const MvUnit* m, float x, float y, float z, float fallback);
static void SlCarry(MvUnit* m, const float w[16], const float v[3], const float om[3], float mass, float dt); /* movers_sling.c */
static int MvCarried(uint32_t entity); /* movers_land.c */
static uint32_t* SeatsMask(uint32_t entity);                         /* movers_seats.c */
static uint32_t SeatsTaken(uint32_t entity, uint64_t resource); /* movers_seats.c */

#include "movers_rest.c" /* SDK 92: it sets down when nobody drives it (HvWant) */

/* A hover on land plans its climb over the path ahead. Its spring holds only the gap under its root and pushes at most
 * 0.95 g, so a 3 m bank at speed needs its climb begun about 2 s out. It reads the ground under its body, near rays in
 * three lanes across its reach (rocks), far rays to HV_PLAN_S, and rises it saw earlier that are not yet behind it.
 * Each asks for a vertical speed, counting on HV_PLAN_ACC of its push: ground dz higher, met by its front in t s, asks
 * (dz - a t^2 / 2) / t; ground lower asks the sink it can still stop from, -sqrt(2 a |dz|). The fastest is climbWant;
 * on that limit climbPush = a, so HvControl follows the planned curve instead of lagging behind it. */
typedef struct HvPath { MvUnit* m; const MvConf* d; const float* p; float ux, uy, vh, acc, best, bestDz, along, side; } HvPath;

/* How far its body reaches along its way and to the side of it: ground.reach all round, or with hover.half_width (SDK 94)
 * a box of that half width and reach's half length, by its heading. A long hull passes between rocks then. */
static void HvSpan(HvPath* h)
{
    const float half = h->d->half_width, reach = h->d->reach;
    h->along = h->side = reach;
    if (half <= 0) return;
    const float c = fabsf(h->uy * cosf(h->m->yaw) - h->ux * sinf(h->m->yaw)), s = sqrtf(fmaxf(1.0f - c * c, 0));
    h->along = c * reach + s * half; h->side = s * reach + c * half;
}

/* 1 when the way over the ground from its root to (gx, gy) meets a wall: more than ground.step_up up within HV_WALL_M. A
 * hull with hover.half_width doesn't climb for what lies behind one: a high rock stops it. Read back from the point, at
 * most HV_WALL_N steps. */
static int HvWalled(const MvUnit* m, const MvConf* d, const float p[3], float gx, float gy, float gz)
{
    const float dx = p[0] - gx, dy = p[1] - gy, l = sqrtf(dx * dx + dy * dy), here = p[2] - m->height;
    if (d->half_width <= 0 || gz - here <= d->step_up) return 0;
    float over = gz;
    for (int k = 1; k <= HV_WALL_N && l > 1e-3f; k++)
    {
        const float x = k * HV_WALL_M, at = fminf(x / l, 1.0f);
        const float z = at < 1.0f ? HvGroundAt(m, gx + dx * at, gy + dy * at, p[2] + HV_LOOK_MAX, here) : here;
        if (over - z > d->step_up) return 1;
        if (at >= 1.0f) return 0;
        over = z;
    }
    return 0;
}

/* Ground (gx, gy, gz) on its path: its vertical speed ask, kept when it is the fastest so far. */
static void HvPlanVz(HvPath* h, float gx, float gy, float gz)
{
    const float rx = gx - h->p[0], ry = gy - h->p[1], x = rx * h->ux + ry * h->uy, side = fabsf(rx * h->uy - ry * h->ux);
    if (x < -h->along - 0.1f || side > h->side + 0.1f) return;
    const float dz = gz + HvWant(h->m, h->d) - h->p[2], t = fmaxf(x - h->along, 0.0f) / h->vh, fall = 0.5f * h->acc * t * t;
    const float vz = dz > 0.02f ? (dz + HV_PLAN_PAD - fall) / fmaxf(t, 0.05f)   /* a rise: a little over it */
                   : dz > 0 ? (dz - fall) / fmaxf(t, 0.05f) : -sqrtf(2.0f * h->acc * -dz);
    /* no faster than it can stop at the rise's top, plus half its speed for a bank taken fast: a 4 m rock under its bow
     * threw it 17 m up from a standstill (run 141). A long hull takes a step it can ride over without that hurry */
    const int bank = t > 0 && (h->d->half_width <= 0 || gz - (h->p[2] - h->m->height) > h->d->step_up);
    const float ask = dz <= 0 ? vz : fminf(vz, sqrtf(1.2f * h->acc * (dz + HV_PLAN_PAD)) + (bank ? 0.5f * h->vh : 0));
    if (ask > h->best) { h->best = ask; h->bestDz = dz; }
}

/* One ray of its path, x ahead and `side` across. 0 when a wall stands there: it stops there, so nothing beyond counts. */
static int HvPlanRay(HvPath* h, float surface, float x, float side)
{
    const float gx = h->p[0] + h->ux * x + h->uy * side, gy = h->p[1] + h->uy * x - h->ux * side;
    const float g = HvGroundAt(h->m, gx, gy, h->p[2] + HV_LOOK_MAX, -1e9f);
    if (g < -1e8f) return 1;
    if (HvWalled(h->m, h->d, h->p, gx, gy, g)) return x <= 0;
    HvPlanVz(h, gx, gy, g);
    if (x <= 0 || g <= surface + 0.05f) return 1;
    float* s = h->m->planSeen[h->m->planNext++ % 24];   /* a rise: kept, so a rock between later rays still counts */
    s[0] = gx; s[1] = gy; s[2] = g; s[3] = 1;
    return 1;
}

/* The path's rays: k -2 .. 0 under its body back to reach behind its root, then near (three lanes in turn) and far. */
static void HvPlanRays(HvPath* h, float surface)
{
    const float nearEnd = h->along + h->vh * HV_NEAR_S, end = fminf(h->along + h->vh * HV_PLAN_S, HV_PLAN_MAX);
    const int last = end > nearEnd ? HV_NEAR_N + HV_FAR_N : HV_NEAR_N;
    for (int k = -2; k <= last; k++)
    {
        const float x = k <= 0 ? 0.5f * k * h->along : k <= HV_NEAR_N ? nearEnd * k / HV_NEAR_N : nearEnd + (end - nearEnd) * (k - HV_NEAR_N) / HV_FAR_N;
        if (!HvPlanRay(h, surface, x, k <= HV_NEAR_N ? (float)((k + 3) % 3 - 1) * 0.9f * h->side : 0.0f)) return;
    }
}

/* Rises seen on earlier updates, until they are behind it. */
static void HvPlanSeen(HvPath* h)
{
    for (int i = 0; i < 24; i++)
    {
        float* s = h->m->planSeen[i];
        if (s[3] == 0) continue;
        if ((s[0] - h->p[0]) * h->ux + (s[1] - h->p[1]) * h->uy < -h->along - 0.1f) s[3] = 0;
        else HvPlanVz(h, s[0], s[1], s[2]);
    }
}

static void HvPlan(MvUnit* m, const MvDef* def, const float p[3], const float v[3], float surface)
{
    const MvConf* d = &def->def;
    m->climbWant = -1e9f; m->climbPush = 0;
    const float vh = sqrtf(v[0] * v[0] + v[1] * v[1]);
    if (!m->engaged || m->lost > 0 || m->waterDepth > 0 || MvFlier(d->mode) || vh < 1.0f) { memset(m->planSeen, 0, sizeof m->planSeen); return; }
    HvPath h = {m, d, p, v[0] / vh, v[1] / vh, vh, HV_PLAN_ACC * 0.95f * MV_G, -1e9f, 0, 0, 0};
    HvSpan(&h);
    const float under = surface + HvWant(m, d) - p[2];   /* the ground under it now: only how fast it may sink */
    if (under <= 0) { h.best = -sqrtf(2.0f * h.acc * -under); h.bestDz = under; }
    HvPlanRays(&h, surface);
    HvPlanSeen(&h);
    m->climbWant = h.best;
    /* on that limit (a climb, or a sink it must stop) it needs the push the plan counted on, not only the speed */
    if (fabsf(h.bestDz) > 0.05f && h.best > v[2] - 0.3f) m->climbPush = h.acc;
}

/* Its gap over the surface, and whether it hovers: it takes hold once the surface is close, lets go when it is lost. */
static float HvGap(MvUnit* m, const MvDef* def, const float p[3], const float v[3], float dt)
{
    const float surface = HvSurface(m, p, HV_REACH);
    const int good = surface > -1e8f && p[2] - surface > -3.0f && p[2] - surface < HV_REACH;
    if (good) m->lastSurface = surface;
    /* deep water it can't read, or a drop: it holds over the last surface it saw rather than falling in */
    float gap = p[2] - (good || !m->engaged ? surface : m->lastSurface);
    m->height = good ? gap : 0;
    m->lost = good ? 0 : m->lost + dt;
    HvPlan(m, def, p, v, good ? surface : m->lastSurface);
    if (!m->engaged && good && gap < HV_ENGAGE * def->def.hover.height)
    {
        m->targetHeight = def->def.hover.height;
        m->engaged = 1;
        ApiLog(def->mod, "mover: unit %u: %s %.2f m under it: it hovers", m->entity, m->waterDepth > 0 ? "water" : "ground", (double)gap);
    }
    RsLift(m, &def->def, dt);
    if (m->engaged && m->lost > 0 && m->lost <= dt) ApiLog(def->mod, "mover: unit %u: no surface in reach: it holds its height and stops", m->entity);
    if (m->engaged && m->lost > HV_LOST_S) { m->engaged = 0; ApiLog(def->mod, "mover: unit %u: no surface in reach for %.0f s: it lets go", m->entity, (double)HV_LOST_S); }
    return gap;
}

/* The ground's height under (x, y), a prop's roof (HvFirstSurface) or a deck included, or `fallback`. */
static float HvGroundAt(const MvUnit* m, float x, float y, float z, float fallback)
{
    HfSight how = {sizeof how, {m->unit, 0, 0, 0}, HV_SKIP, 0};
    const float from[3] = {x, y, z}, to[3] = {x, y, z - HV_REACH};
    const float deck = DkSurface(m, x, y, z);
    float top;
    if (!HvFirstSurface(&how, from, to, &top)) return deck > z - HV_REACH ? deck : fallback;
    return fmaxf(top, deck);
}

/* The ground `at` metres along `dir` from its root, for its lean: what stands behind a wall doesn't tilt it. */
static float HvUnderEnd(const MvUnit* m, const MvConf* d, const float p[3], const float dir[3], float at)
{
    const float x = p[0] + dir[0] * at, y = p[1] + dir[1] * at, here = p[2] - m->height, z = HvGroundAt(m, x, y, p[2] + HV_LOOK_MAX, here);
    return HvWalled(m, d, p, x, y, z) ? here : z;
}

/* The ground's rise per metre ahead and to the right of it. With hover.half_width from under its bow, stern and sides, as a
 * long hull lies over rocks; else from 1.5 m ahead and 1 m to the right. */
static void HvSlopes(const MvUnit* m, const MvConf* d, const float* w, float rise[2])
{
    const float* r = w, * f = w + 4, * p = w + 12, here = p[2] - m->height, half = d->half_width;
    if (half <= 0)
    {
        const float z = p[2] + HvEye(m);
        rise[0] = (HvGroundAt(m, p[0] + f[0] * 1.5f, p[1] + f[1] * 1.5f, z, here) - here) / 1.5f;
        rise[1] = HvGroundAt(m, p[0] + r[0], p[1] + r[1], z, here) - here;
        return;
    }
    const float a = HV_ENDS * d->reach;
    rise[0] = (HvUnderEnd(m, d, p, f, a) - HvUnderEnd(m, d, p, f, -a)) / (2 * a);
    rise[1] = (HvUnderEnd(m, d, p, r, half) - HvUnderEnd(m, d, p, r, -half)) / (2 * half);
}

/* The up it rights itself to: the world's, or with a tilt_limit the ground's under it (water is level), at most
 * tilt_limit from the world's. */
static void HvTargetUp(const MvUnit* m, const MvConf* d, const float* w, float n[3])
{
    n[0] = n[1] = 0; n[2] = 1;
    if (DkOn(m, d)) { memcpy(n, m->deck.up, 3 * sizeof *n); return; }
    if (d->tilt_limit <= 0 || m->waterDepth > 0) return;
    const float* r = w, * f = w + 4;
    float rise[2];
    HvSlopes(m, d, w, rise);
    const float sf = rise[0], sr = rise[1];
    const float lim = tanf(d->tilt_limit * MV_DEG), gf = MvClamp(sf, -lim, lim), gr = MvClamp(sr, -lim, lim);
    /* the normal of a plane rising gf along f and gr along r (both level-projected) */
    n[0] = -(gf * f[0] + gr * r[0]); n[1] = -(gf * f[1] + gr * r[1]);
    const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + 1);
    n[0] /= l; n[1] /= l; n[2] = 1 / l;
}

/* How much of its righting it has, 0 .. 1. A long hull's cushion levels it only near the ground: held level up there, one
 * hung for 12 s by its bow on a boulder with its stern 3 m up (run 162). Without it the hull tips off the rock. */
static float HvLevels(const MvUnit* m, const MvConf* d)
{
    if (m->vented) return 0;
    return d->half_width > 0 ? MvClamp(1.0f - (m->height - d->hover.height - HV_LEVEL) / HV_LEVEL_GONE, 0, 1) : 1.0f;
}

/* Righting toward `n` about roll and pitch (up x n), harder past tilt_limit; yaw toward the wanted rate in 0.4 s. The
 * spin it asks for becomes torque through its body's inertia: SDK 61's unit_inertia (its physics data's, x mass) about
 * its own axes, else the FRV's tuning (roll and pitch 0.9, yaw 1, m2 per kg). A flier's chassis is its own: the A-1
 * Wren's yaw is 4.2, the LH-1 Bee's 0.37, the AH-4 Eagle's 21. Pushed with the FRV's, a heavy one turned 21 x slow;
 * guessed from its spin instead (a measurement the game's spin damping skews by 100 x), a light one shook apart. */
static void HvAttitude(MvUnit* m, const MvConf* d, const float* w, const float om[3], const float n[3], float yawRate, float dt)
{
    const float* up = w + 8;
    const float wn = MV_TAU * d->hover.stiffness, zeta = fminf(d->hover.damping + 0.1f, 2.0f);
    const float past = up[2] < cosf((d->tilt_limit > 0 ? d->tilt_limit : 30.0f) * MV_DEG) ? 3.0f : 1.0f;
    /* in long updates a stiff one would overshoot more each time and flip (a 3 Hz one under 23 FPS): it rights softer */
    const float full = 4 * zeta * wn * dt + wn * wn * past * dt * dt, soft = full > HV_RIGHT_MOST ? HV_RIGHT_MOST / full : 1.0f;
    const float k = soft * wn * wn * past;
    const float ex = up[1] * n[2] - up[2] * n[1], ey = up[2] * n[0] - up[0] * n[2];
    const float c = soft * 2 * zeta * wn, mass = d->hover.mass;
    /* the spin change wanted this update, rad/s, world frame */
    const float r = m->vented ? 0.0f : 1.0f; /* a vented cushion rights nothing */
    const float hold = k * HvLevels(m, d);
    const float a[3] = {r * (hold * ex - c * om[0]) * dt, r * (hold * ey - c * om[1]) * dt, (yawRate - om[2]) / 0.4f * dt};
    float t[3];
    if (d->unit_inertia[0] > 0 || d->unit_inertia[1] > 0 || d->unit_inertia[2] > 0)
    {
        /* body axes: right (pitch), forward (roll), up (yaw); I = sum of axis x axis x its inertia */
        const float* ax[3] = {w, w + 4, w + 8};
        const float in[3] = {d->unit_inertia[2] > 0 ? d->unit_inertia[2] : 1.0f, d->unit_inertia[1] > 0 ? d->unit_inertia[1] : 0.8f,
                             d->unit_inertia[0] > 0 ? d->unit_inertia[0] : 1.0f};
        t[0] = t[1] = t[2] = 0;
        for (int i = 0; i < 3; i++)
        {
            const float* e = ax[i];
            const float s = (e[0] * a[0] + e[1] * a[1] + e[2] * a[2]) * in[i] * mass;
            t[0] += e[0] * s; t[1] += e[1] * s; t[2] += e[2] * s;
        }
    }
    else { t[0] = 0.9f * mass * a[0]; t[1] = 0.9f * mass * a[1]; t[2] = mass * a[2]; }
    g_hvAngular(m->body, t);
    m->pitch = asinf(MvClamp(w[6], -1, 1));
    m->roll = asinf(MvClamp(-w[2], -1, 1));
}

/* Its root's world pose (w), its body's speeds, and m's position and heading from them: 0 when the pose can't be read. */
static int HvRead(MvUnit* m, float w[16], float v[3], float om[3])
{
    if (!ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12])) return 0;
    g_hvVelocity(m->body, v, om);
    memcpy(m->pos, w + 12, 12);
    m->vz = v[2]; /* every body mode's mover_state vertical_speed, not a flier's only */
    m->yaw = atan2f(-w[4], w[5]);
    return 1;
}

/* SDK 59: a skirted cushion (vent_tilt) vents once its hull tilts that far off the up it rights toward. */
static void HvVent(MvUnit* m, const MvDef* def, const float up[3], const float n[3])
{
    const float lim = def->def.vent_tilt;
    const uint32_t vent = lim > 0 && up[0] * n[0] + up[1] * n[1] + up[2] * n[2] < cosf(lim * MV_DEG);
    if (vent != m->vented) ApiLog(def->mod, vent ? "mover: unit %u tilts past vent_tilt: its cushion vents" : "mover: unit %u is back on its cushion", m->entity);
    m->vented = vent;
}

/* The cushion's push, m/s2 (az: up, the weight its data leaves plus the height spring). A skirt carries the weight
 * square to its hull, so on a slope it drifts downhill unless its brake, the skirt set down, holds it. The spring's push
 * past the weight is straight up: tilted with the hull, the extra push a climb asks for would push it back down the
 * slope harder than its fans push it up (a 10 deg rise held it at full throttle). */
static void HvCushion(const MvUnit* m, const MvConf* d, const float up[3], float az, float c[3])
{
    c[0] = c[1] = 0; c[2] = m->vented ? 0.0f : az;
    if (d->vent_tilt <= 0 || m->vented) return;
    const float g = d->hover.carried * MV_G, weight = fminf(az + g, MV_G);
    for (int k = 0; k < 3; k++) c[k] = weight * up[k];
    c[2] += az + g - weight - g;
    const float h = sqrtf(c[0] * c[0] + c[1] * c[1]), keep = m->holding && h > 1e-4f ? fmaxf(h - d->brake, 0) / h : 1.0f;
    /* high over the ground its lift goes straight up: leaning there with the slope far under it pushed it back (run 141) */
    const float hold = MvClamp(1.0f - (m->height - d->hover.height - HV_AIR) / HV_AIR, 0, 1);
    c[0] *= keep * hold; c[1] *= keep * hold;
}

/* SDK 67, hover.nose_follow: the up it rights toward tips back by the view's pitch, about its level right axis, so the
 * nose and a gun fixed to it come up toward the crosshair's point. Its lift stays straight up: it doesn't climb. */
static void HvNoseFollow(const MvUnit* m, const float f[3], float n[3])
{
    const float l = sqrtf(f[0] * f[0] + f[1] * f[1]);
    if (m->viewPitch == 0 || l < 1e-3f) return;
    const float c = cosf(m->viewPitch), s = sinf(m->viewPitch);
    n[0] = c * n[0] - s * f[0] / l; n[1] = c * n[1] - s * f[1] / l; n[2] *= c;
    const float k = 1.0f / sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    n[0] *= k; n[1] *= k; n[2] *= k;
}

/* The hardest its lift lets it fall, m/s2: `over` metres over the height it wants. Far above it sinks, it doesn't dive; with
 * its fan off it falls. A long hull has no cushion up there: thrown up it falls back, to sink_max. Standing on a rock with its
 * driver on the throttle, its fans carry most of it, or it could never pull itself off. */
static float HvLeast(const MvUnit* m, const MvConf* d, float over, const float v[3])
{
    const int high = over > 1.0f, hull = d->half_width > 0;
    const int off = hull && fabsf(m->throttle) > 0.05f && v[0] * v[0] + v[1] * v[1] + v[2] * v[2] < 1;
    float low = high && !hull && v[2] <= 0 ? -0.15f : -0.55f;
    if (high && hull && v[2] > 0) low = -0.95f;
    if (off) low = -0.15f;
    return MV_G * fminf(low, -0.95f * m->down);
}

/* One update of a hover on the machine that simulates it, at the pose w and speeds v, om. */
static void HvStep(MvUnit* m, const MvDef* def, const float w[16], float v[3], float om[3], float dt)
{
    const MvConf* d = &def->def;
    DkEnter(m, def, w, v, om, dt);
    const float* f = w + 4, * p = w + 12;
    const float gap = HvGap(m, def, p, v, dt), mass = d->hover.mass;
    if (!m->engaged)
    {
        m->status = HF_MOVER_WAITING;
        if (v[2] > 0.5f) { const float j[3] = {0, 0, -0.3f * MV_G * mass * dt}; HvPush(m, j, NULL); } /* no drifting up */
        return;
    }
    m->status = HF_MOVER_MOVING;
    m->empty = RsEmpty(m, def);
    RsFan(m, d, gap, dt);
    RsLog(m, def);
    const float want = HvWant(m, d);
    float n[3];
    HvTargetUp(m, d, w, n);
    HvNoseFollow(m, w + 4, n);
    HvVent(m, def, w + 8, n);
    /* heave: the weight its data leaves, plus a spring-damper toward its height (hover.height, moved by lift; HvWant) */
    const float wn = MV_TAU * d->hover.stiffness;
    const float low = HvLeast(m, d, gap - want, v);
    float lift = MvClamp(wn * wn * (want - gap) - 2 * d->hover.damping * wn * (v[2] - RsAlong(m, p, v)), low, 0.95f * MV_G);
    const float up = d->hover.climb_max, down = d->hover.sink_max + m->down * RS_FALL;
    if (m->down <= 0 && m->climbWant > v[2] - 0.3f && (m->climbPush > 0 || m->climbWant > v[2])) /* HvPlan */
        lift = fmaxf(lift, MvClamp(m->climbPush + 2 * d->hover.damping * wn * (m->climbWant - v[2]), low, 0.95f * MV_G));
    if (v[2] > up) lift = fminf(lift, fmaxf(-2.0f * (v[2] - up), low));
    if (v[2] < -down) lift = fmaxf(lift, fminf(2.0f * (-down - v[2]), 0.95f * MV_G));
    SlCarry(m, w, v, om, mass, dt);
    const float az = (1.0f - d->hover.carried) * MV_G + lift + m->slung.pull; /* its cushion bears what hangs on it too */
    float fl[2] = {f[0], f[1]}, a[2] = {0, 0}, yawRate = 0;
    const float len = sqrtf(fl[0] * fl[0] + fl[1] * fl[1]);
    m->holding = 0;
    if (len > 1e-3f) { fl[0] /= len; fl[1] /= len; HvDrive(m, def, fl, v, dt, a, &yawRate); }
    float c[3];
    HvCushion(m, d, w + 8, az, c);
    a[0] += c[0]; a[1] += c[1];
    RsSkid(m, d, v, w[10], gap, dt, a);
    DkStay(m, d, p, v, dt, a, &yawRate);
    const float j[3] = {a[0] * mass * dt, a[1] * mass * dt, c[2] * mass * dt};
    HvPush(m, j, NULL);
    HvAttitude(m, d, w, om, n, yawRate, dt);
    m->speed = len > 1e-3f ? v[0] * fl[0] + v[1] * fl[1] : 0;
    m->turning = om[2];
    m->deck.speed = hypotf(v[0], v[1]);
}

#include "movers_fly.c" /* SDK 43: helicopters and planes (HvSurface, HvDrive, HvTargetUp, HvAttitude) */
#include "movers_boat.c" /* SDK 43: boats and submarines (HvGroundAt, HvDrive, HvAttitude) */

/* One update of a hover or a flier where it is simulated. */
static void HvControl(MvUnit* m, const MvDef* def, float dt)
{
    float w[16], v[3] = {0}, om[3] = {0};
    if (HvRead(m, w, v, om)) (MvFlier(def->def.mode) ? FlStep : HvStep)(m, def, w, v, om, dt);
}

/* Every 2 s for a minute from its start and from each change of driver, and while it is lost or over water. */
static void HvLog(MvUnit* m, const MvDef* def, float dt)
{
    if (m->logUntil <= 0 || m->driver != m->loggedDriver) { m->logUntil = (m->logUntil <= 0 ? def->def.start_delay : m->age) + 60; m->loggedDriver = m->driver; m->sinceLog = 2.0; }
    if ((m->sinceLog += dt) < 2.0 || (m->age > m->logUntil && m->lost <= 0 && m->waterDepth <= 0)) return;
    m->sinceLog = 0;
    /* where it is and how fast it climbs: a craft the game still carries (a Pelican's cargo) shows its path only here */
    ApiLog(def->mod, "mover: unit %u %s %s, %.2f m over %s (target %.2f, water query %.2f), speed %.1f, throttle %.2f, steer %.2f, driver %u, at %.1f %.1f %.1f, vz %.1f", m->entity, MvFlier(def->def.mode) ? "flight" : MvVessel(def->def.mode) ? "sail" : "hover",
        m->engaged ? "on" : "off", (double)m->height, m->waterDepth > 0 ? "water" : "ground", (double)HvWant(m, &def->def), (double)MvWaterAt(m->pos[0], m->pos[1], m->pos[2]),
        (double)m->speed, (double)m->throttle, (double)m->steer, m->driver, (double)m->pos[0], (double)m->pos[1], (double)m->pos[2], (double)m->vz);
}

static void MvReadPose(MvUnit* m, float dt); /* movers_sync.c */
static void SlFollow(MvUnit* m, float dt);   /* movers_sling.c (SDK 91) */
/* Another machine moves it: the engine's copy here. Its speed and heading, and a flier's thrust (SDK 56), are read from
 * how it moves, and its sounds follow them. */
static void HvCopy(MvUnit* m, const MvDef* def, float dt)
{
    const float vz = m->vz;
    MvReadPose(m, dt);
    SlFollow(m, dt);
    if (!MvVessel(def->def.mode)) DkCopy(m, &def->def, dt);
    m->status = HF_MOVER_REMOTE; m->engaged = 0; m->downRead = 0;
    m->throttle = m->lift = 0; m->driver = HF_DRIVER_NONE; /* left from when this machine moved it */
    if (m->arrive.phase && (m->arrive.away += dt) > FA_AWAY_S) m->arrive.phase = 0; /* its new machine lands it */
    if (MvFlier(def->def.mode)) { m->vz = vz; FlCopyClimb(m, dt); JtCopy(m, &def->def, dt); } /* it eases vz itself, for the thrust */
    MvSounds(m, &def->def.sounds);
}

static void HvUnitTick(MvUnit* m, const MvDef* def, float dt)
{
    if (!HvReady()) { m->status = HF_MOVER_WAITING; return; }
    if (ApiIsAuthority(NULL, m->entity) != 1) { HvCopy(m, def, dt); return; }
    if (!m->body || !g_hvResolves(m->body) || g_hvUnit(m->body) != m->unit)
    {
        m->body = HvChassis(m);
        if (!m->body)
        {
            if (!m->told++) ApiLog(def->mod, "mover: unit %u has no physics body that takes pushes: it can't hover", m->entity);
            m->status = HF_MOVER_WAITING; m->started = 0;
            return;
        }
        if (!m->started) ApiLog(def->mod, "mover: unit %u hovers by HellForge (chassis actor %08x)", m->entity, m->body);
        m->started = 1;
    }
    MvDriver(m, def, dt);
    const float moved = fminf(dt, HV_STEP_MOST);
    if (MvVessel(def->def.mode)) BtControl(m, def, moved);
    else HvControl(m, def, moved);
    MvSounds(m, &def->def.sounds);
    HvLog(m, def, dt);
}

/* The seated drivers' inputs, read where the game reads them (VehicleMotionManager +0x60, 16 B each: steer, throttle,
 * brake, then bytes +0xC shift up (Shift), +0xD shift down (Control), +0xE handbrake). The game's steer is positive to
 * the right. Under g_mvLock.
 * Gears (traced 5 Dec, game-code/VEHICLE-GEARS-TRACE.md): VehicleMotionUpdate moves the drive state's +0x618 lever
 * (0 R, 1 N, 2 D, 3 first, 4 second) one step per shift byte, and with the automatic gearbox setting on puts it in R for
 * a brake held at a stop and in D for a throttle held with no brake; in R it swaps throttle and brake. The driver's HUD
 * shows the lever (VehicleHudUpdate). A vehicle HellForge moves has no gearbox: HvNoGears keeps its lever in N and its
 * HUD hidden, and HellForge reads the held keys, so W is always forward and S always back. */
#define HV_LIFT_HOLD_S 30.0 /* the lift keys count for a craft whose seat drove it this recently: its driver is here */

/* Space up, Control down (Jan's keys), while the game's window has the keyboard. */
static float HvLiftKeys(void)
{
    DWORD process = 0;
    const HWND w = GetForegroundWindow();
    if (w == NULL || !GetWindowThreadProcessId(w, &process) || process != GetCurrentProcessId()) return 0;
    return ((GetAsyncKeyState(VK_SPACE) & 0x8000) ? 1.0f : 0.0f) - ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 1.0f : 0.0f);
}

/* A HellForge-moved vehicle: no gear changes, lever in N (no drive through the game's wheels, no engine braking), and
 * on the machine that moves it (authority) the game's engine gets no throttle, brake or steer either, so it neither
 * revs, shifts nor steers its wheels: HellForge has read them already. A client keeps its input, which the game sends
 * on to the host. Under g_mvLock. */
static void HvNoGears(uintptr_t input, uintptr_t leverAt, int moved)
{
    static const uint8_t kNone[4];
    const uint32_t neutral = 1;
    if (moved) memcpy((void*)input, kNone, 4), memcpy((void*)(input + 4), kNone, 4), memcpy((void*)(input + 8), kNone, 4);
    memcpy((void*)(input + 0xC), kNone, 3);
    memcpy((void*)leverAt, &neutral, 4);
}

/* One vehicle's record, input and lever. */
static int ViewSeat(MvUnit* m, const float in[3], float dt); /* movers_view.c (SDK 48) */
static int ViewLocalDriver(const MvUnit* m);                  /* movers_view.c */
static void ViewGearHud(void);                                /* movers_view.c */
static void WhSeat(MvUnit* m, uintptr_t input, const float raw[3]); /* movers_wheels.c (SDK 60) */
/* Held keys, not the game's lever: W forward, S back (a lever left in R once made W reverse too). */
static void HvSeatKeys(MvUnit* m, const float in[3])
{
    const float throttle = in[1] - in[2];
    m->seatThrottle = MvClamp(throttle, -1, 1);
    m->seatSteer = MvClamp(-in[0], -1, 1);
    /* On foot, Space is a jump: the lift keys count only while this Helldiver sits in its driver's seat. */
    m->seatLift = (m->seatAge < HV_LIFT_HOLD_S || (SeatsTaken(m->entity, g_mvDefs[m->def - 1].def.entity) & 1)) && ViewLocalDriver(m) ? HvLiftKeys() : 0;
    if (fabsf(throttle) > 0.02f || fabsf(in[0]) > 0.02f || m->seatLift != 0) m->seatAge = 0;
}

static void HvSeat(uintptr_t record, uintptr_t input, uintptr_t leverAt, float dt)
{
    uintptr_t r;
    uint32_t entity;
    float in[3];
    if (!EvpPtr(record, &r) || SafeRead(r + 8, &entity, 4)) return;
    MvUnit* m = MvUnitOf(entity);
    if (m == NULL || SafeRead(input, in, 12)) return;
    const uint32_t mode = g_mvDefs[m->def - 1].def.mode;
    if (mode == HF_MOVE_GAME) return; /* SDK 64: the game drives it */
    if (mode != HF_MOVE_WHEELS && ViewLocalDriver(m)) ViewGearHud(); /* its driver here sees no gear row */
    if (m->remote) { if (mode != HF_MOVE_WHEELS) HvNoGears(input, leverAt, 0); return; }
    if (!AiIn(in[0], -1.01f, 1.01f) || !AiIn(in[1], -0.01f, 1.01f) || !AiIn(in[2], -0.01f, 1.01f)) return;
    if (mode == HF_MOVE_WHEELS) { WhSeat(m, input, in); return; } /* SDK 60: the game reads them right after */
    HvNoGears(input, leverAt, !MvElsewhere(m)); /* a joiner's keys go on to the machine that moves it */
    if (!ViewSeat(m, in, dt)) HvSeatKeys(m, in); /* mouse_steer: its throttle lever and A/D, while this machine's Helldiver drives */
}

static void HvSeats(uintptr_t manager, float dt)
{
    uint32_t count;
    uintptr_t records, inputs, drive;
    if (SafeRead(manager + 0x34, &count, 4) || !EvpPtr(manager + 0x58, &records) || !EvpPtr(manager + 0x60, &inputs) || !EvpPtr(manager + 0x70, &drive))
        return;
    for (uint32_t i = 0; i < count && i < 4096; i++) HvSeat(records + 8u * i, inputs + 0x10u * i, drive + 0x670u * i + 0x618, dt);
}

static void HvMotionDetour(void* manager, float dt)
{
    HuStart();
    if (manager != NULL && TryAcquireSRWLockExclusive(&g_mvLock))
    {
        HvSeats((uintptr_t)manager, dt > 0 && dt < 0.25f ? dt : 1.0f / 60);
        ReleaseSRWLockExclusive(&g_mvLock);
    }
    g_hvMotionNext(manager, dt);
}

/* The first mover hooks the vehicles' motion update for their seats. After the mods' hooks: they read the driver's own
 * input, which HvNoGears clears, and the mover follows what they write. */
static void HvStart(void)
{
    if (InterlockedExchange(&g_hvHooked, 1)) return;
    if (ApiHookFunction(&g_mvMod, "VehicleMotionUpdate", (void*)HvMotionDetour, (void**)&g_hvMotionNext, HOOK_AFTER_MODS))
        Note("movers: vehicles can't be driven from their seats (VehicleMotionUpdate not hooked)");
}
