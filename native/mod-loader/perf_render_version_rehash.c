/* render-version-rehash (docs/performance.md). The D3D12 device keeps a hash table of dynamic buffer id to version
 * (device +0x13C8) and one of the ids changed since the last present (+0x13F0). Growth rehashes them and nothing
 * shrinks them, so a session's largest burst, a level load, sets their size for good: 56,114 entries after a 16 km map
 * with about 120 in use. Every recording job copies and empties the whole versions table each frame, empty buckets
 * too. Included by hellforge_modloader.c after render_guards.c: ApiCodeMatches, LoaderHook, PerfFixOn, Note. */

#define RVR_NAME "render-version-rehash"
#define RVR_DISPATCH 0x6CECB0u /* D3D12RenderDevice vtable +0xF0: a batch's commands, then the batch end 0x6F0240 */
#define RVR_REHASH 0x6F60F0u   /* (map, buckets): a new array holding every live entry */
#define RVR_POOL 0x1340u       /* the device's dynamic buffer pool: the versions at +0x88, the changed ids at +0xB0 */
#define RVR_LONG 4096u         /* shorter tables cost too little to touch */
#define RVR_WINDOW_MS 1000u    /* a table is sized for its peak over the last one to two of these */

typedef uint64_t (*RvrDispatchFn)(uint64_t device, uint64_t count, uint64_t commands, uint64_t r9, uint64_t flags);
typedef void (*RvrRehashFn)(uintptr_t map, uint32_t buckets);

static int g_rvrState; /* 0 not asked, 2 waiting for the exe's code, 1 installed, -1 not */
static ULONGLONG g_rvrLoadedAt, g_rvrReportedAt, g_rvrWindowAt;
static RvrDispatchFn g_rvrOriginal;
static uintptr_t g_rvrRehash;
static uint32_t g_rvrPeak[2][2]; /* per table: the most entries in use this window and the last */
static volatile LONG g_rvrShrinks, g_rvrFrom, g_rvrTo;
static LONG g_rvrReported;
static ULONGLONG (WINAPI *g_rvrClock)(void) = GetTickCount64; /* a fixture steps it */

static int RvrPinned(uintptr_t exe)
{
    return PinSetDiffers(SDK_PINS_RenderVersionRehash, 0, exe) == NULL;
}

/* A table: size +0, used +0x18, buckets +0x1C. With 4 buckets for each entry of its recent peak it regrows only for
 * a burst about 4 times larger, and the 1/8 rule leaves the regrown table alone until that burst is out of the window. */
static void RvrShrink(uintptr_t map, uint32_t* peak)
{
    uint32_t size = *(volatile uint32_t*)map, used = *(volatile uint32_t*)(map + 0x18), buckets = *(volatile uint32_t*)(map + 0x1C);
    if (used > peak[0]) peak[0] = used;
    uint32_t most = peak[0] > peak[1] ? peak[0] : peak[1];
    if (size < RVR_LONG || most > buckets / 8) return;
    ((RvrRehashFn)g_rvrRehash)(map, most * 4 + 19);
    InterlockedExchange(&g_rvrFrom, (LONG)size);
    InterlockedExchange(&g_rvrTo, (LONG)*(volatile uint32_t*)map);
    InterlockedIncrement(&g_rvrShrinks);
}

/* The dispatch already has the tables to itself: it inserts into them (and grows them) and its batch end frees their
 * version nodes, with no lock. Its callers give it that: an ordered device job at the list's head, or the renderer
 * after it drained that list. So the rehash runs on its thread, after the batch end, before the call returns. */
static uint64_t RvrDispatch(uint64_t device, uint64_t count, uint64_t commands, uint64_t r9, uint64_t flags)
{
    uint64_t result = g_rvrOriginal(device, count, commands, r9, flags);
    ULONGLONG now = g_rvrClock();
    if (now - g_rvrWindowAt >= RVR_WINDOW_MS)
    {
        g_rvrWindowAt = now;
        for (int t = 0; t < 2; t++) { g_rvrPeak[t][1] = g_rvrPeak[t][0]; g_rvrPeak[t][0] = 0; }
    }
    RvrShrink((uintptr_t)device + RVR_POOL + 0x88, g_rvrPeak[0]);
    RvrShrink((uintptr_t)device + RVR_POOL + 0xB0, g_rvrPeak[1]);
    return result;
}

/* giveUp: the code will not change any more, so unpinned bytes are another build's or another tool's. */
static void RvrInstallPolled(uintptr_t exe, int giveUp)
{
    if (g_rvrState == 0) g_rvrState = PerfFixOn(RVR_NAME) ? 2 : -1;
    if (g_rvrState != 2) return;
    if (!RvrPinned(exe))
    {
        if (!giveUp) return;
        g_rvrState = -1;
        Note("render version rehash: not installed; the renderer's code is not the reviewed one");
        return;
    }
    g_rvrRehash = exe + RVR_REHASH;
    if (LoaderHook("render version rehash", exe + RVR_DISPATCH, (void*)RvrDispatch, (void**)&g_rvrOriginal) || g_rvrOriginal == NULL)
    {
        g_rvrState = -1;
        Note("render version rehash: not installed; the D3D12 dispatch could not be hooked");
        return;
    }
    g_rvrState = 1;
    Note("render version rehash: on; D3D12 version tables of %u entries or more, under an eighth used, are rehashed short", RVR_LONG);
}

/* From the watch thread, like the render guards: the exe's code is decoded some time after start, and a minute after
 * the game loaded it never will be the reviewed one. Then what was rehashed, at most every 10 s. */
static void RenderVersionRehashWatch(void)
{
    if (g_rvrState == 0 && !BuildReviewed())
    {
        g_rvrState = -1;
        Note("render version rehash: not installed; it is reviewed for build 25480438 only");
    }
    if (g_rvrState == 0 || g_rvrState == 2)
    {
        if (g_fired[HF_EVENT_GAME_LOADED] && g_rvrLoadedAt == 0) g_rvrLoadedAt = GetTickCount64();
        RvrInstallPolled((uintptr_t)GetModuleHandleW(NULL), g_rvrLoadedAt != 0 && GetTickCount64() - g_rvrLoadedAt >= 60000);
    }
    LONG shrinks = g_rvrShrinks;
    if (g_rvrState != 1 || shrinks == g_rvrReported || GetTickCount64() - g_rvrReportedAt < 10000) return;
    g_rvrReported = shrinks;
    g_rvrReportedAt = GetTickCount64();
    Note("render version rehash: %ld rehash(es) so far; the last took a table from %ld to %ld entries", (long)shrinks, (long)g_rvrFrom, (long)g_rvrTo);
}
