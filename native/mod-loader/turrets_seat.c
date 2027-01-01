/* SDK 87: HF_AIM_BOTH (add_turret): while a player sits in the host's `seat`, the turret's AI sees nothing, so it lets its
 * target go and holds its fire. Its sight's range is a record every copy of the gun shares, so what this one unit has
 * perceived is emptied instead, right before its behaviour reads it (all its stages choose from those lists, and one with
 * no entries stands down). Included by world_calls.c after turrets_live.c. */

#define TS_UNITS 128
#define TS_FIND_S 0.5f
#define TS_MOUNTS 0x20u        /* MountManager: its map, and its children's records (mappings/globals.json) */
#define TS_CHILDREN 0x48u
#define TS_CHILD_STRIDE 24u
#define TS_MAX_ROWS 0x4000u
#define TS_RESCORE 0x90u       /* a sentry behaviour's next choice of a target */

/* Every add_turret unit out here. def: g_trDefs' + 1; off: turret_hold; held: its AI sees nothing now */
typedef struct TsUnit { uint32_t entity, def, host, off; float wait; volatile LONG held; } TsUnit;
static TsUnit g_tsUnits[TS_UNITS]; /* game thread */
typedef void (*TsUpdateFn)(BehaviourCtx* ctx, uint32_t id, float dt);
static TsUpdateFn g_tsNext;
static volatile LONG g_tsHooked;

/* The entity whose mount slots carry `child`, or 0. */
static uint32_t TsHostOf(uint32_t child)
{
    const uintptr_t global = ApiGlobal(&g_mvMod, "MountManager");
    uintptr_t mounts, rows, children;
    uint32_t map[2]; /* capacity, empty key */
    if (!global || !EvpPtr(global, &mounts) || !EvpPtr(mounts + TS_MOUNTS, &rows) || SafeRead(mounts + TS_MOUNTS + 8, map, 8) ||
        !EvpPtr(mounts + TS_CHILDREN, &children) || map[0] > TS_MAX_ROWS)
        return 0;
    for (uint32_t i = 0; i < map[0]; i++)
    {
        uint32_t row[2], child5[5];
        if (SafeRead(rows + 8 * (uintptr_t)i, row, 8)) return 0;
        if (row[0] == map[1] || SafeRead(children + (uintptr_t)row[1] * TS_CHILD_STRIDE, child5, sizeof child5)) continue;
        for (int k = 0; k < 5; k++) if (child5[k] == child) return row[0];
    }
    return 0;
}

/* The host's seats that hold its AI's fire, a bit each. */
static uint32_t TsSeats(const HfTurretDef* d) { return d->aimer != HF_AIM_BOTH || !d->host ? 0 : d->hold_seats | (d->seat ? 1u << (d->seat - 1) : 0); }

static void TsUnitTick(TsUnit* t, float dt)
{
    const HfTurretDef* d = &g_trDefs[t->def - 1].def;
    const uint32_t seats = TsSeats(d);
    if (!seats) { InterlockedExchange(&t->held, (LONG)t->off); return; }
    if (!t->host && (t->wait -= dt) <= 0)
    {
        t->wait = TS_FIND_S;
        t->host = TsHostOf(t->entity);
        if (t->host) ApiLog(g_trDefs[t->def - 1].mod, "add_turret: unit %u is on unit %u: its AI holds fire while one of seats %02X is taken", t->entity, t->host, seats);
    }
    const LONG held = t->off || (t->host && (SeatsTaken(t->host, d->host) & seats));
    if (InterlockedExchange(&t->held, held) != held)
        ApiLog(g_trDefs[t->def - 1].mod, "add_turret: unit %u: %s", t->entity, held ? "its AI holds fire" : "its AI aims again");
}

/* TrTick's, every update. */
static void TsTick(float dt)
{
    if (!g_bhvGame) g_bhvGame = ApiModuleBase("game.dll", NULL); /* TsBlind's; behaviours.c sets it only for its own */
    for (int i = 0; i < TS_UNITS; i++)
    {
        TsUnit* t = &g_tsUnits[i];
        if (!t->entity) continue;
        if (!EvpAlive(t->entity) || TrGone(&g_trDefs[t->def - 1])) memset(t, 0, sizeof *t);
        else TsUnitTick(t, dt);
    }
}

static int TsHeld(uint32_t entity)
{
    for (int i = 0; i < TS_UNITS; i++) if (g_tsUnits[i].entity == entity) return g_tsUnits[i].held;
    return 0;
}

static void TsBlind(BehaviourCtx* ctx)
{
    const uintptr_t manager = *(uintptr_t*)(g_bhvGame + BHV_PERCEPTION);
    const int64_t index = manager != 0 ? BhvMapFind(manager, 0x30, *(uint32_t*)(ctx->p + 0x60)) : -1;
    if (index < 0) return;
    uint8_t* record = *(uint8_t**)(manager + 0x50) + (size_t)index * 0x13F8;
    for (int l = 0; l < 3; l++) *(uint32_t*)(record + kPerceiverLists[l]) = 0;
    for (int k = 0; k < 3; k++) *(uint32_t*)(record + 0x1228 + k * 0x50 + 0x48) = 0;
    *(uint64_t*)(ctx->p + TS_RESCORE) = 0; /* at once, not within its second */
}

static void TsUpdateDetour(BehaviourCtx* ctx, uint32_t id, float dt)
{
    if (ctx != NULL && ctx->entity != NULL && ctx->p != NULL && TsHeld(EntityOf(ctx))) TsBlind(ctx);
    g_tsNext(ctx, id, dt);
}

/* A turret unit spawned (TrSpawned). */
static void TsSpawned(LONG d, uint32_t entity)
{
    for (int i = 0; i < TS_UNITS; i++)
        if (!g_tsUnits[i].entity) { g_tsUnits[i] = (TsUnit){.entity = entity, .def = (uint32_t)d + 1}; return; }
    ApiLog(g_trDefs[d].mod, "add_turret: unit %u: %d turrets are out already: no seat and no turret_hold holds its fire", entity, TS_UNITS);
}

/* The first turret whose AI may have to hold its fire hooks the behaviours' update. */
static void TsHook(void)
{
    if (InterlockedExchange(&g_tsHooked, 1)) return;
    if (ApiHookFunction(&g_mvMod, "BehaviourUpdate", (void*)TsUpdateDetour, (void**)&g_tsNext, HOOK_AFTER_MODS))
        Note("turrets: an AI gun keeps firing while its seat is taken (BehaviourUpdate not hooked)");
}

static void TsStart(const HfTurretDef* d) { if (TsSeats(d)) TsHook(); }

/* SDK 124, turret_hold: one add_turret unit's AI sees nothing while hold is 1. 0 done, 1 refused. */
static int ApiTurretHold(HfMod* mod, uint32_t entity, uint32_t hold)
{
    if (!WcGameThread(mod, "turret_hold")) return 1;
    for (int i = 0; i < TS_UNITS; i++)
    {
        TsUnit* t = &g_tsUnits[i];
        if (!entity || t->entity != entity) continue;
        if (hold) TsHook();
        t->off = hold != 0;
        return 0;
    }
    ApiLog(mod, "turret_hold(%u): refused: not a unit here of a turret of add_turret", entity);
    return 1;
}
