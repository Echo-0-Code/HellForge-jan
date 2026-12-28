/* level_shape (SDK 118): a mod's own ground, for filming stages and boss maps. A link on the generator's op dispatcher
 * (game.dll 0xC14950, one record per call, shared with scatter-cameras):
 *   - before CalculateCornerDownhill (op 44, the step after the heights, so that slopes are computed from our ground)
 *     the mod's heights go into the arrays the RenderHeightmapVoronoi record (op 60) names (level_shape_core.h). The
 *     minimap's program has no op 44: there it is done before op 60.
 *   - with a height function, ForceFlattenZones (op 62, zone cells flattened to their type's own height) is left out;
 *     the flags leave out stamp and location passes. A skipped record is just stepped over: these passes only add.
 * Everything is generated on each machine, so every player needs the same shape. Included by hellforge_modloader.c after
 * perf_all.c (kScDispatchPin, kScDecodePin, SC_DISPATCH, SC_RECORD). */

#include "level_shape_core.h"

#define LS_RENDER_CASE 0xC16257u /* the dispatcher's RenderHeightmapVoronoi case: record + 8 to 0xF499B0 */
#define LS_RENDER_INIT 0xF49940u /* that pass's setup: the area count through the record's +0xE0 */
#define LS_OP_HEIGHTS_DONE 44u
#define LS_OP_RENDER 60u
#define LS_MAX_OPS 256u

static const uint8_t kLsCasePin[] = {0x80,0x3f,0x00,0x74,0x14,0x4d,0x8b,0xc7,0x48,0x8d,0x4e,0x08,0x48,0x8b,0xd6,0xe8,0x45,0x37,0x33,0x00};
static const uint8_t kLsInitPin[] = {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,
    0x20,0x48,0x8b,0x81,0xd8,0x00,0x00,0x00,0x49,0x8b,0xf8,0x48,0x8b,0xf2,0x48,0x8b,0xe9};

static ScDispatchFn g_lsNext;
static SRWLOCK g_lsLock = SRWLOCK_INIT;
static HfLevelShape g_lsShape; /* g_lsLock */
static HfMod* g_lsMod;         /* g_lsLock: NULL, off */

/* The ops a shape leaves out. */
static int LsSkips(uint32_t op, const HfLevelShape* s)
{
    switch (op)
    {
    case 62: return s->height != NULL;                        /* ForceFlattenZones */
    case 9: case 43: case 171: case 184: return (s->flags & HF_LEVEL_NO_ROCKS) != 0; /* route, subregion and city road
                                                                 stamps; rock formations on slopes */
    case 130: return (s->flags & HF_LEVEL_NO_OUTPOSTS) != 0;  /* GenerateOutpostLocations */
    case 142: case 160: return (s->flags & HF_LEVEL_NO_POIS) != 0; /* satellite and exploration locations */
    default: return 0;
    }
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

/* phase: 0 on a record's first call, 1 while it goes on. */
static uint64_t LsDispatch(uint64_t records, uint64_t context, uint64_t index, uint64_t end, uint64_t phase, uint64_t mask)
{
    HfLevelShape shape;
    AcquireSRWLockShared(&g_lsLock);
    HfMod* mod = g_lsMod;
    shape = g_lsShape;
    ReleaseSRWLockShared(&g_lsLock);
    uint32_t i = 0, op = 0;
    if (mod == NULL || ModGone(mod) || !LsStarts(records, index, end, phase, mask, &i, &op))
        return g_lsNext(records, context, index, end, phase, mask);
    if (LsSkips(op, &shape))
    {
        *(uint32_t*)(uintptr_t)index = i + 1;
        ApiLog(mod, "level_shape: generator step %u (op %u) left out", i, op);
        return 0;
    }
    if (shape.height != NULL && (op == LS_OP_HEIGHTS_DONE ||
        (op == LS_OP_RENDER && !LsProgramHas(records, (uint32_t)end, LS_OP_HEIGHTS_DONE))))
        LsShapeNow(records, context, (uint32_t)end, &shape, mod);
    return g_lsNext(records, context, index, end, phase, mask);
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

/* Why `mod` may not set this shape, or NULL. g_lsLock held. */
static const char* LsRefusal(const HfMod* mod, const HfLevelShape* shape)
{
    if (g_lsMod != NULL && g_lsMod != mod && !ModGone(g_lsMod)) return "another mod has set the ground's shape";
    if (shape == NULL) return NULL;
    if (shape->size < sizeof *shape || (shape->flags & ~(HF_LEVEL_NO_ROCKS | HF_LEVEL_NO_OUTPOSTS | HF_LEVEL_NO_POIS)) ||
        (shape->height == NULL && shape->flags == 0))
        return "a wrong size, unknown flags, or neither a height function nor a flag";
    return LsHook() ? NULL : "this game build's generator is not the one HellForge knows";
}

static int ApiLevelShape(HfMod* mod, const HfLevelShape* shape)
{
    if (mod == NULL || ModGone(mod)) return 1;
    AcquireSRWLockExclusive(&g_lsLock);
    const char* why = LsRefusal(mod, shape);
    if (why == NULL)
    {
        if (shape != NULL) g_lsShape = *shape;
        g_lsMod = shape != NULL ? mod : NULL;
    }
    ReleaseSRWLockExclusive(&g_lsLock);
    if (why != NULL) ApiLog(mod, "level_shape: refused: %s", why);
    return why != NULL;
}

/* The mod is taken out: its function goes with it. */
static void LsForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_lsLock);
    if (g_lsMod == mod) g_lsMod = NULL;
    ReleaseSRWLockExclusive(&g_lsLock);
}
