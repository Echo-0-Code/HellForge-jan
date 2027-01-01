/* level_shape (level_shape.c): the heights go into the generator's arrays by weight, a corner once, in both coordinate
 * layouts; the dispatcher link leaves out the flagged passes and shapes each program once. Included by stats_test.c. */

typedef struct LsFake
{
    uint8_t areas[3 * LS_AREA], vertices[2 * LS_VERTEX], cells[LS_CELL], records[5 * SC_RECORD];
    float corners[2];
    uint64_t edge[2];
    uint32_t cellCount, areaCount;
} LsFake;

static void LsFakeArea(LsFake* f, int i, float x, float y, float h)
{
    float v[3] = {x, y, h};
    memcpy(f->areas + i * LS_AREA + 0x80, v, 12);
}

static float LsFakeHeight(const LsFake* f, int i)
{
    float h;
    memcpy(&h, f->areas + i * LS_AREA + 0x88, 4);
    return h;
}

/* Three areas at the middle, 150 m east and 500 m west of it; a cell whose edge is named twice; records 4, 43, 44, 60. */
static void LsFakeMap(LsFake* f, float middle)
{
    static const uint32_t ops[5] = {4, 43, 44, 130, 60};
    memset(f, 0, sizeof *f);
    f->areaCount = 3, f->cellCount = 1;
    LsFakeArea(f, 0, middle, middle, 20.0f);
    LsFakeArea(f, 1, middle + 150.0f, middle, 20.0f);
    LsFakeArea(f, 2, middle - 500.0f, middle, -8.0f);
    float mid[2] = {middle, middle}, east[2] = {middle + 500.0f, middle};
    memcpy(f->vertices, mid, 8);
    memcpy(f->vertices + LS_VERTEX, east, 8);
    f->corners[0] = 6.0f, f->corners[1] = 6.0f;
    f->edge[0] = (uint64_t)(uintptr_t)f->vertices, f->edge[1] = (uint64_t)(uintptr_t)(f->vertices + LS_VERTEX);
    uint64_t edge = (uint64_t)(uintptr_t)f->edge;
    memcpy(f->cells + 8, &edge, 8);
    memcpy(f->cells + 16, &edge, 8);
    for (int i = 0; i < 5; i++) memcpy(f->records + i * SC_RECORD, &ops[i], 4);
    uint8_t* render = f->records + 4 * SC_RECORD;
    uint64_t at[6] = {(uint64_t)(uintptr_t)f->vertices, (uint64_t)(uintptr_t)f->corners, (uint64_t)(uintptr_t)f->cells,
        (uint64_t)(uintptr_t)f->areas, (uint64_t)(uintptr_t)&f->cellCount, (uint64_t)(uintptr_t)&f->areaCount};
    static const uint32_t offsets[6] = {0x18, 0x20, 0x28, 0x48, 0xA0, 0xE0};
    for (int i = 0; i < 6; i++) memcpy(render + offsets[i], &at[i], 8);
}

/* Flat at 1 m within 100 m, half way at 100 to 200 m, the game's ground beyond. */
static float LsFakeStage(float x, float y, float* height, void* user)
{
    float d = x * x + y * y;
    (void)user;
    *height = 1.0f;
    return d < 100.0f * 100.0f ? 1.0f : d < 200.0f * 200.0f ? 0.5f : 0.0f;
}

static int g_lsCalls;
static uint64_t LsFakeDispatch(uint64_t records, uint64_t context, uint64_t index, uint64_t end, uint64_t phase, uint64_t mask)
{
    (void)records, (void)context, (void)end, (void)phase, (void)mask;
    g_lsCalls++;
    ++*(uint32_t*)(uintptr_t)index;
    return 0;
}

static void LevelShapeArrays(float middle)
{
    static LsFake f;
    LsData data;
    LsDone done;
    LsFakeMap(&f, middle);
    assert(LsDataOf(SafeRead, (uintptr_t)(f.records + 4 * SC_RECORD), &data));
    assert(LsApply(SafeRead, &data, 2048.0f, LsFakeStage, NULL, &done));
    assert(done.areas == 2 && done.corners == 1 && done.bad == 0 && done.low == -8.0f && done.high == 20.0f);
    assert(done.middleX == middle && done.middleY == middle);
    assert(LsFakeHeight(&f, 0) == 1.0f && LsFakeHeight(&f, 1) == 10.5f && LsFakeHeight(&f, 2) == -8.0f);
    assert(f.corners[0] == 0.0f && f.corners[1] == 6.0f);
}

/* Runs the program through the link, one record per call, as the generator does. */
static void LevelShapeProgram(uint32_t flags)
{
    static LsFake f;
    static HfMod mod;
    uint64_t context[2] = {0, 0};
    uint8_t level[0x40] = {0};
    uint32_t extent = 2048, index = 0, runs = 0;
    uint8_t phase = 0;
    LsFakeMap(&f, 1024.0f);
    memcpy(level + 0x2C, &extent, 4);
    context[1] = (uint64_t)(uintptr_t)level;
    g_lsNext = LsFakeDispatch;
    g_lsShape = (HfLevelShape){sizeof(HfLevelShape), flags, LsFakeStage, NULL, 0.0f};
    g_lsMod = &mod;
    g_lsCalls = 0;
    while (index < 5 && runs++ < 16)
        LsDispatch((uint64_t)(uintptr_t)f.records, (uint64_t)(uintptr_t)context, (uint64_t)(uintptr_t)&index, 5,
            (uint64_t)(uintptr_t)&phase, 0);
    assert(index == 5 && g_lsCalls == (flags ? 3 : 5)); /* 43 and 130 left out with their flags */
    assert(LsFakeHeight(&f, 0) == 1.0f && LsFakeHeight(&f, 1) == 10.5f); /* once: a second time would give 5.75 */
    g_lsMod = NULL;
    g_lsNext = NULL;
}

/* Tall trees are thinned by their spot, short ones stay; a mod built before SDK 120 is still read. */
/* Tree heights come from the engine's resources. Its two calls take their arguments in opposite orders: can_get(type,
 * name) (exe 0x321930) but resource_data(name, type) (exe 0x3219D0; game.dll 0xFC4382 calls it so). Given the type first,
 * resource_data looks the tree's name up as a type and reads past the resource manager's type list: a crash. */
#define LS_FAKE_TREE 0xCEA6D09596540161ull
static uint8_t g_lsFakeSpeedTree[0x100], g_lsFakeCore[0x580];
static int g_lsBadLookups;

static uint8_t LsFakeCanGet(uint64_t type, uint64_t name)
{
    return type == LS_SPEEDTREE && name == LS_FAKE_TREE;
}

static uint64_t LsFakeResource(uint64_t name, uint64_t type)
{
    if (name != LS_FAKE_TREE || type != LS_SPEEDTREE) { g_lsBadLookups++; return 0; }
    return (uint64_t)(uintptr_t)g_lsFakeSpeedTree;
}

static void LevelShapeTreeHeights(void)
{
    static HfMod mod;
    uint8_t* game = (uint8_t*)calloc(1, LS_TREE_COUNT + 4);
    assert(game != NULL);
    const uint32_t types = 1;
    const uint64_t tree = LS_FAKE_TREE, core = (uint64_t)(uintptr_t)g_lsFakeCore;
    const float middle = 5.0f, half = 7.0f;
    memcpy(game + LS_TREE_COUNT, &types, 4);
    memcpy(game + LS_TREE_LIST, &tree, 8);
    memcpy(g_lsFakeSpeedTree + 0xD8, &core, 8);
    memcpy(g_lsFakeCore + 0x570, &middle, 4);
    memcpy(g_lsFakeCore + 0x57C, &half, 4);
    g_lsTreeCount = 0;
    LsReadTrees(&mod, (uintptr_t)game, LsFakeCanGet, LsFakeResource);
    assert(g_lsBadLookups == 0 && LsTreeHeight(LS_FAKE_TREE) == 12.0f);
    g_lsTreeCount = 0;
    free(game);
}

static void LevelShapeTrees(void)
{
    static uint8_t out[1000 * LS_INSTANCE], again[1000 * LS_INSTANCE];
    for (int i = 0; i < 1000; i++)
    {
        float spot[2] = {(float)(i % 40) * 7.3f - 120.0f, (float)(i / 40) * 5.1f + 3.0f}, scale = i % 4 == 0 ? 0.25f : 1.0f;
        memcpy(out + i * LS_INSTANCE, spot, 8);
        memcpy(out + i * LS_INSTANCE + 0xC, &scale, 4);
    }
    memcpy(again, out, sizeof out);
    assert(LsThin(out, 1000, 4.0f, 0) == 1000);  /* 4 m: no tree */
    assert(LsThin(out, 1000, 12.0f, 0) == 250);  /* only the 3 m ones are left */
    memcpy(out, again, sizeof out);
    const uint32_t some = LsThin(out, 1000, 12.0f, 80);
    assert(some > 270 && some < 370);            /* 250 short and about 8 % of 750 */
    assert(LsThin(again, 1000, 12.0f, 80) == some && !memcmp(out, again, some * LS_INSTANCE));

    HfLevelShape shape, read;
    shape = (HfLevelShape){offsetof(HfLevelShape, trees), HF_LEVEL_NO_ROCKS, NULL, NULL, 9.0f};
    assert(LsRead1(&shape, &read) == NULL && read.trees == 0.0f);
    shape.flags = HF_LEVEL_THIN_TREES;
    assert(LsRead1(&shape, &read) != NULL); /* too short for `trees` */
    shape.size = sizeof shape;
    assert(LsRead1(&shape, &read) != NULL); /* 9 is no share */
    shape.trees = 0.08f;
    assert(LsRead1(&shape, &read) == NULL && read.trees == 0.08f);
}

static uint32_t g_lsSeen, g_lsKinds, g_lsLeft, g_lsGone;
static float g_lsNear, g_lsAlone, g_lsEdge;
static void LsFakePlan(const HfLevelMap* map, HfLevelClear* clear, void* user)
{
    (void)user;
    g_lsSeen = map->count;
    g_lsKinds = 0;
    for (uint32_t i = 0; i < map->count; i++) g_lsKinds |= map->sites[i].kind << (4 * i);
    g_lsEdge = map->border;
    g_lsNear = map->ground(map, 75.0f, 0.0f, 100.0f);
    g_lsAlone = map->ground(map, -900.0f, 0.0f, 10.0f);
    *clear = (HfLevelClear){map->sites[0].x + 200.0f, map->sites[0].y, 150.0f};
}
/* Lets trees stand north of y = 5, and structures at x = 200. */
static int LsFakeKeep(float x, float y, uint32_t what, void* user)
{
    (void)user;
    return what == HF_LEVEL_TREE ? y > 5.0f : x == 200.0f;
}
static void LsFakeLeave(uint64_t level) { g_lsLeft += level == 77; }
static void LsFakeDestroy(uint64_t world, uint64_t level, uint64_t now) { g_lsGone += world == 5 && level == 77 && now == 0; }

/* The mod sees the sites; the stamps in the circle it answers go, a site's stamp and those outside stay; trees go too. */
static void LevelShapeClear(void)
{
    static LsFake f;
    static HfMod mod;
    static uint8_t stamps[4 * LS_STAMP], trees[3 * LS_INSTANCE];
    static const float at[4][2] = {{1024, 1024}, {1224, 1024}, {1300, 1100}, {1500, 1024}}; /* a site, two in the circle, one out */
    static const float spots[3][2] = {{210, 10}, {1234, 1034}, {-300, 0}};                 /* in it, by either count; and out */
    uint8_t* state = (uint8_t*)calloc(1, DIF_PLACES_NEW + 64);
    uint64_t generator[LS_BORDER / 8 + 1] = {0}, context[4] = {0}, entry[2] = {0, kLsTargets[0]}, level = 77, held[LS_MOST_SITES];
    HfLevelSite sites[LS_MOST_SITES];
    LsData data;
    const uint32_t two = 2, one = 1;
    HfLevelShape shape = {sizeof shape, HF_LEVEL_PLAN, LsFakeStage, NULL, 0.0f, LsFakePlan}, read;
    assert(state != NULL && LsRead1(&shape, &read) == NULL && read.plan == LsFakePlan);
    shape.plan = NULL;
    assert(LsRead1(&shape, &read) != NULL);
    shape.plan = LsFakePlan;
    shape.flags |= HF_LEVEL_KEEP;
    assert(LsRead1(&shape, &read) != NULL);
    shape.keep = LsFakeKeep;
    assert(LsRead1(&shape, &read) == NULL && read.keep == LsFakeKeep);
    shape.keep = NULL;
    shape.flags &= ~HF_LEVEL_KEEP;
    LsFakeMap(&f, 1024.0f);
    assert(LsDataOf(SafeRead, (uintptr_t)(f.records + 4 * SC_RECORD), &data));
    for (int i = 0; i < 4; i++)
    {
        memcpy(stamps + i * LS_STAMP, at[i], 8);
        memcpy(stamps + i * LS_STAMP + 0xA8, &level, 8);
    }
    for (int i = 0; i < 3; i++) memcpy(trees + i * LS_INSTANCE, spots[i], 8);
    generator[LS_STATE / 8] = (uint64_t)(uintptr_t)state;
    const float share = 0.38f;
    memcpy((uint8_t*)generator + LS_BORDER, &share, 4);
    context[3] = (uint64_t)(uintptr_t)generator;
    for (int i = 0; i < 2; i++) /* the first two stamps are sites', the first the objective's */
    {
        const uint64_t stamp = (uint64_t)(uintptr_t)(stamps + i * LS_STAMP), what = (uint64_t)(uintptr_t)entry;
        memcpy(state + DIF_OBJECTIVE_LOCATIONS + i * LS_PLACE + 0x98, &stamp, 8);
        memcpy(state + DIF_OBJECTIVE_LOCATIONS + i * LS_PLACE + 0xA4, at[i], 8);
        if (i == 0) memcpy(stamps + 0x90, &what, 8);
    }
    const uint64_t first = (uint64_t)(uintptr_t)(state + DIF_OBJECTIVE_LOCATIONS);
    memcpy(state + LS_PLACE_COUNT, &two, 4);
    memcpy(state + LS_OBJECTIVE_COUNT, &one, 4);
    memcpy(state + DIF_PLACES_OLD, &first, 8);
    LsPlan((uint64_t)(uintptr_t)context, &data, 2048.0f, &shape, &mod);
    assert(g_lsSeen == 2 && g_lsKinds == (HF_LEVEL_SITE_OBJECTIVE | HF_LEVEL_SITE_TARGET));
    assert(g_lsNear == 20.0f && g_lsAlone == -8.0f && g_lsEdge > 389.0f && g_lsEdge < 389.2f);
    assert(g_lsClear.x == 200.0f && g_lsClear.y == 0.0f && g_lsClear.radius == 150.0f && g_lsHalf == 1024.0f);
    /* level 11 or a mod's generation_capacity moves the block's lists: the objective places are read where they went */
    const uint64_t noList = 0;
    memcpy(state + DIF_PLACES_OLD, &noList, 8);
    memcpy(state + DIF_PLACES_NEW, &first, 8);
    g_generationMoved = 1;
    assert(LsSites((uint64_t)(uintptr_t)state, 0, 0, sites, NULL) == 2 && (sites[0].kind & HF_LEVEL_SITE_OBJECTIVE));
    g_generationMoved = 0;
    memcpy(state + DIF_PLACES_OLD, &first, 8);
    const uint32_t sitesHeld = LsSites((uint64_t)(uintptr_t)state, 0, 0, sites, held);
    assert(sitesHeld == 2 && LsTakeOut((uintptr_t)stamps, 4, held, sitesHeld, 5, LsFakeLeave, LsFakeDestroy) == 1);
    assert(g_lsLeft == 1 && g_lsGone == 1);
    for (int i = 0; i < 4; i++)
    {
        memcpy(&level, stamps + i * LS_STAMP + 0xA8, 8);
        assert(level == (i == 2 ? 0u : 77u));
    }
    g_lsKeep = LsFakeKeep;
    assert(LsOutside(trees, 3, &g_lsClear) == 3 && LsGoes(&g_lsClear, 210, 0, HF_LEVEL_TREE));
    assert(!LsGoes(&g_lsClear, 200, 0, HF_LEVEL_STRUCTURE) && LsGoes(&g_lsClear, 210, 10, HF_LEVEL_STRUCTURE));
    g_lsKeep = NULL;
    assert(LsOutside(trees, 3, &g_lsClear) == 1 && !memcmp(trees, spots[2], 8));
    g_lsClear.radius = 0;
    assert(LsOutside(trees, 3, &g_lsClear) == 3);
    free(state);
}

/* The sites' check passes on the game as shipped and with the block moved: the clean-up's last instruction then holds
 * another displacement (run 884: the pin had the moved one, so an unmoved game was refused). */
static void LevelShapeClearKnown(void)
{
    static const uint32_t stampLevels[2] = {DIF_LOCATIONS_A + 0xA8u, DIF_LOCATIONS_A_NEW + 0xA8u};
    uint8_t* game = (uint8_t*)calloc(1, LS_OBJECTIVES + 64);
    assert(game != NULL && !LsClearKnownAt((uintptr_t)game));
    memcpy(game + LS_CLEAN_UP, kLsCleanUpPin, sizeof kLsCleanUpPin);
    memcpy(game + LS_OBJECTIVES, kLsObjectivesPin, sizeof kLsObjectivesPin);
    for (int i = 0; i < 2; i++)
    {
        memcpy(game + 0xF6FEDAu, &stampLevels[i], 4); /* add rbx, imm32 at 0xF6FED7 */
        assert(LsClearKnownAt((uintptr_t)game));
    }
    free(game);
}

static void LevelShapeFixture(void)
{
    LevelShapeClearKnown();
    LevelShapeClear();
    LevelShapeTrees();
    LevelShapeTreeHeights();
    LevelShapeArrays(1024.0f); /* the generator's [0, extent) */
    LevelShapeArrays(0.0f);    /* areas below 0: a centred layout */
    LevelShapeProgram(0);
    LevelShapeProgram(HF_LEVEL_NO_ROCKS | HF_LEVEL_NO_OUTPOSTS);
    puts("level shape: ok");
}
