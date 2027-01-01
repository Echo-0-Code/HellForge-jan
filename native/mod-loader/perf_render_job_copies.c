/* Direct3D 12 records a frame's commands in parallel jobs. Each job's context X takes a copy of the render device's
 * resource-version table (24 bytes an entry, the table's whole size, empty buckets too), and the game never shrinks
 * it: a pool of hundreds of contexts keeps its largest copies for the session. The copy is read only by the job's
 * update pass and recording, so it is given back when the recording returns. Build 25480438; docs/performance.md.
 * Included by hellforge_modloader.c after render_guards.c: AllocateNearGame (damage.c), JournalPut (live_code.c),
 * ApiCodeMatches (hooks.c), PerfFixOn, Note, g_build, g_fired. */

#define RJC_NAME "render-job-copies"
#define RJC_CALL 0x6CA31Cu      /* the job 0x6CA0C0's call of the recording, the only one with a copy of its own */
#define RJC_RECORD 0x6FD1B0u
#define RJC_RESIZE 0x6D55E0u    /* the engine's array resize: to 0, with count 0, it frees the block, data and capacity 0 */
#define RJC_LONG 1024u          /* a shorter copy is 24 KB; all of a pool's together stay small */

typedef uint64_t (*RjcRecordFn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef void (*RjcResizeFn)(uintptr_t array, uint32_t n);

static RjcRecordFn g_rjcRecord;
static RjcResizeFn g_rjcResize;
static int g_rjcState; /* 0 waiting for the exe's code, 1 installed, -1 not */
static ULONGLONG g_rjcLoadedAt;
static volatile LONG g_rjcFreed, g_rjcLargest;
static volatile LONG64 g_rjcBytes;
static LONG g_rjcReportedLargest;

static int RjcPinned(uintptr_t exe)
{
    return PinSetDiffers(SDK_PINS_RenderJobCopies, 0, exe) == NULL;
}

/* On the job's worker thread, its recording done. The map at X+8: count +0, capacity +4, data +8, used +0x18. Used 0
 * first, as after the dispatch's own empty: the reader then looks at no copy. Count 0 spares the resize its one-by-one
 * shrink. The copy's proxy allocator keeps atomic counters (0x5C2ED0); the recording allocates through it on workers. */
static void RjcFree(uintptr_t context)
{
    uintptr_t x = *(volatile uintptr_t*)(context + 0x3B0);
    uint32_t capacity = x != 0 ? *(volatile uint32_t*)(x + 0xC) : 0;
    if (capacity < RJC_LONG) return;
    DWORD error = GetLastError(); /* the game's code around the call may read it */
    *(volatile uint32_t*)(x + 0x20) = 0;
    *(volatile uint32_t*)(x + 8) = 0;
    g_rjcResize(x + 8, 0);
    *(volatile uint32_t*)(x + 0x28) = 0;           /* spill and free list as an empty map's, until the next copy */
    *(volatile uint32_t*)(x + 0x2C) = 0xFFFFFFFFu;
    InterlockedIncrement(&g_rjcFreed);
    InterlockedAdd64(&g_rjcBytes, (LONG64)capacity * 24);
    LONG largest;
    while ((largest = g_rjcLargest) < (LONG)capacity && InterlockedCompareExchange(&g_rjcLargest, (LONG)capacity, largest) != largest) {}
    SetLastError(error);
}

/* The patched call lands here with the game's stack (return 0x6CA321, arguments 5-7 above it): the recording runs
 * through 0x6FD1B0, so a mod's hook on it still runs, then the job's copy goes. */
static uint64_t RjcRecord(uint64_t device, uint64_t lists, uint64_t context, uint64_t count, uint64_t e, uint64_t f, uint64_t g)
{
    uint64_t result = g_rjcRecord(device, lists, context, count, e, f, g);
    RjcFree((uintptr_t)context);
    return result;
}

/* A page for the jump to RjcRecord that the call's rel32 reaches, or NULL. */
static uint8_t* RjcCavePage(uintptr_t exe)
{
    uint8_t* cave = AllocateNearGame(exe, 0x1000);
    if (cave == NULL) return NULL;
    int64_t distance = (int64_t)((uintptr_t)cave - (exe + RJC_CALL + 5));
    return distance < 0x7FFF0000 && distance > -0x7FFF0000 ? cave : NULL; /* one unused page kept: it may be the shared arena's */
}

/* After the pins matched: the jump, then the call's rel32 written with no thread in it. 1 on, -1 not. */
static int RenderJobCopiesInstallAt(uintptr_t exe)
{
    if (!PerfFixOn(RJC_NAME)) return -1;
    uint8_t* cave = RjcCavePage(exe);
    if (cave == NULL) { Note("render job copies: not installed; no memory near the game's exe"); return -1; }
    g_rjcRecord = (RjcRecordFn)(exe + RJC_RECORD);
    g_rjcResize = (RjcResizeFn)(exe + RJC_RESIZE);
    static const uint8_t jump[6] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00}; /* jmp [rip+0], the address after it */
    uint64_t to = (uint64_t)(uintptr_t)RjcRecord;
    memcpy(cave, jump, sizeof jump);
    memcpy(cave + sizeof jump, &to, 8);
    DWORD previous;
    VirtualProtect(cave, 0x1000, PAGE_EXECUTE_READ, &previous);
    FlushInstructionCache(GetCurrentProcess(), cave, 0x1000);
    uint8_t call[5] = {0xE8};
    int32_t rel = (int32_t)((intptr_t)cave - (intptr_t)(exe + RJC_CALL + 5));
    memcpy(call + 1, &rel, 4);
    if (JournalPut(exe + RJC_CALL, call, sizeof call)) { Note("render job copies: not installed; the job's code could not be rewritten"); return -1; }
    Note("render job copies: a render job's version copy of %u entries or more is given back when its recording returns", RJC_LONG);
    return 1;
}

/* From the watch thread. The exe's code is decoded some time after start; a minute after the game loaded, it never
 * will be the reviewed one. */
static void RenderJobCopiesInstall(void)
{
    if (g_rjcState != 0) return;
    if (!BuildReviewed()) { g_rjcState = -1; Note("render job copies: not installed; build %s is not the reviewed one", g_build); return; }
    uintptr_t exe = (uintptr_t)GetModuleHandleW(NULL);
    if (!RjcPinned(exe))
    {
        if (!g_fired[HF_EVENT_GAME_LOADED]) return;
        if (g_rjcLoadedAt == 0) g_rjcLoadedAt = GetTickCount64();
        if (GetTickCount64() - g_rjcLoadedAt < 60000) return;
        g_rjcState = -1;
        Note("render job copies: not installed; the render jobs' code is not the reviewed one");
        return;
    }
    g_rjcState = RenderJobCopiesInstallAt(exe);
}

/* A line each time a longer copy is given back: the table's size is what the fix saves per context. */
static void RenderJobCopiesReport(void)
{
    LONG largest = g_rjcLargest;
    if (g_rjcState != 1 || largest <= g_rjcReportedLargest) return;
    g_rjcReportedLargest = largest;
    Note("render job copies: copies of up to %ld entries given back; %ld copies, %.1f MB so far", (long)largest, (long)g_rjcFreed,
        (double)g_rjcBytes / 1048576.0);
}

static void RenderJobCopiesWatch(void)
{
    RenderJobCopiesInstall();
    RenderJobCopiesReport();
}
