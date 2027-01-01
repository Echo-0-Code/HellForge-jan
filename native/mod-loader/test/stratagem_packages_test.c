/* The packages a mod stratagem brings (stratagem_packages.c): what is refused, the game's list with the mod's added, its
 * limit of 10, and the records the game's loading passed by. Included by stats_test.c. */

static uint32_t g_spFixtureCount;
static uint64_t SpFixturePackages(uint64_t* out, uint32_t type, uint64_t unused, int32_t choice)
{
    (void)type; (void)unused; (void)choice;
    for (uint32_t i = 0; i < g_spFixtureCount; i++) out[i] = 0x100 + i;
    return g_spFixtureCount;
}

static uint64_t SpFixtureGone(uint64_t id) { (void)id; return PKG_WAITING; }

static uint32_t g_spReleased[4]; /* the count, then the types the game's release sees */
static void SpFixtureRelease(uintptr_t history, uint8_t* copy)
{
    (void)history;
    memcpy(g_spReleased, copy + SP_COPY_SLOTS + SP_COUNT_AFTER, 4);
    for (uint32_t i = 0; i < 3; i++) memcpy(&g_spReleased[1 + i], copy + SP_COPY_SLOTS + i * SP_SLOT, 4);
}

static void StratagemPackagesFixture(void)
{
    const uint32_t stratagems = g_stratagemCount, type = STR_VANILLA;
    const int known = g_modPackageCount, held = g_heldCount;
    const Stratagem saved = g_stratagems[0];
    HfMod *mod = &g_mods[0], *other = &g_mods[1];
    g_stratagemCount = 1;
    g_stratagems[0] = (Stratagem){.mod = mod, .name = "a/picked", .type = type, .stable = 77};
    char* plan[2][4] = {{"package", "a", "00000000abc00001", "request"}, {"package", "a", "00000000abc00002", "request"}};
    assert(PackagePlanLine(plan[0], 4) && PackagePlanLine(plan[1], 4) && g_modPackageCount == known + 2);
    const uint64_t ids[2] = {0xABC00001ull, 0xABC00002ull}, unknown[1] = {0xABC00009ull};

    assert(ApiSetStratagemPackages(mod, 0, ids, 2) == 1 && ApiSetStratagemPackages(other, type, ids, 2) == 1);
    assert(ApiSetStratagemPackages(mod, type, unknown, 1) == 1 && ApiSetStratagemPackages(mod, type, ids, 0) == 1 && g_spCount == 0);
    assert(ApiSetStratagemPackages(mod, type, ids, 2) == 0 && g_spCount == 1);
    /* one of the game's own: the first mod's list stays */
    assert(ApiSetStratagemPackages(other, 6, ids, 1) == 0 && g_spCount == 2 && SpListOf(6) == &g_spLists[1] && !SpListOf(7));
    assert(ApiSetStratagemPackages(mod, 6, ids, 1) == 0 && ApiSetStratagemPackages(mod, 6, ids, 2) == 1 && g_spCount == 2);
    g_spCount = 1;
    assert(ApiSetStratagemPackages(mod, type, ids, 2) == 0 && ApiSetStratagemPackages(mod, type, ids, 1) == 1 && g_spCount == 1);

    uint64_t out[11] = {0};
    g_spOriginal = SpFixturePackages; g_spFixtureCount = 1; out[10] = 0xDEAD;
    assert(SpPackagesDetour(out, type, 0, 0) == 3 && out[0] == 0x100 && out[1] == ids[0] && out[2] == ids[1]);
    assert(SpPackagesDetour(out, 5, 0, 0) == 1 && SpPackagesDetour(out, type + 1, 0, 0) == 1 && g_heldCount == held);
    g_spFixtureCount = 9;
    assert(SpPackagesDetour(out, type, 0, 0) == 10 && out[9] == ids[0] && out[10] == 0xDEAD && g_heldCount == held + 2);
    g_heldCount = held;
    g_stratagems[0].stable = 78; g_spFixtureCount = 1; /* the type is another stratagem's now */
    assert(SpPackagesDetour(out, type, 0, 0) == 1);
    g_stratagems[0].stable = 77;

    /* a record that lists the type: held only when the loaded copy does not */
    uint8_t* history = calloc(1, SP_RECORDS_AT + 4);
    const uint32_t one = 1, mission = 2;
    uint8_t* record = history, *copy = history + SP_COPY_AT;
    memcpy(history + SP_RECORDS_AT, &one, 4);
    SpWatch((uintptr_t)history); assert(g_heldCount == held);
    memcpy(record + SP_SLOTS, &type, 4); memcpy(record + SP_SLOTS + SP_COUNT_AFTER, &one, 4);
    memcpy(copy + SP_COPY_SLOTS, &type, 4); memcpy(copy + SP_COPY_SLOTS + SP_COUNT_AFTER, &one, 4); memcpy(copy + SP_LOAD_TYPE_AT, &mission, 4); record[SP_HAS_COPY_AT] = 1;
    SpWatch((uintptr_t)history); assert(g_heldCount == held);
    memset(copy + SP_COPY_SLOTS, 0, 4);
    record[SP_HAS_COPY_AT] = 0; /* the mission ends: the copy is let go, the state still says mission */
    SpWatch((uintptr_t)history); assert(g_heldCount == held);
    record[SP_HAS_COPY_AT] = 1; memcpy(copy + SP_LOAD_TYPE_AT, &one, 4); /* not loaded for the mission yet */
    SpWatch((uintptr_t)history); assert(g_heldCount == held);
    memcpy(copy + SP_LOAD_TYPE_AT, &mission, 4);
    SpWatch((uintptr_t)history); assert(g_heldCount == held + 2);

    /* the release: a ship copy without the types that bring packages, a mission copy as it is, both lists unchanged after */
    const uint32_t listed[3] = {53, type, 92}, three = 3;
    uint8_t before[SP_COUNT_AFTER + 4];
    for (uint32_t i = 0; i < 3; i++) memcpy(copy + SP_COPY_SLOTS + i * SP_SLOT, &listed[i], 4);
    memcpy(copy + SP_COPY_SLOTS + SP_COUNT_AFTER, &three, 4); memcpy(before, copy + SP_COPY_SLOTS, sizeof before);
    g_spReleaseOriginal = SpFixtureRelease;
    memcpy(copy + SP_LOAD_TYPE_AT, &one, 4); SpReleaseDetour((uintptr_t)history, copy);
    assert(g_spReleased[0] == 2 && g_spReleased[1] == 53 && g_spReleased[2] == 92 && !memcmp(before, copy + SP_COPY_SLOTS, sizeof before));
    memcpy(copy + SP_LOAD_TYPE_AT, &mission, 4); SpReleaseDetour((uintptr_t)history, copy);
    assert(g_spReleased[0] == 3 && g_spReleased[2] == type && !memcmp(before, copy + SP_COPY_SLOTS, sizeof before));
    g_spReleaseOriginal = NULL;
    free(history);

    /* a bank whose package went is loaded again when it comes back (sound_banks.c) */
    const int banks = g_bankCount;
    const ModBank bank = g_banks[0];
    uint64_t (*state)(uint64_t) = g_packageState;
    g_bankCount = 1; g_banks[0].done = 1; g_packageState = SpFixtureGone;
    SoundBanksTick(); assert(!g_banks[0].done);
    g_bankCount = banks; g_banks[0] = bank; g_packageState = state;
    g_heldCount = held; g_modPackageCount = known; g_stratagemCount = stratagems; g_stratagems[0] = saved;
    g_spCount = 0; g_spOriginal = NULL; g_spToldFull = 0;
}
