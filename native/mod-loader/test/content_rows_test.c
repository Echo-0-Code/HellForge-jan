/* Content rows (content_rows.h): each kind added, refused twice, taken out and back by the same rules, and explosions,
 * beams and arcs installed by a live change. Included by stats_test.c after live_content_test.c. */

typedef struct RowsSaved { uint32_t count; int state; } RowsSaved;
static int* const kRowStates[LC_KINDS] = {&g_stratagemState, &g_projectileState, &g_damageState, &g_behaviourState, &g_abilityState, &g_explosionState,
    &g_beams.state, &g_arcs.state};

/* Every kind empty, in this state; what it held in saved. */
static void RowsEmpty(RowsSaved saved[LC_ALL], int state)
{
    for (int kind = 0; kind < LC_ALL; kind++)
    {
        if (kind == LC_WEAPON) continue;
        saved[kind].count = *kContentKinds[kind]->count;
        *kContentKinds[kind]->count = 0;
        if (kind < LC_KINDS) { saved[kind].state = *kRowStates[kind]; *kRowStates[kind] = state; }
    }
    memset(g_lcTomb, 0, sizeof g_lcTomb);
}

static void RowsBack(const RowsSaved saved[LC_ALL])
{
    for (int kind = 0; kind < LC_ALL; kind++)
    {
        if (kind == LC_WEAPON) continue;
        *kContentKinds[kind]->count = saved[kind].count;
        if (kind < LC_KINDS) *kRowStates[kind] = saved[kind].state;
    }
    memset(g_lcTomb, 0, sizeof g_lcTomb);
}

static void* RowAdd(const ContentKind* k, HfMod* mod, const char* name)
{
    uint32_t place;
    g_liveSetup = mod;
    void* row = k->kind > LC_KINDS ? LiveReturn(k, k->call, mod, name, NULL) : ContentTaken(k, mod, name, 1) ? NULL : ContentNew(k, mod, name, &place);
    if (row != NULL && k->kind < LC_KINDS) ContentAdded(k, place);
    g_liveSetup = NULL;
    return row;
}

/* A numbered kind: added live, refused twice, out with its mod, back at its number; a refused change leaves nothing. */
static void NumberedKind(const ContentKind* k, const char* name)
{
    HfMod* m = ContentMod("rows");
    uint32_t index = 0;
    ContentChange(NULL, m);
    assert(RowAdd(k, m, name) && *k->count == 1);
    assert(k->nameSize == 0 || RowAdd(k, m, name) == NULL);
    assert(ContentNth(k, &index) == k->rows && (index = 0) == 0); /* content() in a set-up lists what it added so far */
    assert(ContentCommit() && *(HfMod**)k->rows == m && ContentNth(k, &index) == k->rows);
    assert(k->nameSize == 0 || ContentNamed(k, name) == k->first);
    ContentChange(m, NULL);
    index = 0;
    assert(ContentCommit() && LiveTomb(k->kind, 0) && ContentNamed(k, name) == 0 && ContentNth(k, &index) == NULL && index == 0);
    HfMod* again = ContentMod("rows");
    ContentChange(NULL, again);
    assert(RowAdd(k, again, name));
    g_lcRefused[0] = 'x';
    assert(!ContentCommit() && LiveTomb(k->kind, 0) && *k->count == 1);
    ContentChange(NULL, again);
    assert(RowAdd(k, again, name) && ContentCommit() && !LiveTomb(k->kind, 0) && *(HfMod**)k->rows == again && *k->count == 1);
}

/* A kind only a start can add: a live set-up naming its mod's earlier row has it back, and a new one is too late. */
static void StartKind(const ContentKind* k, const char* name)
{
    HfMod* m = ContentMod("rows");
    uint32_t place;
    assert(ContentNew(k, m, name, &place) == k->rows && place == 0);
    ContentAdded(k, place);
    HfMod* again = ContentMod("rows");
    ContentChange(m, again);
    assert(RowAdd(k, again, name) == k->rows && RowAdd(k, again, "other") == NULL && *(HfMod**)k->rows == m);
    g_lcRefused[0] = 'x';
    assert(!ContentCommit() && *(HfMod**)k->rows == m && !LiveTomb(k->kind, 0)); /* the change refused: still the old load's */
    ContentChange(m, again);
    assert(RowAdd(k, again, name) && ContentCommit() && *(HfMod**)k->rows == again && !LiveTomb(k->kind, 0));
    ContentChange(again, NULL);
    assert(ContentCommit() && LiveTomb(k->kind, 0) && ContentNamed(k, name) == 0);
    HfMod* third = ContentMod("rows");
    ContentChange(NULL, third);
    g_liveSetup = third;
    assert(ContentClosed(k, third, "other") && LiveReturn(k, k->call, third, name, NULL) == k->rows);
    g_liveSetup = NULL;
    assert(ContentCommit() && !LiveTomb(k->kind, 0) && *(HfMod**)k->rows == third);
}

/* A name longer than a row keeps comes back at its number too: it is compared as far as the row keeps it. */
static void LongName(const ContentKind* k)
{
    char name[300];
    memset(name, 'n', sizeof name - 1);
    name[sizeof name - 1] = 0;
    HfMod *m = ContentMod("rows"), *again = ContentMod("rows");
    ContentChange(NULL, m);
    assert(RowAdd(k, m, name) && RowAdd(k, m, name) == NULL && ContentCommit());
    ContentChange(m, NULL);
    assert(ContentCommit() && LiveTombNamed(k->kind, name) == 0);
    ContentChange(NULL, again);
    assert(RowAdd(k, again, name) && g_lcShadowed[k->kind][0] == LC_STAND_BACK && ContentCommit() && *k->count == 1);
}

/* A weapon pattern and an attachment of one name share a list: each call has its own row back. */
static void SharedList(void)
{
    HfMod *m = ContentMod("rows"), *again = ContentMod("rows");
    uint32_t place;
    for (int i = 0; i < 2; i++)
    {
        Attachment* a = (Attachment*)ContentNew(&kAttachmentKind, m, "same", &place);
        a->pattern = i == 0;
        ContentAdded(&kAttachmentKind, place);
    }
    ContentChange(m, again);
    g_liveSetup = again;
    assert(LiveReturn(&kAttachmentKind, "add_attachment", again, "same", AttIsPart) == &g_attachments[1]);
    g_liveSetup = NULL;
    assert(ContentCommit() && g_attachments[1].mod == again && LiveTomb(LC_ATTACHMENT, 0) && !LiveTomb(LC_ATTACHMENT, 1));
}

static void ContentKindsFixture(void)
{
    static RowsSaved saved[LC_ALL];
    const int mods = g_modCount, weapons = g_weaponCount;
    char name[300];
    ContentEventsSave();
    RowsEmpty(saved, -1); /* refused at the start: numbered, nothing written to a game */
    g_weaponCount = 0;
    for (int event = HF_EVENT_GAME_LOADED; event <= HF_EVENT_PROJECTILES_READY; event++) InterlockedExchange(&g_fired[event], 1);
    for (int kind = 0; kind < LC_ALL; kind++)
    {
        const ContentKind* k = kContentKinds[kind];
        if (kind == LC_WEAPON) { assert(k == NULL); continue; }
        assert(k->kind == kind && k->max <= LC_MAX);
        memset(name, 'n', sizeof name); /* longer than any row keeps */
        name[kind < LC_KINDS ? sizeof name - 1 : 20] = 0;
        g_modCount = mods;
        (kind < LC_KINDS ? NumberedKind : StartKind)(k, name);
    }
    static RowsSaved again[LC_ALL];
    RowsEmpty(again, -1);
    g_modCount = mods;
    LongName(&kDamageKind);
    SharedList();
    g_modCount = mods;
    g_weaponCount = weapons;
    RowsBack(saved);
    ContentEventsRestore();
}

/* A synthetic game with the explosion, beam and arc lists as reviewed, each with base row 7. */
static uint8_t* RowsGame(size_t size)
{
    static uint8_t explosion[EXP_ROW], added[2][0x200];
    uint8_t* game = ContentGame(size);
    const uintptr_t g = (uintptr_t)game;
    const RowKind* kinds[2] = {&g_beams, &g_arcs};
    uintptr_t row = (uintptr_t)explosion;
    memcpy(game + EXP_CLEAR, kExplosionClearPin, sizeof kExplosionClearPin);
    for (size_t i = 0; i < sizeof kExplosionSites / sizeof kExplosionSites[0]; i++)
        SiteAs(game, kExplosionSites[i].rva, kExplosionSites[i].dispAt, SiteDisplacement(g + EXP_TABLE, g, &kExplosionSites[i]));
    for (size_t i = 0; i < sizeof kExplosionBounds / sizeof kExplosionBounds[0]; i++)
        *(uint32_t*)(game + kExplosionBounds[i].rva + kExplosionBounds[i].immAt) = EXP_VANILLA;
    *(uint32_t*)explosion = 7;
    memcpy(game + EXP_TABLE + 7 * 8, &row, 8);
    for (int k = 0; k < 2; k++)
    {
        assert(kinds[k]->stride <= sizeof added[k]);
        for (size_t i = 0; i < kinds[k]->siteCount; i++)
            SiteAs(game, kinds[k]->sites[i].rva, kinds[k]->sites[i].dispAt, SiteDisplacement(g + kinds[k]->table, g, &kinds[k]->sites[i]));
        *(uint32_t*)added[k] = 7;
        row = (uintptr_t)added[k];
        memcpy(game + kinds[k]->table + 7 * 8, &row, 8);
    }
    return game;
}

static int ExplosionBoundsAt(const uint8_t* game, uint32_t bound)
{
    for (size_t i = 0; i < sizeof kExplosionBounds / sizeof kExplosionBounds[0]; i++)
        if (*(const uint32_t*)(game + kExplosionBounds[i].rva + kExplosionBounds[i].immAt) != bound) return 0;
    return 1;
}

static uint32_t LiveBlast(HfMod* m, const char* name, uint32_t arc)
{
    HfExplosion e = {sizeof e, .base = 7, .name = name, .outer_radius = 12.0f, .arc = arc};
    g_liveSetup = m;
    const uint32_t type = ApiAddExplosion(m, &e);
    g_liveSetup = NULL;
    return type;
}

static void LiveRowsFixture(void)
{
    static RowsSaved saved[LC_ALL];
    const int mods = g_modCount, weapons = g_weaponCount;
    const size_t size = 0x3800000;
    uint8_t *lists[3] = {g_explosionTable, g_beams.list, g_arcs.list}, *game = RowsGame(size);
    const uintptr_t g = (uintptr_t)game;
    const uint32_t in = g_explosionsIn;
    ContentEventsSave();
    RowsEmpty(saved, 1); /* the start had none: nothing moved */
    g_weaponCount = 0;
    g_explosionTable = g_beams.list = g_arcs.list = NULL;
    g_explosionsIn = 0;
    g_lcFixtureGame = g;
    g_lcFixtureGameSize = size;
    for (int event = HF_EVENT_GAME_LOADED; event <= HF_EVENT_PROJECTILES_READY; event++) InterlockedExchange(&g_fired[event], 1);

    /* the first of each: the lists move, and the explosion names the arc of the same change */
    HfMod* m = ContentMod("m");
    ContentChange(NULL, m);
    g_liveSetup = m;
    HfArc ad = {sizeof ad, .name = "a", .base = 7};
    HfBeam bd = {sizeof bd, .name = "b", .base = 7, .radius = 2.0f};
    const uint32_t arc = ApiAddArc(m, &ad), beam = ApiAddBeam(m, &bd), blast = LiveBlast(m, "e", arc);
    assert(arc == ARC_VANILLA && beam == BEAM_VANILLA && blast == EXP_VANILLA && ApiExplosionRow(blast) == 0 && ContentCommit());
    assert(g_explosionTable && ListsAt(g, kExplosionSites, sizeof kExplosionSites / sizeof kExplosionSites[0], (uintptr_t)g_explosionTable) &&
        ExplosionBoundsAt(game, EXP_VANILLA + 1));
    assert(g_beams.list && ListsAt(g, g_beams.sites, g_beams.siteCount, (uintptr_t)g_beams.list));
    assert(g_arcs.list && ListsAt(g, g_arcs.sites, g_arcs.siteCount, (uintptr_t)g_arcs.list));
    const uint8_t* row = (const uint8_t*)ApiExplosionRow(blast);
    assert(row && *(uint8_t* const*)(g_explosionTable + (size_t)blast * 8) == row && *(const uint32_t*)row == blast && *(const uint32_t*)(row + EXP_ARC_AT) == arc);
    assert(*(const uint32_t*)ApiArcRow(arc) == arc && *(const float*)(ApiBeamRow(beam) + BEAM_RADIUS_AT) == 2.0f);

    /* a refused change leaves the bound, the next one takes the next number in the list already moved */
    uint8_t* table = g_explosionTable;
    HfMod* n = ContentMod("n");
    ContentChange(NULL, n);
    assert(LiveBlast(n, "f", 0) == EXP_VANILLA + 1);
    g_lcRefused[0] = 'x';
    assert(!ContentCommit() && g_explosionCount == 1 && ExplosionBoundsAt(game, EXP_VANILLA + 1) && !ExplosionUsable(EXP_VANILLA + 1));
    ContentChange(NULL, n);
    assert(LiveBlast(n, "f", 0) == EXP_VANILLA + 1 && ContentCommit() && g_explosionTable == table && ExplosionBoundsAt(game, EXP_VANILLA + 2));

    /* out with its mod, its row still in the list for what the game holds */
    ContentChange(n, NULL);
    assert(ContentCommit() && ApiExplosionRow(EXP_VANILLA + 1) == 0 && *(uint8_t**)(table + (size_t)(EXP_VANILLA + 1) * 8) != NULL && ApiExplosionRow(blast));

    g_explosionTable = lists[0]; g_beams.list = lists[1]; g_arcs.list = lists[2];
    g_explosionsIn = in;
    g_lcFixtureGame = 0;
    g_lcFixtureGameSize = 0;
    g_modCount = mods;
    g_weaponCount = weapons;
    RowsBack(saved);
    ContentEventsRestore();
    VirtualFree(game, 0, MEM_RELEASE);
}
