/* The package timeline: when each package the engine lists appears, when all its parts are loaded and when it goes,
 * in package-timeline.tsv, and per load burst one modloader.log line with its slowest packages. It reads only the
 * engine's package list that packages.c reads (its pins proven first), from a thread of its own every 50 ms, so the
 * boot is in it too, before the game-thread tick is hooked. Included at the end of packages.c. */

#define PT_SLOTS 8192 /* the list's limit in PackageResident */
#define PT_POLL_MS 50
#define PT_SLOWEST 5

typedef struct PtEntry { uint64_t id; ULONGLONG seen, loaded; uint32_t look; int present; } PtEntry;
static PtEntry g_pt[PT_SLOTS * 2]; /* open addressing on the id, never more than half full */
static HANDLE g_ptLog = INVALID_HANDLE_VALUE;
static uint32_t g_ptLook; /* the polls so far: an entry not stamped with the latest one has gone */

static PtEntry* PtFind(uint64_t id)
{
    for (uint32_t i = (uint32_t)(id ^ (id >> 29)) % (PT_SLOTS * 2), n = 0; n < PT_SLOTS * 2; i = (i + 1) % (PT_SLOTS * 2), n++)
        if (g_pt[i].id == id || g_pt[i].id == 0) { g_pt[i].id = id; return &g_pt[i]; }
    return NULL;
}

static const char* PtName(uint64_t id)
{
    for (size_t i = 0; i < sizeof kRefPackages / sizeof kRefPackages[0]; i++) if (kRefPackages[i].id == id) return kRefPackages[i].name;
    for (int i = 0; i < g_modPackageCount; i++) if (g_modPackages[i].ref.id == id) return g_modPackages[i].ref.name;
    return "";
}

static void PtLine(const char* event, uint64_t id, long long ms)
{
    char line[256];
    SYSTEMTIME now;
    GetSystemTime(&now);
    int length = snprintf(line, sizeof line, "%02u:%02u:%02u.%03u\t%s\t%016llx\t%lld\t%s\n", now.wHour, now.wMinute, now.wSecond,
        now.wMilliseconds, event, (unsigned long long)id, ms, PtName(id));
    DWORD written;
    if (length > 0) WriteFile(g_ptLog, line, (DWORD)(length < (int)sizeof line ? length : (int)sizeof line - 1), &written, NULL);
}

/* The engine's package list now: its count, its entries copied to `packages`; 0 while it is not readable. */
static int PtList(uintptr_t* packages, uint32_t* count)
{
    uintptr_t exe = PackagesExe(), engine = 0, manager = 0, resources = 0, list = 0;
    *count = 0;
    if (SafeRead(exe + PKG_EXE_ENGINE, &engine, 8) || !engine || SafeRead(engine + PKG_MANAGER, &manager, 8) || !manager ||
        SafeRead(manager + PKG_RESOURCES, &resources, 8) || !resources || SafeRead(resources + PKG_LIST_COUNT, count, 4) ||
        *count > PT_SLOTS || (*count && (SafeRead(resources + PKG_LIST, &list, 8) || !list))) return 0;
    return !*count || !SafeRead(list, packages, (size_t)*count * 8);
}

/* One package of the list: new, newly loaded, or still loading (1). */
static int PtLook(uintptr_t package, ULONGLONG now)
{
    uint64_t id = 0;
    PtEntry* e = !package || SafeRead(package + PKG_ID, &id, 8) || !id ? NULL : PtFind(id);
    if (e == NULL) return 0;
    e->look = g_ptLook;
    if (!e->present) { e->present = 1, e->seen = now, e->loaded = 0; PtLine("seen", id, 0); }
    if (!e->loaded && PackagePartsState(package) == PKG_RESIDENT) { e->loaded = now; PtLine("loaded", id, (long long)(now - e->seen)); }
    return !e->loaded;
}

/* One look at the list: new packages, newly loaded ones, and ones gone since the last look. */
static int PtPoll(ULONGLONG now, int* pending)
{
    static uintptr_t packages[PT_SLOTS];
    uint32_t count;
    if (!PtList(packages, &count)) return 0;
    *pending = 0;
    g_ptLook++;
    for (uint32_t i = 0; i < count; i++) *pending += PtLook(packages[i], now);
    for (uint32_t i = 0; i < PT_SLOTS * 2; i++)
        if (g_pt[i].present && g_pt[i].look != g_ptLook) { g_pt[i].present = 0; PtLine("gone", g_pt[i].id, (long long)(now - g_pt[i].seen)); }
    return 1;
}

/* `e` into the slowest list, longest first. */
static void PtSlowest(PtEntry** slow, PtEntry* e)
{
    for (int k = 0; k < PT_SLOWEST; k++)
        if (slow[k] == NULL || e->loaded - e->seen > slow[k]->loaded - slow[k]->seen)
        { memmove(&slow[k + 1], &slow[k], (PT_SLOWEST - 1 - k) * sizeof slow[0]); slow[k] = e; return; }
}

/* A burst ends when nothing is loading: its count, span and slowest packages go to modloader.log. */
static void PtBurstEnd(ULONGLONG start, ULONGLONG end)
{
    PtEntry* slow[PT_SLOWEST] = {0};
    int loaded = 0;
    for (uint32_t i = 0; i < PT_SLOTS * 2; i++)
    {
        PtEntry* e = &g_pt[i];
        if (!e->present || !e->loaded || e->loaded < start) continue;
        loaded++;
        PtSlowest(slow, e);
    }
    char top[512] = "";
    for (int k = 0, used = 0; k < PT_SLOWEST && slow[k] != NULL && used < (int)sizeof top - 96; k++)
        used += snprintf(top + used, sizeof top - (size_t)used, "%s%016llx %s%s%llu ms", k ? "; " : "", (unsigned long long)slow[k]->id,
            PtName(slow[k]->id), *PtName(slow[k]->id) ? " " : "", (unsigned long long)(slow[k]->loaded - slow[k]->seen));
    Note("package timeline: %d package(s) loaded in %.1f s; slowest: %s (package-timeline.tsv)", loaded, (end - start) / 1000.0, top);
}

static DWORD WINAPI PtThread(LPVOID unused)
{
    (void)unused;
    char why[160];
    ULONGLONG burst = 0;
    for (int proven = 0;; Sleep(PT_POLL_MS))
    {
        if (!proven && !(proven = PackagesProve(why, sizeof why))) continue;
        int pending = 0;
        ULONGLONG now = GetTickCount64();
        if (!PtPoll(now, &pending)) continue;
        if (pending && !burst) burst = now;
        if (!pending && burst) { PtBurstEnd(burst, now); burst = 0; }
    }
    return 0;
}

static void PackageTimelineStart(void)
{
    g_ptLog = OpenLog(L"package-timeline.tsv");
    if (g_ptLog == INVALID_HANDLE_VALUE) return;
    HANDLE thread = CreateThread(NULL, 64 * 1024, PtThread, NULL, 0, NULL);
    if (thread != NULL) CloseHandle(thread);
    else Note("package timeline: no thread; not recorded");
}
