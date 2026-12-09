/* The game's u32 hash maps: a header {u64 buckets, u32 capacity, u32 empty key, u32 multiplier}, buckets of `stride`
 * bytes {u32 key, ... a u32 value at valueAt}, probed as the game probes them: (i + key * multiplier) & (capacity - 1).
 * One checked reader: every read is SafeRead; a capacity the game does not build (0, not a power of 2, over 2^20) or
 * buckets below 0x10000 read as absent, and so does a value 0xFFFFFFFF. The walk stops after 4096 probes.
 * behaviours.c keeps its unchecked copy (BhvMapFind) for the behaviour callbacks. Included at the end of globals.c. */

typedef struct GameMap { uint64_t buckets; uint32_t capacity, empty, multiplier; } GameMap;

/* The header, 0 when unreadable or not one the game builds. */
static int GameMapHeader(uintptr_t header, GameMap* m)
{
    uint8_t h[20];
    if (header == 0 || SafeRead(header, h, sizeof h)) return 0;
    memcpy(&m->buckets, h, 8); memcpy(&m->capacity, h + 8, 4); memcpy(&m->empty, h + 12, 4); memcpy(&m->multiplier, h + 16, 4);
    return m->buckets >= 0x10000 && m->capacity != 0 && m->capacity <= (1u << 20) && !(m->capacity & (m->capacity - 1));
}

/* 1 with *value, 0 absent or unreadable. */
static int GameMapFind(uintptr_t header, uint32_t key, uint32_t stride, uint32_t valueAt, uint32_t* value)
{
    GameMap m;
    if (!GameMapHeader(header, &m)) return 0;
    const uint32_t start = key * m.multiplier, probes = m.capacity < 4096 ? m.capacity : 4096;
    uint32_t k = 0, v = 0;
    for (uint32_t i = 0; i < probes; i++)
    {
        const uintptr_t at = (uintptr_t)(m.buckets + (uint64_t)((start + i) & (m.capacity - 1)) * stride);
        if (SafeRead(at, &k, 4)) return 0;
        if (k == key) return !SafeRead(at + valueAt, &v, 4) && v != 0xFFFFFFFFu && (*value = v, 1);
        if (k == m.empty) return 0;
    }
    return 0;
}

/* Small maths every world file uses (movers, turrets, the AI): here so none depends on another's include order. */
static float AiDist(const float* a, const float* b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
static float AiFlat(const float* a, const float* b) { float x = a[0] - b[0], y = a[1] - b[1]; return sqrtf(x * x + y * y); }
static int AiIn(float v, float low, float high) { return v >= low && v <= high; }
