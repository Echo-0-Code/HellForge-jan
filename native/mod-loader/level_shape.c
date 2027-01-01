/* level_shape (SDK 118) and boss_mission_shape (SDK 120): a link on the generator's op dispatcher (game.dll 0xC14950, one
 * record per call). The mod's heights go into the arrays the renderer reads (level_shape_core.h) before
 * CalculateCornerDownhill (op 44; the minimap's program has none: before op 60), and passes are left out by skipping their
 * record. A boss mission's own shape goes before the level_shape. HF_LEVEL_PLAN (SDK 121) is in level_clear.h.
 * Trees are the engine's SpeedTree scatter: it asks game.dll 0x137B6C0 for one tile's instances of one tree type (entry
 * +0, the resource's name), and the link drops tall ones by their spot. Every machine generates alike.
 * Included by hellforge_modloader.c after perf_all.c (the dispatcher's pins). */

#include "level_shape_core.h"

#define BOSS_SHAPES 12 /* BOSS_MAX (boss_missions.c, included later) */
static int BossMissionNow(void);                                 /* boss_missions.c */
static uint32_t BossMissionSetUp(const HfMod* mod, uint32_t* difficulty); /* boss_missions.c */
static int SlotWaits(const HfMod* owner, const HfMod* mod); /* live_slots.c */
static int BossMissionOf(const HfMod* mod, uint32_t mission);    /* boss_missions.c */

#define LS_RENDER_CASE 0xC16257u /* the dispatcher's RenderHeightmapVoronoi case: record + 8 to 0xF499B0 */
#define LS_RENDER_INIT 0xF49940u /* that pass's setup: the area count through the record's +0xE0 */
#define LS_OP_HEIGHTS_DONE 44u
#define LS_OP_RENDER 60u
#define LS_MAX_OPS 256u

static const uint8_t kLsCasePin[] = {0x80,0x3f,0x00,0x74,0x14,0x4d,0x8b,0xc7,0x48,0x8d,0x4e,0x08,0x48,0x8b,0xd6,0xe8,0x45,0x37,0x33,0x00};
static const uint8_t kLsInitPin[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,
    0x20,0x48,0x8b,0x81,0xd8,0x00,0x00,0x00,0x49,0x8b,0xf8,0x48,0x8b,0xf2,0x48,0x8b,0xe9};

#define LS_OP_SCATTER 149u     /* InitializeScatter: the tree types are registered by now */
#define LS_OP_FAR_SCATTER 74u  /* RenderFarScatter */
#define LS_SPAWN 0x137B6C0u    /* game.dll: one scatter tile's instances of one tree type */
#define LS_TREE_LIST 0x3328F90u /* game.dll: the tree types, LS_TREE_ENTRY bytes each, the name at +0 */
#define LS_TREE_COUNT 0x346BF90u
#define LS_TREE_ENTRY 0x2860u
#define LS_SPEEDTREE 0xE985C5F61C169997ull /* murmur64("speedtree") */
#define LS_API 0x3326308u      /* game.dll: the engine's C API; +0x10 its Application table */
#define LS_CAN_GET 0x388u
#define LS_RESOURCE_DATA 0x3F8u
#define LS_INSTANCE 0x30u      /* an instance: x, y at +0, its scale at +0xC */
#define LS_TALL 6.0f           /* m: from this height a tree is thinned */
#define LS_MAX_TREES 1024u
#define LS_KEEP_ALL 1000

static const uint8_t kLsSpawnPin[] = {0x48,0x8b,0xc4,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x57,0x48,0x81,0xec,0x00,0x01,0x00,
    0x00,0x4c,0x8b,0xbc,0x24,0x70,0x01,0x00,0x00,0x41,0x8b,0xf8};

typedef uint32_t (*LsSpawnFn)(uint64_t x, uint64_t y, uint64_t n, uint64_t unused, void* out, uint64_t most, const void* entry);
typedef struct LsTree { uint64_t name; float height; } LsTree;

static ScDispatchFn g_lsNext;
static LsSpawnFn g_lsSpawnNext;
static SRWLOCK g_lsLock = SRWLOCK_INIT;
static HfLevelShape g_lsShape; /* g_lsLock */
static HfMod* g_lsMod;         /* g_lsLock: NULL, off */
static HfLevelShape g_lsWaitShape; /* g_lsLock: a live set-up's, until the version before is taken out */
static HfMod* g_lsWaitMod;
static HfLevelShape g_lsMission[BOSS_SHAPES]; /* g_lsLock: a boss mission's own, by its index */
static HfMod* g_lsMissionMod[BOSS_SHAPES];    /* g_lsLock */
static HfLevelShape g_lsWaitMission[BOSS_SHAPES]; /* g_lsLock: as g_lsWaitShape */
static HfMod* g_lsWaitMissionMod[BOSS_SHAPES];
static LsTree g_lsTrees[LS_MAX_TREES];        /* only added to; the generator writes, scatter jobs read */
static volatile LONG g_lsTreeCount;
static volatile LONG g_lsKept = LS_KEEP_ALL;  /* of 1000 tall trees, on the map now up */

/* HF_LEVEL_THIN_TREES: the trees come from the engine's SpeedTree scatter, which asks game.dll 0x137B6C0 for one tile's
 * instances of one tree type (entry: +0 the speedtree resource's name). The link drops a share of the tall ones from its
 * answer. A type's height is read from its resource when the map is generated: +0xD8 the SpeedTree core, whose +0x570 is
 * the box's middle and +0x57C its half height in metres. */

/* A tree stays when its spot's hash is below `kept` of 1000: the same answer on every machine. */
static int LsStays(float x, float y, LONG kept)
{
    uint32_t a, b;
    memcpy(&a, &x, 4);
    memcpy(&b, &y, 4);
    uint64_t h = ((uint64_t)a << 32 | b) * 0x9E3779B97F4A7C15ull;
    return (h >> 40) % 1000u < (uint64_t)kept;
}

/* The instances that stay, moved up; their count. */
static uint32_t LsThin(uint8_t* out, uint32_t count, float height, LONG kept)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        const uint8_t* at = out + (size_t)i * LS_INSTANCE;
        float spot[2], scale;
        memcpy(spot, at, 8);
        memcpy(&scale, at + 0xC, 4);
        if (height * scale >= LS_TALL && !LsStays(spot[0], spot[1], kept)) continue;
        if (n != i) memcpy(out + (size_t)n * LS_INSTANCE, at, LS_INSTANCE);
        n++;
    }
    return n;
}

#include "level_clear.h"

static float LsTreeHeight(uint64_t name)
{
    const LONG count = g_lsTreeCount;
    for (LONG i = 0; i < count; i++)
        if (g_lsTrees[i].name == name) return g_lsTrees[i].height;
    return 0.0f;
}

static uint32_t LsSpawn(uint64_t x, uint64_t y, uint64_t n, uint64_t unused, void* out, uint64_t most, const void* entry)
{
    uint32_t count = g_lsSpawnNext(x, y, n, unused, out, most, entry);
    const LONG kept = g_lsKept;
    if (out == NULL || count > (uint32_t)most) return count;
    count = LsOutside((uint8_t*)out, count, &g_lsClear);
    if (kept >= LS_KEEP_ALL) return count;
    const float height = LsTreeHeight(*(const uint64_t*)entry);
    return height > 0.0f ? LsThin((uint8_t*)out, count, height, kept) : count;
}

/* A speedtree resource's top above its root, metres; 0 when it does not read. */
static float LsHeightOf(uint64_t resource)
{
    uint64_t core = 0;
    float middle = 0, half = 0;
    if (resource == 0 || SafeRead(resource + 0xD8, &core, 8) || core == 0 || SafeRead(core + 0x570, &middle, 4) ||
        SafeRead(core + 0x57C, &half, 4)) return 0.0f;
    const float top = middle + half;
    return top > 0.0f && top < 500.0f ? top : 0.0f;
}

typedef uint8_t (*LsCanGetFn)(uint64_t type, uint64_t name);
/* resource_data takes the name first, unlike can_get (exe 0x3219D0; game.dll 0xFC4382 calls it so). */
typedef uint64_t (*LsResourceFn)(uint64_t name, uint64_t type);

/* The height of every registered tree type not yet known. */
static void LsReadTrees(HfMod* mod, uintptr_t game, LsCanGetFn canGet, LsResourceFn resource)
{
    uint32_t types = 0;
    if (SafeRead(game + LS_TREE_COUNT, &types, 4) || types > LS_MAX_TREES) return;
    LONG count = g_lsTreeCount, tall = 0, added = 0;
    for (uint32_t i = 0; i < types && count < (LONG)LS_MAX_TREES; i++)
    {
        uint64_t name = 0;
        if (SafeRead(game + LS_TREE_LIST + (uintptr_t)i * LS_TREE_ENTRY, &name, 8) || name == 0 || LsTreeHeight(name) > 0.0f ||
            !canGet(LS_SPEEDTREE, name)) continue;
        const float height = LsHeightOf(resource(name, LS_SPEEDTREE));
        if (height <= 0.0f) continue;
        g_lsTrees[count].name = name;
        g_lsTrees[count].height = height;
        InterlockedExchange(&g_lsTreeCount, ++count);
        added++;
        if (height >= LS_TALL && tall++ < 40)
            ApiLog(mod, "level_shape: tree %016llx is %.1f m tall", (unsigned long long)name, (double)height);
    }
    if (added) ApiLog(mod, "level_shape: %ld new tree types read, %ld of them %.0f m or taller", added, tall, (double)LS_TALL);
}

static void LsTreesNow(HfMod* mod)
{
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    uint64_t api = 0, application = 0, canGet = 0, resource = 0;
    if (game == 0 || SafeRead(game + LS_API, &api, 8) || SafeRead(api + 0x10, &application, 8) ||
        SafeRead(application + LS_CAN_GET, &canGet, 8) || SafeRead(application + LS_RESOURCE_DATA, &resource, 8) ||
        canGet == 0 || resource == 0)
    {
        ApiLog(mod, "level_shape: the engine's resources do not read; the trees stay");
        return;
    }
    LsReadTrees(mod, game, (LsCanGetFn)(uintptr_t)canGet, (LsResourceFn)(uintptr_t)resource);
}

/* The ops a shape leaves out; a skipped record is just stepped over, as these passes only add. Op 62 would flatten zone
 * cells to their type's own height, over the mod's. */
static int LsSkips(uint32_t op, const HfLevelShape* s)
{
    switch (op)
    {
    case 62: return s->height != NULL;                        /* ForceFlattenZones */
    case 9: case 43: case 184: return (s->flags & HF_LEVEL_NO_ROCKS) != 0; /* route, subregion and city road stamps */
    case 171: return (s->flags & (HF_LEVEL_NO_ROCKS | HF_LEVEL_NO_SLOPE_ROCKS)) != 0; /* rock formations on slopes */
    case 130: return (s->flags & HF_LEVEL_NO_OUTPOSTS) != 0;  /* GenerateOutpostLocations */
    case 142: case 160: return (s->flags & HF_LEVEL_NO_POIS) != 0; /* satellite and exploration locations */
    default: return 0;
    }
}

/* The shape for the map being generated: the set-up boss mission's own, else the level_shape. NULL: none. */
static HfMod* LsPick(HfLevelShape* shape)
{
    int any = 0;
    AcquireSRWLockShared(&g_lsLock);
    for (int i = 0; i < BOSS_SHAPES; i++) any |= g_lsMissionMod[i] != NULL;
    ReleaseSRWLockShared(&g_lsLock);
    const int mission = any ? BossMissionNow() : -1;
    AcquireSRWLockShared(&g_lsLock);
    HfMod* mod = g_lsMod;
    *shape = g_lsShape;
    if (mission >= 0 && mission < BOSS_SHAPES && g_lsMissionMod[mission] != NULL && !ModGone(g_lsMissionMod[mission]))
    {
        mod = g_lsMissionMod[mission];
        *shape = g_lsMission[mission];
    }
    ReleaseSRWLockShared(&g_lsLock);
    return mod != NULL && !ModGone(mod) ? mod : NULL;
}

static void LsShapeNow(uint64_t records, uint64_t context, uint32_t end, const HfLevelShape* s, HfMod* mod)
{
    uint64_t level = 0;
    uint32_t extent = 0, op = 0;
    if (SafeRead(context + 8, &level, 8) || SafeRead(level + 0x2C, &extent, 4) || extent < 512 || extent > 65536)
    {
        ApiLog(mod, "level_shape: the map's size does not read; the game's ground stays");
        return;
    }
    for (uint32_t i = 0; i < end && i < LS_MAX_OPS; i++)
    {
        uint64_t record = records + (uint64_t)i * SC_RECORD;
        if (SafeRead(record, &op, 4) || op != LS_OP_RENDER) continue;
        LsData data;
        LsDone done;
        if ((s->flags & HF_LEVEL_PLAN) && LsDataOf(SafeRead, (uintptr_t)record, &data)) LsPlan(context, &data, (float)extent, s, mod);
        if (s->height == NULL) return;
        if (!LsDataOf(SafeRead, (uintptr_t)record, &data) || !LsApply(SafeRead, &data, (float)extent, s->height, s->user, &done))
        {
            ApiLog(mod, "level_shape: the height arrays do not read; the game's ground stays");
            return;
        }
        ApiLog(mod, "level_shape: %u of %u areas and %u corners set (%u left alone); map %u m, middle (%.0f, %.0f); the "
            "game's heights were %.1f to %.1f m", done.areas, data.areaCount, done.corners, done.bad, extent,
            (double)done.middleX, (double)done.middleY, (double)done.low, (double)done.high);
        return;
    }
}

static int LsProgramHas(uint64_t records, uint32_t end, uint32_t wanted)
{
    uint32_t op = 0;
    for (uint32_t i = 0; i < end && i < LS_MAX_OPS; i++)
        if (!SafeRead(records + (uint64_t)i * SC_RECORD, &op, 4) && op == wanted) return 1;
    return 0;
}

/* 1 when this call starts a record that runs (the dispatcher's own mask test), with its index and op. */
static int LsStarts(uint64_t records, uint64_t index, uint64_t end, uint64_t phase, uint64_t mask, uint32_t* i, uint32_t* op)
{
    uint32_t flags = 0;
    uint8_t going = 1;
    if (SafeRead((uintptr_t)index, i, 4) || *i >= (uint32_t)end || SafeRead((uintptr_t)phase, &going, 1) || going) return 0;
    uintptr_t record = (uintptr_t)records + (uint64_t)*i * SC_RECORD;
    if (SafeRead(record, op, 4)) return 0;
    return (uint32_t)mask == 0 || (!SafeRead(record + 0x1998, &flags, 4) && !(flags & (uint32_t)mask));
}

/* The generator's own call, and what follows the levels' spawning once it is through. */
static uint64_t LsNext(uint64_t records, uint64_t context, uint64_t index, uint64_t end, uint64_t phase, uint64_t mask)
{
    uint32_t before = 0, after = 0, op = 0;
    const int spawning = g_lsClear.radius > 0 && !SafeRead((uintptr_t)index, &before, 4) && before < LS_MAX_OPS &&
        !SafeRead((uintptr_t)records + (uint64_t)before * SC_RECORD, &op, 4) && op == LS_OP_SPAWN_STAMPS;
    const uint64_t result = g_lsNext(records, context, index, end, phase, mask);
    if (spawning && !SafeRead((uintptr_t)index, &after, 4) && after > before)
        LsClearStamps((uintptr_t)records + (uint64_t)before * SC_RECORD, (uintptr_t)context);
    return result;
}

/* phase: 0 on a record's first call, 1 while it goes on. */
static uint64_t LsDispatch(uint64_t records, uint64_t context, uint64_t index, uint64_t end, uint64_t phase, uint64_t mask)
{
    HfLevelShape shape;
    uint32_t i = 0, op = 0;
    if (!LsStarts(records, index, end, phase, mask, &i, &op)) return LsNext(records, context, index, end, phase, mask);
    if (i == 0) g_lsClear.radius = 0; /* a new map */
    HfMod* mod = LsPick(&shape);
    const int thin = mod != NULL && (shape.flags & HF_LEVEL_THIN_TREES) != 0;
    InterlockedExchange(&g_lsKept, thin ? (LONG)(shape.trees * 1000.0f + 0.5f) : LS_KEEP_ALL);
    if (mod == NULL) return LsNext(records, context, index, end, phase, mask);
    if (thin && (op == LS_OP_SCATTER || op == LS_OP_FAR_SCATTER)) LsTreesNow(mod);
    if (LsSkips(op, &shape))
    {
        *(uint32_t*)(uintptr_t)index = i + 1;
        ApiLog(mod, "level_shape: generator step %u (op %u) left out", i, op);
        return 0;
    }
    if ((shape.height != NULL || (shape.flags & HF_LEVEL_PLAN)) && (op == LS_OP_HEIGHTS_DONE ||
        (op == LS_OP_RENDER && !LsProgramHas(records, (uint32_t)end, LS_OP_HEIGHTS_DONE))))
        LsShapeNow(records, context, (uint32_t)end, &shape, mod);
    return LsNext(records, context, index, end, phase, mask);
}

static int LsHook(void) /* g_lsLock held */
{
    if (g_lsNext != NULL) return 1;
    uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    if (game == 0 || !PinMatches(game + SC_DISPATCH, kScDispatchPin, sizeof kScDispatchPin) ||
        !PinMatches(game + SC_DECODE, kScDecodePin, sizeof kScDecodePin) ||
        !PinMatches(game + LS_RENDER_CASE, kLsCasePin, sizeof kLsCasePin) ||
        !PinMatches(game + LS_RENDER_INIT, kLsInitPin, sizeof kLsInitPin))
        return 0;
    return LoaderHook("level-shape: the generator's op", game + SC_DISPATCH, (void*)LsDispatch, (void**)&g_lsNext) == 0;
}

static int LsHookTrees(void) /* g_lsLock held */
{
    if (g_lsSpawnNext != NULL) return 1;
    uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    if (game == 0 || !PinMatches(game + LS_SPAWN, kLsSpawnPin, sizeof kLsSpawnPin)) return 0;
    return LoaderHook("level-shape: the trees of a scatter tile", game + LS_SPAWN, (void*)LsSpawn, (void**)&g_lsSpawnNext) == 0;
}

/* A shape as the mod gave it, the fields an older header lacks at zero; why it is refused, or NULL. */
static const char* LsRead1(const HfLevelShape* given, HfLevelShape* shape)
{
    const uint32_t older = offsetof(HfLevelShape, trees);
    memset(shape, 0, sizeof *shape);
    if (given->size < older) return "a wrong size";
    memcpy(shape, given, given->size < sizeof *shape ? given->size : sizeof *shape);
    if ((shape->flags & ~(HF_LEVEL_NO_ROCKS | HF_LEVEL_NO_OUTPOSTS | HF_LEVEL_NO_POIS | HF_LEVEL_THIN_TREES |
            HF_LEVEL_NO_SLOPE_ROCKS | HF_LEVEL_PLAN | HF_LEVEL_KEEP)) ||
        (shape->height == NULL && shape->flags == 0))
        return "unknown flags, or neither a height function nor a flag";
    if ((shape->flags & HF_LEVEL_THIN_TREES) && (given->size < offsetof(HfLevelShape, plan) || !(shape->trees >= 0.0f && shape->trees <= 1.0f)))
        return "the trees kept must be 0 to 1";
    if (!(shape->flags & HF_LEVEL_PLAN) != (shape->plan == NULL)) return "HF_LEVEL_PLAN goes with a plan function";
    if (!(shape->flags & HF_LEVEL_KEEP) != (shape->keep == NULL) || (shape->keep != NULL && shape->plan == NULL))
        return "HF_LEVEL_KEEP goes with a keep and a plan function";
    return NULL;
}

/* 1 when the hooks the shape needs are in. g_lsLock held. */
static const char* LsReady(const HfLevelShape* shape)
{
    if (!LsHook()) return "this game build's generator is not the one HellForge knows";
    if ((shape->flags & HF_LEVEL_PLAN) && !LsClearKnown()) return "this game build's sites are not the ones HellForge knows";
    if ((shape->flags & (HF_LEVEL_THIN_TREES | HF_LEVEL_PLAN)) && !LsHookTrees()) return "this game build's tree scatter is not the one HellForge knows";
    return NULL;
}

static int LsTaken(const HfMod* mod) { return g_lsMod != NULL && g_lsMod != mod && !ModGone(g_lsMod) && !SlotWaits(g_lsMod, mod); }

/* g_lsLock held. A live set-up's shape waits until the version before is taken out (LsForget). */
static void LsSet(HfMod* mod, const HfLevelShape* shape, HfLevelShape* now, HfMod** nowMod, HfLevelShape* wait, HfMod** waitMod)
{
    const int waits = SlotWaits(*nowMod, mod);
    if (shape != NULL) *(waits ? wait : now) = *shape;
    *(waits ? waitMod : nowMod) = shape != NULL ? mod : NULL;
}

/* g_lsLock held. The mod is taken out: its shape goes, and its new version's moves in. */
static void LsDrop(const HfMod* mod, HfLevelShape* now, HfMod** nowMod, const HfLevelShape* wait, HfMod** waitMod)
{
    if (*waitMod == mod) *waitMod = NULL;
    if (*nowMod != mod) return;
    if (*waitMod != NULL) *now = *wait;
    *nowMod = *waitMod;
    *waitMod = NULL;
}

static int ApiLevelShape(HfMod* mod, const HfLevelShape* shape)
{
    if (mod == NULL || ModGone(mod)) return 1;
    HfLevelShape read;
    const char* why = shape != NULL ? LsRead1(shape, &read) : NULL;
    AcquireSRWLockExclusive(&g_lsLock);
    if (why == NULL && LsTaken(mod)) why = "another mod has set the ground's shape";
    if (why == NULL && shape != NULL) why = LsReady(&read);
    if (why == NULL) LsSet(mod, shape != NULL ? &read : NULL, &g_lsShape, &g_lsMod, &g_lsWaitShape, &g_lsWaitMod);
    ReleaseSRWLockExclusive(&g_lsLock);
    if (why != NULL) ApiLog(mod, "level_shape: refused: %s", why);
    return why != NULL;
}

static int ApiBossMissionShape(HfMod* mod, uint32_t mission, const HfLevelShape* shape)
{
    if (mod == NULL || ModGone(mod)) return 1;
    HfLevelShape read;
    const char* why = !BossMissionOf(mod, mission) ? "not a boss mission of this mod's" : NULL;
    if (why == NULL && shape != NULL) why = LsRead1(shape, &read);
    AcquireSRWLockExclusive(&g_lsLock);
    if (why == NULL && shape != NULL) why = LsReady(&read);
    const uint32_t i = mission - 1;
    if (why == NULL) LsSet(mod, shape != NULL ? &read : NULL, &g_lsMission[i], &g_lsMissionMod[i], &g_lsWaitMission[i], &g_lsWaitMissionMod[i]);
    ReleaseSRWLockExclusive(&g_lsLock);
    if (why != NULL) ApiLog(mod, "boss_mission_shape: refused: %s", why);
    return why != NULL;
}

/* The mod is taken out: its functions go with it. */
static void LsForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_lsLock);
    LsDrop(mod, &g_lsShape, &g_lsMod, &g_lsWaitShape, &g_lsWaitMod);
    if (g_lsClearMod == mod)
    {
        g_lsClear.radius = 0;
        g_lsKeep = NULL;
        g_lsClearMod = NULL;
    }
    for (int i = 0; i < BOSS_SHAPES; i++)
        LsDrop(mod, &g_lsMission[i], &g_lsMissionMod[i], &g_lsWaitMission[i], &g_lsWaitMissionMod[i]);
    ReleaseSRWLockExclusive(&g_lsLock);
}
