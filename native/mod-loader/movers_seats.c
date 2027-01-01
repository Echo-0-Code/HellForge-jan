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

static int KitSeatersReviewed(uintptr_t game); /* movers_kit.c */
static uint32_t KitSeatAt(uintptr_t game, uint32_t avatar, int settling, uint32_t* node);

/* How many players sit in the vehicle, or -1 when the game's seat records don't read. */
static int SeatsRiders(uint32_t entity)
{
    EvpPlayer players[EVT_MAX_PLAYERS];
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uint32_t node;
    int riders = 0;
    if (!game || !KitSeatersReviewed(game)) return -1;
    for (int i = EvpPlayers(game, players) - 1; i >= 0; i--) riders += players[i].avatar && KitSeatAt(game, players[i].avatar, 1, &node) == entity;
    return riders;
}

/* The free-seat mask the unit gets for the one the game has. A closed seat's bit reads the same with someone in it (one can
 * still climb in from outside), so seats open again only once the other taken seats account for every rider. */
static uint32_t SeatsMaskFor(MvUnit* m, uint32_t free, uint32_t closed, int riders)
{
    m->seatsSeen |= free;
    m->seatsShut |= free & closed;
    const uint32_t open = m->seatsShut & ~closed;
    int taken = 0;
    for (uint32_t left = m->seatsSeen & ~free & ~m->seatsShut; left; left &= left - 1) taken++;
    if (!open || riders < 0 || riders > taken) return free & ~closed;
    m->seatsShut &= closed;
    return (free & ~closed) | open;
}

static void SeatsClose(MvUnit* m)
{
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    LONG i = 0;
    while (i < g_seatsCount && g_seats[i].entity != resource) i++;
    const uint32_t closed = i < g_seatsCount ? g_seats[i].closed : 0;
    /* read once while it is new and empty, though no seat is closed yet: a seat taken before a mod closes another counts too */
    if (!(closed | m->seatsShut) && m->seatsSeen) return;
    uint32_t* mask = SeatsMask(m->entity), free = 0;
    if (mask == NULL || SafeRead((uintptr_t)mask, &free, 4)) return;
    const uint32_t now = SeatsMaskFor(m, free, closed, m->seatsShut & ~closed ? SeatsRiders(m->entity) : 0);
    if (now != free) *mask = now;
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
