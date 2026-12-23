/* Growing a component table (table_growth.c): the magic numbers the game's compiler chose, found again; the game's own
 * loadout lookup (game.dll+0x4F5C10, 143 bytes, placed so its rip-relative state read lands on this fixture's) run over a
 * 386-slot table, then grown in place (the table rebuilt, its six constants rewritten through ApplyGrowthPatches) and
 * run again over the larger table: every entity's record found where it was, as many new ones as fit. Included by
 * stats_test.c. */

static const uint8_t kGrowthLookup[143] = {
    0x48, 0x85, 0xc9, 0x74, 0x71, 0x48, 0x8b, 0x05, 0x7c, 0x63, 0xf7, 0x02, 0x44, 0x8b, 0xc1, 0x4c,
    0x8b, 0x90, 0x60, 0x25, 0xf1, 0x00, 0x48, 0xb8, 0xc7, 0xea, 0x0f, 0xf4, 0x48, 0x09, 0x39, 0x15,
    0x48, 0xf7, 0xe1, 0x48, 0xc1, 0xea, 0x05, 0x69, 0xc2, 0x82, 0x01, 0x00, 0x00, 0x44, 0x2b, 0xc0,
    0x45, 0x33, 0xc9, 0x0f, 0x1f, 0x40, 0x00, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x41, 0x8b, 0xc0, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc2, 0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1,
    0x74, 0x27, 0x48, 0x85, 0xd2, 0x74, 0x1f, 0x41, 0x8b, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x45, 0x33,
    0xc0, 0x41, 0xff, 0xc1, 0x3d, 0x81, 0x01, 0x00, 0x00, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x81, 0xf9,
    0x82, 0x01, 0x00, 0x00, 0x72, 0xca, 0x33, 0xc0, 0xc3, 0x48, 0x85, 0xc0, 0x74, 0xf8, 0x8b, 0x40,
    0x08, 0x48, 0x05, 0xc1, 0x00, 0x00, 0x00, 0x48, 0xc1, 0xe0, 0x05, 0x49, 0x03, 0xc2, 0xc3};

/* The lookup's six constants: {offset in the function, instruction length, immediate offset, size, formula}. */
static const struct { uint8_t at, length, immOffset, immSize, formula; } kGrowthLookupSites[] = {
    {0x16, 10, 2, 8, GROW_MAGIC},          /* movabs rax, 0x15390948f40feac7 */
    {0x23, 4, 3, 1, GROW_SHIFT},           /* shr rdx, 5 */
    {0x27, 6, 2, 4, GROW_S},               /* imul eax, edx, 0x182 */
    {0x64, 5, 1, 4, GROW_S_MINUS_1},       /* cmp eax, 0x181 */
    {0x6D, 7, 3, 4, GROW_S},               /* cmp r9d, 0x182 */
    {0x81, 6, 2, 4, GROW_INDEX_SCALED}};   /* add rax, 0xc1 (16 * 386 / 32) */

typedef uint8_t* (*GrowthLookupFn)(uint64_t entity);

/* x / d as the 65-bit form computes it (table_growth.c Magic65). */
static uint64_t Divide65(uint64_t x, uint64_t magic, uint32_t shift)
{
    uint64_t hi = (uint64_t)(((unsigned __int128)x * magic) >> 64);
    return (((x - hi) >> 1) + hi) >> shift;
}

/* A busy thread, for the rewrite to pause: counts until told to stop. */
static volatile LONG g_growthSpinStop;
static DWORD WINAPI GrowthSpin(void* counter)
{
    while (!g_growthSpinStop) InterlockedIncrement((volatile LONG*)counter);
    return 0;
}

static uint64_t GrowthKey(uint32_t k) { return (uint64_t)k * 386u + 380 + k % 3; } /* colliding, wrapping keys */

static void GrowthMagicFixture(void)
{
    uint64_t magic;
    uint32_t shift;
    /* the compiler's own choices, as the game's lookups hold them: tables 29 (386), 5 (540) and 0 (152) */
    assert(Magic64(386, &magic, &shift) && magic == 0x15390948f40feac7ull && shift == 5);
    assert(Magic64(540, &magic, &shift) && magic == 0xf2b9d6480f2b9d65ull && shift == 9);
    assert(Magic64(152, &magic, &shift) && magic == 0xd79435e50d79435full && shift == 7);
    assert(!Magic64(0, &magic, &shift) && !Magic64(1, &magic, &shift));
    /* the 65-bit form: table 107's 712 (game.dll+0x4FC706, +0x4FC71F), and any divisor, exactly */
    assert(Magic65(712, &magic, &shift) && magic == 0x702e05c0b81702e1ull && shift == 9);
    for (uint64_t d = 2; d < 5000; d++)
    {
        assert(Magic65(d, &magic, &shift));
        uint64_t edges[6] = {0, d - 1, d, ~0ull, ~0ull - 1, (~0ull / d) * d - 1};
        for (int i = 0; i < 6; i++) assert(Divide65(edges[i], magic, shift) == edges[i] / d);
    }
    /* every divisor that has one divides exactly, at the edges and between */
    uint64_t x = 0x9E3779B97F4A7C15ull;
    int with = 0, without = 0;
    for (uint64_t d = 2; d < 20000; d++)
    {
        if (!Magic64(d, &magic, &shift)) { without++; continue; }
        with++;
        uint64_t probes[8] = {0, 1, d - 1, d, d + 1, ~0ull, ~0ull - d, (~0ull / d) * d};
        for (int i = 0; i < 8; i++)
            assert((uint64_t)(((unsigned __int128)probes[i] * magic) >> (64 + shift)) == probes[i] / d);
        for (int i = 0; i < 16; i++)
        {
            x = x * 6364136223846793005ull + 1442695040888963407ull;
            assert((uint64_t)(((unsigned __int128)x * magic) >> (64 + shift)) == x / d);
        }
    }
    assert(with > 0 && without > 0); /* some divisors need the 65-bit form */
    /* the slot rules */
    GrowthRules any = {100000, 1, 0, 0}, mask = {128, 1, 1, 0}, records = {100000, 5, 0, 1}, tight = {20, 1, 0, 0};
    assert(GrowthSlots(193, &any) == 386 && GrowthSlots(40, &mask) == 128 && GrowthSlots(70, &mask) == 128);
    GrowthRules table5 = {1270, 10, 0, 1}, none = {7, 8, 0, 0};
    uint32_t fallback = GrowthSlots(366 + 270, &table5); /* past its cap: as many as it allows, not its vanilla 540 */
    assert(fallback > 1200 && fallback <= 1270 && fallback % 10 == 0 && Magic64(fallback, &magic, &shift) && GrowthSlots(5, &none) == 0);
    uint32_t s = GrowthSlots(97, &records);
    assert(s >= 194 && s % 5 == 0 && Magic64(s, &magic, &shift));
    assert(GrowthSlots(11, &tight) == 20 && GrowthSlots(10, &tight) == 20);
    int fits; /* lea eax,[rdx+rdx*4]; shl eax,2 at 20 slots -> imul eax,edx,0x70 and nops, whole, in 6 bytes */
    uint64_t window = GrowthValue(GROW_IMUL8, 0x70, 0, 0, 0, &fits);
    assert(fits && !memcmp(&window, "\x6B\xC2\x70\x90\x90\x90", 6) && ImmediateFits(window, 6));
    GrowthValue(GROW_IMUL8, 128, 0, 0, 0, &fits);
    assert(!fits);
    assert(ImmediateFits(127, 1) && !ImmediateFits(128, 1) && ImmediateFits(0x7FFFFFFF, 4) && !ImmediateFits(0x80000000ull, 4));
}

static void GrowthLookupFixture(void)
{
    /* the game's code where its read of [rip+0x2F7637C] (at +5, ending at +12) lands on the state global */
    const size_t span = 0x2F76388u + 0x1000u;
    uint8_t* region = VirtualAlloc(NULL, span, MEM_RESERVE, PAGE_NOACCESS);
    assert(region != NULL);
    assert(VirtualAlloc(region, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE) != NULL);
    memcpy(region, kGrowthLookup, sizeof kGrowthLookup);
    FlushInstructionCache(GetCurrentProcess(), region, sizeof kGrowthLookup);
    uint8_t** global = (uint8_t**)(region + 0x2F76388u);
    assert(VirtualAlloc((void*)((uintptr_t)global & ~(uintptr_t)0xFFF), 0x1000, MEM_COMMIT, PAGE_READWRITE) != NULL);
    uint8_t* state = VirtualAlloc(NULL, 0xF12560 + 8, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(state != NULL);
    *global = state;
    GrowthLookupFn lookup = (GrowthLookupFn)(void*)region;

    /* a 386-slot table of 193 colliding, wrapping entities; record r holds r */
    const uint32_t oldSlots = 386, records = 193, stride = 32;
    uint8_t* block = calloc(1, 32 + (size_t)oldSlots * 16 + (size_t)records * stride);
    uint8_t* table = block + 32;
    for (uint32_t r = 0; r < records; r++)
        for (int w = 0; w < 8; w++) memcpy(table + (size_t)oldSlots * 16 + (size_t)r * stride + 4 * w, &r, 4);
    for (uint32_t k = 0; k < records; k++)
    {
        uint64_t key = GrowthKey(k);
        uint8_t* row = FreeRow(table, oldSlots, 16, key);
        assert(row != NULL);
        memcpy(row, &key, 8);
        memcpy(row + 8, &k, 4);
    }
    memcpy(state + 0xF12560, &table, 8);
    for (uint32_t k = 0; k < records + 30; k++)
        assert(lookup(GrowthKey(k)) == (k < records ? table + (size_t)oldSlots * 16 + (size_t)k * stride : NULL));

    /* grown for 200 more: the slots the rules give, the table rebuilt, the constants rewritten */
    GrowthRules rules = {100000, 2, 0, 1}; /* records start at 16 * S / 32: S even */
    uint32_t slots = GrowthSlots(records + 200, &rules);
    assert(slots >= 2 * (records + 200));
    uint8_t* grown = RebuildTable(table, oldSlots, slots, (size_t)records * stride, (size_t)200 * stride);
    assert(grown != NULL);
    GrowthPatch patches[6];
    for (int i = 0; i < 6; i++)
    {
        int ok;
        patches[i] = (GrowthPatch){(uintptr_t)region + kGrowthLookupSites[i].at, kGrowthLookupSites[i].length, kGrowthLookupSites[i].immOffset,
            kGrowthLookupSites[i].immSize, {0}, GrowthValue(kGrowthLookupSites[i].formula, slots, stride, records, kGrowthLookupSites[i].formula == GROW_INDEX_SCALED ? stride : 0, &ok)};
        assert(ok);
        memcpy(patches[i].original, kGrowthLookup + kGrowthLookupSites[i].at, kGrowthLookupSites[i].length);
    }

    /* all or nothing: one instruction not as reviewed, or a value too large for its immediate, writes nothing */
    GrowthPointer badPointer = {(uintptr_t)(state + 0xF12560), (const uint8_t*)1};
    GrowthPatch wrong[6];
    memcpy(wrong, patches, sizeof wrong);
    wrong[4].original[0] ^= 0xFF;
    assert(ApplyGrowthPatches(wrong, 6, &badPointer, 1) == 1 && !memcmp(region, kGrowthLookup, sizeof kGrowthLookup));
    memcpy(wrong, patches, sizeof wrong);
    wrong[1].value = 200; /* past an imm8 */
    assert(ApplyGrowthPatches(wrong, 6, &badPointer, 1) == 1 && !memcmp(region, kGrowthLookup, sizeof kGrowthLookup));
    assert(*(uint8_t**)(state + 0xF12560) == table); /* refused: the pointer untouched too */

    /* a busy thread meanwhile: paused for the rewrite, running again after */
    static volatile LONG spins;
    spins = 0;
    g_growthSpinStop = 0;
    HANDLE worker = CreateThread(NULL, 0, GrowthSpin, (void*)&spins, 0, NULL);
    assert(worker != NULL);
    while (spins == 0) Sleep(1);
    GrowthPointer pointer = {(uintptr_t)(state + 0xF12560), grown};
    assert(ApplyGrowthPatches(patches, 6, &pointer, 1) == 0);
    assert(*(uint8_t**)(state + 0xF12560) == grown); /* swapped in the same pause */
    LONG before = spins;
    Sleep(20);
    assert(spins != before); /* resumed */
    InterlockedExchange(&g_growthSpinStop, 1);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);

    /* the game's code, rewritten, over the grown table: every entity where it was, the new rows found, none else */

    for (uint32_t k = 0; k < records; k++)
    {
        uint8_t* found = lookup(GrowthKey(k));
        assert(found == grown + (size_t)slots * 16 + (size_t)k * stride && !memcmp(found, table + (size_t)oldSlots * 16 + (size_t)k * stride, stride));
    }
    for (uint32_t k = 0; k < 200; k++) /* new entities, all on one first slot */
    {
        uint64_t key = 0x7100000000ull + (uint64_t)k * slots;
        uint8_t* row = FreeRow(grown, slots, 16, key);
        assert(row != NULL);
        uint32_t record = records + k;
        memcpy(row, &key, 8);
        memcpy(row + 8, &record, 4);
    }
    for (uint32_t k = 0; k < 200; k++)
        assert(lookup(0x7100000000ull + (uint64_t)k * slots) == grown + (size_t)slots * 16 + (size_t)(records + k) * stride);
    assert(lookup(0x70FFFFFFFFull) == NULL && lookup(0) == NULL);
    uint32_t size;
    memcpy(&size, grown - 12, 4);
    assert(size == slots * 16u + (records + 200) * stride);

    VirtualFree(grown - 32, 0, MEM_RELEASE);
    free(block);
    VirtualFree(state, 0, MEM_RELEASE);
    VirtualFree(region, 0, MEM_RELEASE);
}

/* The generated sites (table_growth_sites.h): every constant's immediate, read from its reviewed bytes, is what its
 * formula gives at the table's own size; table 29's are the lookup's six above; and each table has a size for 200 more
 * rows (but 62, whose one-byte bounds stop at 127), whose rewrites all have values that fit. */
static void GrowthSitesFixture(void)
{
    int checked = 0;
    for (size_t t = 0; t < sizeof kGrowthTables / sizeof kGrowthTables[0]; t++)
    {
        const GrowthTable* table = &kGrowthTables[t];
        assert(SlotsOf(table->component) == table->slots && table->component < GROW_COMPONENTS); /* registry.c's sizes agree */
        for (int i = 0; i < table->count; i++)
        {
            const GrowthConstant* c = &kGrowthConstants[table->first + i];
            uint64_t stored = 0;
            memcpy(&stored, c->bytes + c->immOffset, c->immSize);
            int ok;
            uint64_t value = GrowthValue(c->formula, table->slots, table->stride, table->records, c->divisor, &ok);
            uint64_t mask = c->immSize == 8 ? ~0ull : (1ull << (8 * c->immSize)) - 1;
            assert(ok && (c->formula >= GROW_IMUL8 /* whole instructions rewritten */ || (value & mask) == stored));
            checked++;
        }
        uint32_t used = table->slots / 2, more = table->component == 62 ? 40 : 200;
        uint32_t slots = GrowthSlots(used + more, &table->rules);
        assert((slots >= 2 * (used + more) || slots >= table->rules.maxSlots * 3 / 4) && slots <= table->rules.maxSlots);
        static GrowthPatch patches[64];
        assert(table->count <= 64 && GrowthPatchesFor(table, table->slots, slots, 0x180000000ull, patches) == table->count);
        for (int i = 0; i < table->count; i++) assert(ImmediateFits(patches[i].value, patches[i].immSize));
        if (table->component == 62) assert(GrowthSlots(used + 200, &table->rules) == 127); /* its one-byte bounds */
    }
    assert(checked == (int)(sizeof kGrowthConstants / sizeof kGrowthConstants[0]));
    /* table 29's constants are the six the lookup fixture rewrites, byte for byte */
    const GrowthTable* loadout = NULL;
    for (size_t t = 0; t < sizeof kGrowthTables / sizeof kGrowthTables[0]; t++) if (kGrowthTables[t].component == 29) loadout = &kGrowthTables[t];
    assert(loadout != NULL && loadout->count == 6 && (loadout->flags & GROWTH_NEEDS_ARMORY));
    for (int i = 0; i < 6; i++)
    {
        const GrowthConstant* c = &kGrowthConstants[loadout->first + i];
        int found = 0;
        for (int k = 0; k < 6; k++)
            if (c->rva - 0x4F5C10u == kGrowthLookupSites[k].at)
                found = c->length == kGrowthLookupSites[k].length && c->formula == kGrowthLookupSites[k].formula &&
                    !memcmp(c->bytes, kGrowthLookup + kGrowthLookupSites[k].at, c->length);
        assert(found);
    }
}

/* A vanilla table of component t at `slots` slots: `used` entities, record k for entity k, and its header. */
static uint8_t* GrowthVanillaTable(const GrowthTable* t, uint32_t used)
{
    uint32_t size = t->slots * 16u + t->records * t->stride;
    uint8_t* block = calloc(1, 32 + (size_t)size);
    uint8_t* table = block + 32;
    memcpy(block, &t->component, 2);
    memcpy(table - 12, &size, 4);
    for (uint32_t k = 0; k < used; k++)
    {
        uint64_t key = GrowthKey(k);
        uint32_t record = k % t->records;
        uint8_t* row = FreeRow(table, t->slots, 16, key);
        assert(row != NULL);
        memcpy(row, &key, 8);
        memcpy(row + 8, &record, 4);
    }
    return table;
}

/* Every constant of t in the image at `game` holds its value for `slots`, the rest of its instruction as reviewed. */
static void GrowthConstantsAre(const GrowthTable* t, uintptr_t game, uint32_t slots)
{
    for (int i = 0; i < t->count; i++)
    {
        const GrowthConstant* c = &kGrowthConstants[t->first + i];
        const uint8_t* code = (const uint8_t*)(game + c->rva);
        int ok;
        uint64_t value = GrowthValue(c->formula, slots, t->stride, t->records, c->divisor, &ok), stored = 0;
        memcpy(&stored, code + c->immOffset, c->immSize);
        uint64_t mask = c->immSize == 8 ? ~0ull : (1ull << (8 * c->immSize)) - 1;
        assert(ok && stored == (value & mask));
        assert(!memcmp(code, c->bytes, c->immOffset) && !memcmp(code + c->immOffset + c->immSize, c->bytes + c->immOffset + c->immSize,
            c->length - c->immOffset - c->immSize));
    }
}

/* The tables of 6 slots (mappings/table-growth-small.json): the game's own code over them, run at 6 slots, then grown for
 * more rows than the 7 their signed bytes reached. */
/* game.dll+0x50BCA0 and +0x50BD30: table 252 by entity, and by a pointer to it */
static const uint8_t kGrowthChainLookups[303] = {
    0x48, 0x85, 0xc9, 0x74, 0x6c, 0x48, 0x8b, 0x05, 0xec, 0x02, 0xf6, 0x02, 0x44, 0x8b, 0xc1, 0x4c,
    0x8b, 0x90, 0x58, 0x2c, 0xf1, 0x00, 0x48, 0xb8, 0xab, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa,
    0x48, 0xf7, 0xe1, 0x48, 0xc1, 0xea, 0x02, 0x8d, 0x04, 0x52, 0x03, 0xc0, 0x44, 0x2b, 0xc0, 0x45,
    0x33, 0xc9, 0x0f, 0x1f, 0x40, 0x00, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x41, 0x8b, 0xc0, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc2, 0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1,
    0x74, 0x22, 0x48, 0x85, 0xd2, 0x74, 0x1a, 0x41, 0x8b, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x45, 0x33,
    0xc0, 0x41, 0xff, 0xc1, 0x83, 0xf8, 0x05, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x83, 0xf9, 0x06, 0x72,
    0xcf, 0x33, 0xc0, 0xc3, 0x48, 0x85, 0xc0, 0x74, 0xf8, 0x8b, 0x48, 0x08, 0x48, 0x69, 0xc1, 0x88,
    0x00, 0x00, 0x00, 0x48, 0x83, 0xc0, 0x60, 0x49, 0x03, 0xc2, 0xc3, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc,
    0x48, 0x85, 0xc9, 0x75, 0x03, 0x33, 0xc0, 0xc3, 0x48, 0x8b, 0x09, 0x48, 0x85, 0xc9, 0x75, 0x07,
    0x45, 0x33, 0xc9, 0x41, 0x8b, 0xc1, 0xc3, 0x48, 0x8b, 0x05, 0x4a, 0x02, 0xf6, 0x02, 0x44, 0x8b,
    0xc1, 0x4c, 0x8b, 0x98, 0x58, 0x2c, 0xf1, 0x00, 0x48, 0xb8, 0xab, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa,
    0xaa, 0xaa, 0x48, 0xf7, 0xe1, 0x48, 0xc1, 0xea, 0x02, 0x8d, 0x04, 0x52, 0x03, 0xc0, 0x44, 0x2b,
    0xc0, 0x45, 0x33, 0xc9, 0x45, 0x8b, 0xd1, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x41, 0x8b, 0xc0, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc3, 0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1,
    0x74, 0x23, 0x48, 0x85, 0xd2, 0x74, 0x34, 0x41, 0x8b, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x41, 0xff,
    0xc2, 0x45, 0x8b, 0xc1, 0x83, 0xf8, 0x05, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x83, 0xfa, 0x06, 0x72,
    0xcf, 0x49, 0x8b, 0xc1, 0xc3, 0x48, 0x85, 0xc0, 0x74, 0x11, 0x8b, 0x48, 0x08, 0x4d, 0x8d, 0x4b,
    0x60, 0x48, 0x69, 0xc1, 0x88, 0x00, 0x00, 0x00, 0x4c, 0x03, 0xc8, 0x49, 0x8b, 0xc1, 0xc3};
/* game.dll+0x50D310: table 264 */
static const uint8_t kGrowthJumpLookup[139] = {
    0x48, 0x85, 0xc9, 0x74, 0x6c, 0x48, 0x8b, 0x05, 0x7c, 0xec, 0xf5, 0x02, 0x44, 0x8b, 0xc1, 0x4c,
    0x8b, 0x90, 0xb8, 0x2c, 0xf1, 0x00, 0x48, 0xb8, 0xab, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa,
    0x48, 0xf7, 0xe1, 0x48, 0xc1, 0xea, 0x02, 0x8d, 0x04, 0x52, 0x03, 0xc0, 0x44, 0x2b, 0xc0, 0x45,
    0x33, 0xc9, 0x0f, 0x1f, 0x40, 0x00, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x41, 0x8b, 0xc0, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc2, 0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1,
    0x74, 0x22, 0x48, 0x85, 0xd2, 0x74, 0x1a, 0x41, 0x8b, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x45, 0x33,
    0xc0, 0x41, 0xff, 0xc1, 0x83, 0xf8, 0x05, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x83, 0xf9, 0x06, 0x72,
    0xcf, 0x33, 0xc0, 0xc3, 0x48, 0x85, 0xc0, 0x74, 0xf8, 0x8b, 0x48, 0x08, 0x48, 0x69, 0xc1, 0x18,
    0x01, 0x00, 0x00, 0x48, 0x83, 0xc0, 0x60, 0x49, 0x03, 0xc2, 0xc3};
/* game.dll+0x4FB850: table 99 */
static const uint8_t kGrowthRechargeLookup[133] = {
    0x48, 0x85, 0xc9, 0x74, 0x6c, 0x48, 0x8b, 0x05, 0x3c, 0x07, 0xf7, 0x02, 0x44, 0x8b, 0xc1, 0x4c,
    0x8b, 0x90, 0x90, 0x27, 0xf1, 0x00, 0x48, 0xb8, 0xab, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa, 0xaa,
    0x48, 0xf7, 0xe1, 0x48, 0xc1, 0xea, 0x02, 0x8d, 0x04, 0x52, 0x03, 0xc0, 0x44, 0x2b, 0xc0, 0x45,
    0x33, 0xc9, 0x0f, 0x1f, 0x40, 0x00, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x41, 0x8b, 0xc0, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc2, 0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1,
    0x74, 0x22, 0x48, 0x85, 0xd2, 0x74, 0x1a, 0x41, 0x8b, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x45, 0x33,
    0xc0, 0x41, 0xff, 0xc1, 0x83, 0xf8, 0x05, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x83, 0xf9, 0x06, 0x72,
    0xcf, 0x33, 0xc0, 0xc3, 0x48, 0x85, 0xc0, 0x74, 0xf8, 0x8b, 0x40, 0x08, 0x48, 0x83, 0xc0, 0x18,
    0x49, 0x8d, 0x04, 0x82, 0xc3};
/* game.dll+0x4FBC10: table 99's default record, and the padding after it */
static const uint8_t kGrowthRechargeDefault[22] = {
    0x48, 0x8b, 0x05, 0x81, 0x03, 0xf7, 0x02, 0x48, 0x8b, 0x80, 0x90, 0x27, 0xf1, 0x00, 0x48, 0x83,
    0xc0, 0x6c, 0xc3, 0xcc, 0xcc, 0xcc};
/* game.dll+0x574B59: the same, after a lookup that gave 0 */
static const uint8_t kGrowthRechargeInline1[18] = {
    0x48, 0x8b, 0x0d, 0x38, 0x74, 0xef, 0x02, 0x48, 0x8b, 0x81, 0x90, 0x27, 0xf1, 0x00, 0x48, 0x83,
    0xc0, 0x6c};
/* game.dll+0x9EEF43: the same */
static const uint8_t kGrowthRechargeInline2[18] = {
    0x48, 0x8b, 0x0d, 0x4e, 0xd0, 0xa7, 0x02, 0x48, 0x8b, 0x81, 0x90, 0x27, 0xf1, 0x00, 0x48, 0x83,
    0xc0, 0x6c};

#define GROWTH_SMALL_STATE 0x346BF98u /* the entity state's global, which each of these reads */

static void GrowthPlace(uint8_t* image, uint32_t rva, const uint8_t* code, size_t size)
{
    assert(VirtualAlloc(image + rva, size, MEM_COMMIT, PAGE_EXECUTE_READWRITE) != NULL);
    memcpy(image + rva, code, size);
}

/* Every entity's record through one lookup: `used` keys, then keys the table lacks. `byPointer`: it takes the entity's
 * address. */
static void GrowthSmallLookup(uint8_t* image, uint32_t rva, int byPointer, const uint8_t* table, uint32_t slots, uint32_t stride, uint32_t used)
{
    typedef const uint8_t* (*Fn)(uint64_t);
    Fn lookup = (Fn)(void*)(image + rva);
    for (uint32_t k = 0; k < used + 40; k++)
    {
        uint64_t key = GrowthKey(k);
        const uint8_t* found = lookup(byPointer ? (uint64_t)(uintptr_t)&key : key);
        assert(found == (k < used ? table + (size_t)slots * 16 + (size_t)k * stride : NULL));
    }
    assert(lookup(0) == NULL);
}

/* The default record's address, from a piece of code that starts at `rva` with rax 0. */
static const uint8_t* GrowthSmallDefault(uint8_t* image, uint32_t rva)
{
    return ((const uint8_t* (*)(void))(void*)(image + rva))();
}

/* The lookups and default records of tables 252, 264 and 99, at what their code holds now. */
static void GrowthSmallCheck(uint8_t* image, uint8_t* state, uint32_t slots, const uint32_t used[3])
{
    const uint8_t* chain = StatePointer(state, REG_TABLES + 8 * 252);
    const uint8_t* jump = StatePointer(state, REG_TABLES + 8 * 264);
    const uint8_t* recharge = StatePointer(state, REG_TABLES + 8 * 99);
    GrowthSmallLookup(image, 0x50BCA0u, 0, chain, slots, 136, used[0]);
    GrowthSmallLookup(image, 0x50BD30u, 1, chain, slots, 136, used[0]);
    GrowthSmallLookup(image, 0x50D310u, 0, jump, slots, 280, used[1]);
    GrowthSmallLookup(image, 0x4FB850u, 0, recharge, slots, 4, used[2]);
    const uint8_t* last = recharge + (size_t)slots * 16 + 3 * 4; /* the last of the game's own 4 */
    assert(GrowthSmallDefault(image, 0x4FBC10u) == last);
    assert(GrowthSmallDefault(image, 0x574B57u) == last && GrowthSmallDefault(image, 0x9EEF41u) == last);
}

/* A table of `used` rows with record k its row k's, and room for `room` records. */
static uint8_t* GrowthSmallTable(uint32_t slots, uint32_t used, uint32_t room, uint32_t stride)
{
    uint32_t size = slots * 16 + room * stride;
    uint8_t* index = (uint8_t*)calloc(1, 32 + size) + 32;
    memcpy(index - 12, &size, 4);
    for (uint32_t k = 0; k < used; k++)
    {
        uint64_t key = GrowthKey(k);
        uint8_t* row = FreeRow(index, slots, 16, key);
        assert(row != NULL);
        memcpy(row, &key, 8);
        memcpy(row + 8, &k, 4);
    }
    return index;
}

static void GrowthSmallTables(void)
{
    static const uint8_t zero[2] = {0x31, 0xC0}, ret = 0xC3; /* xor eax,eax */
    static const uint32_t components[3] = {252, 264, 99}, strides[3] = {136, 280, 4}, vanilla[3] = {3, 4, 4};
    uintptr_t savedGame = g_game;
    uint8_t* image = VirtualAlloc(NULL, 0x3500000, MEM_RESERVE, PAGE_NOACCESS);
    assert(image != NULL);
    GrowthPlace(image, 0x50BCA0u, kGrowthChainLookups, sizeof kGrowthChainLookups);
    GrowthPlace(image, 0x50D310u, kGrowthJumpLookup, sizeof kGrowthJumpLookup);
    GrowthPlace(image, 0x4FB850u, kGrowthRechargeLookup, sizeof kGrowthRechargeLookup);
    GrowthPlace(image, 0x4FBC10u, kGrowthRechargeDefault, sizeof kGrowthRechargeDefault);
    GrowthPlace(image, 0x574B57u, zero, 2);
    GrowthPlace(image, 0x574B59u, kGrowthRechargeInline1, sizeof kGrowthRechargeInline1);
    GrowthPlace(image, 0x574B6Bu, &ret, 1);
    GrowthPlace(image, 0x9EEF41u, zero, 2);
    GrowthPlace(image, 0x9EEF43u, kGrowthRechargeInline2, sizeof kGrowthRechargeInline2);
    GrowthPlace(image, 0x9EEF55u, &ret, 1);
    static const uint32_t jumpDefaults[3] = {0x50D81Eu, 0x576236u, 0x9B9668u}; /* add rax,imm32: rewritten as any other */
    static const uint8_t jumpDefault[6] = {0x48, 0x05, 0xA8, 0x03, 0x00, 0x00};
    for (int i = 0; i < 3; i++) GrowthPlace(image, jumpDefaults[i], jumpDefault, sizeof jumpDefault);
    uint8_t* state = VirtualAlloc(NULL, REG_TABLES + 8 * 400, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(state != NULL && VirtualAlloc(image + GROWTH_SMALL_STATE, 8, MEM_COMMIT, PAGE_READWRITE) != NULL);
    memcpy(image + GROWTH_SMALL_STATE, &state, 8);
    g_game = (uintptr_t)image;

    uint8_t* first[3];
    GrowthWish wishes[3];
    for (int i = 0; i < 3; i++)
    {
        first[i] = GrowthSmallTable(6, vanilla[i], vanilla[i], strides[i]);
        memcpy(state + REG_TABLES + 8 * components[i], &first[i], 8);
        wishes[i] = (GrowthWish){components[i], 7};
    }
    GrowthSmallCheck(image, state, 6, vanilla);

    assert(GrowTables(state, wishes, 3) == 3); /* 7 rows each: refused before */
    uint32_t slots = SlotsOf(252);
    assert(slots == 15 && /* 14 has no 64-bit divisor */ SlotsOf(264) == slots && SlotsOf(99) == slots);
    GrowthSmallCheck(image, state, slots, vanilla);

    /* filled as the loader fills them, one record a row; then grown again to the largest */
    static const uint32_t full[3] = {12, 12, 12};
    for (int i = 0; i < 3; i++)
    {
        uint8_t* filled = GrowthSmallTable(slots, 12, 12, strides[i]);
        memcpy(state + REG_TABLES + 8 * components[i], &filled, 8);
        wishes[i].rows = 100;
    }
    GrowthSmallCheck(image, state, slots, full);
    assert(GrowTables(state, wishes, 3) == 3 && SlotsOf(252) == 120 && SlotsOf(264) == 120 && SlotsOf(99) == 30); /* the largest with a divisor */
    GrowthSmallLookup(image, 0x50BCA0u, 0, StatePointer(state, REG_TABLES + 8 * 252), 120, 136, 12);
    GrowthSmallLookup(image, 0x50BD30u, 1, StatePointer(state, REG_TABLES + 8 * 252), 120, 136, 12);
    GrowthSmallLookup(image, 0x50D310u, 0, StatePointer(state, REG_TABLES + 8 * 264), 120, 280, 12);
    GrowthSmallLookup(image, 0x4FB850u, 0, StatePointer(state, REG_TABLES + 8 * 99), 30, 4, 12);
    GrowthConstantsAre(GrowthTableOf(264), g_game, 120);

    g_grownCount = 0;
    g_game = savedGame;
    VirtualFree(state, 0, MEM_RELEASE);
    VirtualFree(image, 0, MEM_RELEASE);
}

/* One table through the batch. */
static int GrowTable(uint8_t* state, uint32_t c, uint32_t rows)
{
    GrowthWish wish = {c, rows};
    return GrowTables(state, &wish, 1);
}

/* game.dll+0x4FB460 and +0x4FB4D0: table 95 by entity, and by a pointer to it */
static const uint8_t kGrowthBombLookups[249] = {
    0x48, 0x85, 0xc9, 0x74, 0x4c, 0x48, 0x8b, 0x05, 0x2c, 0x0b, 0xf7, 0x02, 0x44, 0x8b, 0xc1, 0x41,
    0x83, 0xe0, 0x1f, 0x45, 0x33, 0xc9, 0x4c, 0x8b, 0x90, 0x70, 0x27, 0xf1, 0x00, 0x0f, 0x1f, 0x00,
    0x41, 0x8b, 0xc0, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc2, 0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1,
    0x74, 0x22, 0x48, 0x85, 0xd2, 0x74, 0x1a, 0x41, 0x8b, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x45, 0x33,
    0xc0, 0x41, 0xff, 0xc1, 0x83, 0xf8, 0x1f, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x83, 0xf9, 0x20, 0x72,
    0xcf, 0x33, 0xc0, 0xc3, 0x48, 0x85, 0xc0, 0x74, 0xf8, 0x8b, 0x40, 0x08, 0x48, 0x05, 0x00, 0x02,
    0x00, 0x00, 0x49, 0x03, 0xc2, 0xc3, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc,
    0x48, 0x85, 0xc9, 0x75, 0x03, 0x33, 0xc0, 0xc3, 0x48, 0x8b, 0x01, 0x48, 0x85, 0xc0, 0x75, 0x07,
    0x45, 0x33, 0xc9, 0x41, 0x8b, 0xc1, 0xc3, 0x48, 0x8b, 0x0d, 0xaa, 0x0a, 0xf7, 0x02, 0x44, 0x8b,
    0xc0, 0x41, 0x83, 0xe0, 0x1f, 0x45, 0x33, 0xc9, 0x45, 0x8b, 0xd1, 0x4c, 0x8b, 0x99, 0x70, 0x27,
    0xf1, 0x00, 0x0f, 0x1f, 0x40, 0x00, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x41, 0x8b, 0xc8, 0x48, 0xc1, 0xe1, 0x04, 0x49, 0x03, 0xcb, 0x48, 0x8b, 0x11, 0x48, 0x3b, 0xd0,
    0x74, 0x21, 0x48, 0x85, 0xd2, 0x74, 0x2e, 0x41, 0xff, 0xc2, 0x41, 0x8d, 0x50, 0x01, 0x41, 0x83,
    0xf8, 0x1f, 0x45, 0x8b, 0xc1, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x83, 0xfa, 0x20, 0x72, 0xd1, 0x49,
    0x8b, 0xc1, 0xc3, 0x48, 0x85, 0xc9, 0x74, 0x0d, 0x8b, 0x41, 0x08, 0x4d, 0x8d, 0x8b, 0x00, 0x02,
    0x00, 0x00, 0x4c, 0x03, 0xc8, 0x49, 0x8b, 0xc1, 0xc3};
/* game.dll+0x4FB560 and +0x4FB5E0: table 96 by entity, and by a pointer to it */
static const uint8_t kGrowthCraftLookups[282] = {
    0x48, 0x85, 0xc9, 0x74, 0x5c, 0x48, 0x8b, 0x05, 0x2c, 0x0a, 0xf7, 0x02, 0x44, 0x8b, 0xc1, 0x4c,
    0x8b, 0x90, 0x78, 0x27, 0xf1, 0x00, 0x48, 0xb8, 0xa3, 0x8b, 0x2e, 0xba, 0xe8, 0xa2, 0x8b, 0x2e,
    0x48, 0xf7, 0xe1, 0x48, 0xc1, 0xea, 0x03, 0x6b, 0xc2, 0x2c, 0x44, 0x2b, 0xc0, 0x45, 0x33, 0xc9,
    0x41, 0x8b, 0xc0, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc2, 0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1,
    0x74, 0x22, 0x48, 0x85, 0xd2, 0x74, 0x1a, 0x41, 0x8b, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x45, 0x33,
    0xc0, 0x41, 0xff, 0xc1, 0x83, 0xf8, 0x2b, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x83, 0xf9, 0x2c, 0x72,
    0xcf, 0x33, 0xc0, 0xc3, 0x48, 0x85, 0xc0, 0x74, 0xf8, 0x8b, 0x40, 0x08, 0x48, 0x83, 0xc0, 0x58,
    0x49, 0x8d, 0x04, 0xc2, 0xc3, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc,
    0x48, 0x85, 0xc9, 0x75, 0x03, 0x33, 0xc0, 0xc3, 0x48, 0x8b, 0x09, 0x48, 0x85, 0xc9, 0x75, 0x07,
    0x45, 0x33, 0xc9, 0x41, 0x8b, 0xc1, 0xc3, 0x48, 0x8b, 0x05, 0x9a, 0x09, 0xf7, 0x02, 0x44, 0x8b,
    0xc1, 0x4c, 0x8b, 0x98, 0x78, 0x27, 0xf1, 0x00, 0x48, 0xb8, 0xa3, 0x8b, 0x2e, 0xba, 0xe8, 0xa2,
    0x8b, 0x2e, 0x48, 0xf7, 0xe1, 0x48, 0xc1, 0xea, 0x03, 0x6b, 0xc2, 0x2c, 0x44, 0x2b, 0xc0, 0x45,
    0x33, 0xc9, 0x45, 0x8b, 0xd1, 0x66, 0x66, 0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x41, 0x8b, 0xc0, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc3, 0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1,
    0x74, 0x23, 0x48, 0x85, 0xd2, 0x74, 0x2f, 0x41, 0x8b, 0xc0, 0x41, 0x8d, 0x50, 0x01, 0x41, 0xff,
    0xc2, 0x45, 0x8b, 0xc1, 0x83, 0xf8, 0x2b, 0x44, 0x0f, 0x45, 0xc2, 0x41, 0x83, 0xfa, 0x2c, 0x72,
    0xcf, 0x49, 0x8b, 0xc1, 0xc3, 0x48, 0x85, 0xc0, 0x74, 0x0c, 0x44, 0x8b, 0x48, 0x08, 0x49, 0x83,
    0xc1, 0x58, 0x4f, 0x8d, 0x0c, 0xcb, 0x49, 0x8b, 0xc1, 0xc3};
/* game.dll+0x5B83BA: table 96's lookup inlined, the entity in rcx and 0 in ebp, the record left in r10 at +0x5B8424 */
static const uint8_t kGrowthCraftInline[204] = {
    0x48, 0x85, 0xc9, 0x74, 0x62, 0x48, 0x8b, 0x05, 0xd2, 0x3b, 0xeb, 0x02, 0x44, 0x8b, 0xc9, 0x44,
    0x8b, 0xd5, 0x4c, 0x8b, 0x98, 0x78, 0x27, 0xf1, 0x00, 0x48, 0xb8, 0xa3, 0x8b, 0x2e, 0xba, 0xe8,
    0xa2, 0x8b, 0x2e, 0x48, 0xf7, 0xe1, 0x48, 0xc1, 0xea, 0x03, 0x6b, 0xc2, 0x2c, 0x44, 0x2b, 0xc8,
    0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00, 0x41, 0x8b, 0xc1, 0x48, 0xc1, 0xe0, 0x04, 0x49, 0x03, 0xc3,
    0x48, 0x8b, 0x10, 0x48, 0x3b, 0xd1, 0x74, 0x71, 0x48, 0x85, 0xd2, 0x74, 0x1a, 0x41, 0x8b, 0xc1,
    0x41, 0x8d, 0x51, 0x01, 0x41, 0xff, 0xc2, 0x44, 0x8b, 0xcd, 0x83, 0xf8, 0x2b, 0x44, 0x0f, 0x45,
    0xca, 0x41, 0x83, 0xfa, 0x2c, 0x72, 0xcf, 0x4c, 0x8b, 0xd5, 0x41, 0x8b, 0x42, 0x04, 0x8b, 0xd5,
    0x41, 0x89, 0x40, 0x28, 0xb9, 0x18, 0x00, 0x00, 0x00, 0x48, 0x8b, 0xc5, 0x46, 0x0f, 0xb6, 0x0c,
    0x10, 0x45, 0x84, 0xc9, 0x74, 0x1f, 0x46, 0x88, 0x4c, 0x00, 0x04, 0xff, 0xc2, 0x41, 0x89, 0x6c,
    0x08, 0xf0, 0x48, 0xff, 0xc0, 0x42, 0x89, 0x2c, 0x01, 0x48, 0x83, 0xc1, 0x04, 0x41, 0xff, 0x00,
    0x83, 0xfa, 0x04, 0x72, 0xd7, 0x5d, 0xc3, 0x3b, 0xc8, 0x0f, 0x85, 0x2b, 0xff, 0xff, 0xff, 0x42,
    0x8b, 0x44, 0xc3, 0x04, 0xe9, 0x26, 0xff, 0xff, 0xff, 0x48, 0x85, 0xc0, 0x74, 0xa9, 0x44, 0x8b,
    0x50, 0x08, 0x49, 0x83, 0xc2, 0x58, 0x4f, 0x8d, 0x14, 0xd3, 0xeb, 0x9e};

/* Every read of tables 95 and 96, at what their code holds now. */
static void GrowthCraftCheck(uint8_t* image, uint8_t* state, const uint32_t used[2])
{
    const uint8_t* bombs = StatePointer(state, REG_TABLES + 8 * 95);
    const uint8_t* craft = StatePointer(state, REG_TABLES + 8 * 96);
    GrowthSmallLookup(image, 0x4FB460u, 0, bombs, SlotsOf(95), 1, used[0]);
    GrowthSmallLookup(image, 0x4FB4D0u, 1, bombs, SlotsOf(95), 1, used[0]);
    GrowthSmallLookup(image, 0x4FB560u, 0, craft, SlotsOf(96), 8, used[1]);
    GrowthSmallLookup(image, 0x4FB5E0u, 1, craft, SlotsOf(96), 8, used[1]);
    GrowthSmallLookup(image, 0x5B83B7u, 0, craft, SlotsOf(96), 8, used[1]);
}

/* Tables 95 (32 slots) and 96 (44, its records' place added as a signed byte), which copies of vehicles and bombs filled:
 * the game's own code over the vanilla tables full to the last row, grown for more rows than those, then to the largest. */
static void GrowthCraftTables(void)
{
    static const uint8_t enter[3] = {0x55, 0x33, 0xED};            /* push rbp; xor ebp,ebp */
    static const uint8_t leave[5] = {0x5D, 0x49, 0x8B, 0xC2, 0xC3}; /* pop rbp; mov rax,r10; ret */
    static const uint32_t components[2] = {95, 96}, strides[2] = {1, 8}, vanilla[2] = {32, 44};
    uintptr_t savedGame = g_game;
    uint8_t* image = VirtualAlloc(NULL, 0x3500000, MEM_RESERVE, PAGE_NOACCESS);
    assert(image != NULL);
    GrowthPlace(image, 0x4FB460u, kGrowthBombLookups, sizeof kGrowthBombLookups);
    GrowthPlace(image, 0x4FB560u, kGrowthCraftLookups, sizeof kGrowthCraftLookups);
    GrowthPlace(image, 0x5B83BAu, kGrowthCraftInline, sizeof kGrowthCraftInline);
    GrowthPlace(image, 0x5B83B7u, enter, sizeof enter);
    GrowthPlace(image, 0x5B8424u, leave, sizeof leave);
    uint8_t* state = VirtualAlloc(NULL, REG_TABLES + 8 * 400, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(state != NULL && VirtualAlloc(image + GROWTH_SMALL_STATE, 8, MEM_COMMIT, PAGE_READWRITE) != NULL);
    memcpy(image + GROWTH_SMALL_STATE, &state, 8);
    g_game = (uintptr_t)image;

    GrowthWish wishes[2];
    for (int i = 0; i < 2; i++)
    {
        uint8_t* first = GrowthSmallTable(vanilla[i], vanilla[i], vanilla[i], strides[i]);
        memcpy(state + REG_TABLES + 8 * components[i], &first, 8);
        wishes[i] = (GrowthWish){components[i], vanilla[i] + 3};
    }
    GrowthCraftCheck(image, state, vanilla);
    assert(GrowTables(state, wishes, 2) == 2 && SlotsOf(95) == 64 && SlotsOf(96) == 96);
    GrowthCraftCheck(image, state, vanilla);

    /* filled as the loader fills them, one record a row, past what the vanilla tables held; then 96 at its largest */
    static const uint32_t full[2] = {56, 80};
    for (int i = 0; i < 2; i++)
    {
        uint8_t* filled = GrowthSmallTable(SlotsOf(components[i]), full[i], full[i], strides[i]);
        memcpy(state + REG_TABLES + 8 * components[i], &filled, 8);
    }
    GrowthCraftCheck(image, state, full);
    assert(GrowTable(state, 96, 120) && SlotsOf(96) == 120 && !GrowTable(state, 95, 120) && SlotsOf(95) == 64);
    GrowthCraftCheck(image, state, full);
    GrowthConstantsAre(GrowthTableOf(95), g_game, 64);

    g_grownCount = 0;
    g_game = savedGame;
    VirtualFree(state, 0, MEM_RELEASE);
    VirtualFree(image, 0, MEM_RELEASE);
}

/* GrowTable end to end on table 62 (42 slots, one-byte bounds), its constants laid out at their places in a stand-in for
 * game.dll: grown for 41 rows to 82 slots (constants rewritten, the state pointed at the new table, SlotsOf and the
 * profile following), built again at 82 when the loader makes a vanilla table anew, grown again from 82; refused past
 * its bounds and when the code is not as reviewed. */
static void GrowthTableFixture(void)
{
    const GrowthTable* t = GrowthTableOf(62);
    assert(t != NULL && t->slots == 42);
    assert(!GrowthWanted(21, 10, 42) && GrowthWanted(21, 11, 42) && !GrowthWanted(40, 0, 42));
    uintptr_t savedGame = g_game;
    int savedComponents = g_componentCount;
    uint8_t* image = VirtualAlloc(NULL, 0x2200000, MEM_RESERVE, PAGE_READWRITE);
    assert(image != NULL);
    for (int i = 0; i < t->count; i++)
    {
        const GrowthConstant* c = &kGrowthConstants[t->first + i];
        assert(VirtualAlloc(image + c->rva, c->length, MEM_COMMIT, PAGE_EXECUTE_READWRITE) != NULL);
        memcpy(image + c->rva, c->bytes, c->length);
    }
    g_game = (uintptr_t)image;
    uint8_t* state = VirtualAlloc(NULL, REG_TABLES + 8 * 400, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    uint8_t* vanilla = GrowthVanillaTable(t, 21);
    memcpy(state + REG_TABLES + 8 * 62, &vanilla, 8);
    Component* profile = &g_components[g_componentCount++];
    memset(profile, 0, sizeof *profile);
    profile->index = 62; profile->indices = 42; profile->recordOffset = 42 * 16; profile->records = t->records; profile->stride = t->stride;
    memcpy(profile->header, vanilla - 28, 28);

    /* a different instruction at one place: nothing written, nothing swapped */
    image[kGrowthConstants[t->first + 3].rva] ^= 0xFF;
    assert(!GrowTable(state, 62, 41) && g_grownCount == 0 && StatePointer(state, REG_TABLES + 8 * 62) == vanilla);
    image[kGrowthConstants[t->first + 3].rva] ^= 0xFF;
    GrowthConstantsAre(t, g_game, 42);

    assert(GrowTable(state, 62, 41) && SlotsOf(62) == 82);
    GrowthConstantsAre(t, g_game, 82);
    uint8_t* grown = StatePointer(state, REG_TABLES + 8 * 62);
    uint32_t size;
    memcpy(&size, grown - 12, 4);
    assert(grown != vanilla && size == 82 * 16u + t->records * t->stride);
    for (uint32_t k = 0; k < 21; k++)
    {
        uint8_t* row = FindRow(grown, 82, 16, GrowthKey(k));
        uint32_t record;
        assert(row != NULL);
        memcpy(&record, row + 8, 4);
        assert(record == k % t->records);
    }
    assert(!memcmp(grown + 82 * 16, vanilla + 42 * 16, (size_t)t->records * t->stride));
    assert(profile->indices == 82 && profile->recordOffset == 82 * 16 && !memcmp(profile->header, grown - 28, 28));

    /* the loader makes the table again at its vanilla size: built at 82 */
    uint8_t* fresh = GrowthVanillaTable(t, 21);
    memcpy(state + REG_TABLES + 8 * 62, &fresh, 8);
    RegrowLoaded(state);
    uint8_t* again = StatePointer(state, REG_TABLES + 8 * 62);
    assert(again != fresh && again != grown && FindRow(again, 82, 16, GrowthKey(20)) != NULL);
    RegrowLoaded(state); /* once */
    assert(StatePointer(state, REG_TABLES + 8 * 62) == again);

    /* grown again from 82, up to its one-byte bounds */
    assert(GrowTable(state, 62, 60) && SlotsOf(62) == 120 && profile->indices == 120);
    GrowthConstantsAre(t, g_game, 120);
    assert(GrowTable(state, 62, 70) && SlotsOf(62) == 127); /* past twice as many rows: its largest */
    GrowthConstantsAre(t, g_game, 127);
    assert(!GrowTable(state, 62, 70) && SlotsOf(62) == 127); /* and nothing past its one-byte bounds */

    g_grownCount = 0;
    g_componentCount = savedComponents;
    g_game = savedGame;
    VirtualFree(state, 0, MEM_RELEASE);
    VirtualFree(image, 0, MEM_RELEASE);
    free(vanilla - 32);
    free(fresh - 32);
}
