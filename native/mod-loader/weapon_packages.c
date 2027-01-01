/* SDK 109 set_weapon_package (docs/modding/runtime.md "Load a weapon's model only when picked"). Included after fields.c.
 * A weapon loads the one package its LoadoutPackage record names, its base's for a copy. The record takes the mod's, and the
 * base's (sounds, animations, the textures a material copy names) comes ahead of it: the engine loads one after the other.
 * - 0x1752AA0 (u64 out[10], loadout weapon; returns the count) names a loadout weapon's packages. The game's request, release
 *   and wait all ask it, for every player, on the ship and in a mission, so the three stay equal.
 * - 0x139A220 requests an Armory preview's packages and queues its unit, which waits for the record's package. The release
 *   builds its own list, so the base's package gets one reference of ours, kept until the ship is left.
 * With a hook refused, or too late for the first loadout, the bases' packages are held for the session. */

#define WP_PACKAGES 0x1752AA0u
#define WP_PREVIEW 0x139A220u
#define WP_OUT_MAX 10u
#define WP_MAX 128 /* weapons with a package of their own */
#define WP_FILL_LIMIT 0.75 /* of the game's 1024-row reference map, as packages.c */

static const uint8_t kWpPackagesPin[19] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00};
static const uint8_t kWpPreviewPin[29] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D,
    0xAC, 0x24, 0x40, 0xEC, 0xFF, 0xFF, 0xB8, 0xC0, 0x14, 0x00, 0x00};

typedef struct WeaponPackage
{
    HfMod* mod;
    uint32_t item;
    uint64_t entity, package;
    uint64_t base;  /* the base's package, 0 until the entity data is read */
    uint64_t more[HF_WEAPON_PACKAGES_MAX - 1]; /* set_weapon_packages: those beside `package` */
    uint32_t moreCount;
    int shown;      /* our references on the base's and these for the previews */
} WeaponPackage;
typedef uint64_t (*WpPackagesFn)(uint64_t* out, const uint32_t* weapon);
typedef uint64_t (*WpPreviewFn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
typedef void (*WpRequestFn)(uintptr_t system, const uint64_t* ids, uint32_t count);

static WeaponPackage g_wpList[WP_MAX];
static volatile LONG g_wpCount;
static WpPackagesFn g_wpPackages;
static WpPreviewFn g_wpPreview;
static volatile LONG g_wpState; /* 0 not hooked yet, 1 on, -1 off: the bases' packages are held */
static ULONGLONG g_wpFirstTry;
static uintptr_t g_wpSystem;    /* the package system our previews' references were taken from */

/* What goes ahead of the weapon's own package: its base's, then the mod's others. */
static uint32_t WpAhead(const WeaponPackage* w, uint64_t out[HF_WEAPON_PACKAGES_MAX])
{
    out[0] = w->base;
    memcpy(out + 1, w->more, w->moreCount * sizeof *out);
    return 1 + w->moreCount;
}

/* The mod's others held for the session. */
static void WpHoldMore(const WeaponPackage* w)
{
    const char *name, *why;
    for (uint32_t i = 0; i < w->moreCount; i++) PackageWant(w->more[i], &name, &why);
}

static uint64_t WpPackagesDetour(uint64_t* out, const uint32_t* weapon)
{
    uint32_t count = (uint32_t)g_wpPackages(out, weapon);
    if (g_wpState != 1 || count == 0) return count;
    for (LONG i = 0; i < g_wpCount; i++)
    {
        const WeaponPackage* w = &g_wpList[i];
        if (w->item != *weapon || w->base == 0) continue;
        uint64_t ahead[HF_WEAPON_PACKAGES_MAX];
        uint32_t n = WpAhead(w, ahead);
        if (count + n > WP_OUT_MAX) { WpHoldMore(w); n = 1; }
        /* never full in the game: a weapon has at most one pick a slot. The last pick's package would be the one left out. */
        if (count == WP_OUT_MAX) count--;
        memmove(out + n, out, count * sizeof *out);
        memcpy(out, ahead, n * sizeof *out);
        return count + n;
    }
    return count;
}

/* On the game thread: one reference on each package that goes ahead, taken before the preview asks for the mod's. */
static void WpShow(WeaponPackage* w)
{
    double fill = 1;
    const uintptr_t system = PackageSystem(&fill), game = ApiModuleBase("game.dll", NULL);
    if (system == 0 || fill >= WP_FILL_LIMIT) return;
    if (system != g_wpSystem) for (LONG i = 0; i < g_wpCount; i++) g_wpList[i].shown = 0; /* a new system has none of ours */
    g_wpSystem = system;
    if (w->shown) return;
    uint64_t ahead[HF_WEAPON_PACKAGES_MAX];
    const uint32_t n = WpAhead(w, ahead);
    ((WpRequestFn)(game + PKG_REQUEST))(system, ahead, n);
    w->shown = 1;
}

static uint64_t WpPreviewDetour(uint64_t a, uint64_t b, uint64_t entity, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h, uint64_t i, uint64_t j, // lint-ok: R12 mirrors the preview request 0x139A220
    uint64_t k, uint64_t l)
{
    for (LONG n = 0; g_wpState == 1 && n < g_wpCount; n++)
        if (g_wpList[n].entity == entity && g_wpList[n].base != 0) { WpShow(&g_wpList[n]); break; }
    return g_wpPreview(a, b, entity, d, e, f, g, h, i, j, k, l);
}

/* Whether a weapon's packages are these already. */
static int WpSamePackages(const WeaponPackage* w, const uint64_t* packages, uint32_t count)
{
    return w->package == packages[0] && w->moreCount == count - 1 && !memcmp(w->more, packages + 1, w->moreCount * sizeof *packages);
}

/* SDK 124, set_weapon_packages: the first is the one the weapon's model is in. 0 done, 1 refused (logged; the record stays
 * the base's). */
static int ApiSetWeaponPackages(HfMod* mod, uint32_t weapon, const uint64_t* packages, uint32_t count)
{
    if (packages == NULL || count == 0 || count > HF_WEAPON_PACKAGES_MAX)
    { ApiLog(mod, "set_weapon_package: refused: a weapon takes 1 to %u packages", HF_WEAPON_PACKAGES_MAX); return 1; }
    const uint64_t entity = ApiWeaponEntity(weapon);
    const Weapon* w = entity ? ModEntity(entity) : NULL;
    if (mod == NULL || w == NULL || w->mod != mod) { ApiLog(mod, "set_weapon_package: refused: %08x is no weapon this mod added", weapon); return 1; }
    if (g_fired[HF_EVENT_ENTITIES_READY]) { ApiLog(mod, "set_weapon_package(%s): refused: too late; call it from hellforge_mod_init", w->name); return 1; }
    if (!PackagesKnown(mod, "set_weapon_package", w->name, packages, count)) return 1;
    for (LONG i = 0; i < g_wpCount; i++)
        if (g_wpList[i].entity == entity)
        {
            if (WpSamePackages(&g_wpList[i], packages, count)) return 0;
            ApiLog(mod, "set_weapon_package(%s): refused: its package is set", w->name);
            return 1;
        }
    if (g_wpCount >= WP_MAX) { ApiLog(mod, "set_weapon_package(%s): refused: no room for more", w->name); return 1; }
    const HfField field = HF_FIELD(LoadoutPackage, package);
    const HfValue value = HF_U64(packages[0]);
    if (ApiSetField(mod, entity, &field, &value)) return 1;
    g_wpList[g_wpCount] = (WeaponPackage){.mod = mod, .item = weapon, .entity = entity, .package = packages[0], .moreCount = count - 1};
    memcpy(g_wpList[g_wpCount].more, packages + 1, (count - 1) * sizeof *packages);
    InterlockedIncrement(&g_wpCount); /* the detours read whole entries only */
    ApiLog(mod, "weapon %s brings %u package(s), %016llx first, loaded with it and its base's", w->name, count, (unsigned long long)packages[0]);
    return 0;
}

/* SDK 109, set_weapon_package: the one. */
static int ApiSetWeaponPackage(HfMod* mod, uint32_t weapon, uint64_t package) { return ApiSetWeaponPackages(mod, weapon, &package, 1); }

/* The game's gun a mod weapon was registered as a copy of, also through another mod's weapon; 0 before it is registered.
 * Not baseEntity: only add_entity sets it, an add_weapon item names its base by its loadout id. */
static uint64_t WpGameBase(uint64_t entity)
{
    for (int depth = 0; entity != 0 && depth < 8; depth++)
    {
        const Weapon* w = ModEntity(entity);
        if (w == NULL) return entity;
        entity = w->copies;
    }
    return 0;
}

/* The bases' packages, from the entity data. 0 while one can't be read. */
static int WpReadBases(void)
{
    const SdkComponent* c = SdkComponentNamed("LoadoutPackage");
    const SdkField* f = SdkFieldNamed(c, "package");
    int read = f != NULL;
    for (LONG i = 0; f != NULL && i < g_wpCount; i++)
    {
        WeaponPackage* w = &g_wpList[i];
        uint32_t stride = 0;
        const uint64_t from = w->base ? 0 : WpGameBase(w->entity);
        const uint8_t* record = from ? (const uint8_t*)g_fieldRecord(c->component, from, &stride, 1) : NULL;
        if (record != NULL && stride == c->stride) memcpy(&w->base, record + f->offset, 8);
        if (w->base == 0 && !RefusedEntity(w->entity)) read = 0; /* a refused weapon is never in the game: nothing to load */
    }
    return read;
}

static int WpBasesKnown(void)
{
    int known = 0;
    for (LONG i = 0; i < g_wpCount; i++) known += g_wpList[i].base != 0;
    return known;
}

static int WpReviewed(uintptr_t game)
{
    return game != 0 && !strcmp(g_build, "25480438") && PinMatches(game + WP_PACKAGES, kWpPackagesPin, sizeof kWpPackagesPin) &&
        PinMatches(game + WP_PREVIEW, kWpPreviewPin, sizeof kWpPreviewPin);
}

/* Hooks both once the game's code and entity data are there, before the first loadout; else the bases are held. */
static void WpHook(void)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    const ULONGLONG now = GetTickCount64();
    if (!g_wpFirstTry) g_wpFirstTry = now;
    const int read = g_fired[HF_EVENT_ENTITIES_READY] && WpReadBases(), reviewed = WpReviewed(game), early = ReadState(game) < HF_STATE_SHIP;
    if (early && !(read && reviewed) && now - g_wpFirstTry < 60000) return;
    const char* why = !early ? "the ship was there first" : !reviewed ? "the game's list is not the reviewed one" : !read ? "a base's package is not known" : NULL;
    if (!why && (LoaderHook("weapon packages", game + WP_PACKAGES, (void*)WpPackagesDetour, (void**)&g_wpPackages) ||
        LoaderHook("weapon previews", game + WP_PREVIEW, (void*)WpPreviewDetour, (void**)&g_wpPreview))) why = "a hook was refused";
    InterlockedExchange(&g_wpState, why ? -1 : 1);
    if (!why) Note("weapon packages: %d weapon(s) load their own with their base's", (int)g_wpCount);
    else Note("weapon packages: %s; the packages of %d of %d weapon(s)' bases are held for the session", why, WpBasesKnown(), (int)g_wpCount);
}

static void WpHoldBases(void)
{
    static ULONGLONG next;
    const char *name, *why;
    const ULONGLONG now = GetTickCount64();
    if (now >= next && WpBasesKnown() < g_wpCount) { WpReadBases(); next = now + 1000; }
    for (LONG i = 0; i < g_wpCount; i++)
    {
        if (g_wpList[i].base) PackageWant(g_wpList[i].base, &name, &why);
        WpHoldMore(&g_wpList[i]);
    }
}

/* The ship is left: one weapon's preview references let go an update. */
static void WpLetGo(uintptr_t game)
{
    double fill = 1;
    const uintptr_t system = PackageSystem(&fill);
    for (LONG i = 0; i < g_wpCount; i++)
    {
        if (!g_wpList[i].shown) continue;
        g_wpList[i].shown = 0;
        if (system != g_wpSystem) continue;
        uint64_t ahead[HF_WEAPON_PACKAGES_MAX];
        const uint32_t n = WpAhead(&g_wpList[i], ahead);
        ((WpRequestFn)(game + kSdkFunctions[SDK_FN_ReleasePackages].rva))(system, ahead, n);
        return;
    }
    g_wpSystem = 0;
}

/* On the game thread, each update. */
static void WeaponPackagesTick(void)
{
    if (g_wpCount == 0) return;
    if (g_wpState == 0) WpHook();
    if (g_wpState < 0) WpHoldBases();
    if (g_wpState != 1 || g_wpSystem == 0) return;
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    const uint32_t state = ReadState(game);
    if (state != HF_STATE_SHIP && state != HF_STATE_NONE) WpLetGo(game);
}
