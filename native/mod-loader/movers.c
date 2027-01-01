/* SDK 35: movers (docs/modding/movers.md, hellforge_move.h). A walker's or driver's unit is moved by HellForge on the
 * host: its root node is teleported each update, inside the frame of the unit it is parented to (a hellpod), from a
 * throttle and a steer. The ground is found with rays (line_of_sight); movers_sync.c sends its pose to the other machines.
 * SDK 36's hover vehicles stay physics bodies, pushed by movers_hover.c where they are simulated.
 * Included by world_calls.c after ai_orders.c (AiDrivePoint, ApiAiObey). */

#define MV_DEFS 64    /* entities with a mover, all mods together; the tables with a row a mover follow it */
#define MV_UNITS 256
#define MV_KIT_SLOTS 8   /* fixed guns on one mover */
#define MV_GUN_SEATS (1 + HF_GUN_FALLBACK_SEATS) /* a fixed gun's seat and its fallbacks (SDK 53) */
#define MV_ZONE_SLOTS 24 /* damage zones on one mover: armour plates and rotors need more than guns do */
#define MV_INPUT_S 0.5     /* a mod's input holds this long */
#define MV_SOLID_S 0.5     /* how often the moving units near a mover are listed */
#define MV_NEAR_M 20.0f    /* how near: metres */
#define MV_LAND_S 0.5      /* a falling unit's landing samples: seconds apart, */
#define MV_LAND_M 0.25f    /* the most its root may move between two to count as landed, */
#define MV_LAND_MAX_S 60.0f /* and how long it waits before HellForge moves it anyway */
#include "movers_conf.h" /* SDK 62: MvConf, the flat config add_mover's HfMoverDef becomes */
#define MV_G 9.81f
#define MV_DEG 0.0174533f /* radians per degree */
#define MV_RAD 57.29578f  /* degrees per radian */
#define MV_TAU 6.2831853f /* one turn in radians */
#define MV_PI 3.14159265f
#define MV_SLOPE_BASE 0.5f /* metres: an incline is read over at least this, so a millimetre step reads no slope */
#define MV_SLOPE_RUN 2.0f  /* metres: the incline is averaged over this much travel; a shorter rise is a step */
#define MV_WATER_STATE 0x347CE48u /* game.dll: the water state WaterHeight takes (its +0x44 byte: the map has water) */
#define MV_GAME_LEVEL 0xAE288u    /* the Game's mission level, WaterHeight's third argument (mappings/globals.json) */

typedef void (*MvPosFn)(uint32_t unit, int32_t node, const float* position);
typedef void* (*MvLevelFn)(uint32_t unit);
typedef float (*MvWaterFn)(void* state, const float* position, void* level);

typedef struct MvDef { HfMod* mod; MvConf def; int ai; float arrive, slopeTan; uint32_t axles, asked, seats; int gone; struct MvDef* next; } MvDef; /* axles: HF_AXLE_ bits; asked: its mode;
 * gone: its mod was taken out; next, and next's closed seats: movers_live.c */

/* A mover's pose as the machine that moves it sends it to the others (movers_sync.c). */
typedef struct MvWire
{
    uint64_t resource;
    uint32_t entity, network; /* the sender's entity (its key) and network id (WC_NO_NETWORK: none) */
    uint8_t status, driver, driven, boosting;
    float pos[3], start[3], yaw, pitch, roll, speed, turning, grade, pad;
} MvWire;

/* How a mod set a unit down (SDK 96 entity_set_down). on: it still stands so. */
typedef struct MvSet { uint32_t on; float pose[16], balance[3], inertia[3]; } MvSet;

typedef struct MvUnit
{
    uint32_t entity, unit, def, started, status, driver;
    float pos[3], yaw, speed, turning, throttle, steer, par[4][3], parYaw, put[4];
    uint32_t written, reframed, undone, physics; /* physics: driven through its body, which undid HellForge's moves */
    double age, inputAge, sinceSolid, sinceTrace;
    uint32_t mobile[32], mobileCount, blockedLogged;
    uint32_t inside[4], insideCount; /* units it started inside (its hellpod): never a wall or ground to it */
    uint32_t podState, pod; float podWait; /* leaving that hellpod (movers_pod.c) */
    int feet;                             /* a walker whose feet find the ground (LgFeel): they pass whatever moves (LgMoves) */ 
    uint32_t lastHit; float lastHitZ; /* the last solid unit a ray stopped on (the blocked log names it) */
    float height, waterDepth, grade, climb, pitch, roll, side, strafe, lift, boost, boostLeft, targetHeight;
    uint32_t driven, boosting, wasMoving, wasBlocked, sounded;
    float engPower; uint64_t engAt; /* SDK 69: hf_engine_power as last set, and when (sound_keys.c) */
    float engEmpty; uint8_t engOurs, engTold, engAsked; /* seat empty s; HellForge started its engine; logged it; asked once this seating */
    /* hover (movers_hover.c) */
    uint32_t body, engaged, told, flParked; /* flParked: a heli on its gear, not driven since: blades stay flat */
    float lost, lastSurface, seatThrottle, seatSteer, seatLift;
    float climbWant;      /* a hover on land: the vertical speed its path ahead asks for now, m/s (HvPlan; -1e9 none) */
    float climbPush;      /* and the up push, m/s2, it counts on to keep to that path (0: none needed) */
    float planSeen[24][4]; /* raised ground HvPlan saw on its path (x, y, z, 1 while kept), until it is behind it */
    uint32_t planNext;
    float flWant, flIdle; /* a flier: the height it climbs toward, and how long nobody has flown it (movers_fly.c) */
    float flDatum;        /* a flier: the ground under it when it first sat down, where its altitude is 0 */
    float flAoa;          /* a plane: its wing's angle of attack, radians: the nose over the flight path (movers_fly.c) */
    float flPitch;        /* a helicopter: its blades' share of their pitch, 0 flat on its gear to 1 flying */
    float flThrustCut;    /* SDK 85 mover_thrust: the share of its def's thrust_max this craft has lost (0: all of it left) */
    float turnPushed;     /* rad/s its last push left it turning with (MvHeld; 0: none) */
    float flSpot[2];      /* the spot a helicopter on its gear, a hover set down or a parked walker keeps */
    float flLow;          /* a helicopter: seconds with its collective down within FL_REST of its gear */
    float pitchRate, rollRate; /* SDK 62: a walker's or driver's body tilt, settling to the ground (MvAlign) */
    uint32_t loggedDriver;
    double seatAge, sinceLog, logUntil;
    /* co-op (movers_sync.c): remote, another machine moves it and this is its copy; start, where it was first read */
    uint32_t remote, synced, peerEntity;
    uint64_t peerFrom;
    float start[3];
    double syncAge;
    MvWire sync;
    /* SDK 47 (movers_kit.c): its fixed guns and damage zones, by their slot on its mover */
    uint32_t seatsShut, seatsSeen; /* movers_seats.c: the free seats it closed, and every seat seen free */
    uint32_t kitInit, kitSeen, gunRounds[MV_KIT_SLOTS], gunBurst[MV_KIT_SLOTS], gunFiring[MV_KIT_SLOTS], gunSeated[MV_KIT_SLOTS];
    float gunWait[MV_KIT_SLOTS], znSink, znSpin, znSweep, znQuiet, znContact[MV_ZONE_SLOTS]; /* znSink, znSpin: m/s, rad/s a broken zone forces */
    uint8_t gunHeld[MV_KIT_SLOTS], gunLock[MV_KIT_SLOTS], hold; /* SDK 66: fixed_gun_lock, mover_hold */
    float gunRate[MV_KIT_SLOTS], gunSpread[MV_KIT_SLOTS]; /* gunSpread: fixed_gun_spread + 1 (0: its own) */                            /* SDK 66: fixed_gun_rate (0: the gun's own) */
    uint32_t gunRound[MV_KIT_SLOTS], gunShotSound[MV_KIT_SLOTS]; /* SDK 124 fixed_gun_set: its projectile and shot sound (0: the gun's own) */
    uint32_t gunMag[MV_KIT_SLOTS]; float gunReload[MV_KIT_SLOTS]; uint8_t gunSounding[MV_KIT_SLOTS]; /* SDK 80 */
    /* co-op (movers_kit.c "@hellforge.guns"): a joiner's trigger on the host (seconds it holds), and what a joiner last sent */
    float gunRemote[MV_KIT_SLOTS][MV_GUN_SEATS], gunSent[MV_KIT_SLOTS]; /* gunRemote: seconds a joiner's seat stays taken */
    uint8_t gunRemoteHeld[MV_KIT_SLOTS][MV_GUN_SEATS], gunSentSeat[MV_KIT_SLOTS], gunSentHeld[MV_KIT_SLOTS], gunSeat[MV_KIT_SLOTS];
    uint32_t znTold, znEver; float znToldAge; /* movers_zone_sync.c: the broken zones last told the other machines, whether any were, and when */
    int32_t znHealth[MV_ZONE_SLOTS], znHalf[MV_ZONE_SLOTS]; /* znHalf: a leg zone's damage to its shin less that to its thigh */
    /* SDK 48 (movers_view.c): mouse_steer's throttle lever, whether this machine's Helldiver drives it, and A/D */
    float seatLever, seatKeys, viewSteer, viewLift; /* viewSteer, viewLift: the view's asks, eased in */
    float seatStrafe, viewPitch; /* SDK 67: mouse_steer KEYS's A/D, and hover.nose_follow's nose-up ask, radians */
    float viewLogAge; /* SDK 61: seconds since the view's last log line */
    float viewBear, viewBearRate; /* SDK 64: the aimed point's bearing, radians, and how fast it moves (eased) */
    uint32_t viewBearOk;
    uint32_t viewAimUnit; /* the unit the crosshair's ray stopped on (0: the ground, a static object or none) */
    float flCyclic;       /* SDK 64, heli.mouse_pitch NOSE: the nose-down angle the view asks, radians (- nose up) */
    uint32_t flCyclicOn;  /* 1 while the seated driver's view sets flCyclic this update */
    float viewRest, viewFree; /* NOSE: the view's pitch the nose doesn't answer yet, radians, and how far it does, 0 .. 1 (ViewFree) */
    uint32_t seatLocal;
    /* SDK 56: a flier's thrust over its weight and vertical speed (movers_fly.c; a copy's from its climb), and its guns'
     * barrel spin and turret aim (movers_kit.c): this machine's, a joiner's wanted aim on the host, what a joiner sent */
    float flThrust, vz, vzSeen, zSeen;
    float gunSpin[MV_KIT_SLOTS], gunYaw[MV_KIT_SLOTS], gunPitch[MV_KIT_SLOTS];
    float gunRemoteYaw[MV_KIT_SLOTS][MV_GUN_SEATS], gunRemotePitch[MV_KIT_SLOTS][MV_GUN_SEATS], gunSentYaw[MV_KIT_SLOTS], gunSentPitch[MV_KIT_SLOTS];
    uint32_t zSeenOk, flAskOn; float flAsk; /* flAsk: the altitude over flDatum mover_height asked of a craft in the air */
    /* SDK 59 (movers_hover.c): a skirted hover vents past vent_tilt; holding, its brake held it still this update */
    uint32_t vented, holding;
    /* SDK 92 (movers_rest.c): how far its lift fan has run down, 0 hovering .. 1 off, and whether that was read yet;
     * empty: nobody can drive it */
    float down;
    uint32_t downRead, downTold, empty;
    /* SDK 60, wheels (movers_wheels.c): the seat's raw steer and the steer written over it, and its own counters */
    float whRaw, whOut;
    uint32_t whOutOk, whSeen, whTold, whTyreLogs, whSlipTries;
    float whSlip; double whSlipAge;  /* the front tyres' slip angle, degrees (0 unread) */
    double whTyreAge;
    float landAt[3], landAge, landWait; /* where its root was at the last landing sample, and since when (MvLanded) */
    MvSprings springs; MvSet set; MvStand stand; /* entity_set_down: the pose it keeps until it is driven (movers_rest.c RsSetDown) */
    uint32_t landOk, landTold, placed; /* placed: a mod set it down with entity_spawn (MvPlaced) */
    /* SDK 72 ride (MvRide): its root's height over pos (the ground it travels on), and the height mover_height asked
     * (negative: its def's) */
    float rideOff, rideWant;
    MvJet jet;
    MvGunLock gunLockOn[MV_KIT_SLOTS]; /* SDK 87, with what a joiner's seat locked and what a joiner last sent */
    uint32_t gunRemoteLock[MV_KIT_SLOTS][MV_GUN_SEATS], gunSentLock[MV_KIT_SLOTS];
    float znSlow, znBurn, znBurnAge; uint32_t znGunsOut; /* SDK 87: broken zones' lost speed share, fire and guns */
    MvCrash crash;                                       /* SDK 87 (movers_crash.c) */
    MvArrive arrive;                                     /* SDK 90 (movers_arrive.c) */
    MvSlung slung;                                       /* SDK 91 (movers_sling.c) */
    MvDrop drop;                                         /* SDK 93 (movers_drop.c) */
    MvDeck deck;                                         /* SDK 107 (movers_deck.c) */
} MvUnit;

static MvDef g_mvDefs[MV_DEFS];
static volatile LONG g_mvDefCount;
static MvUnit g_mvUnits[MV_UNITS];
static SRWLOCK g_mvLock = SRWLOCK_INIT;
static HfMod g_mvMod;
static volatile LONG g_mvTicking;
static MvPosFn g_mvPos, g_mvRot;
static uint8_t (*g_mvAlive)(uint32_t unit);
static MvLevelFn g_mvLevel, g_mvFromHandle;
static MvWaterFn g_mvWater;
static DWORD g_mvPushThread; /* the game thread while a mod's drive function runs: mover_* refuse rather than deadlock */
/* 1 inside a drive function, where the movers' lock is held and not reentrant: the call is refused, logged once a name. */
static int MvInDrive(HfMod* mod, const char* call)
{
    if (g_mvPushThread != GetCurrentThreadId()) return 0;
    static const char* said;
    if (said != call) { said = call; ApiLog(mod, "%s: refused inside a drive function", call); }
    return 1;
}

/* An angle into -pi..pi without a loop: a subtract-2-pi loop never ends on an infinite or huge angle (a float over ~1.3e8
 * does not change by 2 pi), and a non-finite angle reads as 0. */
static float MvWrap(float a) { return isfinite(a) ? remainderf(a, MV_TAU) : 0.0f; }
static float MvClamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float MvToward(float v, float want, float dv) { return want > v + dv ? v + dv : want < v - dv ? v - dv : want; }

static MvUnit* MvUnitOf(uint32_t entity)
{
    for (int i = 0; i < MV_UNITS; i++) if (entity && g_mvUnits[i].entity == entity) return &g_mvUnits[i];
    return NULL;
}

/* Another machine moves it. A body the engine replicates has no `remote` flag: its update here only reads it. */
static int MvElsewhere(const MvUnit* m) { return m->remote || m->status == HF_MOVER_REMOTE; }

/* ---- the ground ---- */

/* A hit unit that is solid: the level's own (rocks, props), or anything that is not a moving unit listed around it.
 * A ray can still hit a unit the game has just removed; UnitLevel reads its record unchecked, so that one is passed. */
static int (*g_lgMoves)(uint32_t unit); /* movers_legs_seen.c */
static int MvSolid(const MvUnit* m, uint32_t unit)
{
    if (g_mvFromHandle && g_mvFromHandle(unit) == NULL) return 0;
    if (g_mvFromHandle && g_mvLevel && g_mvLevel(unit) != NULL) return 1;
    for (uint32_t i = 0; i < m->mobileCount; i++) if (m->mobile[i] == unit) return 0;
    /* one with a physics body can't stand in another solid: what its start rays met is beside it (run 381: a prop) */
    for (uint32_t i = 0; !m->physics && i < m->insideCount; i++) if (m->inside[i] == unit) return 0;
    return !(m->feet && g_lgMoves(unit));
}

#define MV_INSTANCE 0x800000u /* g_wsHitActor: a level prop of the destruction system, named by its instance, which MvSolid would take for a unit */

#include "movers_water.c" /* MvPastWater: rays for units that wade; MvSinkIn */

/* The first solid hit on the ray, moving units passed (up to three). 1 with its height in *z. */
static int MvRay(const MvUnit* m, const float from[3], const float to[3], float* z)
{
    HfSight how = {sizeof how, {m->unit, 0, 0, 0}, 0, 0};
    for (int k = 1; k <= 4; k++)
    {
        HfSightHit hit;
        memset(&hit, 0, sizeof hit);
        const uint32_t r = MvWades(m) ? MvPastWater(from, to, &how, &hit) : g_mvSight(&g_mvMod, from, to, &how, &hit, WS_RAY_C);
        if (r != HF_SIGHT_BLOCKED || !isfinite(hit.position[2])) return 0;
        if (hit.unit == 0 || (g_wsHitActor & MV_INSTANCE) || MvSolid(m, hit.unit)) { *z = hit.position[2]; ((MvUnit*)m)->lastHit = hit.unit; ((MvUnit*)m)->lastHitZ = hit.position[2]; return 1; }
        if (k < 4) how.ignore[k] = hit.unit;
    }
    return 0;
}

#include "movers_ground.c" /* MvGround: the ground under a step, and a unit that got under it */

/* A sound on the unit, as abilities post theirs (abilities.c: its game.dll base is set once anything posts). */
static void MvSoundCycling(uint32_t entity, uint32_t event, float cycling)
{
    if (event == 0) return;
    if (!g_ablGame) g_ablGame = ApiModuleBase("game.dll", NULL);
    if (!g_bhvGame) g_bhvGame = g_ablGame;
    if (g_ablGame) AbilitySoundCycling(entity, event, cycling);
}

static void MvSound(uint32_t entity, uint32_t event) { MvSoundCycling(entity, event, 0); }

static void MvEngine(MvUnit* m); /* movers_view.c (SDK 69): its engine sound's parameters, and the engine on */

/* Start, stop and blocked sounds on its state's changes; the idle sound once at its start. */
static void MvSounds(MvUnit* m, const HfMoverSounds* s)
{
    MvEngine(m);
    const uint32_t moving = fabsf(m->speed) > 0.3f || fabsf(m->side) > 0.3f;
    const uint32_t blocked = (m->remote && m->synced ? m->sync.status : m->status) == HF_MOVER_BLOCKED; /* a copy's own status is REMOTE */
    if (!m->sounded) { m->sounded = 1; m->wasMoving = moving; MvSound(m->entity, moving ? s->moving : s->idle); }
    else if (moving != m->wasMoving)
    {
        m->wasMoving = moving;
        MvSound(m->entity, moving ? s->start : s->stop);
        MvSound(m->entity, moving ? s->moving : s->idle);
    }
    if (blocked && !m->wasBlocked) MvSound(m->entity, s->blocked);
    m->wasBlocked = blocked;
}

/* The water surface over (x, y), or -500 for none (or no reviewed water query). */
static float MvWaterAt(float x, float y, float z)
{
    uintptr_t game = ApiModuleBase("game.dll", NULL), state, g, level;
    if (!g_mvWater || !game || !EvpPtr(game + MV_WATER_STATE, &state) || !EvpPtr(game + WC_GAME, &g) || !EvpPtr(g + MV_GAME_LEVEL, &level))
        return -500.0f;
    const float p[3] = {x, y, z}, w = g_mvWater((void*)state, p, (void*)level);
    return isfinite(w) ? w : -500.0f;
}

/* A floater in deep water: no deeper than its draft under the surface, within its steps of where it was. */
static int MvFloat(MvUnit* m, const MvConf* d, float g, float w, float z, float* out)
{
    *out = fmaxf(g, w - d->wade_depth);
    if (*out - z > d->step_up || z - *out > d->step_down) return 0;
    m->waterDepth = w - g;
    return 1;
}

/* Where it stands at (x, y): the ground, with the water there as its water setting takes it. 1 with the height. A
 * floater's drop into deep water is no drop: the ground there is looked for straight down. */
static int MvSurface(MvUnit* m, const MvConf* d, float x, float y, float z, float* out)
{
    float g;
    const int ok = MvGround(m, d, x, y, z, &g);
    const float w = d->water == HF_WATER_SINK ? -500.0f : g_mvWaterAt(x, y, z);
    m->waterDepth = 0;
    if (w < -499.0f) { if (ok) *out = g; return ok; }
    if (!ok)
    {
        const float top[3] = {x, y, z + 0.3f}, deep[3] = {x, y, z - 80.0f};
        if (d->water != HF_WATER_FLOAT) return 0;
        if (!MvRay(m, top, deep, &g)) g = w - 80.0f;
    }
    if (w <= g) { *out = g; return 1; }
    if (d->water == HF_WATER_FLOAT) return MvFloat(m, d, g, w, z, out);
    /* too deep, unless a wading one is on its way out of it (it landed there) */
    if (w - g > (d->water == HF_WATER_DRY ? 0.05f : d->wade_depth) && (d->water != HF_WATER_WADE || g < z - 0.001f)) return 0;
    m->waterDepth = w - g;
    *out = g;
    return 1;
}

/* A wall ahead: a ray just over its highest step, from its root to reach past the step, rising at max_slope so that
 * ground it may climb passes under it (a level ray from a long body called a 6 degree hill a wall 15 m out). */
static int MvWall(const MvUnit* m, const MvConf* d, float ux, float uy, float step)
{
    const float h = m->pos[2] + d->step_up + 0.05f, reach = step + d->reach;
    const float rise = d->max_slope < 89.9f ? reach * tanf(d->max_slope * MV_DEG) : 0.0f;
    const float from[3] = {m->pos[0], m->pos[1], h}, to[3] = {m->pos[0] + ux * reach, m->pos[1] + uy * reach, h + rise};
    float z;
    return MvRay(m, from, to, &z);
}

/* The incline along (ux, uy): the ground over MV_SLOPE_BASE or more ahead against the ground under it (its root may sit
 * off the ground: a pod drops it a little low). The reads leave waterDepth as the step's own surface set it. */
static float MvIncline(MvUnit* m, const MvConf* d, float ux, float uy, float len, float g)
{
    const float base = fmaxf(len, MV_SLOPE_BASE), depth = m->waterDepth;
    float here = m->pos[2], ahead = g;
    if (!MvSurface(m, d, m->pos[0], m->pos[1], m->pos[2], &here)) here = m->pos[2];
    if (base > len && !MvSurface(m, d, m->pos[0] + ux * base, m->pos[1] + uy * base, m->pos[2], &ahead)) ahead = g;
    m->waterDepth = depth;
    return MvClamp((ahead - here) / base, -3, 3);
}

/* One step of `step` metres (negative: backward) along its heading; a walker also tries 35, 70 and 105 degrees to either
 * side. 1 moved. */
static int MvStep(MvUnit* m, const MvDef* def, float step)
{
    const MvConf* d = &def->def;
    static const float kTry[] = {0.0f, 0.61f, -0.61f, 1.22f, -1.22f, 1.83f, -1.83f};
    const unsigned tries = d->mode == HF_MOVE_WALK && step > 0 ? 7u : 1u;
    const float fx = -sinf(m->yaw), fy = cosf(m->yaw), sign = step < 0 ? -1.0f : 1.0f, len = fabsf(step);
    for (unsigned i = 0; i < tries; i++)
    {
        const float c = cosf(kTry[i]), s = sinf(kTry[i]);
        const float ux = (fx * c - fy * s) * sign, uy = (fx * s + fy * c) * sign;
        float g;
        if (MvWall(m, d, ux, uy, len) || !MvSurface(m, d, m->pos[0] + ux * len, m->pos[1] + uy * len, m->pos[2], &g)) continue;
        /* a slope is a long incline, a step a sudden rise: averaged over MV_SLOPE_RUN of travel, a step passes */
        const float incline = MvIncline(m, d, ux, uy, len, g), k = fminf(1.0f, len / MV_SLOPE_RUN);
        const float climb = m->climb + k * (incline - m->climb);
        if (climb > def->slopeTan && incline > def->slopeTan) continue; /* still steep here: a stale average never pins it */
        m->climb = climb;
        m->grade = m->grade + k * (incline * sign - m->grade);
        m->pos[0] += ux * len; m->pos[1] += uy * len; m->pos[2] = g;
        return 1;
    }
    return 0;
}

/* A sideways slide of `dist` metres (positive: left), for strafing: no side tries, no slope beyond max_slope. */
static void MvSlide(MvUnit* m, const MvDef* def, float dist)
{
    const float ux = -cosf(m->yaw) * (dist < 0 ? -1.0f : 1.0f), uy = -sinf(m->yaw) * (dist < 0 ? -1.0f : 1.0f), len = fabsf(dist);
    float g;
    if (len < 0.0005f) return; /* too short a step to take, not a wall: the speed goes on building up */
    if (MvWall(m, &def->def, ux, uy, len) || !MvSurface(m, &def->def, m->pos[0] + ux * len, m->pos[1] + uy * len, m->pos[2], &g) ||
        MvIncline(m, &def->def, ux, uy, len, g) > def->slopeTan)
    { m->side = 0; return; }
    m->pos[0] += ux * len; m->pos[1] += uy * len; m->pos[2] = g;
}

/* The moving units around it (Helldivers, enemies, other movers), which its rays pass. Not what has health but no side: such
 * a prop, a tree or a container, stands like a rock, and a Jericho's foot walked through one (run 381). */
static void MvListMobile(MvUnit* m)
{
    HfFind q = {sizeof q, HF_FIND_HOSTILE | HF_FIND_FRIENDLY, 0, 0, {m->pos[0], m->pos[1], m->pos[2]}, MV_NEAR_M};
    HfFoundEnemy f[32];
    const uint32_t n = ApiFindEntities(&g_mvMod, &q, f, 32);
    m->mobileCount = 0;
    for (uint32_t i = 0; i < n && i < 32; i++) if (f[i].unit) m->mobile[m->mobileCount++] = f[i].unit;
    for (int i = 0; i < MV_UNITS && m->mobileCount < 32; i++) /* a mod's own may have no side */
    {
        const MvUnit* o = &g_mvUnits[i];
        if (o != m && o->entity && o->unit && hypotf(o->pos[0] - m->pos[0], o->pos[1] - m->pos[1]) < MV_NEAR_M) m->mobile[m->mobileCount++] = o->unit;
    }
}

/* ---- the root ---- */

/* The root's parent frame from its world and local poses (rows right, forward, up), so moves are written in it. */
static int MvFrameOf(uint32_t unit, float w[16], float par[4][3])
{
    float l[16], wn[9], ln[9];
    if (!ApiJointPose(&g_mvMod, unit, 0, HF_POSE_WORLD, w) || !ApiJointPose(&g_mvMod, unit, 0, HF_POSE_LOCAL, l)) return 0;
    const HfJointPose* L = (const HfJointPose*)(const void*)l;
    for (int i = 0; i < 3; i++)
    {
        const float a = sqrtf(w[4 * i] * w[4 * i] + w[4 * i + 1] * w[4 * i + 1] + w[4 * i + 2] * w[4 * i + 2]);
        const float b = sqrtf(L->axes[3 * i] * L->axes[3 * i] + L->axes[3 * i + 1] * L->axes[3 * i + 1] + L->axes[3 * i + 2] * L->axes[3 * i + 2]);
        if (!(a > 1e-4f) || !(b > 1e-4f) || !isfinite(w[12])) return 0;
        for (int j = 0; j < 3; j++) { wn[3 * i + j] = w[4 * i + j] / a; ln[3 * i + j] = L->axes[3 * i + j] / b; }
    }
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) par[i][j] = ln[i] * wn[j] + ln[3 + i] * wn[3 + j] + ln[6 + i] * wn[6 + j];
    for (int j = 0; j < 3; j++)
        par[3][j] = w[12 + j] - (L->position[0] * par[0][j] + L->position[1] * par[1][j] + L->position[2] * par[2][j]);
    return 1;
}

static int MvFrame(MvUnit* m, float w[16])
{
    if (!MvFrameOf(m->unit, w, m->par)) return 0;
    m->parYaw = atan2f(-m->par[1][0], m->par[1][1]);
    return 1;
}

static int MvParent(MvUnit* m)
{
    float w[16];
    if (!MvFrame(m, w)) return 0;
    memcpy(m->pos, w + 12, 12);
    m->pos[2] -= m->rideOff; /* SDK 72: a ride mover's root is rideOff over the ground it travels on */
    m->yaw = atan2f(-w[4], w[5]);
    m->written = 0;
    return 1;
}

/* Between its own moves the game may move it: a Pelican carries it, its hellpod lets go, something pushes it. When the
 * game shows the root away from where it was put, it goes on from where the game shows it. 0 when the root no longer reads. */
static int HvReady(void);
static uint32_t HvChassis(const MvUnit* m);

/* A physics body (a vehicle's) puts its unit back where it simulates it, so moves written to the root don't stick: twice in
 * a row while it drives and it is driven through its body instead, as a hover is. */
static void MvBodyUndoes(MvUnit* m, const MvDef* def)
{
    if (++m->undone < 2 || m->physics) return;
    m->body = HvReady() ? HvChassis(m) : 0;
    m->physics = m->body != 0;
    if (m->physics) ApiLog(def->mod, "mover: unit %u: its physics body undoes HellForge's moves; it is driven through the body (actor %08x)", m->entity, m->body);
    else if (m->undone == 2) ApiLog(def->mod, "mover: unit %u: something undoes HellForge's moves, and it has no physics body to push", m->entity);
}

/* A vehicle copy's body owns its height and fights a root held still, so once nothing carries it (its root's parent is
 * the world) it is driven through its body from the start, not only after its first moves are undone. */
static void MvTakeBody(MvUnit* m, const MvDef* def)
{
    const float* o = m->par[3];
    if (m->physics || o[0] * o[0] + o[1] * o[1] + o[2] * o[2] > 0.01f || !HvReady() || !(m->body = HvChassis(m))) return;
    m->physics = 1;
    ApiLog(def->mod, "mover: unit %u has a physics body (actor %08x) and nothing carries it: it is driven through the body", m->entity, m->body);
}

static int MvKeepFrame(MvUnit* m, const MvDef* def)
{
    float w[16];
    if (!ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w)) return 0;
    const float dx = w[12] - m->put[0], dy = w[13] - m->put[1], dz = w[14] - m->put[2];
    if (!m->written || dx * dx + dy * dy + dz * dz < 0.25f) { if (m->written) m->undone = 0; return 1; }
    if (fabsf(m->speed) > 0.3f || fabsf(m->turning) > 0.1f) MvBodyUndoes(m, def);
    if (m->reframed++ < 3)
        ApiLog(def->mod, "mover: unit %u shown %.2f m from where it was put: the game moved it, it goes on from there", m->entity,
            (double)sqrtf(dx * dx + dy * dy + dz * dz));
    return MvParent(m);
}

/* Written only when it moved or turned: a root held still is left to its parent, as the game holds it. */
static void MvSetRoot(MvUnit* m)
{
    const float tilt = m->pitch * 3.0f + m->roll; /* any change of either */
    if (m->written && m->put[0] == m->pos[0] && m->put[1] == m->pos[1] && m->put[2] == m->pos[2] + m->rideOff && m->put[3] == m->yaw + tilt) return;
    memcpy(m->put, m->pos, 12); m->put[2] += m->rideOff; m->put[3] = m->yaw + tilt; m->written = 1;
    const float d[3] = {m->put[0] - m->par[3][0], m->put[1] - m->par[3][1], m->put[2] - m->par[3][2]};
    float local[3];
    for (int i = 0; i < 3; i++) local[i] = d[0] * m->par[i][0] + d[1] * m->par[i][1] + d[2] * m->par[i][2];
    /* heading, then pitch about its right axis, then roll about its forward axis (x, y, z, w) */
    const float h = (m->yaw - m->parYaw) * 0.5f, p = m->pitch * 0.5f, r = m->roll * 0.5f;
    const float zw = cosf(h), zz = sinf(h), px = sinf(p), pw = cosf(p), ry = sinf(r), rw = cosf(r);
    const float a[4] = {zw * px, zz * px, zz * pw, zw * pw}; /* yaw x pitch */
    const float q[4] = {a[0] * rw - a[2] * ry, a[3] * ry + a[1] * rw, a[2] * rw + a[0] * ry, a[3] * rw - a[1] * ry};
    g_mvPos(m->unit, 0, local);
    g_mvRot(m->unit, 0, q);
}

#include "movers_sync.c" /* co-op: the poses of walkers and drivers for the other machines (MvSetRoot, MvFrame) */
#include "movers_walk.c" /* SDK 79: AI bodies' motion, walk.lateral */
#include "movers_apart.c" /* AI-driven movers keep out of each other */

/* ---- driving ---- */

/* The AI's inputs toward its next route point, as the mover's own turning allows. */
static void MvAiInputs(MvUnit* m, const MvDef* def)
{
    float point[3];
    uint32_t status = 0;
    m->throttle = 0; m->steer = 0;
    if (!AiDrivePoint(m->entity, point, &status) || (status != HF_AI_MOVING && status != HF_AI_DETOUR)) return;
    const float share = MvApartAim(m, point); /* bends point round another in its way */
    const float dx = point[0] - m->pos[0], dy = point[1] - m->pos[1], dist = sqrtf(dx * dx + dy * dy);
    if (dist < 0.3f || share <= 0) return;
    /* backing off: it faces away from the point (toward the enemy) and drives in reverse */
    const float back = AcReversing(m->entity) ? -1.0f : 1.0f;
    const float err = MvWrap(atan2f(-dx * back, dy * back) - m->yaw), spot = 0.6f;
    const float close = MvClamp(dist / def->arrive, 0.25f, 1.0f) * back;
    if (def->def.turn_radius == 0)
    {
        m->steer = MvClamp(err / spot, -1.0f, 1.0f);
        m->throttle = fabsf(err) > spot ? 0.0f : close * share * (1.0f - fabsf(err) / (spot * 2.0f));
        return;
    }
    m->steer = MvClamp(err / 0.5f * back, -1.0f, 1.0f); /* in reverse a wheeled steer turns the nose the other way */
    m->throttle = share * (fabsf(err) > 1.7f ? 0.35f * back : close); /* behind it: a slow wide turn */
}

static void MvSnapshot(const MvUnit* m, HfMoverState* s);

/* Whether its mod's drive function moves it: not while mover_hold holds it, when it brakes as any other does. */
static int MvPushed(const MvUnit* m, const MvDef* def) { return def->def.drive != NULL && !m->hold && !ModGone(def->mod); }

/* MvConf.drive's push for this update. */
static HfMoverPush MvPush(MvUnit* m, const MvDef* def, float dt)
{
    HfMoverPush push = {sizeof push, 0, 0, 0};
    if (!MvPushed(m, def)) return push;
    HfMoverState s;
    MvSnapshot(m, &s);
    g_mvPushThread = GetCurrentThreadId();
    def->def.drive(def->mod, m->entity, &s, dt, &push, def->def.drive_user);
    g_mvPushThread = 0;
    if (!isfinite(push.forward) || !isfinite(push.side) || !isfinite(push.turn)) memset(&push.forward, 0, 12);
    return push;
}

/* The fastest turn at this speed: turn_rate, or for a vehicle no tighter than turn_radius (backing up turns it back). */
static float MvRate(const MvConf* d, float speed)
{
    const float rate = d->turn_rate * MV_DEG;
    return d->turn_radius > 0 ? fminf(rate, fabsf(speed) / d->turn_radius) * (speed < 0 ? -1.0f : 1.0f) : rate;
}

#include "movers_grade.c" /* MvSpeedToward: the speed its power, grip and slope allow */

/* The share of its speed mover_speed and its broken HF_ZONE_SLOW zones leave it, every way it goes. */
static float MvShare(const MvUnit* m) { return (1.0f - m->jet.speedCut) * (1.0f - m->znSlow); }

/* Boost: boost_speed while the input holds and some is left; it refills at half the rate it is used. */
static float MvTop(MvUnit* m, const MvConf* d, float dt)
{
    const int was = m->boosting;
    m->boosting = d->boost_speed > 0 && m->boost > 0.5f && m->boostLeft > 0 && m->throttle > 0.05f;
    m->boostLeft = m->boosting ? m->boostLeft - dt : fminf(d->boost_time, m->boostLeft + dt * 0.5f);
    if (m->boosting && !was) MvSound(m->entity, d->sounds.boost);
    return (m->boosting ? d->boost_speed : d->speed) * MvShare(m);
}

static void MvBlocked(MvUnit* m, const MvDef* def)
{
    m->speed = 0;
    m->status = HF_MOVER_BLOCKED;
    if (m->blockedLogged++ == 0)
        ApiLog(def->mod, "mover: unit %u blocked at %.1f %.1f %.1f (a step it can't take, a wall, a slope or water too deep; last ray hit "
            "unit %u at %+.2f m)", m->entity, (double)m->pos[0], (double)m->pos[1], (double)m->pos[2], m->lastHit,
            (double)(m->lastHitZ - m->pos[2]));
}

/* A walker's sideways speed toward strafe x strafe_speed, then its slide. */
static void MvStrafe(MvUnit* m, const MvDef* def, float dt)
{
    const MvConf* d = &def->def;
    const float want = m->strafe * d->strafe_speed * MvShare(m), dv = (fabsf(want) > fabsf(m->side) ? d->acceleration : d->brake) * dt;
    m->side = MvToward(m->side, want, dv);
    MvSlide(m, def, m->side * dt);
}

/* Speed and heading from the inputs (or a mod's push), then the step over the ground and a walker's sideways slide. */
/* Speed, turn and (a walker's, from a mod's push) sideways speed from the inputs or the mod's drive function. */
/* SDK 63, tracks with a tread: what skid steering and power allow of the speed and turn asked. The slewing tracks resist a
 * turn with mu x weight x contact / 4 (newton metres; mu falls as the turn widens, Steeds' fit), which the tracks must beat
 * with opposite pushes on a tread lever; past their grip the turn widens until they can. The turn's power (moment x rate)
 * and the climb's (resistance x speed) share tracks.power: both shrink together, the radius kept. */
static void MvTracksLimit(const MvUnit* m, const MvConf* d, float* v, float* w)
{
    const float c = 1.0f / sqrtf(1 + m->grade * m->grade), s = m->grade * c;
    const float W = d->hover.mass * MV_G * c, grip = d->grip * W * 0.5f;
    float moment = 0;
    for (int i = 0; i < 12 && fabsf(*w) > 1e-4f; i++)
    {
        const float radius = fabsf(*v / *w);
        const float mu = fminf(d->side_mu, d->side_mu / (0.925f + 0.15f * radius / d->tread));
        moment = mu * W * d->contact * 0.25f;
        if (moment / d->tread <= grip) break;
        *w *= 0.7f; /* too tight for its grip: widen the turn */
        moment = 0;
    }
    if (fabsf(*w) <= 1e-4f) { *w = 0; moment = 0; }
    if (d->power <= 0) return;
    const float dir = *v >= 0 ? 1.0f : -1.0f;
    const float climb = fmaxf(0, d->hover.mass * MV_G * (s * dir + d->crr * c)) * fabsf(*v);
    const float need = moment * fabsf(*w) + climb;
    if (need > d->power) { const float k = d->power / need; *v *= k; *w *= k; }
}

static void MvSpeedTurn(MvUnit* m, const MvDef* def, float top, float dt)
{
    const MvConf* d = &def->def;
    const float back = d->reverse_speed * MvShare(m);
    if (MvPushed(m, def))
    {
        const HfMoverPush push = MvPush(m, def, dt);
        const float rate = fabsf(MvRate(d, m->speed));
        m->speed = MvClamp(m->speed + push.forward * dt, fminf(-back, m->speed + d->brake * dt), MvMost(m, d, top, dt));
        m->turning = MvClamp(push.turn, -rate, rate);
        if (d->mode == HF_MOVE_WALK)
        {
            const float aside = fmaxf(d->strafe_speed * MvShare(m), fabsf(m->side) - d->brake * dt); /* braked down to, as MvMost */
            m->side = MvClamp(m->side + push.side * dt, -aside, aside);
        }
        return;
    }
    if (def->asked == HF_MOVE_TRACKS && d->tread > 0)
    {
        float v = m->throttle * (m->throttle >= 0 ? top : back), w = m->steer * d->turn_rate * MV_DEG;
        MvTracksLimit(m, d, &v, &w);
        m->speed = MvSpeedToward(m, def, v, top, dt);
        m->turning = w;
        return;
    }
    if (def->asked == HF_MOVE_TRACKS) top *= 1.0f - 0.5f * fabsf(m->steer); /* the inner track brakes to turn */
    m->speed = MvSpeedToward(m, def, m->throttle * (m->throttle >= 0 ? top : back), top, dt);
    m->turning = m->steer * MvRate(d, m->speed);
}

static void MvDrive(MvUnit* m, const MvDef* def, float dt)
{
    const MvConf* d = &def->def;
    const float top = MvTop(m, d, dt);
    MvSpeedTurn(m, def, top, dt);
    MvLateral(m, d, dt);
    m->driven = fabsf(m->throttle) > 0.02f ? def->axles : 0;
    m->yaw = MvWrap(m->yaw + m->turning * dt);
    m->status = HF_MOVER_MOVING;
    if (d->mode == HF_MOVE_WALK && !MvPushed(m, def)) MvStrafe(m, def, dt);
    else if (d->mode == HF_MOVE_WALK) MvSlide(m, def, m->side * dt);
    if (fabsf(m->speed * dt) >= 0.0005f && !MvStep(m, def, m->speed * dt)) MvBlocked(m, def);
    else m->blockedLogged = 0;
    if (d->tilt_limit > 0) MvAlign(m, d, dt);
}

/* Its first half minute every 2 s: where HellForge puts its root against where the game shows it, to see a move go wrong. */
static void MvTrace(MvUnit* m, const MvDef* def, float dt)
{
    if (m->age > def->def.start_delay + 30 || (m->sinceTrace += dt) < 2.0) return;
    m->sinceTrace = 0;
    float w[16];
    const int seen = ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w);
    ApiLog(def->mod, "mover: unit %u (game unit %u) put at %.2f %.2f %.2f yaw %.0f, shown %s %.2f %.2f %.2f; speed %.2f, throttle %.2f, steer %.2f, status %u",
        m->entity, m->unit, (double)m->pos[0], (double)m->pos[1], (double)m->pos[2], (double)(m->yaw * MV_RAD), seen ? "at" : "nowhere",
        (double)(seen ? w[12] : 0), (double)(seen ? w[13] : 0), (double)(seen ? w[14] : 0), (double)m->speed, (double)m->throttle,
        (double)m->steer, m->status);
}

#define HV_SEAT_S 2.0 /* a hover's seated driver's last throttle or steer drives it this long */

static void ViewSteer(MvUnit* m, const MvDef* def, float dt); /* movers_view.c (SDK 48) */
static void ViewCenteringBack(void);                         /* movers_view.c (SDK 61) */
static void FaTick(MvUnit* m, const MvDef* def);             /* movers_arrive.c (SDK 90) */
static void ViewCameraTick(const MvUnit* m);
static int JtLeft(const MvUnit* m, const MvConf* d);         /* movers_jet.c */
/* Who drives it now: a mod's input while it holds, a hover's seated driver, the custom AI, or nobody. */
static void MvDriverRead(MvUnit* m, const MvDef* def, float dt)
{
    m->viewPitch = 0; /* only a driver's view tips it, and ViewSteer sets that again */
    if (m->inputAge < MV_INPUT_S) { m->driver = HF_DRIVER_MOD; return; }
    m->strafe = m->lift = m->boost = 0; /* a mod's input has them, and a seat's lift keys */
    if (m->seatAge < HV_SEAT_S && !JtLeft(m, &def->def)) /* any mover whose unit has a driver's seat, read where it is moved */
    {
        m->driver = HF_DRIVER_SEAT; m->throttle = m->seatThrottle; m->steer = m->seatSteer; m->lift = m->seatLift;
        if (def->def.mouse_steer && m->seatLocal) { m->strafe = m->seatStrafe; ViewSteer(m, def, dt); } /* SDK 48: toward where the camera looks */
    }
    else if (def->ai) { m->driver = HF_DRIVER_AI; MvAiInputs(m, def); }
    else { m->driver = HF_DRIVER_NONE; m->throttle = 0; m->steer = 0; }
}

/* SDK 66, mover_hold: whoever drives it, the inputs read as none, the view's nose asks among them. */
static void MvDriver(MvUnit* m, const MvDef* def, float dt)
{
    MvDriverRead(m, def, dt);
    if (m->arrive.phase) { FaTick(m, def); return; } /* no mover_hold on the way in */
    if (m->hold) { m->throttle = m->steer = m->strafe = m->lift = m->boost = m->viewPitch = 0; m->flCyclicOn = 0; }
}

#include "movers_hover.c" /* SDK 36: hover vehicles (MvUnit, MvRay, MvWaterAt, MvPush, MvRate) */
#include "movers_wheels.c" /* SDK 60: wheeled vehicles on the game's own physics (MvDriver, MvSounds) */

/* A tracked vehicle on a wheeled body pivots against its tyres' sideways grip: the yaw impulse its tracks would add to
 * beat that skid, at most grip x weight on a 1.5 m half-track lever, and no more than the `gap` (kg m2/s) that is left to
 * the turn it wants: a tank slow to turn wants less than any fixed allowance. A walker with walk.turn_lever pushes the
 * same way on that lever: the Ark's wheels, 64 m from its middle, sat fast in dips that its soft push could not lift them
 * out of (run 417b), as its springs push along the slope under each wheel. */
static float MvSkid(const MvUnit* m, const MvDef* def, float gap, float mass, float dt)
{
    const float lever = def->asked != HF_MOVE_TRACKS ? def->def.walk_lever : def->def.tread > 0 ? 0.5f * def->def.tread : 1.5f;
    if (lever <= 0 || fabsf(m->turning) < 0.005f) return 0;
    const float most = def->def.grip * mass * MV_G * lever * dt;
    return MvClamp(gap, -most, most);
}

/* With walk.turn_lever: half the turn (rad/s) the ground took since the last push, given on top, so that the turn over an
 * update, from the push to what is left at its end, is the one it wants. A push of only what is missing is lost again within
 * the update: the Ark slowed to 0.5 of 3.6 degrees/s over rocks (run 446). */
static float MvHeld(const MvUnit* m, const MvDef* def, float turning)
{
    const float lost = m->turnPushed - turning;
    if (def->asked == HF_MOVE_TRACKS || def->def.walk_lever <= 0 || m->turnPushed == 0 || fabsf(m->turning) < 0.005f) return 0;
    return lost * m->turning > 0 ? 0.5f * lost : 0;
}

/* A walker or driver whose physics body undid its moves: the body is pushed toward the speed, sideways speed and turn
 * HellForge wants, as tyres or feet would; the ground, walls and its height stay the body's own. */
static void MvBodyTick(MvUnit* m, const MvDef* def, float dt)
{
    const MvConf* d = &def->def;
    float w[16], v[3] = {0}, om[3] = {0};
    if (!g_hvResolves(m->body) || g_hvUnit(m->body) != m->unit) { m->physics = 0; m->undone = 0; m->started = 0; return; }
    if (!ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12])) return;
    g_hvVelocity(m->body, v, om);
    memcpy(m->pos, w + 12, 12);
    m->yaw = atan2f(-w[4], w[5]);
    m->vz = v[2]; /* mover_state's vertical_speed */
    MvBodyGrade(m, def, w, dt);
    MvDriver(m, def, dt);
    const float top = MvTop(m, d, dt);
    MvSpeedTurn(m, def, top, dt);
    MvLateral(m, d, dt);
    if (!MvPushed(m, def)) m->side = d->mode == HF_MOVE_WALK ? m->strafe * d->strafe_speed * MvShare(m) : 0;
    const int barred = LgBar(m, def, w, dt);
    m->driven = fabsf(m->throttle) > 0.02f ? def->axles : 0;
    const float fx = -sinf(m->yaw), fy = cosf(m->yaw), k = fminf(1.0f, 8.0f * dt), mass = d->hover.mass > 0 ? d->hover.mass : 3000.0f;
    if (RsSetDown(m, w, v, om, mass, dt)) { LgUnride(m, dt); m->status = HF_MOVER_MOVING; MvSounds(m, &d->sounds); MvTrace(m, def, dt); return; }
    RsStand(m, def, w, v, dt);
    float back[2];
    RsParked(m, v, back);
    const float want[2] = {fx * m->speed - fy * m->side + back[0], fy * m->speed + fx * m->side + back[1]};
    float j[3] = {(want[0] - v[0]) * mass * k, (want[1] - v[1]) * mass * k, 0};
    /* its physics data's yaw inertia, as a hover's turn uses: a heavy walker pushed with a car's 2 m^2 per kg spun too fast */
    const float yawInertia = d->unit_inertia[0] > 0 ? d->unit_inertia[0] : 2.0f;
    const float gap = (m->turning - om[2]) * mass * yawInertia;
    const float held = MvHeld(m, def, om[2]) * mass * yawInertia;
    float t[3] = {0, 0, gap * k + MvSkid(m, def, gap * (1 - k) + held, mass, fminf(dt, HV_STEP_MOST))};
    m->turnPushed = fabsf(m->turning) < 0.005f ? 0 : om[2] + t[2] / (mass * yawInertia);
    LgPushBody(m, def, w, v, mass, fminf(dt, HV_STEP_MOST), j);
    LgTurnBody(m, d, w, om, mass, fminf(dt, HV_STEP_MOST), t);
    const float got = v[0] * fx + v[1] * fy;
    m->status = barred || (fabsf(m->speed) > 0.5f && fabsf(got) < 0.1f * fabsf(m->speed)) ? HF_MOVER_BLOCKED : HF_MOVER_MOVING;
    MvSounds(m, &d->sounds);
    MvTrace(m, def, dt);
}

/* The game hands a living entity to another machine with no new spawn (a host leaves), so who moves a walker or driver
 * is asked each update. Taken over, it goes on from the pose shown here; handed away, it waits for the new sender. */
static void MvWhoMoves(MvUnit* m, const MvDef* def)
{
    if (MvPhysical(def->def.mode)) return;
    const int mine = ApiIsAuthority(&g_mvMod, m->entity);
    if (mine < 0 || (mine == 1) == !m->remote) return;
    m->remote = mine != 1;
    m->synced = 0; m->peerEntity = 0; m->peerFrom = 0; m->syncAge = 0;
    m->throttle = 0; m->steer = 0;
    if (mine == 1 && m->started && !MvParent(m)) m->started = 0;
    ApiLog(def->mod, "mover: unit %u is now %s", m->entity, mine == 1 ? "moved by this machine: it goes on from where it shows" :
        "simulated by another machine: this is its copy");
}

/* A hover, a walker or driver its body drives, or another machine's copy: 1 when it had its update here. */
static void MvPodLeave(MvUnit* m, const MvDef* def, float dt); /* movers_pod.c */

static int MvBodyModes(MvUnit* m, const MvDef* def, float dt)
{
    const uint32_t body = MvModeOf(def->def.mode)->body;
    if (body == MV_BODY_GAME) /* SDK 64: its kit only (KitTick), and where the game has it */
    {
        m->started = MvParent(m) != 0;
        m->status = HF_MOVER_MOVING;
        return 1;
    }
    if (m->remote) { MvPodLeave(m, def, dt); MvSyncTick(m, dt); return 1; }
    if (body == MV_BODY_WHEELS) { WhUnitTick(m, def, dt); return 1; }
    if (body == MV_BODY_PUSHED) { HvUnitTick(m, def, dt); return 1; }
    if (!m->physics || !m->started) return 0;
    MvBodyTick(m, def, dt);
    return 1;
}

static void KitTick(MvUnit* m, float dt); /* movers_kit.c */
static void KitTake(void);               /* movers_kit.c */
static void ZsTake(void);                /* movers_zone_sync.c */
static void ZsSend(float dt);
static void ZnBlasts(void);              /* movers_kit.c */
static void CrTick(MvUnit* m, float dt); /* movers_crash.c */
static void CrHits(void);                /* movers_crash.c */
static void EjTick(float dt);            /* movers_eject.c */
static int DrFalls(MvUnit* m, const MvDef* def, float dt); /* movers_drop.c */
static void DrSpawned(MvUnit* m, uint64_t resource, int authority);
static void DrBlasts(void);
static void SlTick(float dt);            /* movers_sling_api.c */
static void SlSweep(void);
static void SlTake(void);
static void SlSpawned(const HfSpawnEvent* e);
static void SlForget(const HfMod* mod);

/* Twice a second: the moving units near it, whether the game moved it, whether its body takes over. 1: its update ends. */
static int MvSolidCheck(MvUnit* m, const MvDef* def, float dt)
{
    if ((m->sinceSolid += dt) < MV_SOLID_S) return 0;
    m->sinceSolid = 0;
    MvListMobile(m);
    if (!MvKeepFrame(m, def)) { ApiLog(def->mod, "mover: unit %u: its root no longer reads; it waits", m->entity); m->started = 0; return 1; }
    MvTakeBody(m, def);
    return m->physics;
}

#include "movers_land.c" /* MvLanded: when a carried or falling unit may be moved */
#include "movers_pod.c" /* the hellpod a mover walked out of goes */

static void MvInsideTell(const MvUnit* m, const MvDef* def, const HfSightHit* hit)
{
    const SeUnitNameFn name = (SeUnitNameFn)ApiFunction(&g_mvMod, "UnitResourceName"); /* g_mvFromHandle knows the unit */
    ApiLog(def->mod, "mover: unit %u starts inside unit %u (%.2f m up, %.1f m away, type 0x%016llX): not a wall or ground to it", m->entity, hit->unit,
        (double)(hit->position[2] - m->pos[2]), (double)AiFlat(hit->position, m->pos), (unsigned long long)(name && g_mvFromHandle ? name(hit->unit) : 0));
}

/* One start-spot ray: each non-level unit other than its own that stops it is listed as one it stands inside. */
static void MvInsideRay(MvUnit* m, const MvDef* def, const float from[3], const float to[3])
{
    HfSight how = {sizeof how, {m->unit, 0, 0, 0}, 0, 0};
    for (int n = 1; n <= 3; n++)
    {
        HfSightHit hit;
        memset(&hit, 0, sizeof hit);
        if (ApiLineOfSight(&g_mvMod, from, to, &how, &hit) != HF_SIGHT_BLOCKED || hit.unit == 0 || hit.unit == m->unit) return;
        if (g_mvFromHandle && (g_mvFromHandle(hit.unit) == NULL || (g_mvLevel && g_mvLevel(hit.unit) != NULL))) return; /* the level's own stays solid */
        uint32_t i = 0;
        while (i < m->insideCount && m->inside[i] != hit.unit) i++;
        if (i == m->insideCount && m->insideCount < 4)
        {
            m->inside[m->insideCount++] = hit.unit;
            MvInsideTell(m, def, &hit);
        }
        how.ignore[n] = hit.unit;
    }
}

/* At its start: the units it stands inside, such as the hellpod a sentry rose out of (its root is a child of the pod's
 * frame and the pod stays around its base), are not walls or ground to it, or a called-in sentry is blocked every way.
 * The rays it would cast from there (down, and out at its step height all round to its reach) find them. */
static void MvInside(MvUnit* m, const MvDef* def)
{
    const MvConf* d = &def->def;
    m->insideCount = 0;
    const float h = m->pos[2] + d->step_up + 0.05f, reach = d->reach + 0.6f;
    const float up[3] = {m->pos[0], m->pos[1], m->pos[2] + 1.2f}, down[3] = {m->pos[0], m->pos[1], m->pos[2] - 0.5f};
    MvInsideRay(m, def, up, down);
    for (int k = 0; k < 8; k++)
    {
        const float a = (float)k * 0.785398f, from[3] = {m->pos[0], m->pos[1], h};
        const float to[3] = {m->pos[0] - sinf(a) * reach, m->pos[1] + cosf(a) * reach, h};
        MvInsideRay(m, def, from, to);
    }
}

#include "movers_ride.c" /* SDK 72: ride heights (MvRide, ApiMoverHeight) */
#include "movers_jet_api.c" /* SDK 86: one unit's shares, nozzles and nose */

/* Its game unit now, read each update. 0: it has none. */
static int MvReadUnit(MvUnit* m, const MvDef* def)
{
    uint32_t unit = 0, network = 0;
    if (!WcEntity(m->entity, &unit, &network) || !unit) return 0;
    if (unit != m->unit) /* a hellpod's payload can change units as it deploys: its root is read again */
    {
        if (m->unit) ApiLog(def->mod, "mover: unit %u is now game unit %u (was %u): its root is read again", m->entity, unit, m->unit);
        m->unit = unit; m->started = 0;
    }
    return 1;
}

static void MvUnitTick(MvUnit* m, float dt)
{
    const MvDef* def = &g_mvDefs[m->def - 1];
    m->age += dt;
    m->inputAge += dt;
    m->seatAge += dt;
    if (!MvReadUnit(m, def)) return;
    if (DrFalls(m, def, dt)) return;
    if (m->age < def->def.start_delay && !m->arrive.phase && !m->deck.placed) { m->status = HF_MOVER_WAITING; return; }
    MvWhoMoves(m, def);
    if (MvBodyModes(m, def, dt)) return;
    if (!m->started)
    {
        if (!MvParent(m) || !(m->placed ? MvPlaced(m, dt) : MvLanded(m, def, dt))) { m->status = HF_MOVER_WAITING; return; }
        m->started = 1; m->placed = 0;
        m->landOk = 0; m->landWait = 0; m->landTold = 0;
        memcpy(m->start, m->pos, 12);
        ApiLog(def->mod, "mover: unit %u moved by HellForge from %.1f %.1f %.1f", m->entity, (double)m->pos[0], (double)m->pos[1], (double)m->pos[2]);
        MvInside(m, def);
    }
    if (MvSolidCheck(m, def, dt)) return;
    if (!m->written && !MvParent(m)) { m->status = HF_MOVER_WAITING; return; } /* still the game's: where it shows it now */
    MvSinkIn(m, dt);
    MvDriver(m, def, dt);
    MvDrive(m, def, dt);
    if (def->ai) MvApartPush(m, def, dt);
    MvRide(m, def, dt);
    MvSounds(m, &def->def.sounds);
    MvPodLeave(m, def, dt);
    MvSetRoot(m);
    MvTrace(m, def, dt);
}

/* The game's calls resolve only once the game has loaded (their code may decode later still), and mods add movers before
 * that: ask each update until they come, and say so once after a minute without them. */
static int MvCalls(float dt)
{
    static float waited;
    static int said;
    if (g_mvPos && g_mvRot) return 1;
    if (said || !g_fired[HF_EVENT_GAME_LOADED]) return 0;
    g_mvPos = (MvPosFn)ApiFunction(&g_mvMod, "UnitTeleportLocalPosition");
    g_mvRot = (MvPosFn)ApiFunction(&g_mvMod, "UnitTeleportLocalRotation");
    g_mvAlive = (uint8_t (*)(uint32_t))ApiFunction(&g_mvMod, "UnitAlive");
    if (!g_mvLevel) g_mvLevel = (MvLevelFn)ApiFunction(&g_mvMod, "UnitLevel");
    if (!g_mvFromHandle) g_mvFromHandle = (MvLevelFn)ApiFunction(&g_mvMod, "UnitFromHandle");
    if (!g_mvWater) g_mvWater = (MvWaterFn)ApiFunction(&g_mvMod, "WaterHeight");
    if (g_mvPos && g_mvRot) { Note(g_mvWater ? "movers: on" : "movers: on, without water (WaterHeight is not the reviewed code)"); return 1; }
    if ((waited += dt) > 60 && !said) { said = 1; Note("movers: off; the teleport calls are not the reviewed ones"); }
    return 0;
}

static void MvTick(HfMod* mod, float dt, void* user)
{
    (void)mod; (void)user;
    if (!MvCalls(dt) || !(dt > 0)) return; /* a stalled frame's 0: the drives divide by it */
    AcquireSRWLockExclusive(&g_mvLock);
    MvSyncTake();
    JtTake();
    SlSweep(); /* movers_sling_api.c: loads that are gone, before a craft moves its own */
    SlTake();
    DkTick(dt); /* movers_deck.c */
    KitTake(); /* joiners' fixed-gun triggers (movers_kit.c) */
    ZsTake();  /* zones broken on the machines that count them (movers_zone_sync.c) */
    for (int i = 0; i < MV_UNITS; i++)
    {
        MvUnit* m = &g_mvUnits[i];
        if (m->entity && !EvpAlive(m->entity))
        {
            ApiLog(g_mvDefs[m->def - 1].mod, "mover: unit %u is gone after %.0f s, last put at %.1f %.1f %.1f", m->entity, m->age,
                (double)m->pos[0], (double)m->pos[1], (double)m->pos[2]);
            memset(m, 0, sizeof *m);
        }
        if (m->entity) { MvUnitTick(m, dt); LgFeel(m, dt); LgFall(m, dt); KitTick(m, dt); CrTick(m, dt); ViewCameraTick(m); }
        MmPublish(m, i, dt);
    }
    SlTick(dt); /* movers_sling_api.c: loads let go, and those whose craft is gone */
    MvSyncSend(dt);
    ZsSend(dt);
    ViewCenteringBack(); /* movers_view.c: the player's camera setting, once nobody flies by mouse here */
    ReleaseSRWLockExclusive(&g_mvLock);
    EjTick(dt); /* before a listener's mover_eject below */
    ZnBlasts(); /* movers_kit.c: listeners run inside each explosion and may call mover_state */
    CrHits();   /* movers_crash.c: the same for damage */
    DrBlasts(); /* movers_drop.c: and for landings */
}

/* A place for one more unit, or NULL. Under g_mvLock. */
static MvUnit* MvFreeUnit(void)
{
    for (int i = 0; i < MV_UNITS; i++) if (!g_mvUnits[i].entity) return &g_mvUnits[i];
    return NULL;
}

static void FiSpawned(MvUnit* m); /* movers_fly_in.c */
static void MvSpawned(HfMod* mod, const HfSpawnEvent* e, void* user)
{
    (void)mod; (void)user;
    SlSpawned(e);
    for (LONG d = 0; d < g_mvDefCount; d++)
    {
        /* every machine follows it: a hover where it is simulated (a client may drive it), the others as copies */
        if (g_mvDefs[d].def.entity != e->resource || g_mvDefs[d].gone) continue;
        AcquireSRWLockExclusive(&g_mvLock);
        MvUnit* m = MvFreeUnit();
        if (m != NULL)
        {
            memset(m, 0, sizeof *m);
            m->entity = e->entity; m->def = (uint32_t)d + 1;
            m->boostLeft = g_mvDefs[d].def.boost_time; m->targetHeight = g_mvDefs[d].def.hover.height;
            m->seatAge = 1e9; /* no seat has driven it: the lift keys wait for one */
            m->rideWant = -1.0f; /* its def's ride height */
            m->inputAge = 1e9; /* nor a mod: a zero age would read as a mod driving it for MV_INPUT_S */
            m->remote = !e->authority && !MvPhysical(g_mvDefs[d].def.mode);
            m->placed = g_mvPlacing;
            if (g_mvPlacing && g_mvSetting) m->set = *g_mvSetting;
            FiSpawned(m);
            DrSpawned(m, e->resource, e->authority);
        }
        ReleaseSRWLockExclusive(&g_mvLock);
        if (m == NULL) ApiLog(g_mvDefs[d].mod, "mover: unit %u is not moved: %d are out already, the most there is room for", e->entity, MV_UNITS);
        return;
    }
}

static void MvMission(HfMod* mod, const HfEventInfo* e, void* user) { (void)mod; (void)e; (void)user; HuForget(); }

static void MvStart(void)
{
    if (InterlockedExchange(&g_mvTicking, 1)) return;
    g_mvMod.api = &g_api;
    snprintf(g_mvMod.id, sizeof g_mvMod.id, "hellforge.movers");
    g_mvMod.log = g_log;
    g_mvMod.loaded = 1;
    ApiSubscribe(&g_mvMod, HF_ON_SPAWN, (HfListener)(void (*)(void))MvSpawned, NULL, 0);
    ApiSubscribe(&g_mvMod, HF_ON_MISSION_START, MvMission, NULL, 0);
    ApiOnGameThread(&g_mvMod, MvTick, NULL);
}

/* 1 with the mover's position when this machine moves the entity (ai_orders.c: units with no brain record). */
static int MvWhere(uint32_t entity, float out[3])
{
    if (!g_mvDefCount || !TryAcquireSRWLockShared(&g_mvLock)) return 0;
    const MvUnit* m = MvUnitOf(entity);
    int ok = m != NULL && m->started && !m->remote;
    if (ok) memcpy(out, m->pos, 12);
    ReleaseSRWLockShared(&g_mvLock);
    return ok;
}

/* ai_orders.c: 1 when ai_drive drives this resource's mover (its units walk HellForge's routes, never their brain's). */
static int MvAiDriven(uint64_t resource) { for (LONG d = 0; d < g_mvDefCount; d++) if (g_mvDefs[d].def.entity == resource) return g_mvDefs[d].ai; return 0; }

/* 1 while the entity is a mover's unit whose root HellForge has not read yet (its start_delay). */
static int MvPending(uint32_t entity)
{
    if (!g_mvDefCount || !TryAcquireSRWLockShared(&g_mvLock)) return 0;
    const MvUnit* m = MvUnitOf(entity);
    int pending = m != NULL && !m->started && !MvElsewhere(m);
    ReleaseSRWLockShared(&g_mvLock);
    return pending;
}

/* 1 while a mover's unit has not started, or turns on the spot: no headway is expected of it yet (ai_orders.c). */
static int MvSettling(uint32_t entity)
{
    if (!g_mvDefCount || !TryAcquireSRWLockShared(&g_mvLock)) return 0;
    const MvUnit* m = MvUnitOf(entity);
    int settling = m != NULL && !MvElsewhere(m) && (!m->started || (fabsf(m->turning) > 0.05f && fabsf(m->speed) < 0.2f));
    ReleaseSRWLockShared(&g_mvLock);
    return settling;
}

/* ---- the API ---- */

#include "movers_conf.c" /* SDK 62: HfMoverDef blocks -> MvConf, defaults, refusals */

#include "movers_live.c" /* a mover defined again, or its mod updated while the game runs */

/* SDK 35, add_mover: HellForge moves the entity's units (hellforge_move.h). Any time, best from hellforge_mod_init.
 * SDK 54: again on the game thread, it replaces the definition. 0 done, 1 refused (the log says why). */
/* add_mover's log lines for a new mover. */
static void MvAddLog(HfMod* mod, const MvConf* d, uint32_t asked)
{
    static const char* const kWater[] = {"", "wades", "stays dry", "floats", "sinks"};
    const char* verb = MvModeOf(asked)->log;
    if (d->mode == HF_MOVE_GAME) ApiLog(mod, "add_mover(%016llx): %s", (unsigned long long)d->entity, verb);
    else ApiLog(mod, "add_mover(%016llx): %s, %.1f m/s (%.1f back), %s at %.0f deg/s, brakes %.1f m/s2, %s (%.2f m)%s", (unsigned long long)d->entity,
        verb, (double)d->speed, (double)d->reverse_speed, d->turn_radius > 0 ? "turns like a vehicle" : "turns on the spot",
        (double)d->turn_rate, (double)d->brake, MvPhysical(d->mode) ? "crosses water" : kWater[d->water], (double)d->wade_depth, d->drive ? ", its own push" : "");
    if (MvModeOf(d->mode)->body == MV_BODY_PUSHED)
        ApiLog(mod, "add_mover(%016llx): holds %.2f m up, %.0f kg (%.0f%% carried by its data), %.1f Hz", (unsigned long long)d->entity,
            (double)d->hover.height, (double)d->hover.mass, (double)(d->hover.carried * 100), (double)d->hover.stiffness);
}

static int ApiAddMover(HfMod* mod, const HfMoverDef* in)
{
    MvConf d;
    const char* why = MvRefusal(in, &d);
    if (why) { ApiLog(mod, "add_mover: refused: %s", why); return 1; }
    /* Readers walk g_mvDefs up to the count without a lock, so a slot is written whole before the count covers it. */
    static SRWLOCK addLock = SRWLOCK_INIT;
    const uint32_t asked = d.mode, axles = MvModeOf(asked)->axles;
    if (axles) d.mode = HF_MOVE_DRIVE; /* one driver from here on, with its axles */
    char changes[512];
    AcquireSRWLockExclusive(&addLock);
    const LONG at = g_mvDefCount, dup = MvSlotOf(d.entity, at);
    if (dup < 0 && at < MV_DEFS)
    {
        g_mvDefs[at] = MvMade(mod, &d, asked, axles);
        InterlockedExchange(&g_mvDefCount, at + 1);
    }
    const int take = dup >= 0 && MvTakeable(&g_mvDefs[dup], mod);
    const char* again = dup >= 0 && !take ? MvRedefine(mod, dup, &d, asked, axles, changes, sizeof changes) : NULL;
    ReleaseSRWLockExclusive(&addLock);
    if (take)
    {
        const MvDef fresh = MvMade(mod, &d, asked, axles);
        return MvRedefined(mod, d.entity, MvTake(mod, dup, &fresh), "taken over from the version before");
    }
    if (dup >= 0) return MvRedefined(mod, d.entity, again, changes);
    if (at >= MV_DEFS) { ApiLog(mod, "add_mover: refused: %d movers already", MV_DEFS); return 1; }
    MvAddLog(mod, &d, asked);
    MvStart();
    HvStart(); /* any mover with a driver's seat is driven from it */
    return 0;
}

/* SDK 35, mover_input: a driver's throttle and steer for the next half second. Game thread, on the host. 0 taken. */
static int ApiMoverInput(HfMod* mod, uint32_t entity, const HfMoverInput* in)
{
    if (!WcGameThread(mod, "mover_input") || in == NULL || in->size < HF_MOVER_INPUT_SIZE_35 || g_mvPushThread == GetCurrentThreadId()) return 1;
    HfMoverInput all;
    memset(&all, 0, sizeof all);
    memcpy(&all, in, in->size < sizeof all ? in->size : sizeof all);
    in = &all;
    if (!isfinite(all.throttle + all.steer + all.strafe + all.lift + all.boost)) return 1; /* MvClamp lets a NaN through, and it would reach the body */
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = MvUnitOf(entity);
    if (m != NULL && MvElsewhere(m)) m = NULL; /* the machine that moves it takes its inputs */
    if (m != NULL)
    {
        m->throttle = MvClamp(in->throttle, -1, 1); m->steer = MvClamp(in->steer, -1, 1); m->inputAge = 0;
        m->strafe = MvClamp(in->strafe, -1, 1); m->lift = MvClamp(in->lift, -1, 1); m->boost = MvClamp(in->boost, 0, 1);
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    return m == NULL;
}

/* A unit's state as mover_state gives it. Under g_mvLock. */
static void MvSnapshot(const MvUnit* m, HfMoverState* s)
{
    memset(s, 0, sizeof *s);
    s->size = sizeof *s;
    if (m == NULL) return;
    s->status = m->started || MvElsewhere(m) ? m->status : HF_MOVER_WAITING; s->driver = m->driver;
    memcpy(s->position, m->pos, 12);
    s->yaw = m->yaw; s->speed = m->speed; s->turning = m->turning; s->throttle = m->throttle; s->steer = m->steer;
    s->height = m->height; s->water_depth = m->waterDepth; s->grade = m->grade; s->driven = m->driven;
    s->pitch = m->pitch; s->roll = m->roll; s->boost_left = m->boostLeft; s->boosting = m->boosting; s->strafe = m->strafe; s->lift = m->lift;
    s->thrust = m->flThrust; s->vertical_speed = m->vz;
    s->launch = m->jet.launch; s->nozzles = m->jet.nozzle; s->water_left = m->jet.water;
}

/* SDK 35, mover_state: how a mover's unit moves (HF_MOVER_...). Any thread; an older size gets its SDK's fields. */
static uint32_t ApiMoverState(HfMod* mod, uint32_t entity, HfMoverState* state)
{
    (void)mod;
    HfMoverState s;
    if (g_mvPushThread == GetCurrentThreadId()) return HF_MOVER_NONE;
    AcquireSRWLockShared(&g_mvLock);
    MvSnapshot(MvUnitOf(entity), &s);
    ReleaseSRWLockShared(&g_mvLock);
    const uint32_t n = state == NULL ? 0 : state->size >= sizeof s ? (uint32_t)sizeof s : state->size >= HF_MOVER_STATE_SIZE_56 ? HF_MOVER_STATE_SIZE_56
        : state->size >= HF_MOVER_STATE_SIZE_37 ? HF_MOVER_STATE_SIZE_37
        : state->size >= HF_MOVER_STATE_SIZE_36 ? HF_MOVER_STATE_SIZE_36
        : state->size >= HF_MOVER_STATE_SIZE_35 ? HF_MOVER_STATE_SIZE_35 : 0;
    s.size = n;
    if (n) memcpy(state, &s, n);
    return s.status;
}

/* SDK 35, ai_drive: the custom AI drives the mover of `entity` (add_mover first). Any time. 0 done, 1 refused. */
static int ApiAiDrive(HfMod* mod, uint64_t entity, const HfAiDrive* in)
{
    if (in != NULL && in->size < offsetof(HfAiDrive, engage_range)) { ApiLog(mod, "ai_drive: refused: HfAiDrive's size"); return 1; }
    const char* fight = in != NULL ? AcSet(entity, in, 0) : NULL;
    if (fight) { ApiLog(mod, "ai_drive(%016llx): refused: %s", (unsigned long long)entity, fight); return 1; }
    LONG d = 0;
    while (d < g_mvDefCount && g_mvDefs[d].def.entity != entity) d++;
    if (d == g_mvDefCount) { ApiLog(mod, "ai_drive(%016llx): refused: add_mover it first", (unsigned long long)entity); return 1; }
    MvDef* m = MvDefFor(mod, d);
    if (in == NULL)
    {
        if (m->mod != mod) { ApiLog(mod, "ai_drive(%016llx): refused: another mod's mover", (unsigned long long)entity); return 1; }
        m->ai = 0;
        ApiLog(mod, "ai_drive(%016llx): the custom AI lets go of it", (unsigned long long)entity);
        return 0;
    }
    if (m->def.mode == HF_MOVE_WHEELS) { ApiLog(mod, "ai_drive(%016llx): refused: an empty wheeled vehicle ignores inputs", (unsigned long long)entity); return 1; }
    if (m->def.mode == HF_MOVE_GAME) { ApiLog(mod, "ai_drive(%016llx): refused: the game moves an HF_MOVE_GAME vehicle", (unsigned long long)entity); return 1; }
    HfAiObey obey;
    memset(&obey, 0, sizeof obey);
    obey.size = sizeof obey; obey.entity = entity; obey.range = in->range; obey.follow_distance = in->follow_distance;
    obey.hold_radius = in->hold_radius; obey.start_order = in->start_order; obey.nav_preset = in->nav_preset;
    if (ApiAiObey(mod, &obey)) return 1; /* the owner rule: another mod's units keep their fight settings */
    AcSet(entity, in, 1);
    m->arrive = in->arrive_distance > 0 ? in->arrive_distance : 3.0f;
    m->ai = 1;
    ApiLog(mod, "ai_drive(%016llx): the custom AI drives it (slows within %.1f m)", (unsigned long long)entity, (double)m->arrive);
    return 0;
}

#include "movers_kit.c" /* SDK 47: fixed guns and damage zones (MvUnitOf, g_hvImpulse, ActLocalAvatar) */
#include "movers_crash.c" /* SDK 87: after movers_kit.c; impacts and fire */
#include "movers_eject.c" /* SDK 88: ejecting (KitSeated, g_hvVelocity) */
#include "movers_border.c" /* SDK 88: past the mission border (EjSeatOf, MvDefFor) */
#include "movers_arc.c" /* SDK 88: a seat's firing arc (KitSeated, TcamView) */
#include "movers_fly_in.c" /* SDK 90: where a flown-in craft starts (BrLevelMap, HvFirstSurface, MvDefFor) */
#include "movers_drop.c" /* SDK 93: vehicles dropped from orbit (FiSpotUnder, HvSurface, HvAttitude) */
#include "movers_sling_api.c" /* SDK 91: a helicopter's cargo hook (WcEntity, HvBodyOf, MvDefFor) */
#include "movers_view.c" /* SDK 48: mouse_steer (TcamView, KitLocalRoot) */
#include "movers_legs.c" /* SDK 68: legs (JpNodeOf, JpApply, g_tcamSetPose, g_mvUnits) */

/* A mod taken out live, on the game thread: its movers, guns, zones and legs keep their slots for the mod set up again. */
static void MvForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_mvLock);
    MvDefsForget(mod);
    KitForget(mod);
    LgForget(mod);
    CrForget(mod);
    FiForget(mod);
    DrForget(mod);
    SlForget(mod);
    DkForget(mod);
    BrForget(mod);
    ReleaseSRWLockExclusive(&g_mvLock);
    SaForget(mod);
}

/* The table's entries from SDK 35 on (ApiInit). */
#define MV_API ApiAddMover, ApiMoverInput, ApiMoverState, ApiAiDrive

/* SDK 43's add_rail, retired in SDK 62 with HF_MOVE_RAIL: always 0. */
static uint32_t ApiAddRail(HfMod* mod, const void* def)
{
    (void)def;
    ApiLog(mod, "add_rail: refused: rails were removed in SDK 62");
    return 0;
}
#define MV_RAIL_API ApiAddRail
