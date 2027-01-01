/* HF_LEVEL_PLAN (SDK 121): the sites of the map being generated, shown to a mod before the ground is shaped, and the circle
 * it keeps free. Included by level_shape.c. The generator's state (level generator +0x2C8, build 25480438) holds:
 *   - the locations, LS_PLACE bytes each: +0x98 the stamp record set down there, x, y at +0xA4. All sites are set down
 *     before the heights are made (op 22 and op 130 come before op 44);
 *   - the objective locations, a list of pointers into those. Level 11 and generation_capacity move both lists, so they
 *     are asked of difficulty_block.c (ImportantLocations, ObjectivePlaces);
 *   - the stamp records, LS_STAMP bytes each: x, y at +0, the stamp's entry at +0x90 (+8 its level resource) and the
 *     spawned level at +0xA8.
 * A stamp in the circle is taken away as the game's own clean-up does it (0xF6FEB0: Level +0xE8, World +0x388, +0xA8 = 0),
 * right after op 49 spawned the levels. The later passes over the records all step over an empty +0xA8. */
#ifndef HELLFORGE_LEVEL_CLEAR_H
#define HELLFORGE_LEVEL_CLEAR_H

#define LS_OP_SPAWN_STAMPS 0x31u
#define LS_CLEAN_UP 0xF6FEB0u   /* game.dll: takes every stamp's level away */
#define LS_OBJECTIVES 0xF736C0u /* game.dll: where the objectives are */
#define LS_STATE 0x2C8u
#define LS_PLACE_COUNT 0x11A715Cu
#define LS_PLACE 0x108u
#define LS_OBJECTIVE_COUNT 0x11A7170u
#define LS_STAMP 0xE0u
#define LS_MOST_SITES 1024u /* as many as generation_capacity allows (difficulty_block.c) */
#define LS_MOST_STAMPS 0x4000u
#define LS_CLEAR_MOST 500.0f /* m: with more, the two readings of a tree's spot would meet (LsOutside) */
#define LS_BORDER 0x2D70u    /* level generator: the playable radius, as a share of half the map */

/* The clean-up up to `add rbx, imm32`: its immediate (the stamps' levels) moves with the generation block. */
static const uint8_t kLsCleanUpPin[] = {0x48,0x89,0x5c,0x24,0x20,0x55,0x48,0x83,0xec,0x20,0x48,0x8b,0x99,0xc8,0x02,0x00,0x00,0x48,0x8b,0xa9,0x20,0x02,
    0x00,0x00,0x8b,0x83,0x08,0x71,0x1a,0x01,0x85,0xc0,0x74,0x75,0x48,0x89,0x74,0x24,0x30,0x48,0x81,0xc3};
static const uint8_t kLsObjectivesPin[] = {0x48,0x89,0x4c,0x24,0x08,0x53,0x55,0x56,0x57,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x10,0x4c,0x8b,0x99,
    0xc8,0x02,0x00,0x00,0x33,0xff,0x4d,0x8b,0xf1,0x49,0x8b,0xe8,0x4c,0x8b,0xfa,0x4c,0x8b,0xe9};
/* The levels an "Eliminate Bile Titan" mission's target stands in; a boss mission is a copy of one. */
static const uint64_t kLsTargets[2] = {0x1db27ca7ae3a1b6cull, 0x226f135e18abff6cull};

static HfLevelClear g_lsClear; /* world axes; radius 0: none. The generator writes, scatter jobs read */
static float g_lsHalf;         /* half the map */
static HfMod* g_lsClearMod;    /* whose circle it is */
static int (*g_lsKeep)(float x, float y, uint32_t what, void* user); /* NULL: nothing in the circle stays */
static void* g_lsKeepUser;

typedef struct LsMap { HfLevelMap map; const LsData* data; float middleX, middleY; } LsMap;

static int LsIn(const HfLevelClear* c, float x, float y)
{
    const float dx = x - c->x, dy = y - c->y;
    return dx * dx + dy * dy < c->radius * c->radius;
}

/* 1 when what stands at (x, y) from the map's middle has to go. */
static int LsGoes(const HfLevelClear* c, float x, float y, uint32_t what)
{
    return LsIn(c, x, y) && !(g_lsKeep != NULL && g_lsKeep(x, y, what, g_lsKeepUser));
}

/* The scattered trees outside the circle, moved up; their count. Whether a tile counts from the map's middle or its corner
 * is not known, so both circles are left out: the wrong one lies beyond the mission's border. */
static uint32_t LsOutside(uint8_t* out, uint32_t count, const HfLevelClear* clear)
{
    uint32_t n = 0;
    if (!(clear->radius > 0)) return count;
    for (uint32_t i = 0; i < count; i++)
    {
        const uint8_t* at = out + (size_t)i * LS_INSTANCE;
        float spot[2];
        memcpy(spot, at, 8);
        if (LsGoes(clear, spot[0], spot[1], HF_LEVEL_TREE) || LsGoes(clear, spot[0] - g_lsHalf, spot[1] - g_lsHalf, HF_LEVEL_TREE)) continue;
        if (n != i) memmove(out + (size_t)n * LS_INSTANCE, at, LS_INSTANCE);
        n++;
    }
    return n;
}

static float LsGround(const HfLevelMap* map, float x, float y, float radius)
{
    const LsMap* m = (const LsMap*)map;
    float sum = 0, nearest = 0, best = -1;
    uint32_t count = 0;
    for (uint32_t i = 0; i < m->data->areaCount; i++)
    {
        float v[3];
        if (SafeRead(m->data->areas + (uintptr_t)i * LS_AREA + 0x80, v, 12) || !(v[2] > -LS_MAX_HEIGHT && v[2] < LS_MAX_HEIGHT)) continue;
        const float dx = v[0] - m->middleX - x, dy = v[1] - m->middleY - y, away = dx * dx + dy * dy;
        if (best < 0 || away < best) { best = away; nearest = v[2]; }
        if (away < radius * radius) { sum += v[2]; count++; }
    }
    return count ? sum / (float)count : nearest;
}

static int LsClearKnownAt(uintptr_t game)
{
    return game != 0 && PinMatches(game + LS_CLEAN_UP, kLsCleanUpPin, sizeof kLsCleanUpPin) &&
           PinMatches(game + LS_OBJECTIVES, kLsObjectivesPin, sizeof kLsObjectivesPin);
}

static int LsClearKnown(void) { return LsClearKnownAt((uintptr_t)GetModuleHandleW(L"game.dll")); }

static uint64_t LsStateOf(uint64_t context)
{
    uint64_t generator = 0, state = 0;
    return SafeRead((uintptr_t)context + 0x18, &generator, 8) || generator == 0 || SafeRead((uintptr_t)generator + LS_STATE, &state, 8) ? 0 : state;
}

static uint32_t LsKind(uint64_t goals, uint32_t objectives, uint64_t place, uint64_t stamp)
{
    uint64_t entry = 0, level = 0, one = 0;
    uint32_t kind = 0;
    for (uint32_t k = 0; k < objectives && !kind; k++)
        if (!SafeRead(goals + (uint64_t)k * 8, &one, 8) && one == place) kind = HF_LEVEL_SITE_OBJECTIVE;
    if (SafeRead(stamp + 0x90, &entry, 8) || entry == 0 || SafeRead(entry + 8, &level, 8)) return kind;
    return level == kLsTargets[0] || level == kLsTargets[1] ? kind | HF_LEVEL_SITE_TARGET : kind;
}

/* The locations that hold a stamp. stamps, when wanted, gets each one's record. */
static uint32_t LsSites(uint64_t state, float middleX, float middleY, HfLevelSite* sites, uint64_t* stamps)
{
    uint32_t places = 0, objectives = 0, count = 0;
    uint32_t room;
    const uint64_t list = state + ImportantLocations(&room);
    const uint64_t goals = state + ObjectivePlaces();
    if (state == 0 || SafeRead(state + LS_PLACE_COUNT, &places, 4) || places > room || places > LS_MOST_SITES) return 0;
    if (SafeRead(state + LS_OBJECTIVE_COUNT, &objectives, 4) || objectives > LS_MOST_SITES) objectives = 0;
    for (uint32_t i = 0; i < places; i++)
    {
        const uint64_t place = list + (uint64_t)i * LS_PLACE;
        uint64_t stamp = 0;
        float at[2];
        if (SafeRead(place + 0x98, &stamp, 8) || stamp == 0 || SafeRead(place + 0xA4, at, 8)) continue;
        sites[count] = (HfLevelSite){at[0] - middleX, at[1] - middleY, LsKind(goals, objectives, place, stamp)};
        if (stamps != NULL) stamps[count] = stamp;
        count++;
    }
    return count;
}

/* Metres from the map's middle to the mission's border; 0 when it does not read. */
static float LsBorder(uint64_t context, float extent)
{
    uint64_t generator = 0;
    float share = 0;
    if (SafeRead((uintptr_t)context + 0x18, &generator, 8) || generator == 0 || SafeRead((uintptr_t)generator + LS_BORDER, &share, 4)) return 0;
    return share > 0.02f && share <= 1.0f ? share * extent * 0.5f : 0;
}

static void LsPlan(uint64_t context, const LsData* data, float extent, const HfLevelShape* shape, HfMod* mod)
{
    static HfLevelSite sites[LS_MOST_SITES]; /* the game thread's */
    LsMap m = {.data = data};
    HfLevelClear clear = {0, 0, 0};
    LsMiddle(SafeRead, data, extent, &m.middleX, &m.middleY);
    const uint32_t count = LsSites(LsStateOf(context), m.middleX, m.middleY, sites, NULL);
    m.map = (HfLevelMap){sizeof m.map, count, sites, extent, LsGround, LsBorder(context, extent), 0, 0};
    m.map.mission = BossMissionSetUp(mod, &m.map.difficulty);
    shape->plan(&m.map, &clear, shape->user);
    if (!(clear.radius > 0 && clear.radius <= LS_CLEAR_MOST)) clear.radius = 0;
    g_lsClear.radius = 0;
    g_lsClear.x = clear.x;
    g_lsClear.y = clear.y;
    g_lsKeep = shape->keep;
    g_lsKeepUser = shape->user;
    g_lsHalf = extent * 0.5f;
    g_lsClear.radius = clear.radius;
    g_lsClearMod = mod;
    ApiLog(mod, "level_shape: planned with %u sites, border %.0f m; %.0f m round (%.0f, %.0f) kept free", count, (double)m.map.border,
        (double)clear.radius, (double)clear.x, (double)clear.y);
}

typedef void (*LsLevelFn)(uint64_t level);
typedef void (*LsDestroyFn)(uint64_t world, uint64_t level, uint64_t now);

/* Takes the stamps in the circle away, the sites' own (held) aside. How many went. */
static uint32_t LsTakeOut(uintptr_t stamps, uint32_t count, const uint64_t* held, uint32_t heldCount, uint64_t world, LsLevelFn leave,
    LsDestroyFn destroy)
{
    const uint64_t none = 0;
    uint32_t taken = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        const uintptr_t stamp = stamps + (uintptr_t)i * LS_STAMP;
        uint64_t level = 0;
        float at[2];
        int site = 0;
        if (SafeRead(stamp, at, 8) || SafeRead(stamp + 0xA8, &level, 8) || level == 0 ||
            !LsGoes(&g_lsClear, at[0] - g_lsHalf, at[1] - g_lsHalf, HF_LEVEL_STRUCTURE)) continue;
        for (uint32_t k = 0; k < heldCount; k++) site |= held[k] == stamp;
        if (site) continue;
        leave(level);
        destroy(world, level, 0);
        memcpy((void*)(stamp + 0xA8), &none, 8);
        taken++;
    }
    return taken;
}

/* `record`: the SpawnStamps one, through with its work. */
static void LsClearStamps(uintptr_t record, uintptr_t context)
{
    static HfLevelSite sites[LS_MOST_SITES];
    static uint64_t held[LS_MOST_SITES];
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    uint64_t stamps = 0, counted = 0, world = 0, api = 0, worlds = 0, levels = 0, leave = 0, destroy = 0;
    uint32_t count = 0;
    HfMod* mod = g_lsClearMod != NULL && !ModGone(g_lsClearMod) ? g_lsClearMod : NULL;
    if (game == 0 || SafeRead(record + 0x68, &stamps, 8) || SafeRead(record + 0x70, &counted, 8) || SafeRead((uintptr_t)counted, &count, 4) ||
        count > LS_MOST_STAMPS || SafeRead(context + 0x40, &world, 8) || world == 0 || SafeRead(game + LS_API, &api, 8) ||
        SafeRead(api + 8, &worlds, 8) || SafeRead(api + 0x50, &levels, 8) || SafeRead(levels + 0xE8, &leave, 8) ||
        SafeRead(worlds + 0x388, &destroy, 8) || leave == 0 || destroy == 0)
    {
        if (mod) ApiLog(mod, "level_shape: the placed structures do not read; the circle is not cleared");
        return;
    }
    const uint32_t siteCount = LsSites(LsStateOf(context), 0, 0, sites, held);
    const uint32_t taken = LsTakeOut((uintptr_t)stamps, count, held, siteCount, world, (LsLevelFn)(uintptr_t)leave, (LsDestroyFn)(uintptr_t)destroy);
    if (mod) ApiLog(mod, "level_shape: %u of %u structures taken out of the circle", taken, count);
}

#endif
