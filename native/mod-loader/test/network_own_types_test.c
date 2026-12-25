/* Own network types' field lists and defaults (nettype_own.c), over a fake configuration whose defaults have no free
 * address space in the 4 GB above them, as the game's have once its memory has grown past them. Two types at once, as a
 * mod set with two such entities adds. Included by stats_test.c after network_types_test.c. */

/* Every field of the fixture's types is 4 bytes. */
static uint32_t NoSlotOffset(uintptr_t config, const uint8_t* entry, uint32_t slot) { return slot * 4; }

/* The type's defaults as the engine finds them for a new object (exe 0x34B77B). */
static const uint8_t* NoDefaults(const uint8_t* config, const uint8_t* entry) { return NtPointer(config + 0x60) + NtU32(entry + 8); }

/* An own type at `entry`: type 10's two fields and defaults, then type 20's Health run. */
static void NoCheck(const uint8_t* config, const uint8_t* entry, uint32_t shortId)
{
    assert(NtU32(entry) == shortId && NtU32(entry + 0x18) == 9 && NtU32(entry + 0x30) == 9 && NtU32(entry + 4) == 36);
    const uint8_t* defaults = NoDefaults(config, entry);
    for (uint32_t i = 0; i < 8; i++) assert(defaults[i] == 1 + i);         /* type 10's bytes 0-7 */
    for (uint32_t i = 0; i < 28; i++) assert(defaults[8 + i] == 1 + 12 + i); /* type 20's Health: its bytes 4-31, at 8 */
    const uint8_t* keys = NtPointer(entry + 0x38);
    for (uint32_t k = 0; k < 7; k++) assert(NtU32(keys + 4 * (2 + k)) == kNetExtras[0].keys[k]);
}

/* The own type at `entry` over type 20 with ArcWeapon's field: type 20's eight fields and defaults, then type 10's
 * second field, the only one with ArcWeapon's key. */
static void NoArcCheck(const uint8_t* config, const uint8_t* entry, uint32_t shortId)
{
    assert(NtU32(entry) == shortId && NtU32(entry + 0x18) == 9 && NtU32(entry + 0x30) == 9 && NtU32(entry + 4) == 36);
    const uint8_t* defaults = NoDefaults(config, entry);
    for (uint32_t i = 0; i < 32; i++) assert(defaults[i] == 1 + 8 + i);
    for (uint32_t i = 0; i < 4; i++) assert(defaults[32 + i] == 1 + 4 + i);
    assert(NtU32(NtPointer(entry + 0x38) + 4 * 8) == kNetExtras[1].keys[0]);
}

static void NetworkOwnTypesFixture(void)
{
    static const uint8_t tail[] = {0x48, 0x8b, 0x00, 0x48, 0x83, 0xc4, 0x38, 0xc3}; /* as NetworkTypesFixture's */
    uint8_t* helper = VirtualAlloc(NULL, 64, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    assert(helper != NULL);
    memcpy(helper, kAllocatePin, sizeof kAllocatePin);
    memcpy(helper + sizeof kAllocatePin, tail, sizeof tail);
    static void* vtable[9];
    vtable[6] = (void*)NtAllocate;
    vtable[7] = helper;
    vtable[8] = (void*)NtFree;
    static NtAllocator allocator = {vtable};

    /* the defaults at the start of 4 GB of taken addresses: 8 bytes of type 10's, then 32 of type 20's */
    uint8_t* taken = VirtualAlloc(NULL, ((size_t)1 << 32) + 0x20000, MEM_RESERVE, PAGE_NOACCESS);
    assert(taken != NULL && VirtualAlloc(taken, 0x1000, MEM_COMMIT, PAGE_READWRITE) == taken);
    for (uint32_t i = 0; i < 40; i++) taken[i] = (uint8_t)(1 + i);

    uint8_t* config = calloc(1, 0x88);
    NtArray(config + 0x70, &allocator, 2, 2, 80, 0);
    NtArray(config + 0x28, &allocator, 2, 2, 4, 0);
    NtArray(config + 0x40, &allocator, 2, 2, 1, 0);
    NtArray(config + 0x58, &allocator, 0, 0, 1, 0);
    uint32_t size[2] = {40, 40};
    memcpy(config + 0x58, size, 8);
    memcpy(config + 0x60, &taken, 8);
    config[0xC] = 11;
    uint8_t* entries = NtPointer(config + 0x78);
    for (uint32_t i = 0; i < 2; i++)
    {
        uint32_t head[3] = {10 * (i + 1), i == 0 ? 8u : 32u, i == 0 ? 0u : 8u}, slots = i == 0 ? 2 : 8;
        memcpy(entries + (size_t)i * 80, head, 12);
        NtArray(entries + (size_t)i * 80 + 0x18, &allocator, slots, slots, 4, 0);
        NtArray(entries + (size_t)i * 80 + 0x30, &allocator, slots, slots, 4, 1000);
    }
    memcpy(NtPointer(entries + 80 + 0x38) + 4, kNetExtras[0].keys, sizeof(uint32_t) * 7);
    memcpy(NtPointer(entries + 0x38) + 4, kNetExtras[1].keys, sizeof(uint32_t));

    uint32_t savedTypeCount = g_networkTypeCount, savedVanilla = g_networkVanillaTypes, savedCapacity = g_netCapacity;
    uint8_t *savedEntries = g_netEntries, *savedOwn = g_netOwn, *savedValues = g_netValues;
    int savedWeaponCount = g_weaponCount;
    Weapon savedWeapons[3];
    assert(WeaponRoom(3));
    memcpy(savedWeapons, g_weapons, sizeof savedWeapons);
    g_netSlotOffset = NoSlotOffset;
    g_networkTypeCount = 0;
    g_weaponCount = 3;
    g_weapons[0] = (Weapon){.entity = 0x100, .state = 1, .shortId = 31, .baseShortId = 10, .netExtras = 1, .name = "fixture/mine"};
    g_weapons[1] = (Weapon){.entity = 0x200, .state = 1, .shortId = 32, .baseShortId = 10, .netExtras = 1, .name = "fixture/dog"};
    g_weapons[2] = (Weapon){.entity = 0x300, .state = 1, .shortId = 33, .baseShortId = 20, .netExtras = 2, .name = "fixture/arcs"};

    NetworkConfig n = {(uintptr_t)config, 2, entries, NtPointer(config + 0x30), NtPointer(config + 0x48)};
    AddNetworkTypes(&n);
    const uint8_t* added = NtPointer(config + 0x78);
    assert(NtU32(config + 0x70) == 5 && g_networkTypeCount == 3);
    NoCheck(config, added + 2 * 80, 31);
    NoCheck(config, added + 3 * 80, 32);
    NoArcCheck(config, added + 4 * 80, 33);
    /* the game's own types keep their offsets and defaults, and each added type's are inside what the array counts */
    assert(NtU32(added + 8) == 0 && NtU32(added + 80 + 8) == 8 && !memcmp(NtPointer(config + 0x60), taken, 40));
    assert(NtU32(added + 2 * 80 + 8) >= 40 && NtU32(added + 3 * 80 + 8) >= NtU32(added + 2 * 80 + 8) + 36);
    assert(NtU32(added + 3 * 80 + 8) + 36 <= NtU32(config + 0x58) && NtU32(config + 0x58) <= NtU32(config + 0x5C));

    /* an allocator that is not the reviewed one: no room, and nothing written */
    void* reviewed = vtable[7];
    vtable[7] = (void*)NtAllocate;
    uint8_t before[0x88];
    memcpy(before, config, sizeof before);
    assert(!NetDefaultsReserve((uintptr_t)config, 0x100000) && !memcmp(before, config, sizeof before));
    vtable[7] = reviewed;

    g_netSlotOffset = NULL;
    g_networkTypeCount = savedTypeCount;
    g_networkVanillaTypes = savedVanilla;
    g_netCapacity = savedCapacity;
    g_netEntries = savedEntries;
    g_netOwn = savedOwn;
    g_netValues = savedValues;
    g_weaponCount = savedWeaponCount;
    memcpy(g_weapons, savedWeapons, sizeof savedWeapons);
    VirtualFree(taken, 0, MEM_RELEASE);
}
