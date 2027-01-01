/* SDK 117, boss missions (docs/modding/boss-missions.md): a mission whose one objective is one large enemy of
 * a mod's. Included by hellforge_modloader.c after world_calls.c (WcGameThread, actions.c's ActPins).
 * A boss mission is a copy of one of the game's Eliminate missions, by faction, in a mission row the game leaves
 * disabled, so the game places the site and completes it itself. The mod only swaps its unit in for the target. */

#define BOSS_MAX 16u /* an operation lists 32 missions; the fullest Terminid one has 19 of the game's, so it takes 13 */
#define BOSS_GROUP 64u /* most targets one boss_mission_group call names */
#define BOSS_OBJECTIVE_MANAGER 0x3326DA0u
#define BOSS_RECORD 0x1078u
#define BOSS_PLACE 100u /* the objective's map pin, at the manager's +0x68: its position first */
#define BOSS_ENTRIES 256u
#define BOSS_TYPES 0x998u      /* in the objective's settings: 8 target types of 0x18, the resource first */
#define BOSS_STAGE_TEXT 0x118u /* in the objective's settings: the first stage's line in the objective list */
#define BOSS_TITLE_TEXT 0xA6Cu /* in the objective's settings: the list's line in its other state */
#define BOSS_OBJECTIVE_UNIT 0x18u  /* in the objective's table row (difficulty.c's DIF_OBJECTIVES): its entity */
#define BOSS_ROW_TITLE 0x34u       /* there too: the title over the objective list */
#define BOSS_ROW_NAME 0x38u        /* and its name on the map and in the mission's summary */
#define BOSS_ROW_LOWEST 0x24u      /* and the difficulties the game draws it at, lowest and highest (0 any) */
#define BOSS_LINK 0x5D2550u
#define BOSS_SETTINGS 0x4FA880u
#define BOSS_ENTITY_OF 0xFD9980u
#define BOSS_UNIT_OF 0xFD98C0u
#define BOSS_NO_ENTITY 0x348456Cu
#define BOSS_WALK 0x5DDC70u /* counts over an objective's targets: (manager, objective entity) */

/* The Eliminate mission a boss mission copies, one a faction (the game's numbers): its row in the mission table
 * (difficulty.c's DIF_MISSIONS), its id and its objective. Their objectives differ only in targets and texts; the
 * Automaton Hulk mission is no use, as its objective also waits for a stratagem. */
typedef struct BossTemplate { uint32_t faction, row, id; uint64_t objective; } BossTemplate;
static const BossTemplate kBossTemplates[] = {
    {2, 72, 0x81B2E179u, 0x6403797EB4E18638ull},  /* Bile Titan */
    {3, 25, 0x4D2698EAu, 0xF0C9B2D04A4A3E68ull},  /* Devastators */
    {4, 132, 0xD37E8405u, 0x52B7F9E280503F1Dull}, /* Harvester */
};
#define BOSS_TEMPLATES (sizeof kBossTemplates / sizeof kBossTemplates[0])

/* Disabled rows no operation lists, in the order they are taken: the Terminid ones, then Automaton and Illuminate ones
 * (the whole row is written over, only its id stays). */
static const uint8_t kBossRows[BOSS_MAX] = {75, 76, 106, 112, 70, 73, 2, 9, 11, 19, 117, 121, 13, 20, 124, 126};

static const ActPin kBossPins[] = {
    {0, BOSS_LINK, "4055415541574883ec60488b41504c8be9448bc2"},
    {0, BOSS_WALK, "405741554881ec98000000488b058ee305024833c4"},
    {0, BOSS_SETTINGS, "4885c97471488b050c17f702448bc14c8b905827f100"},
    {0, BOSS_ENTITY_OF, "4883ec084c8bc985d275108b05dbab4a02"},
    {0, BOSS_UNIT_OF, "4053488b1dcf2649024533c93b159aac4a024c8bd1"}};

typedef struct BossMission
{
    const HfMod* mod;    /* NULL: taken out, its row kept for the same mod and name */
    char owner[64], title[96];
    struct BossMission* next; /* a live set-up's, until the version before is taken out */
    uint32_t name, briefing, lowest, highest, side;
    uint32_t copies; /* its place in kBossTemplates */
    float weight, enemies;
    uint32_t row, id;
    int state; /* 0 waiting, 1 in the game, -1 refused */
    int hidden; /* boss_mission_offer: the operations do not offer it */
} BossMission;
static BossMission g_bosses[BOSS_MAX];
static volatile LONG g_bossCount;
static int g_bossPins; /* 0 not checked, 1 as reviewed, -1 not */
/* The taken target in the running mission, and what is changed while it runs. */
static struct { uintptr_t level; uint32_t record, entry; int taken, grouped, full; } g_bossRun;
static uint8_t (*g_bossUnitAlive)(uint32_t unit);
#define BOSS_TEXTS 4
static struct { uintptr_t row; uint32_t before[8], after[8]; uintptr_t text[BOSS_TEXTS]; uint32_t textBefore[BOSS_TEXTS]; } g_bossApplied;
static const uint16_t kBossSettings[8] = {0xE4, 0xE8, 0x2A0, 0x2A4, 0x2A8, 0x2AC, 0x2B0, 0x2B4}; /* budgets, patrol intervals, caps */

/* The walk goes into a target that is an objective itself. The site's unit, held as a target while groups are to come
 * (BossGroup), is its own objective's: unguarded, the walk calls itself until the stack is gone and the game exits. */
typedef int (*BossWalkFn)(uintptr_t manager, uint32_t entity);
static BossWalkFn g_bossWalk;
static _Thread_local uint32_t g_bossWalking = UINT32_MAX; /* the objective being walked */

static int BossWalkDetour(uintptr_t manager, uint32_t entity)
{
    const uint32_t outer = g_bossWalking;
    if (entity == outer) return 0;
    g_bossWalking = entity;
    const int counted = g_bossWalk(manager, entity);
    g_bossWalking = outer;
    return counted;
}

/* 1 once the guard is live: the site's unit must not be a target without it. Flushed here, as a queued hook goes live
 * only later and the walk can run before that. */
static int BossWalkGuarded(uintptr_t game)
{
    if (g_bossWalk != NULL) return 1;
    if (LoaderHook("the objective's target walk", game + BOSS_WALK, (void*)BossWalkDetour, (void**)&g_bossWalk) != 0) return 0;
    HooksFlush("boss mission guard");
    return 1;
}

/* The game's image once the functions are proven; 0 otherwise. */
static uintptr_t BossGame(void)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    if (!game || strcmp(g_build, "25480438")) return 0;
    if (g_bossPins == 0) g_bossPins = ActPins(game, kBossPins, sizeof kBossPins / sizeof kBossPins[0]) ? 1 : -1;
    return g_bossPins > 0 ? game : 0;
}

static void BossOffered(uintptr_t game, BossMission* b, int offered);

/* A slot taken by the same mod's mission again: the tick writes it over the old one's row, which keeps its id. One that
 * copies another faction's mission gets a new row: the old faction's operations list the old one, which is turned off. */
static void BossRenew(BossMission* b, const BossMission* fresh)
{
    BossMission renewed = *fresh;
    if (renewed.copies == b->copies) { renewed.row = b->row; renewed.id = b->id; }
    else BossOffered(BossGame(), b, 0);
    *b = renewed;
}

/* The slot of the mod's mission of that name, a new one's when it has none. */
static LONG BossSlot(const HfMod* mod, const char* name)
{
    LONG at = 0;
    while (at < g_bossCount && (strcmp(g_bosses[at].owner, mod->id) || strncmp(g_bosses[at].title, name, sizeof g_bosses[0].title - 1))) at++;
    return at;
}

/* Into its slot, or kept there until the version before is taken out. 0 out of memory. */
static int BossKeep(LONG at, const BossMission* b, int waits)
{
    if (at == g_bossCount) { g_bosses[at] = *b; InterlockedIncrement(&g_bossCount); return 1; }
    BossMission* old = &g_bosses[at];
    if (!waits) { BossRenew(old, b); return 1; }
    BossMission* next = (BossMission*)SlotKeep(old->next, b, sizeof *b);
    if (next != NULL) old->next = next;
    return next != NULL;
}

/* The place in kBossTemplates of a definition's faction (0, or a definition from before the field: Terminids);
 * BOSS_TEMPLATES when the game has no mission to copy for it. */
static uint32_t BossTemplateOf(const HfBossMission* def)
{
    uint32_t faction = def->size >= offsetof(HfBossMission, faction) + sizeof def->faction ? def->faction : 0, at = 0;
    if (faction == 0) faction = HF_BOSS_TERMINIDS;
    while (at < BOSS_TEMPLATES && kBossTemplates[at].faction != faction) at++;
    return at;
}

/* What is wrong with a definition of the right size; NULL nothing. */
static const char* BossDefRefused(const HfBossMission* def)
{
    if (def->lowest < 1 || def->highest > DIF_VANILLA || def->lowest > def->highest) return "difficulties are 1 to 10, the lowest first";
    if (!(def->weight > 0.0f && def->weight <= 100.0f)) return "the weight is above 0, to 100";
    if (!(def->enemies >= 0.0f && def->enemies <= 1.0f)) return "enemies is 0 to 1";
    if (def->side_objectives > 31) return "at most 31 side objectives";
    return BossTemplateOf(def) < BOSS_TEMPLATES ? NULL : "the faction is an HF_BOSS_ value";
}

static uint32_t ApiAddBossMission(HfMod* mod, const HfBossMission* def)
{
    if (mod == NULL || def == NULL || def->size < offsetof(HfBossMission, reserved) || def->name == NULL || def->name[0] == 0)
    { ApiLog(mod, "add_boss_mission: refused: it needs an HfBossMission with its size and a name"); return 0; }
    const char* why = BossDefRefused(def);
    if (why != NULL) { ApiLog(mod, "add_boss_mission(%s): refused: %s", def->name, why); return 0; }
    const LONG count = BossSlot(mod, def->name);
    const HfMod* holder = count < g_bossCount ? g_bosses[count].mod : NULL;
    const int waits = SlotWaits(holder, mod);
    if (holder != NULL && !waits && !ModGone(holder)) { ApiLog(mod, "add_boss_mission(%s): refused: the mod has one of that name", def->name); return 0; }
    if (count >= (LONG)BOSS_MAX) { ApiLog(mod, "add_boss_mission(%s): refused: no room for another", def->name); return 0; }
    char key[32];
    BossMission b = {.mod = mod, .lowest = def->lowest, .highest = def->highest, .side = def->side_objectives, .copies = BossTemplateOf(def),
                     .weight = def->weight, .enemies = def->enemies};
    snprintf(key, sizeof key, "boss-%ld-name", count);
    b.name = ApiAddText(mod, key, def->name);
    if (!b.name) return 0;
    if (def->briefing != NULL && def->briefing[0])
    {
        snprintf(key, sizeof key, "boss-%ld-briefing", count);
        b.briefing = ApiAddText(mod, key, def->briefing);
    }
    snprintf(b.owner, sizeof b.owner, "%s", mod->id);
    snprintf(b.title, sizeof b.title, "%s", def->name);
    return BossKeep(count, &b, waits) ? (uint32_t)count + 1 : 0;
}

/* A mod taken out (live_code.c, on the game thread): its missions are its new version's, or are offered no more. */
static void BossForget(const HfMod* mod)
{
    for (LONG i = 0; i < g_bossCount; i++)
    {
        BossMission* b = &g_bosses[i];
        BossMission* next = b->next;
        if (next != NULL && next->mod == mod) { free(next); b->next = next = NULL; }
        if (b->mod != mod) continue;
        b->next = NULL;
        if (next != NULL) BossRenew(b, next);
        else { BossOffered(BossGame(), b, 0); b->mod = NULL; }
        free(next);
    }
}

static int BossListed(uintptr_t game, uint32_t id)
{
    for (uint32_t o = 0; o < DIF_OPERATION_ROWS; o++)
        for (uint32_t k = 0; k < 32; k++)
        {
            uint32_t listed = 0;
            if (!SafeRead(game + DIF_OPERATIONS + o * DIF_OPERATION_ROW + 0x38 + 8 * k, &listed, 4) && listed == id) return 1;
        }
    return 0;
}

/* The side objectives: at most `side` kinds, the major ones first, one of each, packed after the primary. */
static void BossEntries(uint8_t* row, uint32_t side)
{
    uint32_t entries[32][6], kept[32][6], n = 1;
    memcpy(entries, row + 0x40, sizeof entries);
    memset(kept, 0, sizeof kept);
    memcpy(kept[0], entries[0], sizeof kept[0]);
    kept[0][4] = kept[0][5] = 1; /* one site */
    for (uint32_t cls = 2; cls <= 3; cls++)
        for (uint32_t k = 1; k < 32 && n <= side && n < 32; k++)
        {
            if (entries[k][0] == 0 || entries[k][3] != cls) continue;
            memcpy(kept[n], entries[k], sizeof kept[n]);
            kept[n++][5] = 1;
        }
    memcpy(row + 0x40, kept, sizeof kept);
}

/* The copy of the game's mission goes in a free disabled row: its index, or 0. A mission row is +0 id, +4 enabled,
 * +8 faction, +0xC/+0x10 difficulties, +0x34 kind (1 main), +0x40 objectives, +0x340/+0x344 name and briefing. */
static uint32_t BossFreeRow(uintptr_t game, uint32_t* id)
{
    for (uint32_t i = 0; i < BOSS_MAX; i++)
    {
        uint8_t first[5];
        if (g_bossRowRange[kBossRows[i]][0] || SafeRead(game + DIF_MISSIONS + kBossRows[i] * DIF_MISSION_ROW, first, sizeof first) || first[4]) continue;
        memcpy(id, first, 4);
        if (*id && !BossListed(game, *id)) return kBossRows[i];
    }
    return 0;
}

static const char* BossCopy(uintptr_t game, const BossMission* b, uint32_t* high, uint32_t* at, uint32_t* id)
{
    static uint8_t row[DIF_MISSION_ROW];
    const BossTemplate* from = &kBossTemplates[b->copies];
    uint32_t head[3];
    if (SafeRead(game + DIF_MISSIONS + from->row * DIF_MISSION_ROW, row, DIF_MISSION_ROW)) return "the missions are unreadable";
    memcpy(head, row, sizeof head);
    if (head[0] != from->id || head[2] != from->faction || row[0x34] != 1) return "the mission it copies is not the reviewed one";
    const int again = *at != 0; /* its own row, written once before */
    if (!again) *at = BossFreeRow(game, id);
    if (!*at) return "no mission row is free";
    const uintptr_t to = game + DIF_MISSIONS + (uintptr_t)*at * DIF_MISSION_ROW;
    if (!again && SafeRead(to + 0xC, g_bossRowRange[*at], 8)) return "the missions are unreadable";
    if (*high == DIF_VANILLA && g_difficultyAdded && g_difficultyState == 1) *high = DIF_VANILLA + 1; /* as the game's own rows are widened */
    memcpy(row, id, 4);
    row[4] = b->hidden ? 0 : 1;
    memcpy(row + 0xC, &b->lowest, 4);
    memcpy(row + 0x10, high, 4);
    memcpy(row + 0x340, &b->name, 4);
    if (b->briefing) memcpy(row + 0x344, &b->briefing, 4);
    BossEntries(row, b->side);
    return ApiWrite(to, row, DIF_MISSION_ROW) ? "the mission could not be written" : NULL;
}

static uint32_t BossFaction(uintptr_t game, uint32_t mission)
{
    for (uint32_t r = 0; r < DIF_MISSION_ROWS; r++)
    {
        uint32_t id = 0, faction = 0;
        if (SafeRead(game + DIF_MISSIONS + r * DIF_MISSION_ROW, &id, 4) || id != mission) continue;
        SafeRead(game + DIF_MISSIONS + r * DIF_MISSION_ROW + 8, &faction, 4);
        return faction;
    }
    return 0;
}

/* Into its own or the first empty place of an operation's 32 {mission id, f32 weight} at +0x38. 1 written. */
static int BossOffer(uintptr_t operation, uint32_t id, float weight)
{
    for (uint32_t k = 0; k < 32; k++)
    {
        uint32_t listed = 0, entry[2] = {id, 0};
        if (SafeRead(operation + 0x38 + 8 * k, &listed, 4)) return 0;
        if (listed && listed != id) continue;
        memcpy(&entry[1], &weight, 4);
        return !ApiWrite(operation + 0x38 + 8 * k, entry, sizeof entry);
    }
    return 0;
}

static uintptr_t BossSettings(uintptr_t game, const BossMission* b)
{
    return (uintptr_t)((void* (*)(uint64_t))(game + BOSS_SETTINGS))(kBossTemplates[b->copies].objective);
}

/* The table row of the objective, found by its entity as the game finds it; 0 none. */
static uintptr_t BossObjectiveRow(uintptr_t game, const BossMission* b)
{
    for (uint32_t i = 0; i < DIF_OBJECTIVE_ROWS; i++)
    {
        const uintptr_t row = game + DIF_OBJECTIVES + (uintptr_t)i * DIF_OBJECTIVE_ROW;
        uint64_t entity = 0;
        if (!SafeRead(row + BOSS_OBJECTIVE_UNIT, &entity, 8) && entity == kBossTemplates[b->copies].objective) return row;
    }
    return 0;
}

/* The game leaves an objective out of a mission above or below the difficulties in the objective's own row, a primary
 * one too. The Devastators' ends at 2. */
static int BossWiden(uintptr_t game, const BossMission* b, uint32_t high)
{
    const uintptr_t row = BossObjectiveRow(game, b);
    uint32_t range[2];
    if (!row || SafeRead(row + BOSS_ROW_LOWEST, range, sizeof range)) return 0;
    const int low = range[0] > b->lowest, over = range[1] != 0 && range[1] < high;
    if (low) range[0] = b->lowest;
    if (over) range[1] = high;
    return (!low && !over) || !ApiWrite(row + BOSS_ROW_LOWEST, range, sizeof range);
}

/* Into a free row, and into every operation whose first mission is one of the same faction. */
static void BossInstall(uintptr_t game, BossMission* b)
{
    uint32_t high = b->highest, row = b->row, id = b->id, operations = 0;
    b->state = -1;
    const char* why = BossCopy(game, b, &high, &row, &id);
    if (why == NULL && !BossWiden(game, b, high)) why = "the objective's difficulties are unreadable";
    if (why != NULL) { ApiLog((HfMod*)b->mod, "add_boss_mission: not added: %s", why); return; }
    for (uint32_t o = 0; o < DIF_OPERATION_ROWS; o++)
    {
        const uintptr_t at = game + DIF_OPERATIONS + o * DIF_OPERATION_ROW;
        uint32_t first = 0;
        if (!SafeRead(at + 0x38, &first, 4) && BossFaction(game, first) == kBossTemplates[b->copies].faction) operations += BossOffer(at, id, b->weight);
    }
    b->row = row;
    b->id = id;
    b->state = 1;
    ApiLog((HfMod*)b->mod, "add_boss_mission: mission %08x (row %u) at difficulty %u to %u, in %u operations", id, row, b->lowest, high, operations);
}

/* The level and difficulty of the mission set up now, and its boss mission; NULL when it is none. */
static BossMission* BossCurrent(uintptr_t game, uintptr_t* levelOut, uint32_t* difficulty)
{
    uintptr_t world, level;
    uint16_t index;
    uint8_t d;
    if (!EvpPtr(game + DIF_WORLD, &world) || !EvpPtr(world + 0xAE288, &level) || SafeRead(level + 0x10A, &index, 2) ||
        SafeRead(level + 0xF9, &d, 1) || d == 0 || d > DIF_VANILLA + 1) return NULL;
    *levelOut = level;
    *difficulty = d;
    for (LONG i = 0; i < g_bossCount; i++)
        if (g_bosses[i].state == 1 && g_bosses[i].mod != NULL && g_bosses[i].row == index) return &g_bosses[i];
    return NULL;
}

_Static_assert(BOSS_MAX == BOSS_SHAPES, "level_shape.c keeps a shape for every boss mission");

/* For level_shape.c (the generator's thread): the index of the boss mission set up now, -1 none. */
static int BossMissionNow(void)
{
    uintptr_t level;
    uint32_t difficulty;
    const uintptr_t game = BossGame();
    const BossMission* b = game ? BossCurrent(game, &level, &difficulty) : NULL;
    return b != NULL ? (int)(b - g_bosses) : -1;
}

/* For level_shape.c: the mod's boss mission set up now (its handle, 0 none), and the set-up mission's difficulty. */
static uint32_t BossMissionSetUp(const HfMod* mod, uint32_t* difficulty)
{
    uintptr_t level;
    const uintptr_t game = BossGame();
    *difficulty = 0;
    const BossMission* b = game ? BossCurrent(game, &level, difficulty) : NULL;
    return b != NULL && b->mod == mod ? (uint32_t)(b - g_bosses) + 1 : 0;
}

static int BossMissionOf(const HfMod* mod, uint32_t mission)
{
    if (mod == NULL || mission == 0 || mission > (uint32_t)g_bossCount) return 0;
    const BossMission* b = &g_bosses[mission - 1];
    return b->mod == mod || (b->next != NULL && b->next->mod == mod);
}

static void BossWrite(uintptr_t row, int i, uint32_t before, uint32_t after)
{
    if (before == after || ApiWrite(row + kBossSettings[i], &after, 4)) return;
    DifficultyMirror(row, kBossSettings[i], &before, &after, 4);
}

static void BossRestore(void)
{
    if (g_bossApplied.row)
        for (int i = 0; i < 8; i++) BossWrite(g_bossApplied.row, i, g_bossApplied.after[i], g_bossApplied.before[i]);
    for (int i = 0; i < BOSS_TEXTS; i++)
        if (g_bossApplied.text[i]) ApiWrite(g_bossApplied.text[i], &g_bossApplied.textBefore[i], 4);
    memset(&g_bossApplied, 0, sizeof g_bossApplied);
}

/* One row value turned down by the mission's share: points and caps shrink, intervals grow. */
static uint32_t BossScaled(int i, uint32_t before, float enemies)
{
    float value;
    uint32_t after;
    if (i >= 5) return (uint32_t)((float)before * enemies + 0.5f); /* most living patrol enemies */
    memcpy(&value, &before, 4);
    value = i < 2 ? value * enemies : value / enemies; /* encounter and guard points, then patrol intervals */
    memcpy(&after, &value, 4);
    return after;
}

static void BossTurnDown(const BossMission* b, uint32_t difficulty)
{
    int ready = 0;
    const uintptr_t row = DifficultyRowOf(difficulty, &ready);
    if (!row || !ready) return;
    for (int i = 0; i < 8; i++)
    {
        uint32_t before = 0;
        if (SafeRead(row + kBossSettings[i], &before, 4)) return;
        g_bossApplied.before[i] = before;
        g_bossApplied.after[i] = BossScaled(i, before, b->enemies);
    }
    g_bossApplied.row = row;
    for (int i = 0; i < 8; i++) BossWrite(row, i, g_bossApplied.before[i], g_bossApplied.after[i]);
}

/* The mission's name over every text of the objective, each kept to be put back. */
static void BossName(uintptr_t game, const BossMission* b)
{
    const uintptr_t settings = BossSettings(game, b), row = BossObjectiveRow(game, b);
    const uintptr_t at[BOSS_TEXTS] = {settings ? settings + BOSS_STAGE_TEXT : 0, settings ? settings + BOSS_TITLE_TEXT : 0,
                                      row ? row + BOSS_ROW_TITLE : 0, row ? row + BOSS_ROW_NAME : 0};
    for (int i = 0; i < BOSS_TEXTS; i++)
        if (at[i] && !SafeRead(at[i], &g_bossApplied.textBefore[i], 4) && !ApiWrite(at[i], &b->name, 4)) g_bossApplied.text[i] = at[i];
}

/* While a boss mission is set up: its name on the objective and its difficulty's enemies turned down. */
static void BossApply(uintptr_t game, const BossMission* b, uint32_t difficulty)
{
    (void)BossWalkGuarded(game); /* while the mission loads: its freeze is unseen, and no group can come before it */
    if (b->enemies > 0.0f && b->enemies < 1.0f) BossTurnDown(b, difficulty);
    BossName(game, b);
    ApiLog((HfMod*)b->mod, "boss mission: set up at difficulty %u, enemies at %.2f", difficulty, b->enemies);
}

/* The game thread's tick (packages.c). */
static void BossMissionsTick(void)
{
    static const BossMission* current;
    static uint32_t at;
    if (!g_bossCount || g_difficultyState == 0) return;
    const uintptr_t game = BossGame();
    if (!game) return;
    for (LONG i = 0; i < g_bossCount; i++)
        if (g_bosses[i].state == 0 && g_bosses[i].mod != NULL) BossInstall(game, &g_bosses[i]);
    uintptr_t level = 0;
    uint32_t difficulty = 0;
    const BossMission* now = BossCurrent(game, &level, &difficulty);
    if (now == NULL || level != g_bossRun.level) { memset(&g_bossRun, 0, sizeof g_bossRun); g_bossRun.level = level; }
    if (now == current && difficulty == at) return;
    BossRestore();
    current = now;
    at = difficulty;
    if (now != NULL) BossApply(game, now, difficulty);
}

static int BossType(const uint64_t types[8], uint64_t resource)
{
    for (int t = 0; t < 8; t++)
        if (types[t] == resource) return 1;
    return 0;
}

/* The entry of one record that is a target type, the taken one first; -1 none. An entry is {u32 unit, u32 flags
 * (1 dead, 8 counts), u64 resource}; the taken unit keeps the placed target's resource, so it matches too. */
static int BossMatch(uintptr_t at, uint32_t record, const uint64_t types[8])
{
    uint32_t entries = 0, kind = 1;
    if (SafeRead(at + 0x1038, &kind, 4) || kind != 0 || SafeRead(at + 8, &entries, 4) || entries > BOSS_ENTRIES) return -1;
    for (uint32_t n = 0; n <= entries; n++)
    {
        const uint32_t j = n != 0 ? n - 1 : g_bossRun.taken && g_bossRun.record == record ? g_bossRun.entry : UINT32_MAX;
        uint32_t unit = 0;
        uint64_t of = 0;
        if (j >= entries || SafeRead(at + 0x10 + 16 * j, &unit, 4) || !unit || SafeRead(at + 0x18 + 16 * j, &of, 8) || !of) continue;
        if (BossType(types, of)) return (int)j;
    }
    return -1;
}

/* The resources the objective counts as its targets, as the game placed them. */
static int BossTypes(uintptr_t game, const BossMission* b, uint64_t types[8])
{
    const uintptr_t settings = BossSettings(game, b);
    memset(types, 0, 8 * sizeof types[0]);
    if (!settings) return 0;
    for (int t = 0; t < 8; t++) SafeRead(settings + BOSS_TYPES + 0x18 * t, &types[t], 8);
    return 1;
}

/* The running boss mission's target entry: its record, its index, and the manager. 0 when there is none.
 * The manager: +0x24 count, +0x50 entity data, +0x60 records; a record has +8 count and +0x10 entries. */
static uintptr_t BossEntry(uintptr_t game, const BossMission* b, uint32_t* record, uint32_t* entry, uintptr_t* manager)
{
    uintptr_t data, records;
    uint32_t count = 0;
    uint64_t types[8];
    if (!BossTypes(game, b, types) || !EvpPtr(game + BOSS_OBJECTIVE_MANAGER, manager) || SafeRead(*manager + 0x24, &count, 4) || count > 64 ||
        !EvpPtr(*manager + 0x50, &data) || !EvpPtr(*manager + 0x60, &records)) return 0;
    for (uint32_t i = 0; i < count; i++)
    {
        uintptr_t entity;
        uint64_t resource = 0;
        const uintptr_t at = records + (uintptr_t)i * BOSS_RECORD;
        if (!EvpPtr(data + 8 * i, &entity) || SafeRead(entity, &resource, 8) || resource != kBossTemplates[b->copies].objective) continue;
        const int j = BossMatch(at, i, types);
        if (j >= 0) { *record = i; *entry = (uint32_t)j; return at; }
    }
    return 0;
}

static BossMission* BossAsked(const HfMod* mod, uint32_t mission, uintptr_t game)
{
    uintptr_t level;
    uint32_t difficulty;
    if (!game || mission == 0 || mission > (uint32_t)g_bossCount) return NULL;
    BossMission* b = BossCurrent(game, &level, &difficulty);
    return b == &g_bosses[mission - 1] && b->mod == mod ? b : NULL;
}

static int BossHost(void)
{
    AcquireSRWLockShared(&g_sessionLock);
    const uint32_t role = g_session.role;
    ReleaseSRWLockShared(&g_sessionLock);
    return role != HF_SESSION_JOINER;
}

static uint32_t ApiBossMissionTarget(HfMod* mod, uint32_t mission)
{
    if (!WcGameThread(mod, "boss_mission_target") || !BossHost()) return 0;
    const uintptr_t game = BossGame();
    uint32_t record, entry, unit = 0, entity = 0;
    uintptr_t manager;
    const BossMission* b = BossAsked(mod, mission, game);
    if (b == NULL) return 0;
    const uintptr_t at = BossEntry(game, b, &record, &entry, &manager);
    if (!at || SafeRead(at + 0x10 + 16 * entry, &unit, 4) || !unit) return 0;
    ((void (*)(uint32_t*, uint32_t))(game + BOSS_ENTITY_OF))(&entity, unit);
    return entity == EvpU32(game + BOSS_NO_ENTITY, 0) ? 0 : entity;
}

/* Any other target at the site stops counting: the mission is the one enemy. */
static void BossRetireOthers(uintptr_t at, uint32_t entry, uint32_t count, const uint64_t types[8])
{
    for (uint32_t j = 0; j < count && j < BOSS_ENTRIES; j++)
    {
        uint32_t other[4];
        uint64_t of = 0;
        if (j == entry || SafeRead(at + 0x10 + 16 * j, other, 16)) continue;
        memcpy(&of, &other[2], 8);
        if (of == 0 || !BossType(types, of)) continue;
        other[1] |= 1u;
        ApiWrite(at + 0x10 + 16 * j, other, 16);
    }
}

/* The game asks for the deaths of a record's entries once (+0x1010), so it is asked again with these entries alone. */
static int BossAskDeath(uintptr_t game, uintptr_t manager, uint32_t record, uintptr_t at, const uint32_t taken[][4], uint32_t n)
{
    const uint8_t unasked = 0;
    uint32_t first[BOSS_GROUP][4], count = 0;
    if (n == 0 || n > BOSS_GROUP || SafeRead(at + 8, &count, 4) || SafeRead(at + 0x10, first, 16 * n) ||
        ApiWrite(at + 0x10, taken, 16 * n) || ApiWrite(at + 8, &n, 4) || ApiWrite(at + 0x1010, &unasked, 1)) return 0;
    ((void (*)(uintptr_t, uint32_t))(game + BOSS_LINK))(manager, record);
    ApiWrite(at + 0x10, first, 16 * n);
    ApiWrite(at + 8, &count, 4);
    return 1;
}

/* The unit takes the target entry of the running site, and its death is what the game waits for. 1 done. */
static int BossTake(uintptr_t game, const BossMission* b, uint32_t unit)
{
    uint32_t record, entry, count = 0, taken[4];
    uint64_t types[8];
    uintptr_t manager;
    const uintptr_t at = BossEntry(game, b, &record, &entry, &manager);
    if (!unit || !at || SafeRead(at + 8, &count, 4) || SafeRead(at + 0x10 + 16 * entry, taken, 16)) return 0;
    taken[0] = unit;
    taken[1] = (taken[1] & ~1u) | 8u;
    if (ApiWrite(at + 0x10 + 16 * entry, taken, 16)) return 0;
    if (BossTypes(game, b, types)) BossRetireOthers(at, entry, count, types);
    if (!BossAskDeath(game, manager, record, at, (const uint32_t(*)[4])&taken, 1)) return 0;
    g_bossRun.record = record;
    g_bossRun.entry = entry;
    g_bossRun.taken = 1;
    return 1;
}

static int ApiBossMissionTake(HfMod* mod, uint32_t mission, uint32_t entity)
{
    if (!WcGameThread(mod, "boss_mission_take")) return 0;
    const uintptr_t game = BossGame();
    uint32_t unit = 0;
    const BossMission* b = BossHost() ? BossAsked(mod, mission, game) : NULL;
    if (b == NULL || !EvpAlive(entity)) return 0;
    ((void (*)(uint32_t*, uint32_t))(game + BOSS_UNIT_OF))(&unit, entity);
    if (!BossTake(game, b, unit)) return 0;
    ApiLog(mod, "boss mission: entity %u is the target now", entity);
    return 1;
}

/* The entries that stay when a group is added. The first group replaces what the game placed (the entries of its
 * target types); later ones keep the groups and drop the site's unit. Their number, or UINT32_MAX when unreadable. */
static uint32_t BossKept(uintptr_t at, uint32_t listed, uint32_t site, const uint64_t types[8], uint32_t list[][4])
{
    uint32_t kept = 0;
    for (uint32_t j = 0; j < listed; j++)
    {
        if (SafeRead(at + 0x10 + 16 * j, list[kept], 16)) return UINT32_MAX;
        uint64_t of;
        memcpy(&of, &list[kept][2], 8);
        const int drop = g_bossRun.grouped ? list[kept][0] == site : of != 0 && BossType(types, of);
        if (!drop) kept++;
    }
    return kept;
}

/* One target: a unit, whether its death is asked for, and the resource the objective counts. */
static void BossSetEntry(uint32_t entry[4], uint32_t unit, uint32_t flags, const uint32_t of[2])
{
    entry[0] = unit;
    entry[1] = flags;
    memcpy(&entry[2], of, 8);
}

/* The unit of the objective itself, which stands as long as the site; 0 unknown. */
static uint32_t BossSiteUnit(uintptr_t manager, uint32_t record)
{
    uintptr_t data, objective;
    uint32_t unit = 0;
    if (!EvpPtr(manager + 0x50, &data) || !EvpPtr(data + 8 * record, &objective) || SafeRead(objective + 0xC, &unit, 4)) return 0;
    return unit;
}

/* A group may only be empty to let an already given one finish, and the site's unit must stand while more are to come. */
static int BossGroupRefused(uint32_t count, int more, uint32_t site)
{
    if (count > BOSS_GROUP || (count == 0 && (more || !g_bossRun.grouped))) return 1;
    return more && (!site || !g_bossUnitAlive || !g_bossUnitAlive(site));
}

/* The objective's targets are the mod's units, given group by group. While `more` groups are to come, the site's own
 * unit counts as a target too, so the mission is not done before them. 1 done. */
static int BossGroup(uintptr_t game, const BossMission* b, const uint32_t* units, uint32_t count, int more)
{
    uint32_t record, entry, listed = 0, of[2], list[BOSS_ENTRIES][4];
    uint64_t types[8];
    uintptr_t manager;
    const uintptr_t at = BossEntry(game, b, &record, &entry, &manager);
    if (!at || SafeRead(at + 8, &listed, 4) || listed > BOSS_ENTRIES || SafeRead(at + 0x18 + 16 * entry, of, 8)) return 0;
    const uint32_t site = BossSiteUnit(manager, record), extra = more ? 1u : 0u;
    if (BossGroupRefused(count, more, site) || !BossTypes(game, b, types)) return 0;
    uint32_t total = BossKept(at, listed, site, types, list);
    if (total <= BOSS_ENTRIES && total + count + extra > BOSS_ENTRIES && !g_bossRun.full)
    {
        g_bossRun.full = 1;
        Note("boss_mission_group: refused for the rest of this mission: %u targets are listed, dead ones too, and %u is the most", total, BOSS_ENTRIES);
    }
    if (total > BOSS_ENTRIES || total + count + extra > BOSS_ENTRIES || total + count == 0) return 0;
    for (uint32_t i = 0; i < count; i++) BossSetEntry(list[total + i], units[i], 8u, of);
    if (count && !BossAskDeath(game, manager, record, at, (const uint32_t(*)[4])&list[total], count)) return 0;
    total += count;
    if (more) BossSetEntry(list[total++], site, 0, of);
    if (ApiWrite(at + 0x10, list, 16 * total) || ApiWrite(at + 8, &total, 4)) return 0;
    g_bossRun.grouped = 1;
    g_bossRun.taken = 0;
    return 1;
}

/* The units of the entities still alive: how many, or -1 when one is not drawn yet. */
static int BossUnitsOf(uintptr_t game, const uint32_t* entities, uint32_t count, uint32_t units[BOSS_GROUP])
{
    int found = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t unit = 0;
        if (!EvpAlive(entities[i])) continue; /* already gone: not a target */
        ((void (*)(uint32_t*, uint32_t))(game + BOSS_UNIT_OF))(&unit, entities[i]);
        if (!unit) return -1;
        units[found++] = unit;
    }
    return found;
}

static int ApiBossMissionGroup(HfMod* mod, uint32_t mission, const uint32_t* entities, uint32_t count, int more)
{
    if (!WcGameThread(mod, "boss_mission_group") || count > BOSS_GROUP || (count && entities == NULL)) return 0;
    const uintptr_t game = BossGame();
    uint32_t units[BOSS_GROUP];
    const BossMission* b = BossHost() ? BossAsked(mod, mission, game) : NULL;
    if (b == NULL || (more && !BossWalkGuarded(game))) return 0;
    const int found = BossUnitsOf(game, entities, count, units);
    if (found < 0) return 0;
    if (more && !g_bossUnitAlive) g_bossUnitAlive = (uint8_t (*)(uint32_t))ApiFunction(mod, "UnitAlive");
    if (!BossGroup(game, b, units, (uint32_t)found, more)) return 0;
    ApiLog(mod, "boss mission: %d more targets%s", found, more ? ", further ones to come" : "");
    return 1;
}

static uint32_t ApiBossMissionCurrent(HfMod* mod, uint32_t* difficulty)
{
    uintptr_t level;
    uint32_t d = 0;
    if (difficulty) *difficulty = 0;
    if (!WcGameThread(mod, "boss_mission_current")) return 0;
    const uintptr_t game = BossGame();
    if (!game) return 0;
    const BossMission* b = BossCurrent(game, &level, &d);
    if (difficulty) *difficulty = d;
    return b != NULL && b->mod == mod ? (uint32_t)(b - g_bosses) + 1 : 0;
}

/* The mission row's enabled byte: the operations offer only enabled missions. */
static void BossOffered(uintptr_t game, BossMission* b, int offered)
{
    const uint8_t on = offered != 0;
    b->hidden = !on;
    if (game && b->state == 1) ApiWrite(game + DIF_MISSIONS + (uintptr_t)b->row * DIF_MISSION_ROW + 4, &on, 1);
}

static int ApiBossMissionOffer(HfMod* mod, uint32_t mission, int offered)
{
    if (!WcGameThread(mod, "boss_mission_offer") || mission == 0 || mission > (uint32_t)g_bossCount) return 0;
    BossMission* b = &g_bosses[mission - 1];
    if (b->next != NULL && b->next->mod == mod) { b->next->hidden = !offered; return 1; } /* set up live: it waits with the rest */
    if (b->mod != mod) return 0;
    if (b->hidden == !offered) return 1;
    BossOffered(BossGame(), b, offered);
    ApiLog(mod, "boss mission %u: %s", mission, offered ? "offered" : "no longer offered");
    return 1;
}

/* The running objective's map pin. */
static int BossPin(uintptr_t game, const BossMission* b, const float position[3])
{
    uintptr_t manager, data, places, entity;
    uint32_t count = 0;
    if (!EvpPtr(game + BOSS_OBJECTIVE_MANAGER, &manager) || SafeRead(manager + 0x24, &count, 4) || count > 64 ||
        !EvpPtr(manager + 0x50, &data) || !EvpPtr(manager + 0x68, &places)) return 0;
    for (uint32_t i = 0; i < count; i++)
    {
        uint64_t resource = 0;
        if (!EvpPtr(data + 8 * i, &entity) || SafeRead(entity, &resource, 8) || resource != kBossTemplates[b->copies].objective) continue;
        return !ApiWrite(places + (uintptr_t)i * BOSS_PLACE, position, 12);
    }
    return 0;
}

static int ApiBossMissionMarker(HfMod* mod, uint32_t mission, const float position[3])
{
    if (!WcGameThread(mod, "boss_mission_marker") || position == NULL) return 0;
    for (int k = 0; k < 3; k++)
        if (!(position[k] > -100000.0f && position[k] < 100000.0f)) return 0;
    const uintptr_t game = BossGame();
    const BossMission* b = BossAsked(mod, mission, game);
    return b != NULL && BossPin(game, b, position);
}
