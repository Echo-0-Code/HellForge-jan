/* SDK 89, get_ping: a Helldiver's newest ping. Every machine keeps its own ring of the markers players put into the world
 * (MarkerSystem), so this only reads it. Included by world_calls.c. */

#define PG_RING 128u
#define PG_NOT_ANSWERED 0x200u /* a flag: no squad member has answered this ping yet */
#define PG_ANSWER_AGE 8.0f     /* s: the first answer sets the age to minus this, so the ping shows longer */

typedef struct PgEntry
{
    uint32_t type;
    float position[3], life, age;
    uint32_t pinger, flags, unit;
    uint8_t look[0x34]; /* icon, text and colour */
} PgEntry;
typedef struct PgSystem { uint8_t shown, pad[7]; uint32_t oldest, end; PgEntry ring[PG_RING]; } PgSystem;
_Static_assert(sizeof(PgEntry) == 0x58 && offsetof(PgEntry, unit) == 0x20 && offsetof(PgSystem, ring) == 0x10, "the game's marker ring");

/* A Helldiver's ping on a unit or the ground: not on an item, no squad mark, no stratagem beacon. */
static int PgAims(uint32_t type) { return type <= 8 || (type >= 16 && type <= 18); }

/* Seconds since the ping, or since its first answer. */
static float PgSince(const PgEntry* e) { return e->flags & PG_NOT_ANSWERED ? e->age : e->age + PG_ANSWER_AGE; }

/* The player's newest ping that shows (0: anyone's), or NULL. The ring is in the order of the first pings. Only a unit pinged again after
 * its marker went breaks that: it keeps its place and starts at age 0. So an earlier entry is newer when its age is lower,
 * and an answered one's age says nothing about when it was pinged. */
static const PgEntry* PgNewest(const PgSystem* s, uint32_t player)
{
    const PgEntry* best = NULL;
    if (!s->shown || s->oldest >= PG_RING || s->end >= PG_RING) return NULL;
    for (uint32_t i = s->oldest; i != s->end; i = (i + 1) % PG_RING)
    {
        const PgEntry* e = &s->ring[i];
        if ((player && e->pinger != player) || !PgAims(e->type) || !(e->age < e->life)) continue;
        if (best == NULL || !(best->flags & PG_NOT_ANSWERED) || PgSince(best) >= PgSince(e)) best = e;
    }
    return best;
}

static int PgReviewed(void)
{
    static int state;
    if (state == 0)
    {
        state = PinMapped(SDK_PIN_MarkerRingAdd) && PinMapped(SDK_PIN_MarkerRingPinger) && PinMapped(SDK_PIN_MarkerRingAnswer) &&
            PinMapped(SDK_PIN_MarkerRingShown) ? 1 : -1;
        if (state < 0) Note("get_ping: no pings: the game's marker code is not the reviewed one");
    }
    return state > 0;
}

/* *ping but its size from an entry; the pinged unit's own place goes over the position after. */
static void PgTell(const PgEntry* e, uint32_t entity, HfPing* ping)
{
    ping->type = e->type;
    ping->entity = entity;
    memcpy(ping->position, e->position, sizeof ping->position);
    ping->age = PgSince(e);
    ping->seconds_left = e->life - e->age;
    if (ping->size >= sizeof *ping) ping->player = e->pinger;
}

static int ApiGetPing(HfMod* mod, uint32_t player, HfPing* ping)
{
    (void)mod;
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    uintptr_t system;
    uint32_t none, unit;
    PgSystem s;
    if (ping == NULL || ping->size < offsetof(HfPing, player) || !game || !PgReviewed()) return 1;
    if (!EvpPtr(game + SDK_GLOBAL_MarkerSystem, &system) || SafeRead(system, &s, sizeof s) || SafeRead(game + ABL_HANDLE_NONE, &none, 4)) return 1;
    const PgEntry* e = player != none ? PgNewest(&s, player) : NULL;
    if (e == NULL) return 1;
    const uint32_t entity = e->unit != none ? e->unit : 0;
    if (entity && !EvpEntityResource(game, entity, &unit)) return 1; /* the unit is gone: the game ends its marker next */
    PgTell(e, entity, ping);
    if (entity) EvpUnitPosition(unit, ping->position); /* unread: the place it was pinged at stays */
    return 0;
}
