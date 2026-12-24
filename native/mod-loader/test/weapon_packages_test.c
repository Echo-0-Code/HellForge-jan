/* A mod weapon's own package (weapon_packages.c): what is refused, a loadout weapon's list with its base's package ahead, and
 * the one reference a preview takes on it. Included by stats_test.c. */

static uint32_t g_wpFixtureCount, g_wpFixtureCalls;
static uint64_t WpFixturePackages(uint64_t* out, const uint32_t* weapon)
{
    (void)weapon;
    for (uint32_t i = 0; i < g_wpFixtureCount; i++) out[i] = 0x100 + i;
    return g_wpFixtureCount;
}
static uint64_t WpFixturePreview(uint64_t a, uint64_t b, uint64_t entity, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h, uint64_t i, uint64_t j,
    uint64_t k, uint64_t l)
{
    (void)entity;
    g_wpFixtureCalls++;
    return a + b + d + e + f + g + h + i + j + k * 100 + l * 1000;
}

static void WeaponPackagesFixture(void)
{
    const int weapons = g_weaponCount, known = g_modPackageCount;
    HfMod *mod = &g_mods[0], *other = &g_mods[1];
    const uint32_t item = 0x7E570001u;
    const uint64_t entity = 0x7E57000100000001ull, package = 0xABC00011ull;
    g_weapons[g_weaponCount++] = (Weapon){.mod = mod, .id = item, .entity = entity, .name = "a/rifle"};
    char* plan[4] = {"package", "a", "00000000abc00011", "request"};
    assert(PackagePlanLine(plan, 4));

    assert(ApiSetWeaponPackage(mod, item + 1, package) == 1 && ApiSetWeaponPackage(other, item, package) == 1);
    const LONG ready = g_fired[HF_EVENT_ENTITIES_READY];
    g_fired[HF_EVENT_ENTITIES_READY] = 1;
    assert(ApiSetWeaponPackage(mod, item, package) == 1);
    g_fired[HF_EVENT_ENTITIES_READY] = 0;
    assert(ApiSetWeaponPackage(mod, item, 0xABC00019ull) == 1 && g_wpCount == 0);
    g_fired[HF_EVENT_ENTITIES_READY] = ready;

    g_wpList[0] = (WeaponPackage){.mod = mod, .item = item, .entity = entity, .package = package, .base = 0xBA5E};
    g_wpCount = 1; g_wpPackages = WpFixturePackages; g_wpPreview = WpFixturePreview;
    uint64_t out[11] = {0};
    const uint32_t vanilla = 5;
    out[10] = 0xDEAD; g_wpFixtureCount = 3;
    assert(WpPackagesDetour(out, &item) == 3 && out[0] == 0x100); /* not on yet: the game's list as it is */
    g_wpState = 1;
    assert(WpPackagesDetour(out, &item) == 4 && out[0] == 0xBA5E && out[1] == 0x100 && out[3] == 0x102);
    assert(WpPackagesDetour(out, &vanilla) == 3 && out[0] == 0x100);
    g_wpFixtureCount = 10;
    assert(WpPackagesDetour(out, &item) == 10 && out[0] == 0xBA5E && out[9] == 0x108 && out[10] == 0xDEAD);
    g_wpFixtureCount = 0;
    assert(WpPackagesDetour(out, &item) == 0);

    /* every argument reaches the game, with or without a package system to take the reference from */
    assert(WpPreviewDetour(1, 1, entity, 1, 1, 1, 1, 1, 1, 1, 2, 3) == 3209 && WpPreviewDetour(1, 1, 9, 1, 1, 1, 1, 1, 1, 1, 2, 3) == 3209);
    assert(g_wpFixtureCalls == 2);

    g_wpState = 0; g_wpCount = 0; g_wpPackages = NULL; g_wpPreview = NULL; g_wpSystem = 0;
    memset(&g_wpList[0], 0, sizeof g_wpList[0]);
    g_weaponCount = weapons; g_modPackageCount = known;
}
