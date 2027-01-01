/* World calls (world_calls.c): the effects' table (kept through the first tick, found by owner, the one kept longest
 * stopped when it is full, forgotten with the game's state), another machine's effects on the wire and in the inbox,
 * find_enemies' refusals and order, and the Armory's selected item. No game is loaded here, so no effect plays: the
 * records are kept as a play keeps them. Included by stats_test.c. */

static void WcPut32(uint8_t* at, uint32_t value) { memcpy(at, &value, 4); }

static void WorldEffectsFixture(void)
{
    HfMod a = {0}, b = {0}; strcpy(a.id, "test.a"); strcpy(b.id, "test.b");
    uint32_t seen = g_wcStateSeen;
    DWORD thread = g_gameThread;
    LONG ticking = InterlockedExchange(&g_wcTicking, 1); /* the fixture runs the tick itself */
    g_gameThread = GetCurrentThreadId();
    memset(g_wcEffects, 0, sizeof g_wcEffects);

    /* an effect kept before the first tick stays: the play follows the game's state, so the tick finds nothing new */
    g_wcStateSeen = HF_STATE_MISSION;
    WcKeep(&a, (WcEffect){&a, 0, 0, 7, 100, 0});
    assert(g_wcStateSeen == HF_STATE_NONE && WcFind(&a, 0, 7) != NULL);
    WcTick(NULL, 0, NULL);
    assert(WcFind(&a, 0, 7) != NULL && WcFind(NULL, 0, 7) != NULL && WcFind(&b, 0, 7) == NULL && WcFind(&a, 5, 7) == NULL);

    /* only its mod stops it, once, on the game thread (stop_effect: 0 done, 1 refused) */
    assert(ApiStopEffect(&b, 7, HF_EFFECT_STOP) && ApiStopEffect(&a, 7, HF_EFFECT_DESTROY + 1));
    g_gameThread = GetCurrentThreadId() + 1;
    HfEffect effect = {sizeof effect};
    assert(ApiStopEffect(&a, 7, HF_EFFECT_STOP) && !ApiPlayEffect(&a, &effect));
    g_gameThread = GetCurrentThreadId();
    assert(!ApiStopEffect(&a, 7, HF_EFFECT_DESTROY) && ApiStopEffect(&a, 7, HF_EFFECT_STOP));
    effect.size = 0;
    assert(!ApiPlayEffect(&a, NULL) && !ApiPlayEffect(&a, &effect));

    /* a full table: a new effect takes the place of the one kept longest, also after a slot was used again */
    for (uint32_t i = 1; i <= WC_EFFECTS; i++) WcKeep(&a, (WcEffect){&a, 0, 0, i, 1000 + i, 0});
    assert(!ApiStopEffect(&a, 1, HF_EFFECT_STOP));
    WcKeep(&a, (WcEffect){&a, 0, 0, 300, 1300, 0}); /* the newest, in the first slot */
    WcKeep(&a, (WcEffect){&a, 0, 0, 301, 1301, 0});
    assert(WcFind(&a, 0, 2) == NULL && WcFind(&a, 0, 3) != NULL && WcFind(&a, 0, 300) != NULL && WcFind(&a, 0, 301) != NULL);

    /* another state: every effect is forgotten */
    g_wcStateSeen = HF_STATE_MISSION;
    WcTick(NULL, 0, NULL);
    assert(g_wcStateSeen == HF_STATE_NONE && WcFind(&a, 0, 3) == NULL && WcFind(&a, 0, 301) == NULL);

    /* the wire: another size or version is not read; a stop ends that machine's effect of the handle, no other's */
    WcWire wire = {WC_WIRE_VERSION, WC_OP_STOP, 0, 9, WC_NO_NETWORK, 0, HF_EFFECT_DESTROY, 0, {0}};
    assert(sizeof wire == 40);
    WcReceive(0x22, (const uint8_t*)&wire, sizeof wire - 1);
    wire.version++; WcReceive(0x22, (const uint8_t*)&wire, sizeof wire); wire.version--;
    assert(g_wcInboxCount == 0);
    WcKeep(NULL, (WcEffect){NULL, 0x22, 0, 9, 50, 0});
    WcKeep(NULL, (WcEffect){NULL, 0x33, 0, 9, 51, 0});
    WcReceive(0x22, (const uint8_t*)&wire, sizeof wire);
    wire.position[1] = NAN; WcReceive(0x22, (const uint8_t*)&wire, sizeof wire); /* no place at all, or past every map: not read */
    wire.position[1] = 1e9f; WcReceive(0x22, (const uint8_t*)&wire, sizeof wire);
    wire.position[1] = 0;
    assert(g_wcInboxCount == 1 && g_wcInbox[0].from == 0x22 && g_wcInbox[0].wire.handle == 9);
    WcTick(NULL, 0, NULL);
    assert(g_wcInboxCount == 0 && WcFind(NULL, 0x22, 9) == NULL && WcFind(NULL, 0x33, 9) != NULL);

    /* more messages than a frame's inbox holds: the rest is dropped and counted, and the tick empties both */
    for (int i = 0; i < WC_INBOX + 3; i++) WcReceive(0x33, (const uint8_t*)&wire, sizeof wire);
    assert(g_wcInboxCount == WC_INBOX && g_wcInboxDropped == 3);
    WcTick(NULL, 0, NULL);
    assert(g_wcInboxCount == 0 && g_wcInboxDropped == 0 && WcFind(NULL, 0x33, 9) == NULL);

    memset(g_wcEffects, 0, sizeof g_wcEffects);
    g_wcStateSeen = seen; g_gameThread = thread;
    InterlockedExchange(&g_wcTicking, ticking);
}

/* Who owns a network id (channel_peer.c): the engine's table walked as its own code does, and a broken one read safely. */
static void PeerOwnerFixture(void)
{
    enum { SLOTS = 8 };
    static uint8_t session[0x700], table[SLOTS * PEER_ENTRY];
    const uint64_t at = (uint64_t)(uintptr_t)table;
    const uint32_t slots = SLOTS, held = 2, empty = PEER_EMPTY, end = PEER_END;
    memcpy(session + 0x648, &at, 8); memcpy(session + 0x658, &held, 4); memcpy(session + 0x65C, &slots, 4);
    for (uint32_t i = 0; i < SLOTS; i++) memcpy(table + i * PEER_ENTRY + 0x240, &empty, 4);
    /* two ids of one slot: the second hangs on the first's chain */
    uint32_t ids[2] = {0}, found = 0, home = 0;
    for (uint32_t id = 0x1000; found < 2; id++)
    {
        uint32_t h = id * 0x5BD1E995u;
        h = ((h >> 24) ^ h) * 0x5BD1E995u;
        if (h % SLOTS == 3) ids[found++] = id;
        home = 3;
    }
    const uint32_t other = 6;
    const uint64_t a = 0x110000100000021ull, b = 0x110000100000022ull;
    memcpy(table + home * PEER_ENTRY, &ids[0], 4); memcpy(table + home * PEER_ENTRY + 0x10, &a, 8); memcpy(table + home * PEER_ENTRY + 0x240, &other, 4);
    memcpy(table + other * PEER_ENTRY, &ids[1], 4); memcpy(table + other * PEER_ENTRY + 0x10, &b, 8); memcpy(table + other * PEER_ENTRY + 0x240, &end, 4);
    assert(PeerOwnerIn((uintptr_t)session, ids[0]) == a && PeerOwnerIn((uintptr_t)session, ids[1]) == b);
    for (uint32_t id = 0; id < 0x8000; id++) if (id != ids[0] && id != ids[1]) assert(PeerOwnerIn((uintptr_t)session, id) == 0);
    memcpy(table + other * PEER_ENTRY + 0x240, &home, 4); /* a chain that runs in a ring ends */
    for (uint32_t id = 0; id < 0x8000; id++) if (id != ids[0] && id != ids[1]) assert(PeerOwnerIn((uintptr_t)session, id) == 0);
    const uint32_t outside = 0x7FFFFFF0u;
    memcpy(table + home * PEER_ENTRY + 0x240, &outside, 4);
    assert(PeerOwnerIn((uintptr_t)session, ids[1]) == 0);
    memset(session, 0, sizeof session);
    assert(PeerOwnerIn((uintptr_t)session, ids[0]) == 0 && PeerOwnerIn(0, ids[0]) == 0);
    /* nobody is host, owner or seated where the game is not the reviewed one; a network id has 15 bits */
    assert(!PeerOwns(a, 5) && !PeerSeated(a, 5) && !PeerIsHost(a) && PeerAvatar(a) == 0);
    assert(ApiEntityOfNetwork(NULL, 0x7FFF) == 0xFFFFFFFFu && ApiEntityOfNetwork(NULL, 0x8000) == 0xFFFFFFFFu && ApiEntityOfNetwork(NULL, 0xFFFFFFFFu) == 0xFFFFFFFFu);
}

static void WorldCallsFixture(void)
{
    WorldEffectsFixture();
    PeerOwnerFixture();

    /* find_enemies: refused without a centre, a radius or room; nothing outside a mission; nearest first */
    HfMod a = {0}; strcpy(a.id, "test.a");
    float centre[3] = {0};
    HfFoundEnemy found[3] = {0};
    assert(!ApiFindEnemies(&a, NULL, 10.0f, found, 3) && !ApiFindEnemies(&a, centre, 0.0f, found, 3) && !ApiFindEnemies(&a, centre, 10.0f, NULL, 3));
    assert(!ApiFindEnemies(&a, centre, 10.0f, found, 3));
    for (uint32_t i = 0; i < WC_FOUND_MAX * 2; i++) g_wcFound[i].distance = (float)(WC_FOUND_MAX * 2 - i); /* the nearest last */
    assert(WcKeepNearest(WC_FOUND_MAX * 2) == WC_FOUND_MAX && g_wcFound[0].distance == 1.0f && g_wcFound[WC_FOUND_MAX - 1].distance == (float)WC_FOUND_MAX);
    const float nowhere[3] = {0, NAN, 0}, past[3] = {0, 0, 1e30f};
    assert(WcOnMap(centre) && !WcOnMap(nowhere) && !WcOnMap(past));
    found[0].distance = 9.0f; found[1].distance = 2.5f; found[2].distance = 4.0f;
    found[0].entity = 1; found[1].entity = 2; found[2].entity = 3;
    qsort(found, 3, sizeof found[0], WcNearer);
    assert(found[0].entity == 2 && found[1].entity == 3 && found[2].entity == 1);

    /* the Armory's selection: three categories of 2, 3 and 4 items, the ids in one row */
    uint8_t* screen = calloc(1, WC_ARMORY_LIST + WC_LIST_IDS + 4 * WC_LIST_MAX);
    uintptr_t object[WC_ARMORY_SCREEN / 8 + 1] = {0};
    assert(screen != NULL && WcArmorySelected((uintptr_t)object) == 0); /* no screen */
    object[WC_ARMORY_SCREEN / 8] = (uintptr_t)screen;
    uint8_t* list = screen + WC_ARMORY_LIST;
    WcPut32(list + WC_LIST_CATEGORIES, 3);
    WcPut32(list + WC_LIST_COUNTS, 2); WcPut32(list + WC_LIST_COUNTS + 4, 3); WcPut32(list + WC_LIST_COUNTS + 8, 4);
    for (uint32_t i = 0; i < 9; i++) WcPut32(list + WC_LIST_IDS + 4 * i, 0x500 + i);
    WcPut32(list + WC_LIST_SELECTED, 1); WcPut32(list + WC_LIST_SELECTED + 4, 2);
    assert(WcArmorySelected((uintptr_t)object) == 0x504);
    WcPut32(list + WC_LIST_SELECTED, 0);
    assert(WcArmorySelected((uintptr_t)object) == 0x502);
    WcPut32(list + WC_LIST_SELECTED, 3); /* past the categories */
    assert(WcArmorySelected((uintptr_t)object) == 0);
    WcPut32(list + WC_LIST_SELECTED, 1); WcPut32(list + WC_LIST_SELECTED + 4, ~0u); /* nothing selected */
    assert(WcArmorySelected((uintptr_t)object) == 0);
    WcPut32(list + WC_LIST_SELECTED + 4, 2); WcPut32(list + WC_LIST_COUNTS, WC_LIST_MAX); /* a count past the ids */
    assert(WcArmorySelected((uintptr_t)object) == 0);
    free(screen);
    /* SDK 58: find_entities takes an SDK 27 HfFind (no resource, faction) and filters by type and faction mask */
    HfFind old = {offsetof(HfFind, resource), HF_FIND_HOSTILE, 0, 0, {0, 0, 0}, 10.0f};
    assert(!ApiFindEntities(&a, &old, found, 3)); /* accepted; no mission here, so none */
    HfFind fq = {sizeof fq, HF_FIND_HOSTILE | HF_FIND_NEUTRAL, 0, 0, {0, 0, 0}, 10.0f, 0, 0};
    assert(WcAdmits(&fq, HF_SIDE_HOSTILE, 7, 4) && WcAdmits(&fq, HF_SIDE_NEUTRAL, 7, 0) && !WcAdmits(&fq, HF_SIDE_FRIENDLY, 7, 1));
    fq.resource = 9;
    assert(!WcAdmits(&fq, HF_SIDE_HOSTILE, 7, 4) && WcAdmits(&fq, HF_SIDE_HOSTILE, 9, 4));
    fq.resource = 0; fq.faction = 4;
    assert(WcAdmits(&fq, HF_SIDE_HOSTILE, 7, 6) && !WcAdmits(&fq, HF_SIDE_HOSTILE, 7, 8) && !WcAdmits(&fq, HF_SIDE_NEUTRAL, 7, 0));
}

/* entity_unit: a live entity's unit on the game thread; 0 for none, for one without a unit and for a unit that is gone. */
static uint8_t g_euRecord[24];
static uint8_t* EuDescriptor(uint32_t entity) { return entity == 5 ? g_euRecord : NULL; }
static uint8_t EuAlive(uint32_t unit) { return unit == 77 ? 0xFF : 0; }
static void EntityUnitFixture(void)
{
    HfMod a = {0};
    const DWORD thread = g_gameThread;
    g_euDescriptor = EuDescriptor; g_euAlive = EuAlive;
    g_gameThread = GetCurrentThreadId();
    WcPut32(g_euRecord + 0xC, 77);
    assert(ApiEntityUnit(&a, 5) == 77 && !ApiEntityUnit(&a, 0) && !ApiEntityUnit(&a, 6));
    WcPut32(g_euRecord + 0xC, 78); assert(!ApiEntityUnit(&a, 5));
    WcPut32(g_euRecord + 0xC, 0xFFFFFFFFu); assert(!ApiEntityUnit(&a, 5));
    WcPut32(g_euRecord + 0xC, 77);
    g_gameThread = GetCurrentThreadId() + 1; assert(!ApiEntityUnit(&a, 5));
    g_gameThread = thread; g_euDescriptor = NULL; g_euAlive = NULL;
}

/* key_held: what is open over the game, and which keys count then. */
static void PlayerKeysFixture(void)
{
    HfMod a = {0};
    uint8_t* hud = calloc(1, PK_HUD_MAP + 1);
    uint8_t window[PK_WINDOW_CURSOR + 1] = {0};
    const LONG modal = InterlockedExchange(&g_overlayModalOpen, 0);
    assert(hud && PkOpenIn((uintptr_t)hud, (uintptr_t)window) == 0 && PkOpenIn(0, 0) == 0);
    hud[PK_HUD_CHAT] = 1; assert(PkOpenIn((uintptr_t)hud, (uintptr_t)window) == PK_CHAT);
    hud[PK_HUD_CHAT] = 7; hud[PK_HUD_MAP] = 1; assert(PkOpenIn((uintptr_t)hud, (uintptr_t)window) == PK_MAP);
    window[PK_WINDOW_CURSOR] = 1; assert(PkOpenIn((uintptr_t)hud, (uintptr_t)window) == (PK_MAP | PK_POINTER));
    g_overlayModalOpen = 1; assert(PkOpenIn(0, 0) == PK_SCREEN);
    g_overlayModalOpen = modal;
    free(hud);
    assert(PkCounts(HF_KEY_FREE, 0) && !PkCounts(HF_KEY_FREE, PK_MAP) && !PkCounts(HF_KEY_FREE, PK_POINTER));
    assert(PkCounts(HF_KEY_MAP, PK_MAP | PK_POINTER) && !PkCounts(HF_KEY_MAP, PK_CHAT) && !PkCounts(HF_KEY_MAP, PK_SCREEN));
    assert(PkCounts(HF_KEY_ANY, PK_CHAT | PK_SCREEN));
    assert(!ApiKeyHeld(&a, 0, HF_KEY_FREE) && !ApiKeyHeld(&a, 0x1FF, HF_KEY_FREE) && !ApiKeyHeld(&a, 'W', HF_KEY_ANY + 1));
}
