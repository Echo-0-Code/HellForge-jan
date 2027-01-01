/* SDK 108 set_stratagem_packages (docs/modding/runtime.md "Load a stratagem's models only when picked"): the mods' packages a
 * mod stratagem brings, loaded and let go by the game with its own. Included by stats.c after stratagem_rearm.c.
 *
 * The game names a stratagem's packages in one function, 0x1753080 (u64 out[10], type, unused, choice; returns the
 * count), which its request before a mission, its release after it and its wait for them all ask. The detour adds the mod's
 * to that answer, so the three stay equal. Its callers read only eax and saved registers after it.
 *
 * Should the hook be refused, the packages are held for the session. So are those of a stratagem written into a player's
 * record past the game's loading (test tools do), which the game would spawn without them. */

/* The game releases a loadout's copy in 0x1369100 (history, copy), then asks again for each stratagem the copy lists, as
 * "shared", until the ship. That is for things a leaving player left in the mission. It does so for a copy loaded on the
 * ship (type 1) too, whose stratagems never loaded: the last mission's picks would fill video memory in the next one. */

#define SP_PACKAGES 0x1753080u
#define SP_OUT_MAX 10u
#define SP_HISTORY 0x347CE50u
#define SP_RECORDS_AT 0x2D200u
#define SP_RECORD 0x1690u
#define SP_COPY_AT 0xA28u      /* the record's loadout as it was loaded; its load type at +0x9E4, 2 for a mission */
#define SP_LOAD_TYPE_AT 0x9E4u
#define SP_COPY_SLOTS 0x188u   /* 0x30 each, the type first; their count at +0x788 */
#define SP_SLOTS 0x1C0u        /* the same list in the record's live loadout, at record +0x38 */
#define SP_COUNT_AFTER 0x600u  /* from a slot list to its count */
#define SP_SLOT 0x30u
#define SP_WATCH_MS 1000u
#define SP_HAS_COPY_AT 0x2Fu   /* set while the record's copy is loaded; cleared as a mission ends, before the state changes */
#define SP_MISSION 2u
#define SP_RELEASE 0x1369100u

static const uint8_t kSpReleasePin[45] = {0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x41, 0x57, 0x49, 0x8D, 0x6B, 0x88, 0x48, 0x81, 0xEC, 0x60,
    0x01, 0x00, 0x00, 0x48, 0x8B, 0x05, 0xF7, 0x2E, 0x2D, 0x01, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x45, 0x40, 0x83, 0xBA, 0xE4, 0x09, 0x00,
    0x00, 0x00, 0x48, 0x8B, 0xDA, 0x4C, 0x8B, 0xF9};
static const uint8_t kSpPin[28] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C,
    0x24, 0x20, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x33, 0xFF};

typedef struct StratagemPackages
{
    HfMod* mod;
    uint32_t type, stable, count;
    uint64_t ids[HF_STRATAGEM_PACKAGES_MAX];
} StratagemPackages;
typedef uint64_t (*SpPackagesFn)(uint64_t* out, uint32_t type, uint64_t unused, int32_t choice);

static StratagemPackages g_spLists[STR_MAX_NEW];
static volatile LONG g_spCount;
static SpPackagesFn g_spOriginal;
typedef void (*SpReleaseFn)(uintptr_t history, uint8_t* copy);
static SpReleaseFn g_spReleaseOriginal;
static volatile LONG g_spState; /* 0 not hooked yet, 1 hooked, -1 refused */
static ULONGLONG g_spFirstTry, g_spWatched;
static int g_spToldFull;

/* The mod stratagem of a type, NULL for one of the game's. */
static const Stratagem* SpOwn(uint32_t type)
{
    return type >= STR_VANILLA && type - STR_VANILLA < g_stratagemCount ? &g_stratagems[type - STR_VANILLA] : NULL;
}

/* The list of a type, a mod's while the stratagem that gave it still has the type. The game's own have stable 0. */
static const StratagemPackages* SpListOf(uint32_t type)
{
    const Stratagem* s = SpOwn(type);
    if (s == NULL && (type == 0 || type >= STR_VANILLA)) return NULL;
    for (LONG i = 0; i < g_spCount; i++)
        if (g_spLists[i].type == type && g_spLists[i].stable == (s != NULL ? s->stable : 0)) return &g_spLists[i];
    return NULL;
}

static void SpHold(const StratagemPackages* list)
{
    const char *name, *why;
    for (uint32_t i = 0; i < list->count; i++) PackageWant(list->ids[i], &name, &why);
}

static uint64_t SpPackagesDetour(uint64_t* out, uint32_t type, uint64_t unused, int32_t choice)
{
    uint32_t count = (uint32_t)g_spOriginal(out, type, unused, choice);
    const StratagemPackages* list = SpListOf(type);
    for (uint32_t i = 0; list != NULL && i < list->count; i++)
    {
        uint32_t k = 0;
        while (k < count && out[k] != list->ids[i]) k++;
        if (k < count) continue;
        if (count < SP_OUT_MAX) { out[count++] = list->ids[i]; continue; }
        if (!g_spToldFull++) ApiLog(list->mod, "stratagem %u brings more packages than the game's %u: the rest are held for the session", type, SP_OUT_MAX);
        SpHold(list);
        break;
    }
    return count;
}

/* A copy not loaded for a mission is released without the stratagems that bring packages, then gets its list back. */
static void SpReleaseDetour(uintptr_t history, uint8_t* copy)
{
    uint8_t slots[SP_COUNT_AFTER], *list = copy + SP_COPY_SLOTS;
    uint32_t type = 0, count = 0, kept = 0;
    memcpy(&type, copy + SP_LOAD_TYPE_AT, 4); memcpy(&count, list + SP_COUNT_AFTER, 4);
    if (type == 0 || type == SP_MISSION || count > SP_COUNT_AFTER / SP_SLOT) { g_spReleaseOriginal(history, copy); return; }
    memcpy(slots, list, sizeof slots);
    for (uint32_t i = 0; i < count; i++)
    {
        memcpy(&type, slots + i * SP_SLOT, 4);
        if (SpListOf(type) == NULL) memcpy(list + kept++ * SP_SLOT, slots + i * SP_SLOT, SP_SLOT);
    }
    memcpy(list + SP_COUNT_AFTER, &kept, 4);
    g_spReleaseOriginal(history, copy);
    memcpy(list, slots, sizeof slots); memcpy(list + SP_COUNT_AFTER, &count, 4);
}

/* Whether each is a package of the mods' data or the catalogue (`call` logs the first that is not). */
static int PackagesKnown(HfMod* mod, const char* call, const char* name, const uint64_t* packages, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++)
        if (CataloguePackage(packages[i]) == NULL)
        { ApiLog(mod, "%s(%s): refused: %016llx is no package of the mods' data or the catalogue", call, name, (unsigned long long)packages[i]); return 0; }
    return 1;
}

/* A stratagem by name for the log, in out; 0 when it is another mod's or none. */
static int SpNamed(const HfMod* mod, uint32_t type, char out[64])
{
    const Stratagem* s = SpOwn(type);
    if (s != NULL) snprintf(out, 64, "%s", s->name);
    else snprintf(out, 64, "the game's %u", type);
    return s != NULL ? s->mod == mod : type != 0 && type < STR_VANILLA;
}

/* SDK 108, set_stratagem_packages. 0 done, 1 refused (logged). A type's list never changes: the game may hold the old one's
 * packages and would release the new one's. */
static int ApiSetStratagemPackages(HfMod* mod, uint32_t type, const uint64_t* packages, uint32_t count)
{
    char name[64];
    if (mod == NULL || !SpNamed(mod, type, name) || packages == NULL || count == 0 || count > HF_STRATAGEM_PACKAGES_MAX)
    { ApiLog(mod, "set_stratagem_packages(%u): refused: it needs a stratagem this mod added or one of the game's, and 1 to %u packages", type, HF_STRATAGEM_PACKAGES_MAX); return 1; }
    if (!PackagesKnown(mod, "set_stratagem_packages", name, packages, count)) return 1;
    const StratagemPackages* before = SpListOf(type);
    if (before != NULL)
    {
        if (before->count == count && !memcmp(before->ids, packages, count * sizeof *packages)) return 0;
        ApiLog(mod, "set_stratagem_packages(%s): refused: its packages are set; other ones wait for a restart", name);
        return 1;
    }
    AcquireSRWLockExclusive(&g_lock);
    const LONG at = g_spCount;
    if (at < STR_MAX_NEW)
    {
        g_spLists[at] = (StratagemPackages){.mod = mod, .type = type, .stable = SpOwn(type) ? SpOwn(type)->stable : 0, .count = count};
        memcpy(g_spLists[at].ids, packages, count * sizeof *packages);
        InterlockedIncrement(&g_spCount); /* the detour reads whole lists only */
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (at >= STR_MAX_NEW) { ApiLog(mod, "set_stratagem_packages(%s): refused: no room for more", name); return 1; }
    ApiLog(mod, "stratagem %s brings %u package(s), loaded when a player has it in the loadout", name, count);
    return 0;
}

/* Hooks once the game's code reads as reviewed; after a minute without that, or a refused hook, everything is held. */
static void SpHook(void)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    const ULONGLONG now = GetTickCount64();
    if (!g_spFirstTry) g_spFirstTry = now;
    const int reviewed = game != 0 && !strcmp(g_build, "25480438") && PinMatches(game + SP_PACKAGES, kSpPin, sizeof kSpPin);
    if (!reviewed && now - g_spFirstTry < 60000) return;
    g_spState = reviewed && !LoaderHook("stratagem packages", game + SP_PACKAGES, (void*)SpPackagesDetour, (void**)&g_spOriginal) ? 1 : -1;
    Note(g_spState == 1 ? "stratagem packages: %d stratagem(s) load theirs when picked" :
        "stratagem packages: the game's list is not the reviewed one or its hook was refused; the packages of %d stratagem(s) are held for the session", (int)g_spCount);
    if (g_spState == 1 && (!PinMatches(game + SP_RELEASE, kSpReleasePin, sizeof kSpReleasePin) ||
        LoaderHook("stratagem packages", game + SP_RELEASE, (void*)SpReleaseDetour, (void**)&g_spReleaseOriginal)))
        Note("stratagem packages: the game's release is not the reviewed one or its hook was refused; the last mission's picks stay loaded for one more mission");
}

static int SpListed(uintptr_t slots, uint32_t type)
{
    uint32_t count = 0, at = 0;
    if (SafeRead(slots + SP_COUNT_AFTER, &count, 4)) return 0;
    for (uint32_t i = 0; i < count && i < SP_COUNT_AFTER / SP_SLOT; i++)
        if (!SafeRead(slots + i * SP_SLOT, &at, 4) && at == type) return 1;
    return 0;
}

/* In a mission: holds the packages of each stratagem a player's record lists and its loaded mission copy does not. A record
 * without such a copy is left alone: the game has yet to load it, or has let it go as the mission ends. */
static void SpWatch(uintptr_t history)
{
    uint32_t records = 0;
    if (history == 0 || SafeRead(history + SP_RECORDS_AT, &records, 4)) return;
    for (uint32_t r = 0; r < records && r < SP_RECORDS_AT / SP_RECORD; r++)
        for (LONG i = 0; i < g_spCount; i++)
        {
            const uintptr_t record = history + (uintptr_t)r * SP_RECORD, copy = record + SP_COPY_AT;
            const uint32_t type = g_spLists[i].type;
            uint32_t loaded = 0;
            uint8_t has = 0;
            if (SafeRead(record + SP_HAS_COPY_AT, &has, 1) || !has || SafeRead(copy + SP_LOAD_TYPE_AT, &loaded, 4) || loaded != SP_MISSION) continue;
            if (SpListOf(type) != &g_spLists[i] || !SpListed(record + SP_SLOTS, type) || SpListed(copy + SP_COPY_SLOTS, type)) continue;
            SpHold(&g_spLists[i]);
        }
}

/* On the game thread, each update. */
static void StratagemPackagesTick(void)
{
    if (g_spCount == 0) return;
    if (g_spState == 0) SpHook();
    if (g_spState < 0) { for (LONG i = 0; i < g_spCount; i++) SpHold(&g_spLists[i]); return; }
    const ULONGLONG now = GetTickCount64();
    if (g_spState == 0 || now - g_spWatched < SP_WATCH_MS) return;
    g_spWatched = now;
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t state = 0, history = 0;
    uint32_t in = 0;
    if (SafeRead(game + EVT_STATE_GAME, &state, 8) || !state || SafeRead(state + EVT_STATE_AT, &in, 4) || in != 4) return;
    if (!SafeRead(game + SP_HISTORY, &history, 8)) SpWatch(history);
}
