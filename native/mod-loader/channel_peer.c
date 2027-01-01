/* Who may say what on HellForge's own message lines ("@hellforge.*", channel.c ChannelOwn). The backend vouches for the
 * sender of a message (a player of this lobby), not for what it says: any player can send a line about any unit. So each
 * line asks here whether its sender has a say in the unit it names. A player's peer is their Steam id, in the game as in
 * the backend. Included by world_calls.c (WcEntity) before the lines' own files. Game thread. */

/* The engine's owner of a game object: GameSession C API game_object_owner (session vtable +0x178, helldivers2.exe+0x29AEA0),
 * game-code/NETWORK-MAP.md. It reads past its table for an id it does not have, so its walk is done here: the session's
 * object table, +0x648 entries of 0x248 bytes (+0x658 how many it holds, +0x65C its slots), each the id, +0x10 the owner's
 * peer, +0x240 the next of its chain. Variables so the fixture can stand in for the game's. */
#define PEER_OWNER_AT 0x29AEA0u
#define PEER_MANAGER 0x1A10278u      /* the network manager: +0xA8 the session, as netreap.c */
#define PEER_SESSION_VT 0x1675B70u
#define PEER_ENTRY 0x248u
#define PEER_END 0x7FFFFFFFu
#define PEER_EMPTY 0xFFFFFFFEu
#define PEER_CHAIN 4096u             /* no chain is longer than the objects one machine makes */
static const uint8_t kPeerOwnerPin[29] = {0x83, 0xB9, 0x58, 0x06, 0x00, 0x00, 0x00, 0x44, 0x8B, 0xCA, 0x4C, 0x8B, 0xD9, 0x41, 0xB8,
    0xFF, 0xFF, 0xFF, 0x7F, 0x74, 0x6A, 0x4D, 0x8B, 0x93, 0x48, 0x06, 0x00, 0x00, 0x33};
static int g_peerPin; /* 0 not looked at, 1 the reviewed code, -1 not */

/* The peer that owns a network id in this session object, or 0: none, or not readable. */
static uint64_t PeerOwnerIn(uintptr_t session, uint32_t network)
{
    uint32_t held = 0, slots = 0;
    uintptr_t table = 0;
    if (SafeRead(session + 0x658, &held, 4) || held == 0 || SafeRead(session + 0x65C, &slots, 4) || slots == 0 ||
        SafeRead(session + 0x648, &table, 8) || table == 0) return 0;
    uint32_t hash = network * 0x5BD1E995u;
    hash = ((hash >> 24) ^ hash) * 0x5BD1E995u;
    uint32_t at = hash % slots, next = 0, id = 0;
    for (uint32_t step = 0; step < PEER_CHAIN && at != PEER_END; step++, at = next)
    {
        const uintptr_t entry = table + (uintptr_t)at * PEER_ENTRY;
        uint64_t owner = 0;
        if (SafeRead(entry + 0x240, &next, 4) || next == PEER_EMPTY || SafeRead(entry, &id, 4)) return 0;
        if (id == network) return SafeRead(entry + 0x10, &owner, 8) ? 0 : owner;
    }
    return 0;
}

/* Whether the engine's code is the reviewed one; said once when not. */
static int PeerReviewed(uintptr_t exe)
{
    uint8_t code[sizeof kPeerOwnerPin];
    if (g_peerPin == 0 && exe != 0)
    {
        g_peerPin = !SafeRead(exe + PEER_OWNER_AT, code, sizeof code) && !memcmp(code, kPeerOwnerPin, sizeof code) ? 1 : -1;
        if (g_peerPin < 0) Note("co-op: the engine's owner lookup is not the reviewed one; only the host may tell about units of other players");
    }
    return g_peerPin > 0;
}

static uint64_t PeerOwnerOf(uint32_t network)
{
    const uintptr_t exe = ApiModuleBase("helldivers2.exe", NULL);
    uintptr_t manager = 0, session = 0, vtable = 0;
    if (!PeerReviewed(exe) || SafeRead(exe + PEER_MANAGER, &manager, 8) || manager == 0 || SafeRead(manager + 0xA8, &session, 8) ||
        session == 0 || SafeRead(session, &vtable, 8) || vtable != exe + PEER_SESSION_VT) return 0;
    return PeerOwnerIn(session, network);
}

#define PEER_HOST_AT 0xB3A8u /* LocalUser +0xB3A8 (hellforge_globals.h): the host's peer */
static int PeerIsHost(uint64_t from)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t user = 0;
    uint64_t host = 0;
    return from != 0 && game != 0 && !SafeRead(game + EVT_LOCAL_PEER, &user, 8) && user != 0 && !SafeRead(user + PEER_HOST_AT, &host, 8) && host == from;
}

/* A player's Helldiver, 0 none. */
static uint32_t PeerAvatar(uint64_t from)
{
    EvpPlayer players[EVT_MAX_PLAYERS];
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    const int n = from != 0 && game != 0 ? EvpPlayers(game, players) : 0;
    for (int i = 0; i < n; i++) if (players[i].peer == from) return players[i].avatar;
    return 0;
}

/* Whether the entity is another player's Helldiver than the sender's. */
static int PeerOthersAvatar(uint64_t from, uint32_t entity)
{
    EvpPlayer players[EVT_MAX_PLAYERS];
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    const int n = entity != 0 && game != 0 ? EvpPlayers(game, players) : 0;
    for (int i = 0; i < n; i++) if (players[i].avatar == entity) return players[i].peer != from;
    return 0;
}

/* Whether the sender's machine simulates the entity. The host's word counts for every unit but this machine's own: it
 * hands units over, and its machine may have let go of one a moment ago. */
static int PeerOwns(uint64_t from, uint32_t entity)
{
    uint32_t unit = 0, network = WC_NO_NETWORK;
    if (ApiIsAuthority(NULL, entity) != 0) return 0; /* this machine's own, or none */
    if (PeerIsHost(from)) return 1;
    return from != 0 && WcEntity(entity, &unit, &network) && network != WC_NO_NETWORK && PeerOwnerOf(network) == from;
}

static uint32_t KitSeatAt(uintptr_t game, uint32_t avatar, int settling, uint32_t* node); /* movers_kit.c */
static int KitSeatersReviewed(uintptr_t game);
#define PEER_NEAR 30.0f /* where the seat records are not the reviewed ones: the sender's Helldiver this near the vehicle */

/* Whether the sender's Helldiver sits in the vehicle. */
static int PeerSeated(uint64_t from, uint32_t entity)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    const uint32_t avatar = PeerAvatar(from);
    uint32_t node = 0, unit = 0, network = 0;
    float a[3], b[3];
    if (avatar == 0 || entity == 0) return 0;
    if (KitSeatersReviewed(game)) return KitSeatAt(game, avatar, 1, &node) == entity;
    if (!WcEntity(avatar, &unit, &network) || !EvpUnitPosition(unit, a) || !WcEntity(entity, &unit, &network) || !EvpUnitPosition(unit, b)) return 0;
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z < PEER_NEAR * PEER_NEAR;
}

/* One line in the log for each HellForge line that carried something its sender has no say in. */
static void PeerRefused(const char* line, uint64_t from, uint32_t entity)
{
    static const char* said[8];
    for (int i = 0; i < 8; i++)
    {
        if (said[i] == line) return;
        if (said[i] != NULL) continue;
        said[i] = line;
        Note("co-op: %s: player %016llx has no say in unit %u; such messages are not used", line, (unsigned long long)from, entity);
        return;
    }
}
