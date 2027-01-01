/* SDK 88, mover_border: riders of a mover may cross the mission border for a while. The game checks this machine's
 * Helldiver each frame (DesertionUpdate). While the rider has time left it is given no border, so its warning, its 10 s
 * and its shells start only after; everything else it does goes on. Included by movers.c. */

#define BR_AFOOT_S 30.0f /* seconds its time lasts at most for one who got out past the border: to glide or walk back */
typedef struct BrRow { HfMod* mod; uint64_t entity; float time, margin; } BrRow;
static BrRow g_brRows[MV_DEFS];
static volatile LONG g_brCount;
static HfBorderState g_brShown; /* under g_ejLock */
static struct { int granted; float left, margin, radius; } g_br; /* the game thread's */
typedef void (*BrDesertionFn)(void* desertion, float dt);
static BrDesertionFn g_brNext;

/* The game's border: a circle about the middle of the map. All in metres. */
typedef struct BrMap { float middle, radius, half; } BrMap;

/* A mission level's map, as DesertionUpdate reads it (its pins). 0: no mission's map there. */
static int BrLevelMap(uintptr_t level, BrMap* map)
{
    uintptr_t layout, grid;
    uint64_t busy;
    uint32_t cells;
    float size, share;
    if (SafeRead(level, &busy, 8) || busy || SafeRead(level + 0x1E0, &size, 4) ||
        !EvpPtr(level + 0x2A8, &layout) || !EvpPtr(layout + 0x19B010, &grid) || SafeRead(grid + 0x2C, &cells, 4) || SafeRead(grid + 0x50, &share, 4))
        return 0;
    map->half = size * 0.5f;
    map->middle = (float)cells * 0.5f - map->half;
    map->radius = (float)cells * share * 0.5f;
    return AiIn(size, 64, 16384) && AiIn(map->radius, 16, 16384);
}

static int BrMapOf(const uint8_t* desertion, BrMap* map)
{
    uintptr_t level;
    return EvpPtr((uintptr_t)desertion + 0x10, &level) && BrLevelMap(level, map);
}

/* The Helldiver's row when it rides a mover that has one. */
static const BrRow* BrRide(uintptr_t game, uint32_t avatar)
{
    const uint32_t vehicle = EjSeatOf(game, avatar);
    const uint64_t resource = vehicle ? EvpEntityResource(game, vehicle, NULL) : 0;
    for (LONG i = 0; resource && i < g_brCount; i++) if (g_brRows[i].entity == resource) return &g_brRows[i];
    return NULL;
}

/* Where p is from the border, and the time left there. 1 while the game's check is held off. */
static int BrStep(HfBorderState* s, const BrMap* map, const float p[3], const BrRow* ride, float dt)
{
    const float x = p[0] - map->middle, y = p[1] - map->middle;
    s->radius = map->radius;
    s->distance = map->radius - sqrtf(x * x + y * y);
    s->edge_distance = map->half - fmaxf(fabsf(p[0]), fabsf(p[1]));
    if (s->distance > 0) { g_br.granted = 0; return 0; }
    s->status = HF_BORDER_OUTSIDE;
    if (!g_br.granted && ride == NULL) return 0;
    if (!g_br.granted) { g_br.granted = 1; g_br.left = ride->time; g_br.margin = ride->margin; }
    else g_br.left = fmaxf(0, (ride != NULL ? g_br.left : fminf(g_br.left, BR_AFOOT_S)) - dt);
    if (s->edge_distance < g_br.margin) g_br.left = 0; /* once spent it is back only inside the border */
    return g_br.left > 0;
}

/* Whether the check reads the map as BrMapOf does: asked once it runs, as the game's code is not decoded before. */
static int BrReviewed(void)
{
    static int state;
    if (state) return state > 0;
    state = PinMapped(SDK_PIN_DesertionBorder) && PinMapped(SDK_PIN_DesertionRadius) ? 1 : -1;
    if (state < 0) Note("mission border: the game's own for every rider; its check is not the reviewed one");
    return state > 0;
}

/* 1 while the game's check is held off; *s as far as this machine's Helldiver and the map read. */
static int BrUpdate(const uint8_t* desertion, HfBorderState* s, float dt)
{
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    ActHealth h;
    const char* why;
    BrMap map;
    float p[3];
    const uint32_t avatar = game && desertion[0] && BrMapOf(desertion, &map) ? ActLocalAvatar(game, 0, &h, &why) : 0;
    if (!avatar || !EvpUnitPosition(h.unit, p)) { g_br.granted = 0; return 0; }
    if (map.radius != g_br.radius)
    {
        g_br.radius = map.radius;
        Note("mission border: %.0f m from the middle, the map's edge at %.0f m", (double)map.radius, (double)map.half);
    }
    return BrStep(s, &map, p, BrRide(game, avatar), dt);
}

static void BrDetour(void* desertion, float dt)
{
    uint8_t* d = desertion;
    HfBorderState s = {sizeof s, 0, 0, 0, 0, 0};
    const int held = BrReviewed() && BrUpdate(d, &s, dt);
    uint64_t level = 0;
    if (held) { memcpy(&level, d + 0x10, 8); memset(d + 0x10, 0, 8); }
    g_brNext(desertion, dt);
    if (held) memcpy(d + 0x10, &level, 8);
    float seconds;
    memcpy(&seconds, d + 4, 4);
    if (d[2]) s.status = HF_BORDER_DESERTER;
    else if (s.status == HF_BORDER_OUTSIDE) s.seconds_left = fmaxf(0, seconds) + (held ? g_br.left : 0);
    AcquireSRWLockExclusive(&g_ejLock);
    g_brShown = s;
    ReleaseSRWLockExclusive(&g_ejLock);
}

/* Hooked once a mod asks for either call. After the mods' hooks: they see the game's own border. */
static int BrHook(void)
{
    static volatile LONG state;
    if (InterlockedCompareExchange(&state, 1, 0) == 0 && ApiHookFunction(&g_mvMod, "DesertionUpdate", (void*)BrDetour, (void**)&g_brNext, HOOK_AFTER_MODS))
        InterlockedExchange(&state, -1);
    return state > 0;
}

static void BrTell(HfMod* mod, const char* call)
{
    ApiLog(mod, "%s: refused: the game's border check is not the reviewed one", call);
}

/* *row from the mod's values with the defaults; why not, else NULL. */
static const char* BrRefusal(const HfMod* mod, uint64_t entity, const HfMoverBorder* in, BrRow* row)
{
    *row = (BrRow){NULL, entity, 30, 24};
    if (in != NULL && in->size < sizeof *in) return "size";
    if (in != NULL && in->time != 0) row->time = in->time;
    if (in != NULL && in->edge_margin != 0) row->margin = in->edge_margin;
    if (!AiIn(row->time, 1, 600)) return "time 1 .. 600";
    if (!AiIn(row->margin, 1, 500)) return "edge_margin 1 .. 500";
    const LONG slot = MvSlotOf(entity, g_mvDefCount);
    return slot < 0 || MvDefFor(mod, slot)->mod != mod ? "add_mover it first, from this mod" : NULL;
}

/* A mod taken out live: its rows stay in place, for no entity. */
static void BrForget(const HfMod* mod) { for (LONG i = 0; i < g_brCount; i++) if (g_brRows[i].mod == mod) g_brRows[i].entity = 0; }

static int ApiMoverBorder(HfMod* mod, uint64_t entity, const HfMoverBorder* in)
{
    if (MvInDrive(mod, "mover_border")) return 1;
    BrRow row;
    const char* why = BrRefusal(mod, entity, in, &row);
    if (why != NULL) { ApiLog(mod, "mover_border(%016llx): refused: %s", (unsigned long long)entity, why); return 1; }
    if (!BrHook()) { BrTell(mod, "mover_border"); return 1; }
    static SRWLOCK addLock = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&addLock);
    LONG at = 0;
    while (at < g_brCount && g_brRows[at].entity != entity) at++;
    for (LONG i = 0; at == g_brCount && i < g_brCount; i++) if (!g_brRows[i].entity) at = i; /* a mod's that was taken out */
    if (at < MV_DEFS) /* a row a mover: there are never more */
    {
        row.mod = mod;
        g_brRows[at] = row;
        if (at == g_brCount) InterlockedExchange(&g_brCount, at + 1); /* whole before the update sees it */
    }
    ReleaseSRWLockExclusive(&addLock);
    ApiLog(mod, "mover_border(%016llx): %.0f s past the mission border, up to %.0f m from the map's edge", (unsigned long long)entity, (double)row.time, (double)row.margin);
    return 0;
}

static int ApiBorderState(HfMod* mod, HfBorderState* state)
{
    static volatile LONG told; /* a HUD asks every frame */
    if (!BrHook())
    {
        if (InterlockedExchange(&told, 1) == 0) BrTell(mod, "border_state");
        return 1;
    }
    return EjCopy(state, state != NULL ? state->size : 0, &g_brShown, sizeof *state);
}
