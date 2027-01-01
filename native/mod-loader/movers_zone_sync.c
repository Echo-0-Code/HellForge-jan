/* Co-op for damage zones. The game takes a Helldiver's hit off the vehicle on the shooter's machine, and only the machine
 * that simulates the vehicle counts zone damage (ZnCount). So that machine tells the others which zones are broken, under
 * "@hellforge.zones": broken_scale and the zone behind a broken one then hold for everybody's shots, and a machine that
 * takes the vehicle over knows its damage. Included by movers_kit.c after ApiRepairZones. */

#define ZS_CHANNEL "@hellforge.zones" /* no mod can have it: mod ids start with a letter or digit */
#define ZS_VERSION 1u
#define ZS_CHECK_S 0.1f /* seconds between looks for a change */
#define ZS_AGAIN_S 1.0f /* seconds after which a vehicle that had a broken zone is told again: a lost message, a late joiner */
#define ZS_PER 64u      /* vehicles in one message */

typedef struct ZsHead { uint8_t version, count; uint16_t pad; } ZsHead;
typedef struct ZsWire { uint32_t network, broken; } ZsWire; /* broken: bit N: the mover's zone N + 1 */
typedef struct ZsInbox { uint64_t from; ZsWire w; } ZsInbox;
_Static_assert(sizeof(ZsHead) + ZS_PER * sizeof(ZsWire) <= HF_MESSAGE_MAX, "one message holds ZS_PER vehicles");
_Static_assert(MV_ZONE_SLOTS <= 32, "a bit for each zone");

static ZsInbox g_zsInbox[MV_UNITS];
static uint32_t g_zsInboxCount;
static SRWLOCK g_zsInboxLock = SRWLOCK_INIT;

static uint32_t ZsBroken(const MvUnit* m)
{
    uint32_t broken = 0;
    for (uint32_t s = 0; s < MV_ZONE_SLOTS; s++) if ((m->kitInit & KIT_ZONE_BIT(s)) && m->znHealth[s] == 0) broken |= 1u << s;
    return broken;
}

/* Whether this machine has the unit's broken zones to tell now; `w` gets them. */
static int ZsDue(MvUnit* m, ZsWire* w)
{
    if (!m->entity || ApiIsAuthority(&g_mvMod, m->entity) != 1) return 0;
    w->broken = ZsBroken(m);
    m->znToldAge += ZS_CHECK_S;
    if (w->broken == m->znTold && !(m->znEver && m->znToldAge >= ZS_AGAIN_S)) return 0;
    uint32_t unit = 0;
    w->network = WC_NO_NETWORK;
    if (!WcEntity(m->entity, &unit, &w->network) || w->network == WC_NO_NETWORK) return 0; /* no network id yet: asked again next time */
    m->znTold = w->broken;
    m->znToldAge = 0;
    m->znEver = 1;
    return 1;
}

/* Game thread, g_mvLock held: at most one message each ZS_CHECK_S, vehicles past ZS_PER in the next one. */
static void ZsSend(float dt)
{
    static float wait;
    static int next;
    if (g_kitZoneCount == 0 || (wait += dt) < ZS_CHECK_S || MvRole() == HF_SESSION_SOLO) return;
    wait = 0;
    struct { ZsHead head; ZsWire w[ZS_PER]; } msg = {{ZS_VERSION, 0, 0}, {{0}}};
    int k = 0;
    for (; k < MV_UNITS && msg.head.count < ZS_PER; k++)
        if (ZsDue(&g_mvUnits[(next + k) % MV_UNITS], &msg.w[msg.head.count])) msg.head.count++;
    next = (next + k) % MV_UNITS;
    if (msg.head.count == 0) return;
    const uint32_t bytes = (uint32_t)(sizeof msg.head + msg.head.count * sizeof(ZsWire));
    char hex[sizeof msg * 2 + 1], line[64 + sizeof hex];
    ChannelHex((const uint8_t*)&msg, bytes, hex);
    snprintf(line, sizeof line, "send\t%s\tall\t%s", ZS_CHANNEL, hex);
    LiveQueue(line);
}

/* The live pipe's thread: the newest word per sender's vehicle, kept for the next update. */
static void ZsReceive(uint64_t from, const uint8_t* data, uint32_t bytes)
{
    ZsHead head;
    if (bytes < sizeof head) return;
    memcpy(&head, data, sizeof head);
    if (head.version != ZS_VERSION || bytes != sizeof head + head.count * sizeof(ZsWire)) return;
    AcquireSRWLockExclusive(&g_zsInboxLock);
    for (uint32_t k = 0; k < head.count; k++)
    {
        ZsWire w;
        memcpy(&w, data + sizeof head + k * sizeof w, sizeof w);
        uint32_t i = 0;
        while (i < g_zsInboxCount && (g_zsInbox[i].from != from || g_zsInbox[i].w.network != w.network)) i++;
        if (i == g_zsInboxCount && g_zsInboxCount < MV_UNITS) g_zsInboxCount++;
        if (i < g_zsInboxCount) g_zsInbox[i] = (ZsInbox){from, w};
    }
    ReleaseSRWLockExclusive(&g_zsInboxLock);
}

/* The unit's zones as the machine that counts them has them: broken or whole. */
static void ZsApply(MvUnit* m, uint32_t broken)
{
    KitInit(m);
    if (ZsBroken(m) == broken) return;
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    for (LONG i = 0; i < g_kitZoneCount; i++)
    {
        const KitZone* z = &g_kitZones[i];
        if (z->def.entity != resource) continue;
        int32_t* hp = &m->znHealth[z->slot];
        if (broken >> z->slot & 1) *hp = 0;
        else if (*hp == 0) *hp = z->def.health;
    }
    ZnEffects(m);
}

/* Game thread, g_mvLock held. */
static void ZsTake(void)
{
    if (g_kitZoneCount == 0) return;
    ZsInbox in[MV_UNITS];
    AcquireSRWLockExclusive(&g_zsInboxLock);
    const uint32_t n = g_zsInboxCount;
    memcpy(in, g_zsInbox, sizeof in[0] * n);
    g_zsInboxCount = 0;
    ReleaseSRWLockExclusive(&g_zsInboxLock);
    for (uint32_t k = 0; k < n; k++)
    {
        MvUnit* m = MvUnitOf(ApiEntityOfNetwork(NULL, in[k].w.network));
        if (m == NULL) continue;
        if (PeerOwns(in[k].from, m->entity)) ZsApply(m, in[k].w.broken);
        else PeerRefused("zones", in[k].from, m->entity);
    }
}
