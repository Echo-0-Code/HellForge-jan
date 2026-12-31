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

static void LevelShapeFixture(void)
{
    LevelShapeTrees();
    LevelShapeArrays(1024.0f); /* the generator's [0, extent) */
    LevelShapeArrays(0.0f);    /* areas below 0: a centred layout */
    LevelShapeProgram(0);
    LevelShapeProgram(HF_LEVEL_NO_ROCKS | HF_LEVEL_NO_OUTPOSTS);
    puts("level shape: ok");
}
