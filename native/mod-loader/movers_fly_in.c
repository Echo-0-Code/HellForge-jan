/* SDK 90, add_fly_in: a stratagem whose payload is {craft, 0} makes the craft its own transport, and the game spawns it
 * 800 m over the drop spot, off to one side (docs/modding/jets.md "Flying in"). HellForge moves that spawn to where the
 * craft comes from. The dispatcher 0x6ABDB0 and SpawnEntity 0xFDC140 (event_sources.c) both run on the thrower's
 * machine, inside one call, and that machine then moves the craft. Included by movers.c. */

#define FI_DROP 800.0f      /* metres the game spawns a call-in over its spot (0x6A8F00) */
#define FI_ASIDE 201.0f     /* and at most this far beside it */
#define FI_SPOT 0x610u      /* a beacon's record: the spot the game chose, */
#define FI_BEACON 0x3A8u    /* and the beacon itself */
#define FI_WAYS 8
#define FI_LOOKS 8          /* rays down along a way in */
#define FI_EDGE 24.0f       /* metres kept from the map's edge */
#define FI_WAITING 8

typedef struct FiRow { HfMod* mod; HfFlyInDef def; } FiRow;
typedef struct FiWait { uint32_t entity; MvArrive arrive; } FiWait;
typedef float (*FiGroundFn)(float x, float y, float top);

static FiRow g_fiRows[MV_DEFS]; /* written under g_mvLock */
static void* g_fiRowsNext[MV_DEFS]; /* live_slots.c */
static volatile LONG g_fiCount;
static volatile LONG g_drCount; /* movers_drop.c (SDK 93) */
static FiWait g_fiWaiting[FI_WAITING]; /* spawned, not yet a mover's unit: the game thread's */
static uint32_t g_fiNext;
static struct { DWORD thread; int depth; float at[3]; const uint8_t* record; } g_fi; /* the call-in under way */

static const FiRow* FiRowOf(uint64_t resource)
{
    for (LONG i = 0; i < g_fiCount; i++) if (g_fiRows[i].def.entity == resource && !ModGone(g_fiRows[i].mod)) return &g_fiRows[i];
    return NULL;
}

static int FiFliesIn(uint64_t resource) { return FiRowOf(resource) != NULL; }

/* The highest ground at (x, y) under `top`; -1e9 where no ray hits. */
static float FiGround(float x, float y, float top)
{
    HfSight how = {sizeof how, {0, 0, 0, 0}, 0, 0};
    const float from[3] = {x, y, top}, to[3] = {x, y, top - 1200.0f};
    float z;
    return HvFirstSurface(&how, from, to, &z) ? z : -1e9f;
}

/* Where a call-in lands: the spot in the beacon's record when it is the one `at` was made from, else the beacon. */
static int FiSpot(const float at[3], const uint8_t* record, float spot[3])
{
    static const float none[3];
    if (record == NULL) return 0;
    if (!SafeRead((uintptr_t)record + FI_SPOT, spot, 12) && fabsf(at[2] - spot[2] - FI_DROP) < 1 && hypotf(at[0] - spot[0], at[1] - spot[1]) < FI_ASIDE) return 1;
    return !SafeRead((uintptr_t)record + FI_BEACON, spot, 12) && memcmp(spot, none, 12) != 0 && at[2] - spot[2] > -60 && at[2] - spot[2] < FI_DROP + 60 &&
        hypotf(at[0] - spot[0], at[1] - spot[1]) < FI_ASIDE + 60;
}

/* A way in along `out` (from the spot outward): the lowest height that clears its ground, or 1e9 past the map's edge. */
static float FiWay(const HfFlyInDef* d, const float spot[3], const float out[2], float dist, const BrMap* map, FiGroundFn ground)
{
    const float x = spot[0] + out[0] * dist, y = spot[1] + out[1] * dist;
    if (map != NULL && fmaxf(fabsf(x - map->middle), fabsf(y - map->middle)) > map->half - FI_EDGE) return 1e9f;
    float top = -1e9f;
    for (int k = 1; k <= FI_LOOKS; k++)
    {
        const float s = dist * (float)k / FI_LOOKS;
        top = fmaxf(top, ground(spot[0] + out[0] * s, spot[1] + out[1] * s, spot[2] + 600));
    }
    return fmaxf(spot[2] + d->from_height, top + FA_CLEAR);
}

/* Where it starts: from behind the way the drop faces, or the way nearest to that which lets it come in lower. A map too
 * small for from_distance shortens it, down to straight above the spot. */
static void FiPlan(const HfFlyInDef* d, const float spot[3], const float facing[2], const BrMap* map, FiGroundFn ground, MvArrive* a, float start[3])
{
    static const int kTurn[FI_WAYS] = {0, 1, -1, 2, -2, 3, -3, 4};
    const float behind = atan2f(-facing[1], -facing[0]);
    float best = 1e9f, way[2] = {0, 0}, dist = d->from_distance;
    for (; best >= 1e9f && dist > 20; dist *= 0.5f)
        for (int k = 0; k < FI_WAYS; k++)
        {
            const float turn = behind + (float)kTurn[k] * MV_PI / 4, out[2] = {cosf(turn), sinf(turn)};
            const float height = FiWay(d, spot, out, dist, map, ground);
            if (height < best - 1) { best = height; way[0] = out[0] * dist; way[1] = out[1] * dist; }
        }
    if (best >= 1e9f) best = spot[2] + d->from_height;
    start[0] = spot[0] + way[0]; start[1] = spot[1] + way[1]; start[2] = best;
    *a = (MvArrive){.phase = FA_COMING, .spot = {spot[0], spot[1], spot[2]}, .cruise = best, .speed = d->speed, .sink = d->land_rate,
        .limit = 2 * hypotf(way[0], way[1]) / d->speed + 30, .ahead = -1e9f};
}

static const BrMap* FiMap(BrMap* map)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t g, level;
    return game && EvpPtr(game + WC_GAME, &g) && EvpPtr(g + MV_GAME_LEVEL, &level) && BrLevelMap(level, map) ? map : NULL;
}

/* Metres from p along the level `way` to the mission border: 0 past it, no end to them without a mission's map. */
static float FiRoom(const float p[3], const float way[2])
{
    BrMap map;
    if (!FiMap(&map)) return 1e9f;
    const float x = p[0] - map.middle, y = p[1] - map.middle, along = x * way[0] + y * way[1], in = map.radius * map.radius - x * x - y * y;
    return in > 0 ? sqrtf(along * along + in) - along : 0;
}

static void FiCallBegin(const float* position, const void* record)
{
    if ((!g_fiCount && !g_drCount) || position == NULL) return;
    memcpy(g_fi.at, position, 12);
    g_fi.record = record;
    g_fi.depth = 0;
    g_fi.thread = GetCurrentThreadId();
}

static void FiCallEnd(void) { if (g_fi.thread == GetCurrentThreadId()) g_fi.thread = 0; }

/* The landing spot of what the call-in under way spawns with `pose`. 0: none found. */
static int FiSpotUnder(const float pose[16], float spot[3])
{
    if (!FiSpot(g_fi.at, g_fi.record, spot))
    {
        const float z = FiGround(g_fi.at[0], g_fi.at[1], g_fi.at[2] + 1);
        if (z < -1e8f) return 0;
        spot[0] = g_fi.at[0]; spot[1] = g_fi.at[1]; spot[2] = z;
    }
    for (int k = 0; k < 2; k++) spot[k] += pose[12 + k] - g_fi.at[k]; /* the row's own offset for this one */
    return 1;
}

static void EsFacingPose(float pose[16], const float position[3], const float facing[2]); /* entity_spawn.c */
/* The craft's spawn block (+8 its pose), before the game reads it: its start in place of the point over the spot. */
static void FiDeliver(const FiRow* row, uint32_t entity, uint8_t* info)
{
    float pose[16], spot[3], start[3];
    memcpy(pose, info + 8, 64);
    if (!FiSpotUnder(pose, spot)) { ApiLog(row->mod, "fly-in: entity %u: no landing spot found; it drops as the game has it", entity); return; }
    FiWait* wait = &g_fiWaiting[g_fiNext++ % FI_WAITING];
    BrMap map;
    wait->entity = entity;
    FiPlan(&row->def, spot, pose + 4, FiMap(&map), FiGround, &wait->arrive, start);
    const float to[2] = {spot[0] - start[0], spot[1] - start[1]};
    const int above = hypotf(to[0], to[1]) < 1;
    EsFacingPose(pose, start, above ? NULL : to);
    memcpy(info + 8, pose, 64);
    if (row->mod) ApiLog(row->mod, "fly-in: entity %u comes from %.1f %.1f %.1f to %.1f %.1f %.1f", entity, (double)start[0], (double)start[1], (double)start[2],
        (double)spot[0], (double)spot[1], (double)spot[2]);
}

static void DrCalled(uint32_t entity, uint64_t resource, uint8_t* info); /* movers_drop.c */
/* Around SpawnEntity. Only what the call-in itself spawns is flown in: a Pelican's cargo spawns inside the Pelican's spawn. */
static void FiSpawnBegin(uint32_t entity, uint64_t resource, const uint8_t* info)
{
    if (g_fi.thread != GetCurrentThreadId() || g_fi.depth++ > 0 || info == NULL) return;
    const FiRow* row = FiRowOf(resource);
    uint8_t* block = (uint8_t*)(uintptr_t)info; /* the caller's own, on its stack */
    if (row != NULL) FiDeliver(row, entity, block);
    else DrCalled(entity, resource, block);
}

static void FiSpawnEnd(void) { if (g_fi.thread == GetCurrentThreadId()) g_fi.depth--; }

/* A new unit of a mover: HellForge flies it when it was just delivered so. */
static void FiSpawned(MvUnit* m)
{
    for (int i = 0; i < FI_WAITING; i++)
    {
        if (g_fiWaiting[i].entity != m->entity || !m->entity) continue;
        m->arrive = g_fiWaiting[i].arrive;
        m->lastSurface = m->arrive.spot[2];
        g_fiWaiting[i].entity = 0;
        return;
    }
}

static void FiHeard(HfMod* mod, const HfStratagemEvent* e, void* user) { (void)mod; (void)e; (void)user; }

/* A listener keeps the activation hook in place. 0: refused (logged). */
static int FiListens(void)
{
    static volatile LONG heard;
    if (InterlockedCompareExchange(&heard, 1, 0) || ApiSubscribe(&g_mvMod, HF_ON_STRATAGEM, (HfListener)(void (*)(void))FiHeard, NULL, 0)) return 1;
    InterlockedExchange(&heard, 0);
    return 0;
}

/* A jet whose nozzles can hold it up lands on them as a helicopter does on its rotor. */
static int FiHovers(const MvConf* d) { return d->mode == HF_MOVE_HELI || JtVtol(d); }
static float FiSpeed(const MvConf* d) { return d->mode == HF_MOVE_HELI ? d->speed : d->vtol.hover_speed; }

/* *d from the mod's values with the defaults; heli: the mover it is for, NULL when it isn't a craft of this mod. */
static const char* FiRefusal(const HfFlyInDef* in, const MvConf* heli, HfFlyInDef* d)
{
    if (in == NULL || in->size < sizeof *in || in->entity == 0) return "no HfFlyInDef, its size or its entity";
    if (heli == NULL || !FiHovers(heli)) return "add_mover it first, from this mod, as HF_MOVE_HELI or an HF_MOVE_PLANE with plane.vtol";
    *d = *in;
    MvOr(&d->from_distance, 400); MvOr(&d->from_height, 60); MvOr(&d->speed, FiSpeed(heli)); MvOr(&d->land_rate, 1.5f);
    if (!AiIn(d->from_distance, 50, 800) || !AiIn(d->from_height, 20, 300)) return "from_distance 50 .. 800, from_height 20 .. 300";
    if (!AiIn(d->speed, 1, FiSpeed(heli)) || !AiIn(d->land_rate, 0.5f, 4)) return "speed 1 .. drive.speed (a jet: vtol.hover_speed), land_rate 0.5 .. 4";
    return NULL;
}

/* MvForget's part for the fly-ins (live_slots.c). */
static void FiForget(const HfMod* mod)
{
    for (LONG i = 0; i < g_fiCount; i++) SlotRowForget(mod, &g_fiRows[i], sizeof g_fiRows[i], &g_fiRowsNext[i]);
}

/* 0 done, 1 refused (logged). A second one for the entity replaces the first. */
static int ApiAddFlyIn(HfMod* mod, const HfFlyInDef* in)
{
    if (MvInDrive(mod, "add_fly_in")) return 1;
    HfFlyInDef d;
    const LONG slot = in != NULL && in->size >= sizeof *in ? MvSlotOf(in->entity, g_mvDefCount) : -1;
    const MvDef* def = slot >= 0 ? MvDefFor(mod, slot) : NULL;
    const char* why = FiRefusal(in, def != NULL && def->mod == mod ? &def->def : NULL, &d);
    if (why == NULL && !FiListens()) why = "call-ins can't be heard (see above)";
    if (why != NULL) { ApiLog(mod, "add_fly_in: refused: %s", why); return 1; }
    AcquireSRWLockExclusive(&g_mvLock);
    LONG at = 0;
    while (at < g_fiCount && g_fiRows[at].def.entity != d.entity) at++;
    const FiRow row = {mod, d}; /* a row a mover: there are never more */
    const int done = SlotRowPut(mod, &g_fiRows[at], &row, sizeof row, &g_fiRowsNext[at]);
    if (at == g_fiCount) InterlockedExchange(&g_fiCount, at + 1);
    ReleaseSRWLockExclusive(&g_mvLock);
    if (!done) { ApiLog(mod, "add_fly_in: refused: out of memory"); return 1; }
    ApiLog(mod, "add_fly_in(%016llx): called in without a transport, it comes from %.0f m away and %.0f m up at %.0f m/s", (unsigned long long)d.entity,
        (double)d.from_distance, (double)d.from_height, (double)d.speed);
    return 0;
}
