/* Managed hooks (SDK 13; docs/modding/hooks.md). Every hook the loader puts in the game's process, a mod's
 * (hook, hook_ex) or HellForge's own (event sources, the registry, the game thread...), goes into one chain per hooked
 * function, so any number of them coexist and none silently replaces another. Included by hellforge_modloader.c.
 *
 * A function is patched once: MinHook (or FarHook, hooks_far.c, where MinHook finds no room) sends it to a head stub, a jump through a
 * pointer to the first link's detour. Each link's original is the next link's detour; the last link's is a tail stub, a
 * jump through the pointer to the trampoline that runs the function's own code. Adding a link only changes pointers,
 * one 8-byte write each, the new link's own original first, so a call in flight always finds a whole chain. Detours of
 * any signature chain: the stubs only jump.
 *
 * The order, first to run to last (each calls the next through its original):
 *   1. mods, highest priority first (hook is priority 0; hook_ex takes one); equal priorities by load order, the mod
 *      higher on the Mods page (loaded later) first, as it wins other conflicts. A mod's own later hook on the same
 *      function goes before its earlier one;
 *   2. HellForge's own hooks last, nearest the game's code (the newest first): what a mod's detour passes on is what
 *      HellForge's events see.
 * A mod's hooks stay until it is taken out (a live change, SDK 16) or it unhooks one: a link leaves its chain the way
 * it went in, one pointer write (the link before it, or the head stub, now leads where the link's original led), so a
 * call in flight through it finishes and later ones skip it; the function stays patched, its chain maybe empty. A mod
 * must call the original through the variable it passed: HellForge rewrites it when a hook goes in after it in the
 * chain. */

/* MinHook freezes every thread of the process for each enable, about 20 ms with the game's threads up; a start puts in
 * some 300, and a freeze holds MinHook's lock, which every MH_CreateHook waits for. Inside a batch (per thread: the
 * mods' set-up, a watch pass, a game-thread update) the hook is made at once (its original is set) and only the enable
 * is queued. The set-up's end, and a game-thread update that queued its own, apply at once; the watch thread applies
 * on a load event or at most every HOOK_APPLY_MS. Hooks in game.dll and in the engine (helldivers2.exe) are batched;
 * hooks elsewhere (USER32, dxgi...) go live at once (the log line still says "outside game.dll"). A mod can put in
 * dozens of engine hooks at start, each a freeze of 120-200 ms with the game's threads up. */
#define HOOK_APPLY_MS 1000
#define HOOK_QUEUE 512
static _Thread_local int t_hookBatch, t_hookQueuedHere; /* t_hookQueuedHere: this thread queued since its batch began */
static volatile LONG g_hookQueued, g_hookQueuedCount, g_hookNow;
static uintptr_t g_hookQueuedAt[HOOK_QUEUE]; /* the queued targets, for HooksBeforeRead */
static SRWLOCK g_hookQueueLock = SRWLOCK_INIT;
static ULONGLONG g_hookAppliedAt;
/* Held while queued hooks go live: a flush that finds another thread applying them returns only once they are in. */
static SRWLOCK g_hookApplyLock = SRWLOCK_INIT;
static int HookInModule(HMODULE module, uintptr_t at)
{
    if (module == NULL) return 0;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)((uint8_t*)module + ((IMAGE_DOS_HEADER*)module)->e_lfanew);
    return at >= (uintptr_t)module && at < (uintptr_t)module + nt->OptionalHeader.SizeOfImage;
}
static int HookInGame(void* target)
{
    return HookInModule(GetModuleHandleA("game.dll"), (uintptr_t)target) || HookInModule(GetModuleHandleW(NULL), (uintptr_t)target);
}
static MH_STATUS HookEnable(void* target)
{
    if (t_hookBatch == 0 || !HookInGame(target))
    {
        if (t_hookBatch) InterlockedIncrement(&g_hookNow); /* counted in the next apply's line */
        FreezeBegin();
        MH_STATUS now = MH_EnableHook(target);
        FreezeEnd();
        return now;
    }
    MH_STATUS status = MH_QueueEnableHook(target);
    if (status != MH_OK) return status;
    AcquireSRWLockExclusive(&g_hookQueueLock);
    LONG n = g_hookQueuedCount;
    if (n < HOOK_QUEUE) g_hookQueuedAt[n] = (uintptr_t)target;
    g_hookQueuedCount = n + 1;
    ReleaseSRWLockExclusive(&g_hookQueueLock);
    t_hookQueuedHere = 1, InterlockedExchange(&g_hookQueued, 1); /* the flag last */
    return status;
}
static void HooksApply(const char* why)
{
    AcquireSRWLockExclusive(&g_hookQueueLock);
    LONG count = g_hookQueuedCount;
    g_hookQueuedCount = 0;
    ReleaseSRWLockExclusive(&g_hookQueueLock);
    LONG now = InterlockedExchange(&g_hookNow, 0);
    LARGE_INTEGER from, to, rate;
    QueryPerformanceCounter(&from);
    FreezeBegin();
    MH_STATUS status = MH_ApplyQueued();
    FreezeEnd();
    QueryPerformanceCounter(&to), QueryPerformanceFrequency(&rate);
    g_hookAppliedAt = GetTickCount64();
    Note("hooks: %ld put in together (%s), the threads stopped %.1f ms; %ld outside game.dll went in at once since%s", (long)count, why,
        (double)(to.QuadPart - from.QuadPart) * 1000.0 / (double)rate.QuadPart, (long)now, status == MH_OK ? "" : " (MinHook refused some)");
}
static void HooksFlush(const char* why)
{
    AcquireSRWLockExclusive(&g_hookApplyLock);
    if (InterlockedExchange(&g_hookQueued, 0)) HooksApply(why);
    ReleaseSRWLockExclusive(&g_hookApplyLock);
}
/* 1 when a queued hook's patched bytes lie in [from, to): a read or search there must see them. A full list counts. */
static int HookQueuedIn(uintptr_t from, uintptr_t to)
{
    int hit = 0;
    AcquireSRWLockShared(&g_hookQueueLock);
    LONG n = g_hookQueuedCount;
    hit = n > HOOK_QUEUE;
    for (LONG i = 0; i < n && i < HOOK_QUEUE && !hit; i++) hit = g_hookQueuedAt[i] + 32 > from && g_hookQueuedAt[i] < to;
    ReleaseSRWLockShared(&g_hookQueueLock);
    return hit;
}
static void HooksBatchBegin(void) { if (t_hookBatch++ == 0) t_hookQueuedHere = 0; }
static void HooksSetupEnd(void) { if (--t_hookBatch == 0) HooksFlush("set-up end"); }
/* A game-thread update's end: only its own hooks force an apply; the watch thread's wait for its timer. */
static void HooksUpdateEnd(void) { if (--t_hookBatch == 0 && t_hookQueuedHere) HooksFlush("game-thread update"); }

#include "hooks_room.c" /* memory kept near D3D12Core.dll for MinHook */
#include "hooks_far.c"  /* a hook where MinHook finds none */

#define HOOK_TARGETS 1024
#define HOOK_LINKS 16
#define HOOK_SAVED 32
/* For the hooks the loader puts in as a mod of its own (g_mvMod, g_aiMod...). Such a mod counts as loaded last, so at
 * priority 0 its hook would run before every mod's and miss what they change. */
#define HOOK_AFTER_MODS INT32_MIN
#define HOOK_BEFORE_MODS INT32_MAX

typedef struct HookLink
{
    HfMod* mod;       /* NULL: HellForge's own */
    char owner[96];   /* the mod's id, or "HellForge (<what>)" */
    int32_t priority;
    int loadIndex;    /* the mod's place in load order */
    void* detour;
    void** original;
} HookLink;

typedef struct HookTarget
{
    uintptr_t target;
    uint8_t* stubs;               /* head stub (+0, its pointer at +8) and tail stub (+16, its pointer at +24) */
    uint8_t saved[HOOK_SAVED];    /* the function's first bytes before it was hooked (HookedCode) */
    size_t savedSize;             /* 0 when the hook changed none of them (an overlay's stub, a jump followed) */
    char how[96];
    int count;
    HookLink links[HOOK_LINKS];   /* first to run (outermost) to last */
} HookTarget;

static HookTarget g_hookTargets[HOOK_TARGETS];
static volatile LONG g_hookTargetCount;
static SRWLOCK g_hookLock = SRWLOCK_INIT;
static uint8_t* g_hookStubPage;
static size_t g_hookStubUsed;
#define HOOK_STUB_PAGE 0x10000

/* game.dll functions hooked (the Lua bridge's hellforge_lua_rewrites): their rvas. */
#define HOOKED_MAX 256
static uint32_t g_hookedRvas[HOOKED_MAX];
static volatile LONG g_hookedCount;

static void** StubPointer(uint8_t* stub) { return (void**)(stub + 8); }

/* jmp [rip+2]; int3; int3; <pointer>: the pointer 8-byte aligned, so it is swapped in one write. */
static void WriteStub(uint8_t* stub, void* to)
{
    static const uint8_t jump[8] = {0xFF, 0x25, 0x02, 0x00, 0x00, 0x00, 0xCC, 0xCC};
    memcpy(stub, jump, 8);
    *StubPointer(stub) = to;
}

static void SetPointer(void** at, void* value)
{
    if (((uintptr_t)at & 7) == 0) InterlockedExchangePointer((void* volatile*)at, value);
    else memcpy(at, &value, sizeof value);
}

/* "game.dll+0x13c0a80", or the bare address outside a module. */
static void HookWhere(uintptr_t at, char* out, size_t size)
{
    HMODULE module = NULL;
    char path[MAX_PATH];
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)at, &module) &&
        GetModuleFileNameA(module, path, sizeof path))
    {
        const char* name = strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path;
        snprintf(out, size, "%s+0x%llx", name, (unsigned long long)(at - (uintptr_t)module));
    }
    else snprintf(out, size, "0x%llx", (unsigned long long)at);
}

/* True when `a` runs before `b` (is outside it) in a chain. */
static int HookRunsBefore(const HookLink* a, const HookLink* b)
{
    if ((a->mod == NULL) != (b->mod == NULL)) return a->mod != NULL; /* mods before HellForge's own */
    if (a->mod == NULL) return 1;                                     /* HellForge's: the newest first */
    if (a->priority != b->priority) return a->priority > b->priority;
    return a->loadIndex >= b->loadIndex;                              /* later in load order first; the same mod's newest first */
}

/* One chain's lines of hooks.tsv, first to last. */
static void HookReportChain(HANDLE file, const HookTarget* h)
{
    char line[512];
    DWORD written;
    char where[128];
    HookWhere(h->target, where, sizeof where);
    for (int i = 0; i < h->count; i++)
    {
        int length = snprintf(line, sizeof line, "%s\t%d of %d\t%s\t%d\t%s\n", where, i + 1, h->count, h->links[i].owner,
            (int)h->links[i].priority, h->how[0] ? h->how : "MinHook");
        if (length > 0) WriteFile(file, line, (DWORD)(length < (int)sizeof line ? length : (int)sizeof line - 1), &written, NULL);
    }
}

/* The session's hooks, every chain first to last: logs/sessions/<session>/hooks.tsv. Under g_hookLock. */
static void HookReport(void)
{
    HANDLE file;
    wchar_t path[MAX_PATH];
    if (!g_logs[0] || swprintf(path, MAX_PATH, L"%ls\\hooks.tsv", g_logs) < 0) return;
    file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    char line[512];
    DWORD written;
    int length = snprintf(line, sizeof line, "function\tplace\towner\tpriority\thow\n");
    WriteFile(file, line, (DWORD)length, &written, NULL);
    for (LONG t = 0; t < g_hookTargetCount; t++) HookReportChain(file, &g_hookTargets[t]);
    CloseHandle(file);
}

/* Whether the i-th link is its owner's first in the chain. */
static int HookFirstOfOwner(const HookTarget* h, int i)
{
    int seen = 0;
    for (int j = 0; j < i; j++) seen |= h->links[j].mod == h->links[i].mod;
    return !seen;
}

/* A chain with two owners or more: one line naming them all, first to last, in modloader.log and each mod's log. */
static void HookShared(HookTarget* h)
{
    int owners = 0;
    for (int i = 0; i < h->count; i++) owners += HookFirstOfOwner(h, i);
    if (owners < 2) return;
    char where[128], list[1024];
    size_t used = 0;
    HookWhere(h->target, where, sizeof where);
    list[0] = 0;
    for (int i = 0; i < h->count && used < sizeof list; i++)
    {
        int n = snprintf(list + used, sizeof list - used, "%s%s (priority %d)", i ? ", then " : "", h->links[i].owner, (int)h->links[i].priority);
        if (n < 0) break;
        used += (size_t)n;
    }
    Note("hooks: shared hook %s, first to last: %s", where, list);
    for (int i = 0; i < h->count; i++)
        if (h->links[i].mod != NULL && HookFirstOfOwner(h, i)) ApiLog(h->links[i].mod, "shared hook %s, first to last: %s", where, list);
}

/* MinHook's hook of a chain's function, enabled; where it finds no memory near it, given what HellForge kept there. */
static MH_STATUS HookNear(HookTarget* h)
{
    MH_STATUS status = MH_CreateHook((void*)h->target, h->stubs, StubPointer(h->stubs + 16));
    while (status == MH_ERROR_MEMORY_ALLOC && HookRoomGive(h->target))
        status = MH_CreateHook((void*)h->target, h->stubs, StubPointer(h->stubs + 16));
    return status == MH_OK ? HookEnable((void*)h->target) : status;
}

/* The function's first patch: MinHook, else FarHook, sending it to the head stub; the trampoline goes into the tail
 * stub's pointer. 0 when hooked. Under g_hookLock. */
static int HookInstall(HookTarget* h, char* why, size_t whySize)
{
    if (!g_hooksReady) g_hooksReady = MH_Initialize() == MH_OK ? 1 : -1;
    if (g_hooksReady != 1) { snprintf(why, whySize, "MinHook did not start"); return 1; }
    MakeExecutable(h->target);
    MH_STATUS status = HookNear(h);
    if (status == MH_OK) { h->savedSize = HOOK_SAVED; return 0; }
    if (status == MH_ERROR_MEMORY_ALLOC)
    {
        const char* how = NULL;
        HookRoomReport(h->target);
        if (FarHook(h->target, h->stubs, StubPointer(h->stubs + 16), &how) == 0)
        {
            snprintf(h->how, sizeof h->how, "no room near it for MinHook: %s", how);
            h->savedSize = strstr(how, "trampoline") ? HOOK_SAVED : 0;
            return 0;
        }
        snprintf(why, whySize, "MinHook %d, then: %s", (int)status, how ? how : "?");
        return 1;
    }
    snprintf(why, whySize, status == MH_ERROR_ALREADY_CREATED ? "MinHook %d: hooked outside HellForge's chain" : "MinHook %d", (int)status);
    return 1;
}

/* A hook refused before it is looked at: no function, detour or original. */
static void HookRefused(HfMod* mod, const char* what, uintptr_t target, void* detour)
{
    if (mod) ApiLog(mod, "hook refused: %s", target == 0 ? "no function (0)" : detour == NULL ? "no detour" : "no variable for the original");
    else Note("hooks: %s refused (no function, detour or original)", what ? what : "?");
}

/* The link a hook adds: its owner (`mod`, or HellForge's own, `what` naming it), its priority and place in load order. */
static HookLink HookLinkOf(HfMod* mod, const char* what, void* detour, void** original, int32_t priority)
{
    HookLink link = {0};
    link.mod = mod;
    link.priority = mod ? priority : 0;
    link.loadIndex = mod ? ModLoadIndex(mod) : -1;
    link.detour = detour;
    link.original = original;
    if (mod) snprintf(link.owner, sizeof link.owner, "%s", mod->id);
    else snprintf(link.owner, sizeof link.owner, "HellForge (%s)", what ? what : "loader");
    return link;
}

/* The chain of `target`, NULL none yet. Under g_hookLock. */
static HookTarget* HookTargetOf(uintptr_t target)
{
    HookTarget* h = NULL;
    for (LONG t = 0; t < g_hookTargetCount && h == NULL; t++) if (g_hookTargets[t].target == target) h = &g_hookTargets[t];
    return h;
}

/* A hooked function of game.dll's: its rva noted (hellforge_lua_rewrites). */
static void HookNoteRva(uintptr_t target)
{
    size_t gameSize = 0;
    uintptr_t game = ApiModuleBase("game.dll", &gameSize);
    if (game != 0 && target >= game && target < game + gameSize && g_hookedCount < HOOKED_MAX)
    {
        g_hookedRvas[g_hookedCount] = (uint32_t)(target - game);
        InterlockedIncrement(&g_hookedCount);
    }
}

/* A hook's jump and the bytes it moved are its first 16. */
static int HookCovers(uint32_t rva, uint32_t size)
{
    for (LONG i = 0; i < g_hookedCount; i++) if (rva < g_hookedRvas[i] + 16 && g_hookedRvas[i] < rva + size) return 1;
    return 0;
}

/* A function's first hook: its chain made (its stubs, the link) and the function patched. NULL with *why. Under
 * g_hookLock. */
static HookTarget* HookFirst(uintptr_t target, const HookLink* link, char* why, size_t whySize)
{
    if (g_hookTargetCount >= HOOK_TARGETS) { snprintf(why, whySize, "%d hooked functions already (the most)", HOOK_TARGETS); return NULL; }
    if (g_hookStubPage == NULL && (g_hookStubPage = (uint8_t*)VirtualAlloc(NULL, HOOK_STUB_PAGE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) == NULL)
    { snprintf(why, whySize, "no memory for its stubs"); return NULL; }
    if (g_hookStubUsed + 32 > HOOK_STUB_PAGE) { snprintf(why, whySize, "no room for its stubs"); return NULL; }
    HookTarget* h = &g_hookTargets[g_hookTargetCount];
    memset(h, 0, sizeof *h);
    h->target = target;
    h->stubs = g_hookStubPage + g_hookStubUsed;
    if (SafeRead(target, h->saved, HOOK_SAVED)) { snprintf(why, whySize, "its code cannot be read"); return NULL; }
    /* the whole chain before the function is patched: the link, its original the tail stub */
    void* before = *link->original;
    *link->original = h->stubs + 16;
    WriteStub(h->stubs, link->detour);
    WriteStub(h->stubs + 16, NULL);
    FlushInstructionCache(GetCurrentProcess(), h->stubs, 32);
    if (HookInstall(h, why, whySize)) { *link->original = before; return NULL; }
    h->links[0] = *link;
    h->count = 1;
    g_hookStubUsed += 32;
    InterlockedIncrement(&g_hookTargetCount);
    HookNoteRva(target);
    return h;
}

/* A hook added to a function's chain in its place: the new link's original first, then the pointer that leads to it.
 * NULL with *why. Under g_hookLock. */
static HookTarget* HookChainAdd(HookTarget* h, const HookLink* link, char* why, size_t whySize)
{
    for (int i = 0; i < h->count && !why[0]; i++)
        if (h->links[i].detour == link->detour) snprintf(why, whySize, "%s hooks it with this detour already", h->links[i].owner);
    if (!why[0] && h->count >= HOOK_LINKS) snprintf(why, whySize, "%d hooks on it already (the most)", HOOK_LINKS);
    if (why[0]) return NULL;
    int at = 0;
    while (at < h->count && !HookRunsBefore(link, &h->links[at])) at++;
    SetPointer(link->original, at < h->count ? h->links[at].detour : (void*)(h->stubs + 16));
    for (int i = h->count; i > at; i--) h->links[i] = h->links[i - 1];
    h->links[at] = *link;
    h->count++;
    SetPointer(at == 0 ? StubPointer(h->stubs) : h->links[at - 1].original, link->detour);
    return h;
}

/* The detour's place in its chain, from 1. */
static int HookPlace(const HookTarget* h, void* detour)
{
    int place = 0;
    for (int i = 0; i < h->count; i++) if (h->links[i].detour == detour) place = i + 1;
    return place;
}

static void HookNotHooked(HfMod* mod, uintptr_t target, const char* where, const char* why, const char* owner)
{
    if (mod)
    {
        uint8_t bytes[16] = {0};
        SafeRead(target, bytes, sizeof bytes);
        ApiLog(mod, "could not hook %s (%s); its first bytes %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x",
            where, why, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7], bytes[8], bytes[9],
            bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
    }
    Note("hooks: %s could not hook %s (%s)", owner, where, why);
}

/* how: a first hook's way in ("" when MinHook's, or for a hook added to a chain). */
static void HookNoteHooked(HfMod* mod, const HookLink* link, const char* where, int place, int count, const char* how)
{
    if (mod) ApiLog(mod, "hooked %s (priority %d; %d of %d in its chain%s%s)", where, (int)link->priority, place, count, how[0] ? "; " : "", how);
    Note("hooks: %s hooked %s (priority %d; %d of %d in its chain%s%s)", link->owner, where, (int)link->priority, place, count,
        how[0] ? "; " : "", how);
}

/* Adds `detour` to the chain of `target` for `mod` (NULL: HellForge's own, `what` naming it), on this thread. 0 when it is in. */
static int HookAdd(HfMod* mod, const char* what, uintptr_t target, void* detour, void** original, int32_t priority)
{
    char where[128];
    HookWhere(target, where, sizeof where);
    if (target == 0 || detour == NULL || original == NULL) { HookRefused(mod, what, target, detour); return 1; }
    if (ModGone(mod)) { ApiLog(mod, "hook refused: the mod is being taken out"); return 1; }
    if (mod != NULL && PaidGuardRefuses(mod, "hook", target, 1)) return 1;
    HookLink link = HookLinkOf(mod, what, detour, original, priority);

    AcquireSRWLockExclusive(&g_hookLock);
    HookTarget* h = HookTargetOf(target);
    char why[192] = "";
    int fresh = h == NULL;
    if (fresh) h = HookFirst(target, &link, why, sizeof why);
    else h = HookChainAdd(h, &link, why, sizeof why);
    int place = 0, count = 0;
    if (h != NULL)
    {
        place = HookPlace(h, detour);
        count = h->count;
        HookShared(h);
        HookReport();
    }
    ReleaseSRWLockExclusive(&g_hookLock);

    if (h == NULL) { HookNotHooked(mod, target, where, why, link.owner); return 1; }
    HookNoteHooked(mod, &link, where, place, count, fresh ? h->how : "");
    return 0;
}

/* Code as the game has it: `size` bytes at `at`, with a hooked function's first bytes as they were before its hook (a
 * function behind a hook is still the reviewed one). 0 when read. */
static int HookedCode(uintptr_t at, uint8_t* bytes, size_t size)
{
    if (SafeRead(at, bytes, size)) return 1;
    AcquireSRWLockShared(&g_hookLock);
    for (LONG t = 0; t < g_hookTargetCount; t++)
    {
        const HookTarget* h = &g_hookTargets[t];
        for (size_t i = 0; i < h->savedSize; i++)
            if (h->target + i >= at && h->target + i < at + size) bytes[h->target + i - at] = h->saved[i];
    }
    ReleaseSRWLockShared(&g_hookLock);
    return 0;
}

/* HfApi.read_code and code_matches (SDK 13): a mod's check of a function before it hooks it, which another hook in
 * front (a mod's that hooked first, or HellForge's) does not fail. Only hooks are read through: other writes, a mod's
 * hf->write or HellForge's rewritten instructions, read as they are. */
static int ApiReadCode(uintptr_t address, void* buffer, size_t size)
{
    return address == 0 || buffer == NULL ? 1 : HookedCode(address, (uint8_t*)buffer, size);
}

static int ApiCodeMatches(uintptr_t address, const char* pattern)
{
    uint8_t bytes[256], mask[256], code[256];
    size_t count = ParsePattern(pattern, bytes, mask);
    if (address == 0 || count == 0 || HookedCode(address, code, count)) return 0;
    for (size_t i = 0; i < count; i++) if (mask[i] && code[i] != bytes[i]) return 0;
    return 1;
}

/* Takes link `at` out of chain h: the pointer that led to it now leads where its original led. Under g_hookLock. */
static void HookUnlink(HookTarget* h, int at)
{
    void* next = *h->links[at].original;
    SetPointer(at == 0 ? StubPointer(h->stubs) : h->links[at - 1].original, next);
    char where[128];
    HookWhere(h->target, where, sizeof where);
    Note("hooks: %s's hook of %s left its chain (%d left)", h->links[at].owner, where, h->count - 1);
    for (int i = at; i < h->count - 1; i++) h->links[i] = h->links[i + 1];
    h->count--;
}


/* The watch thread's pass: one freeze for whatever queued in the last HOOK_APPLY_MS or since an event the pass fired. */
static void HooksPassEnd(void)
{
    static LONG eventsSeen;
    LONG events = 0;
    for (int e = 0; e <= HF_EVENT_SESSION_END; e++) events += g_fired[e] != 0;
    int fired = events != eventsSeen; /* a load event this pass (game loaded, entities ready...): apply at once */
    eventsSeen = events;
    if (--t_hookBatch == 0 && g_hookQueued && (fired || GetTickCount64() - g_hookAppliedAt >= HOOK_APPLY_MS)) HooksFlush(fired ? "load event" : "timer");
}

/* A mod reading memory or searching code sees the hooks placed before, as it did when each went in at once; only a
 * read or a search over a queued hook's bytes applies the queue. */
static int ApiMemoryRead(uintptr_t address, void* buffer, size_t size)
{
    if (g_hookQueued && HookQueuedIn(address, address + size)) HooksFlush("read of a queued hook");
    return SafeRead(address, buffer, size);
}
static uintptr_t ApiFindPatternLive(const char* module, const char* pattern)
{
    uintptr_t found = ApiFindPattern(module, pattern);
    if (!g_hookQueued) return found;
    size_t size = 0;
    uintptr_t base = ApiModuleBase(module, &size);
    if (found ? !HookQueuedIn(found, found + 64) : !HookQueuedIn(base, base + size)) return found;
    HooksFlush("find_pattern over a queued hook");
    return ApiFindPattern(module, pattern);
}

/* Every hook of mod `mod` out of its chain (a live change takes the mod out: live_code.c). The number taken out. */
static int HookRemoveMod(const HfMod* mod)
{
    int removed = 0;
    AcquireSRWLockExclusive(&g_hookLock);
    for (LONG t = 0; t < g_hookTargetCount; t++)
        for (int i = g_hookTargets[t].count - 1; i >= 0; i--)
            if (g_hookTargets[t].links[i].mod == mod) { HookUnlink(&g_hookTargets[t], i); removed++; }
    if (removed) HookReport();
    ReleaseSRWLockExclusive(&g_hookLock);
    return removed;
}

/* One link of `target`, a mod's (mod) or HellForge's own with that detour (mod NULL), out of its chain: its detour, or
 * NULL when there was none. */
static void* HookTake(const HfMod* mod, uintptr_t target, void* detour)
{
    void* found = NULL;
    AcquireSRWLockExclusive(&g_hookLock);
    for (LONG t = 0; t < g_hookTargetCount && !found; t++)
    {
        HookTarget* h = &g_hookTargets[t];
        if (h->target != target) continue;
        for (int i = h->count - 1; i >= 0 && !found; i--)
            if (mod != NULL ? h->links[i].mod == mod : h->links[i].mod == NULL && h->links[i].detour == detour) { found = h->links[i].detour; HookUnlink(h, i); }
    }
    if (found) HookReport();
    ReleaseSRWLockExclusive(&g_hookLock);
    return found;
}
/* HellForge's own hook out of its chain: 0 when it was there. */
static int HookRemove(const HfMod* mod, uintptr_t target, void* detour) { return HookTake(mod, target, detour) == NULL; }

static int FnUnhook(const HfMod* mod, uintptr_t target, void* detour); /* functions.c */

/* HfApi.unhook (SDK 16): the mod's own hook of target out of its chain, or its hook by name that still waits for target's
 * code. */
static int ApiUnhook(HfMod* mod, uintptr_t target)
{
    if (mod == NULL || target == 0) return 1;
    void* detour = HookTake(mod, target, NULL);
    int result = !FnUnhook(mod, target, detour) && detour == NULL;
    if (result) ApiLog(mod, "unhook: the mod has no hook of 0x%llx", (unsigned long long)target);
    return result;
}

/* HfApi.hook (SDK 1) and hook_ex (SDK 13). */
static int ApiHook(HfMod* mod, uintptr_t target, void* detour, void** original) { return HookAdd(mod, NULL, target, detour, original, 0); }
static int ApiHookEx(HfMod* mod, uintptr_t target, void* detour, void** original, int32_t priority)
{
    return HookAdd(mod, NULL, target, detour, original, priority);
}

/* HellForge's own hooks: the last in every chain. */
static int LoaderHook(const char* what, uintptr_t target, void* detour, void** original) { return HookAdd(NULL, what, target, detour, original, 0); }
