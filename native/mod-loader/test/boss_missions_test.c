/* Boss missions (boss_missions.c) on a fake game.dll image: the mission goes into a free row and the Terminid
 * operations only, and a mod's unit takes the placed target's entry. Included by stats_test.c. */

#define BOSS_IMAGE 0x3800000u
#define BOSS_TITAN 0x9E2E17F2CCCCAFDDull
#define BOSS_OBJECTIVE_ENTITY kBossTemplates[0].objective
#define BOSS_TEMPLATE_ROW kBossTemplates[0].row
#define BOSS_TEMPLATE_ID kBossTemplates[0].id
static const BossMission kBossBug = {.copies = 0};

static uint8_t g_bossSettingsFake[0x1000];
static struct { uintptr_t manager; uint32_t record, count, unit, asked; int calls; } g_bossLinked;
static uint8_t* g_bossRecordsFake;

static void* BossSettingsFake(uint64_t entity) { return entity == BOSS_OBJECTIVE_ENTITY ? g_bossSettingsFake : NULL; }

static void BossLinkFake(uintptr_t manager, uint32_t record)
{
    const uint8_t* at = g_bossRecordsFake + record * BOSS_RECORD;
    g_bossLinked.manager = manager;
    g_bossLinked.record = record;
    memcpy(&g_bossLinked.count, at + 8, 4);
    memcpy(&g_bossLinked.unit, at + 0x10, 4);
    g_bossLinked.asked = at[0x1010];
    g_bossLinked.calls++;
}

/* mov rax, to; jmp rax */
static void BossJump(uint8_t* at, uintptr_t to)
{
    at[0] = 0x48; at[1] = 0xB8;
    memcpy(at + 2, &to, 8);
    at[10] = 0xFF; at[11] = 0xE0;
}

static uint8_t* BossRow(uintptr_t game, uint32_t row) { return (uint8_t*)(game + DIF_MISSIONS + (uintptr_t)row * DIF_MISSION_ROW); }

static void BossSetRow(uintptr_t game, uint32_t row, uint32_t id, uint8_t enabled, uint32_t faction)
{
    uint8_t* at = BossRow(game, row);
    memcpy(at, &id, 4);
    at[4] = enabled;
    memcpy(at + 8, &faction, 4);
}

static void BossFakeGame(uintptr_t game)
{
    BossSetRow(game, BOSS_TEMPLATE_ROW, BOSS_TEMPLATE_ID, 1, 2);
    uint8_t* template_ = BossRow(game, BOSS_TEMPLATE_ROW);
    const uint32_t range[2] = {4, 5}, entries[3][6] = {{0x9D3B0F6Cu, 0, 0, 0, 1, 2}, {111, 0, 0, 3, 1, 3}, {222, 0, 0, 2, 1, 3}};
    memcpy(template_ + 0xC, range, 8);
    template_[0x34] = 1;
    memcpy(template_ + 0x40, entries, sizeof entries);
    BossSetRow(game, 75, 0x7500u, 0, 2);
    BossSetRow(game, 76, 0x7600u, 0, 2);
    BossSetRow(game, 106, 0x10600u, 0, 2);
    BossSetRow(game, 10, 0x1000u, 1, 3);
    const uint32_t wide[2] = {3, 10};
    memcpy(BossRow(game, 76) + 0xC, wide, 8);
    /* operation 0 offers Terminids (and already lists row 75's mission), operation 1 does not */
    uint32_t* bugs = (uint32_t*)(game + DIF_OPERATIONS + 0x38);
    uint32_t* bots = (uint32_t*)(game + DIF_OPERATIONS + DIF_OPERATION_ROW + 0x38);
    bugs[0] = BOSS_TEMPLATE_ID;
    bugs[2] = 0x7500u; /* pairs of {id, weight} */
    bots[0] = 0x1000u;
}

static void BossInstallTest(uintptr_t game)
{
    BossMission b = {.mod = &g_mods[0], .name = 0xAAAA, .lowest = 8, .highest = 9, .side = 1, .weight = 2.0f, .enemies = 0.5f};
    BossInstall(game, &b);
    assert(b.state == 1 && b.row == 76 && b.id == 0x7600u);
    const uint8_t* row = BossRow(game, 76);
    uint32_t head[5], objectives[3][6], name;
    memcpy(head, row, sizeof head);
    memcpy(objectives, row + 0x40, sizeof objectives);
    memcpy(&name, row + 0x340, 4);
    assert(head[0] == 0x7600u && row[4] == 1 && head[3] == 8 && head[4] == 9 && name == 0xAAAA);
    assert(objectives[0][4] == 1 && objectives[0][5] == 1);                      /* one site */
    assert(objectives[1][0] == 222 && objectives[1][5] == 1 && objectives[2][0] == 0); /* one side objective, the major one */
    const uint32_t* bugs = (const uint32_t*)(game + DIF_OPERATIONS + 0x38);
    float weight;
    memcpy(&weight, &bugs[5], 4); /* {id, weight} pairs: the boss goes in the third */
    assert(bugs[4] == 0x7600u && weight == 2.0f);
    assert(((const uint32_t*)(game + DIF_OPERATIONS + DIF_OPERATION_ROW + 0x38))[2] == 0);
    uint32_t range[2];
    assert(MissionRange(game, 76, range) == 0 && range[0] == 3 && range[1] == 10); /* the check sees the game's own */
    BossMission second = {.mod = &g_mods[0], .name = 0xBBBB, .lowest = 6, .highest = 7, .weight = 1.0f};
    BossInstall(game, &second);
    assert(second.state == 1 && second.row == 106);
}

/* Every boss mission has a row of its own in the game's table. */
static void BossRowsTest(void)
{
    for (uint32_t i = 0; i < BOSS_MAX; i++)
    {
        assert(kBossRows[i] != 0 && kBossRows[i] < DIF_MISSION_ROWS);
        for (uint32_t k = 0; k < i; k++) assert(kBossRows[i] != kBossRows[k]);
    }
}

/* An Automaton one: into the operations whose first mission is theirs, the objective drawn at its difficulties too. */
static void BossFactionTest(uintptr_t game)
{
    const BossTemplate* bots = &kBossTemplates[1];
    BossSetRow(game, bots->row, bots->id, 1, 3);
    BossRow(game, bots->row)[0x34] = 1;
    uint8_t* objective = (uint8_t*)(game + DIF_OBJECTIVES + 43 * DIF_OBJECTIVE_ROW);
    uint32_t range[2] = {1, 2};
    memcpy(objective + BOSS_OBJECTIVE_UNIT, &bots->objective, 8);
    memcpy(objective + BOSS_ROW_LOWEST, range, 8);
    BossSetRow(game, 112, 0x11200u, 0, 2);
    BossMission b = {.mod = &g_mods[0], .name = 0xCCCC, .lowest = 7, .highest = 9, .weight = 1.0f, .copies = 1};
    BossInstall(game, &b);
    uint32_t faction;
    memcpy(&faction, BossRow(game, b.row) + 8, 4);
    memcpy(range, objective + BOSS_ROW_LOWEST, 8);
    assert(b.state == 1 && b.row == 112 && faction == 3 && range[0] == 1 && range[1] == 9);
    assert(((const uint32_t*)(game + DIF_OPERATIONS + 0x38))[8] == 0);
    assert(((const uint32_t*)(game + DIF_OPERATIONS + DIF_OPERATION_ROW + 0x38))[2] == 0x11200u);
    HfBossMission d = {.size = sizeof d, .faction = HF_BOSS_ILLUMINATE};
    assert(BossTemplateOf(&d) == 2);
    d.size = offsetof(HfBossMission, reserved); /* a mod built before the field */
    assert(BossTemplateOf(&d) == 0);
}

static void BossTakeTest(uintptr_t game)
{
    static uint8_t manager[0x100], records[2 * BOSS_RECORD];
    static uint64_t objective, other = 1;
    objective = BOSS_OBJECTIVE_ENTITY;
    static uintptr_t data[2];
    data[0] = (uintptr_t)&other;
    data[1] = (uintptr_t)&objective;
    g_bossRecordsFake = records;
    const uint32_t two = 2;
    const uintptr_t dataAt = (uintptr_t)data, recordsAt = (uintptr_t)records, managerAt = (uintptr_t)manager;
    memcpy(manager + 0x24, &two, 4);
    memcpy(manager + 0x50, &dataAt, 8);
    memcpy(manager + 0x60, &recordsAt, 8);
    memcpy((void*)(game + BOSS_OBJECTIVE_MANAGER), &managerAt, 8);
    uint8_t* at = records + BOSS_RECORD;
    uint32_t entries[2][4] = {{11, 8, (uint32_t)BOSS_TITAN, (uint32_t)(BOSS_TITAN >> 32)},
                              {12, 8, 0x77u, 0}}; /* of the objective's second target type */
    memcpy(at + 8, &two, 4);
    memcpy(at + 0x10, entries, sizeof entries);
    at[0x1010] = 1;
    const uint64_t titan = BOSS_TITAN;
    const uint64_t second = 0x77u;
    memcpy(g_bossSettingsFake + BOSS_TYPES, &titan, 8);
    memcpy(g_bossSettingsFake + BOSS_TYPES + 0x18, &second, 8);
    memset(&g_bossRun, 0, sizeof g_bossRun);
    assert(!BossTake(game, &kBossBug, 0));
    assert(BossTake(game, &kBossBug, 99));
    assert(g_bossLinked.calls == 1 && g_bossLinked.manager == managerAt && g_bossLinked.record == 1);
    assert(g_bossLinked.count == 1 && g_bossLinked.unit == 99 && g_bossLinked.asked == 0); /* asked for the boss alone */
    memcpy(entries, at + 0x10, sizeof entries);
    uint32_t count;
    memcpy(&count, at + 8, 4);
    assert(count == 2 && entries[0][0] == 99 && entries[0][1] == 8 && entries[1][0] == 12 && entries[1][1] == 9);
    assert(BossTake(game, &kBossBug, 100)); /* the boss spawned anew takes the same entry */
    memcpy(entries, at + 0x10, sizeof entries);
    assert(g_bossRun.entry == 0 && entries[0][0] == 100);
}

static uint8_t BossAliveFake(uint32_t unit) { return unit == 500; }

/* Groups: the first replaces the placed Titans and keeps the site's unit counting; the last drops it. */
static void BossGroupTest(uintptr_t game)
{
    static uint8_t manager[0x100], records[BOSS_RECORD], objective[0x20], places[BOSS_PLACE];
    static uintptr_t data[1];
    const uint64_t titan = BOSS_TITAN, resource = BOSS_OBJECTIVE_ENTITY;
    const uint32_t one = 1, site = 500;
    memcpy(objective, &resource, 8);
    memcpy(objective + 0xC, &site, 4);
    data[0] = (uintptr_t)objective;
    g_bossRecordsFake = records;
    const uintptr_t dataAt = (uintptr_t)data, recordsAt = (uintptr_t)records, placesAt = (uintptr_t)places, managerAt = (uintptr_t)manager;
    memcpy(manager + 0x24, &one, 4);
    memcpy(manager + 0x50, &dataAt, 8);
    memcpy(manager + 0x60, &recordsAt, 8);
    memcpy(manager + 0x68, &placesAt, 8);
    memcpy((void*)(game + BOSS_OBJECTIVE_MANAGER), &managerAt, 8);
    uint32_t entries[8][4] = {{11, 8, (uint32_t)BOSS_TITAN, (uint32_t)(BOSS_TITAN >> 32)}}, count;
    memcpy(records + 8, &one, 4);
    memcpy(records + 0x10, entries, 16);
    memcpy(g_bossSettingsFake + BOSS_TYPES, &titan, 8);
    memset(&g_bossRun, 0, sizeof g_bossRun);
    memset(&g_bossLinked, 0, sizeof g_bossLinked);
    g_bossUnitAlive = BossAliveFake;
    const uint32_t first[2] = {21, 22}, last[1] = {31};
    assert(!BossGroup(game, &kBossBug, first, 0, 0));
    assert(BossGroup(game, &kBossBug, first, 2, 1));
    memcpy(&count, records + 8, 4);
    memcpy(entries, records + 0x10, 16 * 3);
    assert(count == 3 && entries[0][0] == 21 && entries[1][0] == 22 && entries[1][1] == 8 && entries[2][0] == site && entries[2][1] == 0);
    assert(g_bossLinked.calls == 1 && g_bossLinked.count == 2 && g_bossLinked.unit == 21);
    entries[0][1] = 9; /* the first one has died */
    memcpy(records + 0x10, entries, 16);
    assert(BossGroup(game, &kBossBug, last, 1, 0));
    memcpy(&count, records + 8, 4);
    memcpy(entries, records + 0x10, 16 * 3);
    assert(count == 3 && entries[0][0] == 21 && entries[0][1] == 9 && entries[1][0] == 22 && entries[2][0] == 31 && entries[2][1] == 8);
    assert(g_bossLinked.count == 1 && g_bossLinked.unit == 31);
    const float spot[3] = {1.0f, 2.0f, 3.0f};
    assert(BossPin(game, &kBossBug, spot) && memcmp(places, spot, 12) == 0);
    g_bossUnitAlive = NULL;
}

static int g_bossWalked;

/* An objective whose targets are its own unit and another's, as the game's walk meets it. */
static int BossWalkFake(uintptr_t manager, uint32_t entity)
{
    g_bossWalked++;
    return entity == 7 ? 1 + BossWalkDetour(manager, 7) + BossWalkDetour(manager, 8) : 2;
}

static void BossWalkTest(void)
{
    g_bossWalk = BossWalkFake;
    assert(BossWalkDetour(0, 7) == 3 && g_bossWalked == 2); /* not into itself, still into the other */
    assert(BossWalkDetour(0, 7) == 3 && g_bossWalking == UINT32_MAX);
    g_bossWalk = NULL;
}

static void BossOfferedTest(uintptr_t game)
{
    BossMission b = {.mod = &g_mods[0], .state = 1, .row = 76};
    BossOffered(game, &b, 0);
    assert(b.hidden == 1 && BossRow(game, 76)[4] == 0);
    BossOffered(game, &b, 1);
    assert(b.hidden == 0 && BossRow(game, 76)[4] == 1);
}

static void BossScaledTest(void)
{
    float points = 600.0f, interval = 60.0f;
    uint32_t a, b;
    memcpy(&a, &points, 4);
    memcpy(&b, &interval, 4);
    a = BossScaled(0, a, 0.5f);
    b = BossScaled(2, b, 0.5f);
    memcpy(&points, &a, 4);
    memcpy(&interval, &b, 4);
    assert(points == 300.0f && interval == 120.0f && BossScaled(5, 41, 0.5f) == 21);
}

static void BossTextTest(uintptr_t game)
{
    const BossMission b = {.mod = &g_mods[0], .name = 0xAAAA};
    uint8_t* row = (uint8_t*)(game + DIF_OBJECTIVES + 11 * DIF_OBJECTIVE_ROW);
    const uint64_t titan = BOSS_OBJECTIVE_ENTITY;
    uint8_t* at[4] = {g_bossSettingsFake + BOSS_STAGE_TEXT, g_bossSettingsFake + BOSS_TITLE_TEXT, row + BOSS_ROW_TITLE, row + BOSS_ROW_NAME};
    uint32_t now;
    memcpy(row + BOSS_OBJECTIVE_UNIT, &titan, 8);
    for (uint32_t i = 0; i < 4; i++) { const uint32_t before = 0x1000 + i; memcpy(at[i], &before, 4); }
    BossApply(game, &b, 8);
    for (int i = 0; i < 4; i++) { memcpy(&now, at[i], 4); assert(now == 0xAAAA); } /* the mission's name, title and all */
    BossRestore();
    for (uint32_t i = 0; i < 4; i++) { memcpy(&now, at[i], 4); assert(now == 0x1000 + i); }
}

static void BossMissionsFixture(void)
{
    uint8_t* image = (uint8_t*)VirtualAlloc(NULL, BOSS_IMAGE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    assert(image != NULL);
    const uintptr_t game = (uintptr_t)image;
    BossJump(image + BOSS_SETTINGS, (uintptr_t)BossSettingsFake);
    BossJump(image + BOSS_LINK, (uintptr_t)BossLinkFake);
    BossFakeGame(game);
    memcpy((void*)(game + DIF_OBJECTIVES + 11 * DIF_OBJECTIVE_ROW + BOSS_OBJECTIVE_UNIT), &kBossTemplates[0].objective, 8);
    BossInstallTest(game);
    BossRowsTest();
    BossFactionTest(game);
    BossTakeTest(game);
    BossGroupTest(game);
    BossWalkTest();
    BossOfferedTest(game);
    BossScaledTest();
    BossTextTest(game);
    memset(g_bossRowRange, 0, sizeof g_bossRowRange);
    memset(&g_bossRun, 0, sizeof g_bossRun);
    VirtualFree(image, 0, MEM_RELEASE);
    printf("PASS Boss missions: a free row and the Terminid operations, and the boss takes the target's place\n");
}
