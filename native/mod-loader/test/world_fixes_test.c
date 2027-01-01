/* Rules, effects, pings, hits and boss missions that change hands or run out: what each keeps and what it lets go.
 * Included by stats_test.c. */

static void WorldRuleFixture(void)
{
    HfMod* const old = &g_mods[0];
    HfMod* const other = &g_mods[1];
    const LONG rules = g_aiRuleCount, fights = g_acDefCount;
    char id[sizeof other->id];
    snprintf(id, sizeof id, "%s", other->id);
    HfAiObey d = {.size = sizeof d, .entity = 0xA1, .range = 60, .follow_distance = 6, .hold_radius = 3};
    HfAiDrive fight = {.size = sizeof fight, .leash = 30, .owner = HF_OWNER_CALLER};
    assert(AiAddRule(old, &d) == NULL && AcSet(0xA1, &fight, 1) == NULL);
    assert(AiAddRule(other, &d) != NULL); /* another mod's */
    /* an order reaches it from its caller only */
    assert(AcHears(0xA1, 7, 7) && !AcHears(0xA1, 7, 8) && !AcHears(0xA1, 0, 0) && AcHears(0xA2, 0, 8));
    AiUnit* u = AiUnitOf(0x501, 1);
    u->mod = old; u->rule = (uint32_t)rules + 1;
    /* a live set-up's rule waits: refused it leaves nothing, accepted it moves in and keeps the unit */
    snprintf(other->id, sizeof other->id, "%s", old->id);
    g_liveSetup = other;
    d.range = 90; fight.leash = 40;
    assert(AiAddRule(other, &d) == NULL && AcSet(0xA1, &fight, 1) == NULL);
    assert(g_aiRules[rules].mod == old && g_aiRules[rules].def.range == 60 && AcDefFor(0xA1)->fight.leash == 30);
    AiModForget(other);
    assert(g_aiRules[rules].mod == old && g_aiRules[rules].nextMod == NULL && !AcDefFor(0xA1)->waits);
    assert(AiAddRule(other, &d) == NULL && AcSet(0xA1, &fight, 1) == NULL);
    g_liveSetup = NULL;
    AiModForget(old);
    assert(g_aiRules[rules].mod == other && g_aiRules[rules].def.range == 90 && AcDefFor(0xA1)->fight.leash == 40 && u->mod == other);
    /* taken out for good: no rule, no fight, no unit, and the places are free again */
    old->removing = 1;
    AiModForget(other);
    assert(AiUnitOf(0x501, 0) == NULL && AcDefFor(0xA1) == NULL && AiRuleSlot(0xA3) == rules);
    old->removing = 0;
    snprintf(other->id, sizeof other->id, "%s", id);
    g_aiRuleCount = rules; g_acDefCount = fights;
}

static void WorldOrderFixture(void)
{
    /* an order's distances are its own, and the next one has the rule's again */
    AiUnit* u = AiUnitOf(0x502, 1);
    const float at[3] = {4, 5, 6};
    memcpy(u->lastPos, at, 12);
    u->sent[0] = 900;
    AiSetOrder(u, HF_ORDER_GOTO, 0, (float[3]){50, 0, 0}, "the test");
    assert(u->sent[0] == 4 && u->goal[1] == 5 && u->follow == 6 && u->hold == 3);
    /* five metres on the straight way and the next snag is a first one; a detour's metres do not count */
    u->tries = 2;
    for (int i = 1; i <= 3; i++) AiHeadway(u, (float[3]){2.0f * (float)i, 0, 0}, 0);
    assert(u->tries == 0);
    u->tries = 2; u->detour = 1; AiHeadway(u, (float[3]){60, 0, 0}, 0);
    assert(u->tries == 2);
    memset(u, 0, sizeof *u);
    /* the lock is taken once a thread */
    const int first = AiEnter();
    assert(first && !AiEnter() && ApiAiState(&g_mods[0], 0x502, NULL) == HF_AI_IDLE);
    AiLeave(first);
    assert(g_aiHolder == 0);
    /* the wheel's lines: today's as before, an item by its id only as itself */
    g_aiInboxCount = 0;
    AiWire wire = {AI_WIRE_VERSION, HF_ORDER_HOLD, 0, 9, 0};
    AiReceive(1, (const uint8_t*)&wire, AI_WIRE_V1); assert(g_aiInboxCount == 1);
    wire = (AiWire){AI_WIRE_ITEM, HF_ORDER_OTHER, 0, 9, 0x1234};
    AiReceive(1, (const uint8_t*)&wire, sizeof wire); assert(g_aiInboxCount == 2 && g_aiInbox[1].item == 0x1234);
    wire.item = AI_COMMS_HOLD; AiReceive(1, (const uint8_t*)&wire, sizeof wire);
    wire.item = 0; AiReceive(1, (const uint8_t*)&wire, sizeof wire);
    wire = (AiWire){AI_WIRE_ITEM, HF_ORDER_HOLD, 0, 9, 5}; AiReceive(1, (const uint8_t*)&wire, sizeof wire);
    wire = (AiWire){AI_WIRE_VERSION, HF_ORDER_GOTO, 0, 9, 0}; AiReceive(1, (const uint8_t*)&wire, AI_WIRE_V1);
    assert(g_aiInboxCount == 2);
    g_aiInboxCount = 0;
}

static uint32_t g_wfFrom, g_wfTo, g_wfCalls;
static void WorldLevel(HfMod* mod, uint32_t effect, uint32_t entity, uint32_t from, uint32_t to, int remote, void* user)
{
    (void)mod; (void)effect; (void)entity; (void)remote; (void)user;
    g_wfFrom = from; g_wfTo = to; g_wfCalls++;
}

static void WorldStatusFixture(void)
{
    const HfEffectLevel level = {.enter = 10};
    assert(SeLeave(&level) == 10 && SeLeave(&(HfEffectLevel){.enter = 10, .leave = 4}) == 4);
    HfStatusEffect d = {.size = sizeof d, .name = "wf", .full = 20, .level_count = 1, .levels = {{.enter = 10, .leave = -1}}, .on_level = WorldLevel};
    assert(SeRefusal(&d) != NULL);
    d.levels[0].leave = 0; assert(SeRefusal(&d) == NULL);
    const LONG count = g_seCount;
    d.feed_count = 1; d.feeds[0] = (HfEffectFeed){HF_FEED_DAMAGE_KIND(2), 0, 0.5f};
    g_se[count] = (SeEffect){.mod = &g_mods[0], .def = d};
    g_seCount = count + 1;
    /* a hit of that kind feeds it, one of another kind does not */
    const uint32_t queued = g_seQueued, hit[3] = {0x77, 2, 5};
    uint8_t event[0x60] = {0};
    const int32_t amount = 40;
    memcpy(event, hit, sizeof hit); memcpy(event + 0x2C, &amount, 4);
    assert(SeWantsDamage());
    SeDamage(event);
    assert(g_seQueued == queued + 1 && g_seQueue[queued].status == HF_FEED_DAMAGE_KIND(2) && g_seQueue[queued].amount == 40);
    event[4] = 3; SeDamage(event);
    assert(g_seQueued == queued + 1);
    g_seQueued = queued;
    /* a feed that names the hit only as what it must arrive with still listens to hits */
    g_se[count].def.feeds[0] = (HfEffectFeed){1, HF_FEED_DAMAGE_KIND(2), 0.5f};
    assert(SeWantsDamage());
    /* a level from another machine scales the damage here too: this machine may be the shooter's */
    g_se[count].def.levels[0].damage_taken = 0.5f;
    const SeTarget theirs = {.entity = 0x77, .slots = {{.effect = (uint32_t)count + 1, .level = 1, .remote = 1}}};
    assert(SeDamageScale(&theirs) == 0.5f);
    /* an entity that goes ends its level; find_entities knows who has it */
    SeTarget* t = &g_seTargets[SE_TARGETS - 1];
    const SeTarget kept = *t;
    *t = (SeTarget){.entity = 0x77};
    t->slots[0].effect = (uint32_t)count + 1; t->slots[0].level = 1;
    uint32_t who[2];
    assert(SeHolders((uint32_t)count + 1, 0, who, 2) == 1 && who[0] == 0x77 && SeHolders((uint32_t)count + 1, 2, who, 2) == 0);
    SeEnd(t); SeEnd(t);
    assert(g_wfCalls == 1 && g_wfFrom == 1 && g_wfTo == 0);
    *t = kept;
    memset(&g_se[count], 0, sizeof g_se[count]);
    g_seCount = count;
}

static void WorldReadsFixture(void)
{
    /* anyone's newest ping */
    PtSpan(0, 2);
    PtAdd(0, 0, PT_ME, PT_NONE, 3.0f);
    PtAdd(1, 0, PT_FRIEND, PT_NONE, 1.0f);
    const PgEntry* e = PgNewest((const PgSystem*)g_ptRing, 0);
    assert(e != NULL && e->pinger == PT_FRIEND);
    /* an old hit with the same key and target is not this one */
    uint8_t event[0x60] = {0};
    const uint32_t key = 0xC0FFEE, target = 0x66;
    memcpy(event, &target, 4); memcpy(event + 0x20, &key, 4);
    DapHit* h = &g_dapHits[g_dapNext++ % DAP_HITS];
    *h = (DapHit){.key = key, .target = target, .penetration = 4, .used = 1, .raw = 80, .share = 0.65f, .bullet = 1, .at = GetTickCount64()};
    HfHitInfo info = {.size = sizeof info};
    const DWORD thread = g_gameThread;
    g_gameThread = GetCurrentThreadId();
    g_dapEvent = event;
    assert(ApiDamageHit(&g_mods[0], &info) == 1 && info.penetration == 4 && info.damage == 80 && info.bullet == 1);
    h->at -= DAP_KEEP_MS;
    assert(ApiDamageHit(&g_mods[0], &info) == 0 && ApiDamagePenetration(&g_mods[0]) == HF_PENETRATION_UNKNOWN);
    g_dapEvent = NULL;
    g_gameThread = thread;
    h->used = 0;
}

/* A mission's level shape set in a live update: the running version's stays until that one is out; a refused one drops. */
static void WorldShape(HfMod* old, HfMod* newer)
{
    const HfLevelShape first = {.size = 1}, second = {.size = 2};
    HfLevelShape now = {0}, wait = {0};
    HfMod *nowMod = NULL, *waitMod = NULL;
    LsSet(old, &first, &now, &nowMod, &wait, &waitMod);
    LsSet(newer, &second, &now, &nowMod, &wait, &waitMod);
    assert(nowMod == old && now.size == 1 && waitMod == newer);
    LsDrop(newer, &now, &nowMod, &wait, &waitMod);
    assert(nowMod == old && waitMod == NULL);
    LsSet(newer, &second, &now, &nowMod, &wait, &waitMod);
    LsDrop(old, &now, &nowMod, &wait, &waitMod);
    assert(nowMod == newer && now.size == 2 && waitMod == NULL);
}

static void WorldBossFixture(void)
{
    HfMod* const old = &g_mods[0];
    const LONG count = g_bossCount;
    const BossMission kept = g_bosses[count];
    HfBossMission d = {.size = sizeof d, .name = "World fixture", .lowest = 1, .highest = 5, .weight = 1};
    const uint32_t handle = ApiAddBossMission(old, &d);
    assert(handle == (uint32_t)count + 1 && ApiAddBossMission(old, &d) == 0); /* one of a name */
    g_bosses[count].row = 75; g_bosses[count].id = 0x99; g_bosses[count].state = 1;
    /* taken out and back: the same slot, row and id, written again by the tick */
    BossForget(old);
    assert(g_bosses[count].mod == NULL && !BossMissionOf(old, handle));
    d.highest = 9;
    assert(ApiAddBossMission(old, &d) == handle && g_bossCount == count + 1);
    assert(g_bosses[count].row == 75 && g_bosses[count].id == 0x99 && g_bosses[count].state == 0 && g_bosses[count].highest == 9);
    /* another faction's: a row of its own, since the old faction's operations list the first one */
    BossForget(old);
    d.faction = HF_BOSS_AUTOMATONS;
    assert(ApiAddBossMission(old, &d) == handle && g_bosses[count].row == 0 && g_bosses[count].id == 0 && g_bosses[count].state == 0);
    /* a live update's mission waits, and its boss_mission_offer with it */
    HfMod* const newer = &g_mods[1];
    char id[sizeof newer->id];
    memcpy(id, newer->id, sizeof id);
    strcpy(newer->id, old->id);
    const DWORD thread = g_gameThread;
    g_gameThread = GetCurrentThreadId();
    g_liveSetup = newer;
    assert(ApiAddBossMission(newer, &d) == handle && g_bosses[count].mod == old && ApiBossMissionOffer(newer, handle, 0) == 1);
    assert(!g_bosses[count].hidden && g_bosses[count].next->hidden);
    WorldShape(old, newer);
    g_liveSetup = NULL;
    g_gameThread = thread;
    BossForget(old);
    assert(g_bosses[count].mod == newer && g_bosses[count].hidden);
    memcpy(newer->id, id, sizeof id);
    g_bosses[count] = kept;
    g_bossCount = count;
}

static void WorldFixesFixture(void)
{
    WorldRuleFixture();
    WorldOrderFixture();
    WorldStatusFixture();
    WorldReadsFixture();
    WorldBossFixture();
}
