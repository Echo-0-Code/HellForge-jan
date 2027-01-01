/* SDK 82 closed seats (docs/modding/movers.md "Closed seats"): seats the switch-seat key (C) skips, such as the seats an
 * FRV copy's data can't remove. The game keeps a free-seat mask per vehicle and C picks only seats whose bit is set, so
 * clearing a seat's bit every update keeps it out (game-code: SeatManager in mappings/globals.json). Included by
 * movers_kit.c; KitTick closes them on every machine, as each machine picks its own player's next seat. */

typedef struct SeatsRow { HfMod* mod; uint64_t entity; uint32_t closed; } SeatsRow;
static SeatsRow g_seats[MV_DEFS];
static volatile LONG g_seatsCount;

/* The vehicle's free-seat mask (bit N set: seat N free), found as the next-seat query 0x6364F0 finds its row, or NULL. */
static uint32_t* SeatsMask(uint32_t entity)
{
    const uintptr_t global = ApiGlobal(&g_mvMod, "SeatManager");
    uintptr_t mgr = 0, slots = 0, masks = 0;
    uint32_t map[3]; /* capacity, empty key, probe step */
    if (!global || SafeRead(global, &mgr, 8) || !mgr || SafeRead(mgr + 0x28, map, 12) || SafeRead(mgr + 0x20, &slots, 8) ||
        SafeRead(mgr + 0x50, &masks, 8) || !slots || !masks || map[0] == 0 || (map[0] & (map[0] - 1)))
        return NULL;
    for (uint32_t k = 0; k < map[0]; k++)
    {
        uint32_t slot[2];
        if (SafeRead(slots + 8 * (uintptr_t)((k + map[2] * entity) & (map[0] - 1)), slot, 8) || slot[0] == map[1]) return NULL;
        if (slot[0] == entity) return (uint32_t*)(masks + (uintptr_t)slot[1] * 12);
    }
    return NULL;
}

/* The seats of a unit of `resource` someone sits in, a bit each; 0 when they don't read. A closed seat's bit is cleared as
 * a taken one's is, so closed seats never count. */
static uint32_t SeatsTaken(uint32_t entity, uint64_t resource)
{
    const uint32_t* mask = SeatsMask(entity);
    uint32_t free = ~0u;
    if (mask == NULL || SafeRead((uintptr_t)mask, &free, 4)) return 0;
    for (LONG i = 0; i < g_seatsCount; i++) if (g_seats[i].entity == resource) free |= g_seats[i].closed;
    return ~free;
}

static void SeatsClose(const MvUnit* m)
{
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    for (LONG i = 0; i < g_seatsCount; i++)
    {
        if (g_seats[i].entity != resource || !g_seats[i].closed) continue;
        uint32_t* mask = SeatsMask(m->entity), free = 0;
        if (mask && !SafeRead((uintptr_t)mask, &free, 4) && (free & g_seats[i].closed)) *mask = free & ~g_seats[i].closed;
        return;
    }
}

/* The entity's row, made when it closes a seat for the first time. */
static void SeatsSet(HfMod* mod, uint64_t entity, uint32_t seats)
{
    static SRWLOCK addLock = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&addLock);
    LONG at = 0;
    while (at < g_seatsCount && g_seats[at].entity != entity) at++;
    if (at == g_seatsCount && seats && at < MV_DEFS) /* a row a mover: there are never more */
    {
        g_seats[at] = (SeatsRow){mod, entity, 0};
        InterlockedExchange(&g_seatsCount, at + 1);
    }
    if (at < g_seatsCount) InterlockedExchange((volatile LONG*)&g_seats[at].closed, (LONG)seats);
    ReleaseSRWLockExclusive(&addLock);
}

/* SDK 82, mover_closed_seats: bit N of seats closes seat N of every unit of this mover to the switch-seat key; 0 opens
 * them all again. 0 done, 1 refused (no add_mover of this mod for that entity, logged). */
static int ApiMoverClosedSeats(HfMod* mod, uint64_t entity, uint32_t seats)
{
    if (MvInDrive(mod, "mover_closed_seats")) return 1;
    const LONG slot = MvSlotOf(entity, g_mvDefCount);
    MvDef* def = slot >= 0 ? MvDefFor(mod, slot) : NULL;
    const int ok = def != NULL && def->mod == mod;
    if (ok && def != &g_mvDefs[slot]) def->seats = seats; /* closed once the version before is out (MvDefsForget) */
    else if (ok) SeatsSet(mod, entity, seats);
    if (!ok) ApiLog(mod, "mover_closed_seats(%016llx): refused: add_mover it first, from this mod", (unsigned long long)entity);
    else ApiLog(mod, "mover_closed_seats(%016llx): seats %08X closed to the switch-seat key", (unsigned long long)entity, seats);
    return !ok;
}
