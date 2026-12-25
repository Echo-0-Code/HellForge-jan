/* Own network types (SDK 78). Included by entity_parts.c, after NetworkDonor.
 *
 * An entity from parts with its base's networked components and one of kNetExtras more gets a network type of its own:
 * the base's entry with the extra's fields appended, and an apply case of its own (netapply_own.c). The engine places a
 * component's fields by key in the entry (exe 0x34B830), the state buffer follows the entry's slot order (exe 0x173DE0)
 * and an apply case calls one applier per component in that order, each reading its fields from the buffer in turn. So
 * fields appended last are read by the extra's applier called last. Trace: game-code/NETWORK-OWN-TYPE.md. */

#define NET_SLOT_OFFSET 0x173DE0u  /* exe: (configuration, entry, slot) -> the slot's byte offset in the state buffer */
#define NET_DEFAULTS_USE 0x34B77Bu /* exe: mov edi,[rsi+8]; mov r9d,8; add rdi,[r14+0x60]: a new object's defaults */
#define NET_EXTRA_KEYS 8
#define NET_APPLIER_PIN 12

static const uint8_t kNetSlotOffsetPin[16] = {0x40, 0x55, 0x48, 0x83, 0xEC, 0x20, 0x45, 0x33, 0xD2, 0x48, 0x8B, 0xE9, 0x45, 0x85, 0xC0, 0x0F};
static const uint8_t kNetDefaultsPin[13] = {0x8B, 0x7E, 0x08, 0x41, 0xB9, 0x08, 0x00, 0x00, 0x00, 0x49, 0x03, 0x7E, 0x60};

/* A component an own type may add: its field keys (its create-fields function's), its manager's offset in the apply
 * switch's world (rbx there), the global that holds that manager, its applier, the state bytes the applier reads and
 * the applier's first code bytes, checked before it is called. */
typedef struct NetExtra
{
    uint16_t component;
    uint8_t keyCount;
    uint32_t keys[NET_EXTRA_KEYS];
    uint32_t manager, managerGlobal, applier, bytes;
    const char* name;
    uint8_t pin[NET_APPLIER_PIN];
} NetExtra;

static const NetExtra kNetExtras[] = {
    /* Health: create-fields game.dll 0x927830, applier 0x927AC0 reads 7 four-byte fields into HealthComponent +0x1060 */
    {224, 7, {0xDAB52FE8u, 0x0565F571u, 0x169D5ED7u, 0x82830AEDu, 0xCAD5B537u, 0x9DDF0683u, 0x95417727u}, 0x7C6230u, 0x3326688u, 0x927AC0u, 28, "Health",
        {0x48, 0x89, 0x5C, 0x24, 0x20, 0x41, 0x56, 0x41, 0x57, 0x3B, 0x15, 0x51}},
    /* ArcWeapon: create-fields game.dll 0x545E30, applier 0x80E5C0 reads the arcs' random seed (game-code/ARC-SHOT-TRACE.md) */
    {265, 1, {0x7030C54Eu}, 0xEB64A0u, 0x3326C10u, 0x80E5C0u, 4, "ArcWeapon",
        {0x41, 0x56, 0x41, 0x57, 0x3B, 0x15, 0x6A, 0x56, 0xC7, 0x02, 0x4D, 0x8B}},
};
#define NET_EXTRAS ((uint32_t)(sizeof kNetExtras / sizeof kNetExtras[0]))

/* Where one extra's fields are taken from: a vanilla entry holding all its keys as one run of slots. */
typedef struct NetSlice { uint32_t type, first; } NetSlice;

typedef uint32_t (*NetSlotOffsetFn)(uintptr_t config, const uint8_t* entry, uint32_t slot);

static NetSlotOffsetFn g_netSlotOffset; /* a fixture's own; NULL: the engine's */

/* The engine's slot offset function, once its code and the defaults read are the reviewed ones; else NULL. */
static NetSlotOffsetFn NetSlotOffset(void)
{
    if (g_netSlotOffset != NULL) return g_netSlotOffset;
    uintptr_t exe = ApiModuleBase(g_networkModule, NULL);
    uint8_t code[sizeof kNetSlotOffsetPin], use[sizeof kNetDefaultsPin];
    if (exe == 0 || SafeRead(exe + NET_SLOT_OFFSET, code, sizeof code) || memcmp(code, kNetSlotOffsetPin, sizeof code) != 0 ||
        SafeRead(exe + NET_DEFAULTS_USE, use, sizeof use) || memcmp(use, kNetDefaultsPin, sizeof use) != 0) return NULL;
    return (NetSlotOffsetFn)(exe + NET_SLOT_OFFSET);
}

static uint32_t EntrySlots(const uint8_t* entry) { uint32_t n; memcpy(&n, entry + 0x18, 4); return n; }
static const uint32_t* EntryArray(const uint8_t* entry, uint32_t at) { const uint32_t* p; memcpy(&p, entry + at + 8, 8); return p; }
static uint32_t EntryU32(const uint8_t* entry, uint32_t at) { uint32_t v; memcpy(&v, entry + at, 4); return v; }

/* The extras (a bit per kNetExtras entry) a list adds to its base's networked components: 0 when none, -1 when it lacks
 * one of the base's or adds one with no entry. */
static int NetExtrasOf(uint8_t* state, const uint16_t* list, uint64_t count, const uint8_t* baseRow)
{
    const uint16_t* baseList;
    uint64_t baseCount;
    memcpy(&baseList, baseRow + 8, 8);
    memcpy(&baseCount, baseRow + 16, 8);
    ComponentSet own = NetworkedSet(state, list, count), base = NetworkedSet(state, baseList, baseCount);
    int mask = 0;
    for (uint32_t c = 0; c < REG_COMPONENT_SLOTS; c++)
    {
        int mine = (own.bits[c / 64] >> (c % 64)) & 1, theirs = (base.bits[c / 64] >> (c % 64)) & 1;
        if (theirs && !mine) return -1;
        if (!mine || theirs) continue;
        uint32_t e = 0;
        while (e < NET_EXTRAS && kNetExtras[e].component != c) e++;
        if (e == NET_EXTRAS) return -1;
        mask |= 1 << e;
    }
    return mask;
}

static int NetHasKey(const NetExtra* e, uint32_t key)
{
    for (uint32_t j = 0; j < e->keyCount; j++) if (key == e->keys[j]) return 1;
    return 0;
}

/* Whether `keys` from `at` hold the extra's keys, each once, and no others. */
static int NetRunMatches(const NetExtra* e, const uint32_t* keys, uint32_t slots, uint32_t at)
{
    if (at + e->keyCount > slots) return 0;
    for (uint32_t k = 0; k < e->keyCount; k++)
    {
        int found = NetHasKey(e, keys[at + k]);
        for (uint32_t j = 0; j < k; j++) found &= keys[at + j] != keys[at + k];
        if (!found) return 0;
    }
    return 1;
}

/* The first vanilla entry holding the extra's fields as one run whose bytes are what its applier reads; 0 if none. */
static int NetExtraSlice(const NetworkConfig* n, NetSlotOffsetFn offset, const NetExtra* e, NetSlice* out)
{
    for (uint32_t t = 0; t < n->count; t++)
    {
        const uint8_t* entry = n->entries + (size_t)t * 80;
        uint32_t slots = EntrySlots(entry);
        const uint32_t* keys = EntryArray(entry, 0x30);
        if (slots == 0 || keys == NULL || EntryU32(entry, 0x30) != slots) continue;
        uint32_t s = 0;
        while (s < slots && !NetHasKey(e, keys[s])) s++;
        if (s == slots || !NetRunMatches(e, keys, slots, s)) continue; /* the first of its keys starts the run, or another type */
        uint32_t bytes = offset(n->config, entry, s + e->keyCount) - offset(n->config, entry, s);
        if (bytes == e->bytes && offset(n->config, entry, slots) == EntryU32(entry, 4)) { *out = (NetSlice){t, s}; return 1; }
    }
    return 0;
}

/* The base's entry index and each extra's slice for an own type; -1 with *why when it cannot have one. */
static int NetOwnPlan(const NetworkConfig* n, uint32_t baseShortId, int mask, NetSlice* slices, const char** why)
{
    NetSlotOffsetFn offset = NetSlotOffset();
    int base = NetworkEntryOf(n->entries, n->count, baseShortId);
    *why = offset == NULL ? "the engine's network code is not the reviewed one" : base < 0 ? "its base has no network type" : NULL;
    if (*why != NULL) return -1;
    const uint8_t* entry = n->entries + (size_t)base * 80;
    if (offset(n->config, entry, EntrySlots(entry)) != EntryU32(entry, 4)) { *why = "its base's state size is not its fields' sum"; return -1; }
    for (uint32_t e = 0; e < NET_EXTRAS; e++)
        if ((mask >> e) & 1 && !NetExtraSlice(n, offset, &kNetExtras[e], &slices[e])) { *why = "no game type holds the added component's fields as one run"; return -1; }
    return base;
}

/* The state bytes the extras in `mask` add. */
static uint32_t NetExtraBytes(int mask)
{
    uint32_t bytes = 0;
    for (uint32_t e = 0; e < NET_EXTRAS; e++) if ((mask >> e) & 1) bytes += kNetExtras[e].bytes;
    return bytes;
}

static int NetDefaultsWant(const NetworkConfig* n, int base, int mask);

/* The network type an entity from parts takes when no game type has its networked components: its base's with the
 * extras appended (w->netExtras), or NULL (logged when it would otherwise have had one). */
static uint8_t* OwnNetworkRow(const WeaponLoad* L, Weapon* w, const uint8_t* baseRow, const uint16_t* list, uint64_t count)
{
    int mask = baseRow != NULL ? NetExtrasOf(L->state, list, count, baseRow) : -1;
    if (mask <= 0) return NULL;
    NetworkConfig n;
    NetSlice slices[NET_EXTRAS];
    const char* why = L->late ? "a live change cannot give one (restart the game)" : !ReadNetworkConfig(&n) ? "the network configuration is not loaded" : NULL;
    uint32_t baseShortId;
    memcpy(&baseShortId, baseRow + 24, 4);
    int base = why == NULL ? NetOwnPlan(&n, baseShortId, mask, slices, &why) : -1;
    if (base >= 0 && !NetDefaultsWant(&n, base, mask)) why = "no room for its defaults";
    if (why != NULL) { ApiLog(w->mod, "%s: no network type of its own (%s)", w->name, why); return NULL; }
    w->netExtras = (uint32_t)mask;
    for (uint32_t e = 0; e < NET_EXTRAS; e++)
        if ((mask >> e) & 1) ApiLog(w->mod, "%s: a network type of its own: its base's and %s's fields (from type %u, slot %u)", w->name, kNetExtras[e].name, slices[e].type, slices[e].first);
    return (uint8_t*)(uintptr_t)baseRow;
}

/* The configuration's defaults (+0x58), an engine array of bytes that entries' +8 are offsets into: its header read; 1,
 * or 0 when it has none. */
typedef struct NetDefaults { uint32_t count, capacity; uint8_t* data; } NetDefaults;

static int ReadNetDefaults(uintptr_t config, NetDefaults* d)
{
    return !SafeRead(config + 0x58, d, sizeof *d) && d->data != NULL && d->count <= d->capacity;
}

#define NET_DEFAULTS_ALIGN 16u
#define NET_DEFAULTS_SPARE 0x1000u

/* Room for `bytes` more after the array's count; 1, or 0 (nothing written). The array moves as the engine's own growth
 * moves it (exe 0x5AA10), by its allocator, which frees it at the quit. Its readers take the pointer afresh for each
 * object (exe 0x34B784, 0x2975D8, 0x2978CF, 0x29C277, 0x34B6BD); one may be copying now, so the old block is left. */
static int NetDefaultsReserve(uintptr_t config, uint32_t bytes)
{
    NetDefaults d;
    if (!ReadNetDefaults(config, &d)) return 0;
    if (d.capacity - d.count >= bytes) return 1;
    uint32_t capacity = d.count + bytes + NET_DEFAULTS_SPARE;
    uint8_t* data = EngineAllocate(config + 0x58, capacity);
    if (data == NULL) return 0;
    memcpy(data, d.data, d.count);
    return !ApiWrite(config + 0x60, &data, 8) && !ApiWrite(config + 0x5C, &capacity, 4);
}

static uint32_t g_netDefaultsWanted; /* the bytes the own types so far take (OwnNetworkRow) */

/* Room for one more own type's defaults beside those of the ones before it, made while its entity can still be refused:
 * once the entity is in the game's tables, a type without them crashes the host at its spawn. */
static int NetDefaultsWant(const NetworkConfig* n, int base, int mask)
{
    uint32_t wanted = g_netDefaultsWanted + EntryU32(n->entries + (size_t)base * 80, 4) + NetExtraBytes(mask) + NET_DEFAULTS_ALIGN;
    if (!NetDefaultsReserve(n->config, wanted)) return 0;
    g_netDefaultsWanted = wanted;
    return 1;
}

/* One of the entry's two u32 arrays (+0x18 type rows, +0x30 keys) as its base's with each extra's run appended. */
static int NetGrowArray(const NetworkConfig* n, uint8_t* entry, const uint8_t* base, uint32_t at, int mask, const NetSlice* slices)
{
    uint32_t count = EntrySlots(base), total = count;
    for (uint32_t e = 0; e < NET_EXTRAS; e++) if ((mask >> e) & 1) total += kNetExtras[e].keyCount;
    uint32_t* data = (uint32_t*)EngineAllocate((uintptr_t)(entry + at), (size_t)total * 4);
    if (data == NULL) return 0;
    memcpy(data, EntryArray(base, at), (size_t)count * 4);
    for (uint32_t e = 0; e < NET_EXTRAS; e++)
    {
        if (!((mask >> e) & 1)) continue;
        memcpy(data + count, EntryArray(n->entries + (size_t)slices[e].type * 80, at) + slices[e].first, (size_t)kNetExtras[e].keyCount * 4);
        count += kNetExtras[e].keyCount;
    }
    uint32_t header[2] = {total, total};
    memcpy(entry + at, header, 8);
    memcpy(entry + at + 8, &data, 8);
    return 1;
}

/* The defaults a new object of the type starts from, at the end of the configuration's: its base's, then each extra's
 * from its slice's type. */
static int NetGrowDefaults(const NetworkConfig* n, uint8_t* entry, const uint8_t* base, int mask, const NetSlice* slices)
{
    NetSlotOffsetFn offset = NetSlotOffset();
    NetDefaults d;
    uint32_t size = EntryU32(base, 4), total = size + NetExtraBytes(mask);
    if (offset == NULL || !NetDefaultsReserve(n->config, total + NET_DEFAULTS_ALIGN) || !ReadNetDefaults(n->config, &d)) return 0;
    uint32_t at = (d.count + NET_DEFAULTS_ALIGN - 1) & ~(NET_DEFAULTS_ALIGN - 1), end = at + total;
    uint8_t* defaults = d.data + at;
    memcpy(defaults, d.data + EntryU32(base, 8), size);
    for (uint32_t e = 0; e < NET_EXTRAS; e++)
    {
        if (!((mask >> e) & 1)) continue;
        const uint8_t* from = n->entries + (size_t)slices[e].type * 80;
        memcpy(defaults + size, d.data + EntryU32(from, 8) + offset(n->config, from, slices[e].first), kNetExtras[e].bytes);
        size += kNetExtras[e].bytes;
    }
    memcpy(entry + 4, &total, 4);
    memcpy(entry + 8, &at, 4);
    return !ApiWrite(n->config + 0x58, &end, 4);
}

/* An own type's entry (a copy of its base's at `entry`) given the extras' fields; 1, or 0 (logged). */
static int OwnNetworkEntry(const NetworkConfig* n, uint8_t* entry, const Weapon* w)
{
    if (w->netExtras == 0) return 1;
    NetSlice slices[NET_EXTRAS];
    const char* why = NULL;
    int base = NetOwnPlan(n, w->baseShortId, (int)w->netExtras, slices, &why);
    if (base >= 0)
    {
        const uint8_t* from = n->entries + (size_t)base * 80;
        why = !NetGrowArray(n, entry, from, 0x18, (int)w->netExtras, slices) || !NetGrowArray(n, entry, from, 0x30, (int)w->netExtras, slices)
            ? "no memory for its field lists" : !NetGrowDefaults(n, entry, from, (int)w->netExtras, slices) ? "no memory for its defaults" : NULL;
    }
    if (why != NULL) { ApiLog(w->mod, "%s: its own network type was not made (%s); spawning it crashes the host", w->name, why); return 0; }
    ApiLog(w->mod, "%s: its own network type has %u fields, %u state bytes (+0x14 %08x, +0x48 %016llx kept from its base)", w->name, EntrySlots(entry),
        EntryU32(entry, 4), EntryU32(entry, 0x14), (unsigned long long)*(const uint64_t*)(entry + 0x48));
    return 1;
}
