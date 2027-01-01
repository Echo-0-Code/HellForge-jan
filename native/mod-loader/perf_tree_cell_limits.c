/* tree-cell-limits (docs/performance.md), build 25480438. SpeedTree cuts each view's rectangle of cells to the
 * forest's extents (0x9548C0), but only while both axes have a range. Whenever trees are taken out (a destroyed tree's
 * record, a level's unload) or one moves out of the last cell it shared, the game rebuilds the extents from its cell
 * map and leaves the second axis at row 0 (0x215C68, 0x216B4F: it never reads the row). The cut then stops, and every
 * view walks its whole far rectangle for the rest of the level. Right after either rebuild, the second axis is set
 * from the same cell map, the way the game already sets the first. Included by hellforge_modloader.c after
 * render_guards.c: PinMatches (packages.c), LoaderHook (hooks.c), PerfFixOn, Note, g_build, g_fired. */

#define TL_PUSH 0x214310u        /* (forest): hands the forest's extents to every view's limits */
#define TL_REMOVED_AT 0x215D3Eu  /* where the push returns after the rebuild that taking trees out runs */
#define TL_MOVED_AT 0x216F44u    /* where it returns after a move to another cell, rebuilt or not */
#define TL_CELL_SIZE 0x1F8u      /* f32: the cell map's and every view's cell size */
#define TL_CELLS 0x160u          /* the cell map: u32 slots, entries at +8 */
#define TL_CELL_STRIDE 0x68u     /* an entry: i32 column at +0, i32 row at +4, i32 +0x60 below 0 when the slot is empty */
#define TL_ROW_MIN 0x37Cu        /* f32: the extents' second axis, low */
#define TL_ROW_MAX 0x388u        /* f32: and high */

typedef void (*TlPushFn)(uint8_t* forest);
static void* g_tlOriginal; /* the next in the push's hook chain */
static uintptr_t g_tlExe;
static int g_tlState; /* 0 waiting for the exe's code, 1 installed, -1 not */
static ULONGLONG g_tlLoadedAt, g_tlReportedAt;
static volatile LONG g_tlRestored;
static LONG g_tlRestoredReported;

static int TreeLimitsPinned(uintptr_t exe)
{
    return PinSetDiffers(SDK_PINS_TreeCellLimits, 0, exe) == NULL;
}

/* The rows of the forest's cells, as the game makes their keys: floor(y / cell size). 0 when there are none. */
static int TreeLimitsRows(const uint8_t* forest, int32_t* low, int32_t* high)
{
    uint32_t slots = *(const uint32_t*)(forest + TL_CELLS);
    const uint8_t* cell = *(const uint8_t* const*)(forest + TL_CELLS + 8);
    *low = INT32_MAX;
    *high = INT32_MIN;
    for (uint32_t i = 0; i < slots; i++, cell += TL_CELL_STRIDE)
    {
        if (*(const int32_t*)(cell + 0x60) < 0) continue;
        int32_t row = *(const int32_t*)(cell + 4);
        if (row < *low) *low = row;
        if (row > *high) *high = row;
    }
    return *low <= *high;
}

/* After a rebuild one end of the second axis is row 0's centre, so other pushes skip the walk. The rows are written
 * only when the game's range misses a cell's row, and as the game writes the first axis (a row's centre), so the
 * limits hold every cell with trees: the views draw what they drew before the cut stopped. 1 when written. */
static int TreeLimitsRestore(uint8_t* forest)
{
    float size = *(const float*)(forest + TL_CELL_SIZE);
    float* low = (float*)(forest + TL_ROW_MIN);
    float* high = (float*)(forest + TL_ROW_MAX);
    if (!(size > 0.0f) || !(*low <= *high) || !(*low > -1e9f) || !(*high < 1e9f)) return 0; /* empty, or not a world's */
    if (*low != 0.5f * size && *high != 0.5f * size) return 0;
    int32_t rowLow, rowHigh;
    if (!TreeLimitsRows(forest, &rowLow, &rowHigh)) return 0;
    if ((int32_t)floorf(*low / size) <= rowLow && (int32_t)floorf(*high / size) >= rowHigh) return 0;
    *low = ((float)rowLow + 0.5f) * size;
    *high = ((float)rowHigh + 0.5f) * size;
    InterlockedIncrement(&g_tlRestored);
    return 1;
}

/* On the render thread, where the game applies the forest's changes. Only a call straight from the two rebuilds is
 * looked at: one through another hook in front keeps the game's extents. */
static void TreeLimitsPush(uint8_t* forest)
{
    uintptr_t from = (uintptr_t)__builtin_return_address(0);
    if (from == g_tlExe + TL_REMOVED_AT || from == g_tlExe + TL_MOVED_AT) TreeLimitsRestore(forest);
    ((TlPushFn)g_tlOriginal)(forest);
}

/* 1 when hooked. */
static int TreeLimitsInstallAt(uintptr_t exe)
{
    if (!PerfFixOn("tree-cell-limits")) return 0;
    g_tlExe = exe;
    if (LoaderHook("tree cell limits", exe + TL_PUSH, (void*)TreeLimitsPush, &g_tlOriginal))
    {
        Note("performance fix tree-cell-limits: not installed; the forest's extents could not be hooked");
        return 0;
    }
    Note("performance fix tree-cell-limits: installed; a rebuilt forest keeps both axes of its view cut");
    return 1;
}

/* From the watch thread, from the start: the exe's code is decoded some time after start; a minute after the game
 * loaded, it never will be the reviewed one. */
static void TreeLimitsInstall(void)
{
    if (g_tlState != 0) return;
    if (!BuildReviewed()) { g_tlState = -1; return; }
    uintptr_t exe = (uintptr_t)GetModuleHandleW(NULL);
    if (!TreeLimitsPinned(exe))
    {
        if (!g_fired[HF_EVENT_GAME_LOADED]) return;
        if (g_tlLoadedAt == 0) g_tlLoadedAt = GetTickCount64();
        if (GetTickCount64() - g_tlLoadedAt < 60000) return;
        g_tlState = -1;
        Note("performance fix tree-cell-limits: not installed; SpeedTree's forest code is not the reviewed one");
        return;
    }
    g_tlState = TreeLimitsInstallAt(exe) ? 1 : -1;
}

/* How often the second axis was put back, at most every 30 s, so a tester sees the fix at work. */
static void TreeLimitsWatch(void)
{
    TreeLimitsInstall();
    LONG restored = g_tlRestored;
    if (g_tlState != 1 || restored == g_tlRestoredReported || GetTickCount64() - g_tlReportedAt < 30000) return;
    g_tlReportedAt = GetTickCount64();
    g_tlRestoredReported = restored;
    Note("performance fix tree-cell-limits: %ld rebuilt forest range(s) given their rows back so far", (long)restored);
}
