/* armory-hold (docs/performance.md#armory-hold): the Armory preview's item packages stay loaded for the ship visit.
 * Each despawn (0x18EB9E0 item change, 0x18E8470 page close) releases the slot's packages (0x139BBE0), the engine
 * unloads them at a count of 0 and the next look loads them again through its serial queue. One reference of ours on
 * each, taken just before, keeps them; all go when the ship is left or memory runs low. The request and release are
 * byte-checked by the Vanilla Plus Megapack, so the despawns are hooked instead. Included by perf_all.c. */

#define AH_DESPAWN 0x18EB9E0u        /* preview_despawn(preview) */
#define AH_PAGE_CLOSE 0x18E8470u     /* preview_page_close_despawn(preview) */
#define AH_ENTITY_PACKAGE 0x4F5680u  /* entity_package_record(entity): the record, package at +8 */
#define AH_PACKAGE_OF 0xFD25A0u      /* the package map: a customization item's package */
#define AH_RELEASE 0x12FE4E0u        /* pkg_release(system, ids, count) */
#define AH_PREVIEWS 0x347CE60u       /* the preview system */
#define AH_GROUPS 0x37C5B50u         /* customization groups: pointers to {entries, u32 count} */
#define AH_GROUP_COUNT 0x348DA98u
#define AH_SLOTS 0x12918u
#define AH_SLOT_SIZE 0x618u
#define ARMORY_HOLD_MAX 192
#define AH_LOW_MEMORY (2ull << 30)
#define AH_FILL_LIMIT 0.6 /* of the game's 1024-row reference map: room for a mission's requests before the holds go */

static const uint8_t kAhDespawnPin[] = {0x40,0x53, 0x48,0x83,0xec,0x30, 0x80,0xb9,0xc1,0x07,0x00,0x00,0x00, 0x48,0x8b,0xd9,
    0x74,0x48, 0x8b,0x81,0xf0,0x07,0x00,0x00, 0x48,0x8b,0x0d,0x61,0x14,0xb9,0x01, 0x48,0x69,0xd0,0x18,0x06,0x00,0x00,
    0xc6,0x44,0x24,0x20,0x00, 0x48,0x81,0xc2,0x18,0x29,0x01,0x00, 0x48,0x03,0xd1, 0xe8,0xc6,0x01,0xab,0xff};
static const uint8_t kAhPageClosePin[] = {0x40,0x53, 0x48,0x83,0xec,0x30, 0x8b,0x81,0xf0,0x07,0x00,0x00, 0x48,0x8b,0xd9,
    0x48,0x8b,0x0d,0xda,0x49,0xb9,0x01, 0x48,0x69,0xd0,0x18,0x06,0x00,0x00, 0xc6,0x44,0x24,0x20,0x00,
    0x48,0x81,0xc2,0x18,0x29,0x01,0x00, 0x48,0x03,0xd1, 0xe8,0x3f,0x37,0xab,0xff};
static const uint8_t kAhEntityPackagePin[] = {0x48,0x85,0xc9, 0x74,0x71, 0x48,0x8b,0x05,0x0c,0x69,0xf7,0x02, 0x44,0x8b,0xc1,
    0x4c,0x8b,0x90,0x58,0x25,0xf1,0x00};
static const uint8_t kAhPackageOfPin[] = {0x48,0x89,0x5c,0x24,0x08, 0x48,0x89,0x7c,0x24,0x10, 0x44,0x8b,0x05,0x67,0x72,0x7c,0x02,
    0x33,0xd2};
static const uint8_t kAhReleasePin[] = {0x45,0x85,0xc0, 0x0f,0x84,0x60,0x01,0x00,0x00, 0x41,0x56, 0x41,0x57, 0x48,0x83,0xec,0x38};

typedef void (*AhDespawnFn)(uintptr_t preview, uintptr_t a2, uintptr_t a3, uintptr_t a4);
typedef uintptr_t (*AhEntityPackageFn)(uint64_t entity);
typedef uint64_t (*AhPackageOfFn)(uint64_t item);
typedef void (*AhPackagesFn)(uintptr_t system, const uint64_t* ids, uint32_t count);

static volatile LONG g_ahState;      /* 0 waiting for the code, 1 on, -1 off */
static uintptr_t g_ahGame;
static AhDespawnFn g_ahDespawnOriginal, g_ahPageCloseOriginal;
static uint64_t g_ahHeld[ARMORY_HOLD_MAX]; /* newest last */
static int g_ahCount, g_ahPeak;
static uintptr_t g_ahSystem;         /* the package system the references were taken from */
static uint32_t g_ahTaken, g_ahKept, g_ahEvicted;
static ULONGLONG g_ahMemoryAt, g_ahLoadedAt;

/* 1 when customization group g lists item. */
static int AhGroupHas(uint32_t g, uint64_t item)
{
    uintptr_t group = 0, entries = 0;
    uint32_t count = 0;
    if (SafeRead(g_ahGame + AH_GROUPS + 8 * g, &group, 8) || !group || SafeRead(group, &entries, 8) || !entries ||
        SafeRead(group + 8, &count, 4) || count > 65536) return 0;
    for (uint32_t e = 0; e < count; e++)
    {
        uint64_t id = 0;
        if (SafeRead(entries + 0x58 * (uintptr_t)e + 0x20, &id, 8)) return 0;
        if (id == item) return 1;
    }
    return 0;
}

/* A customization item's package, when a group knows the item as unit_release_packages (0x139BBE0) checks it: so no
 * package outside the game's own list is ever requested. */
static uint64_t AhItemPackage(uint64_t item, uint32_t groupCount)
{
    for (uint32_t g = 0; g < groupCount; g++)
        if (AhGroupHas(g, item)) return ((AhPackageOfFn)(g_ahGame + AH_PACKAGE_OF))(item);
    return 0;
}

/* The slot's packages as the game releases them: the entity's, then each customization item's (at most 11). */
static int AhSlotPackages(uintptr_t slot, uint64_t* out)
{
    uint32_t unit = 0, count = 0, groupCount = 0;
    uint64_t entity = 0;
    int n = 0;
    if (SafeRead(slot, &unit, 4) || unit == 0 || SafeRead(slot + 0x80, &entity, 8) || SafeRead(slot + 0x90, &count, 4)) return 0;
    uintptr_t record = entity ? ((AhEntityPackageFn)(g_ahGame + AH_ENTITY_PACKAGE))(entity) : 0;
    if (record != 0 && !SafeRead(record + 8, &out[n], 8) && out[n] != 0) n++;
    if (count > 10 || SafeRead(g_ahGame + AH_GROUP_COUNT, &groupCount, 4) || groupCount > 64) return n;
    for (uint32_t i = 0; i < count; i++)
    {
        uint64_t item = 0, package = 0;
        if (!SafeRead(slot + 0x98 + 8 * i, &item, 8) && item != 0) package = AhItemPackage(item, groupCount);
        if (package != 0) out[n++] = package;
    }
    return n;
}

static void AhReleaseAll(const char* why, int release)
{
    if (g_ahCount == 0) return;
    if (release && g_ahSystem != 0)
        ((AhPackagesFn)(g_ahGame + AH_RELEASE))(g_ahSystem, g_ahHeld, (uint32_t)g_ahCount);
    Note("armory hold: %d packages %s (%s); this visit: %u held, %u shown again while held, %u let go when full, peak %d",
        g_ahCount, release ? "released" : "dropped", why, g_ahTaken, g_ahKept, g_ahEvicted, g_ahPeak);
    g_ahCount = 0;
    g_ahPeak = 0;
    g_ahTaken = g_ahKept = g_ahEvicted = 0;
}

/* 1 when package is held already: it moves to the newest end. */
static int AhTouch(uint64_t package)
{
    for (int j = 0; j < g_ahCount; j++)
    {
        if (g_ahHeld[j] != package) continue;
        memmove(&g_ahHeld[j], &g_ahHeld[j + 1], sizeof g_ahHeld[0] * (size_t)(g_ahCount - j - 1));
        g_ahHeld[g_ahCount - 1] = package;
        g_ahKept++;
        return 1;
    }
    return 0;
}

/* One reference of ours on package, the oldest let go when full; 0 when the reference map cannot take it. */
static int AhTake(uint64_t package)
{
    double fill = 1;
    uintptr_t system = PackageSystem(&fill);
    if (system == 0 || fill >= AH_FILL_LIMIT) return 0;
    if (g_ahCount > 0 && system != g_ahSystem) AhReleaseAll("the package system changed", 0);
    if (g_ahCount == ARMORY_HOLD_MAX)
    {
        ((AhPackagesFn)(g_ahGame + AH_RELEASE))(system, &g_ahHeld[0], 1);
        memmove(&g_ahHeld[0], &g_ahHeld[1], sizeof g_ahHeld[0] * (ARMORY_HOLD_MAX - 1));
        g_ahCount--;
        g_ahEvicted++;
    }
    ((AhPackagesFn)(g_ahGame + PKG_REQUEST))(system, &package, 1);
    g_ahSystem = system;
    g_ahHeld[g_ahCount++] = package;
    g_ahTaken++;
    if (g_ahCount > g_ahPeak) g_ahPeak = g_ahCount;
    return 1;
}

/* On the game thread, before the game releases the slot's packages: on the ship, one reference of ours on each. */
static void AhHold(uintptr_t preview)
{
    uint32_t index = 0;
    uintptr_t previews = 0;
    if (ReadState(g_ahGame) != HF_STATE_SHIP || SafeRead(preview + 0x7F0, &index, 4) || index >= 8 ||
        SafeRead(g_ahGame + AH_PREVIEWS, &previews, 8) || !previews) return;
    uint64_t packages[11];
    int n = AhSlotPackages(previews + AH_SLOTS + AH_SLOT_SIZE * (uintptr_t)index, packages);
    for (int i = 0; i < n; i++)
        if (!AhTouch(packages[i]) && !AhTake(packages[i])) return;
}

static void AhDespawnDetour(uintptr_t preview, uintptr_t a2, uintptr_t a3, uintptr_t a4)
{
    uint8_t shown = 0;
    if (g_ahState == 1 && !SafeRead(preview + 0x7C1, &shown, 1) && shown) AhHold(preview);
    g_ahDespawnOriginal(preview, a2, a3, a4);
}

static void AhPageCloseDetour(uintptr_t preview, uintptr_t a2, uintptr_t a3, uintptr_t a4)
{
    if (g_ahState == 1) AhHold(preview);
    g_ahPageCloseOriginal(preview, a2, a3, a4);
}

static int AhPinned(uintptr_t game)
{
    return PinMatches(game + AH_DESPAWN, kAhDespawnPin, sizeof kAhDespawnPin) &&
        PinMatches(game + AH_PAGE_CLOSE, kAhPageClosePin, sizeof kAhPageClosePin) &&
        PinMatches(game + AH_ENTITY_PACKAGE, kAhEntityPackagePin, sizeof kAhEntityPackagePin) &&
        PinMatches(game + AH_PACKAGE_OF, kAhPackageOfPin, sizeof kAhPackageOfPin) &&
        PinMatches(game + AH_RELEASE, kAhReleasePin, sizeof kAhReleasePin) &&
        PinMatches(game + PKG_REQUEST, kPackageRequestPin, sizeof kPackageRequestPin);
}

/* NULL when hooked, else why not; 0 (as NULL with *wait) while the code may still be decoding. */
static const char* AhHook(uintptr_t game, int* wait)
{
    *wait = 0;
    if (strcmp(g_build, "25480438") || !game) return "an unsupported build";
    if (g_tickState < 0) return "the game thread's update is not hooked";
    if (!AhPinned(game))
    {
        if (g_ahLoadedAt == 0) g_ahLoadedAt = GetTickCount64();
        *wait = GetTickCount64() - g_ahLoadedAt < 60000;
        return "the Armory preview's despawn or the package calls are not the reviewed ones";
    }
    if (!PerfFixOn("armory-hold")) return "";
    g_ahGame = game;
    if (LoaderHook("armory hold (preview despawn)", game + AH_DESPAWN, (void*)AhDespawnDetour, (void**)&g_ahDespawnOriginal) ||
        LoaderHook("armory hold (page close)", game + AH_PAGE_CLOSE, (void*)AhPageCloseDetour, (void**)&g_ahPageCloseOriginal))
        return "could not hook the Armory preview's despawn";
    return NULL;
}

/* From the watch thread once the game has loaded and its update is hooked (the releases run on the game thread). */
static void ArmoryHoldInstall(void)
{
    if (g_ahState != 0 || !g_fired[HF_EVENT_GAME_LOADED] || g_tickState == 0) return;
    int wait = 0;
    const char* why = AhHook(ApiModuleBase("game.dll", NULL), &wait);
    if (wait) return;
    InterlockedExchange(&g_ahState, why == NULL ? 1 : -1);
    if (why == NULL) Note("armory hold: on; Armory preview packages stay loaded on the ship (up to %d, released at a mission or low memory)", ARMORY_HOLD_MAX);
    else if (*why) Note("armory hold: off; %s", why);
}

/* From packages.c's TickDetour, on the game thread. */
static void ArmoryHoldTick(void)
{
    if (g_ahState != 1 || g_ahCount == 0) return;
    uint32_t state = ReadState(g_ahGame);
    if (state != HF_STATE_SHIP && state != HF_STATE_NONE) { AhReleaseAll("the ship was left", 1); return; }
    ULONGLONG now = GetTickCount64();
    if (now - g_ahMemoryAt < 2000) return;
    g_ahMemoryAt = now;
    MEMORYSTATUSEX status;
    status.dwLength = sizeof status;
    if (GlobalMemoryStatusEx(&status) && status.ullAvailPhys < AH_LOW_MEMORY) AhReleaseAll("free memory below 2 GB", 1);
}
