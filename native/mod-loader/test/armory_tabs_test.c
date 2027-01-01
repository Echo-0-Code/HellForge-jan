/* add_text (registry.c ApiAddText) and the Armory's tabs (menu_tabs.c): a mod's own texts (one id a key, a new text in
 * the same entry, the room one mod has) and its tabs: the refusals, the room each list has after its vanilla labels,
 * the list a bar shows, the callbacks as the selection moves, the game's select kept from a mod's label, and a mod
 * taken out. The bar and the label lists are stand-ins; the game's own label calls are not run here. Included by
 * stats_test.c. */

static void ApiTextsFixture(void)
{
    HfMod a = {0}, b = {0}, c = {0}; strcpy(a.id, "test.a"); strcpy(b.id, "test.b"); strcpy(c.id, "test.c");
    LONG before = g_apiTextCount;
    int shared = g_textCount;
    uint32_t id = ApiAddText(&a, "tab", "SUPPORT");
    assert(id != 0 && g_apiTextCount == before + 1 && !strcmp(TextDetour(id, NULL, NULL, NULL), "SUPPORT"));
    /* the key again: the same id and entry, with the text it names now */
    assert(ApiAddText(&a, "tab", "SUPPORT") == id && g_apiTextCount == before + 1);
    assert(ApiAddText(&a, "tab", "GEAR") == id && g_apiTextCount == before + 1 && !strcmp(TextDetour(id, NULL, NULL, NULL), "GEAR"));
    uint32_t other = ApiAddText(&b, "tab", "SUPPORT"); /* another mod's key of the same name is its own */
    assert(other != 0 && other != id && g_apiTextCount == before + 2 && !strcmp(TextDetour(id, NULL, NULL, NULL), "GEAR"));
    char longKey[300];
    memset(longKey, 'k', sizeof longKey - 1); longKey[sizeof longKey - 1] = 0;
    assert(!ApiAddText(NULL, "tab", "x") && !ApiAddText(&a, NULL, "x") && !ApiAddText(&a, "", "x") && !ApiAddText(&a, "tab", NULL) &&
        !ApiAddText(&a, "tab", "") && !ApiAddText(&a, longKey, "x") && g_apiTextCount == before + 2);
    /* one mod's room: its keys past it are refused, a text for a key it has is not, and other mods keep theirs */
    char key[16];
    for (int i = 0; i < REG_API_TEXTS_A_MOD; i++) { snprintf(key, sizeof key, "k%d", i); assert(ApiAddText(&c, key, "x") != 0); }
    assert(!ApiAddText(&c, "one more", "x") && ApiAddText(&c, "k0", "y") != 0 && ApiAddText(&b, "another", "x") != 0);
    assert(g_textCount == shared); /* none of it in the weapons' and stratagems' texts, which a live change rolls back */
    InterlockedExchange(&g_apiTextCount, before);
}

static uint32_t g_atTestSelected, g_atTestSelects;
static void AtTestSelect(uintptr_t screen, uint32_t index) { g_atTestSelected = index; g_atTestSelects++; }
static char g_atTestCalls[64];
static void AtTestTab(HfMod* mod, uint32_t tab, int selected, void* user)
{
    size_t n = strlen(g_atTestCalls);
    snprintf(g_atTestCalls + n, sizeof g_atTestCalls - n, "%s%u%c", (const char*)user, tab, selected ? '+' : '-');
}

/* A bar showing a list's vanilla labels and then extra ones, with the index-th selected. */
static void AtTestBar(uint8_t* bar, int list, const uint32_t* extra, uint32_t extras, uint32_t index)
{
    uint32_t count = kAtLists[list].count + extras;
    memcpy(bar + AT_BAR_IDS, (const void*)(g_atGame + kAtLists[list].ids), 4u * kAtLists[list].count);
    if (extras) memcpy(bar + AT_BAR_IDS + 4u * kAtLists[list].count, extra, 4u * extras);
    memcpy(bar + AT_BAR_COUNT, &count, 4);
    memcpy(bar + AT_BAR_INDEX, &index, 4);
}

/* The Armory's label lists where game.dll has them, each with ids of its own. */
static uint8_t* AtTestGame(void)
{
    uint8_t* game = VirtualAlloc(NULL, 0x3312000, MEM_RESERVE, PAGE_NOACCESS);
    assert(game != NULL);
    for (uint32_t list = 0; list <= HF_ARMORY_TABS_COSMETICS; list++)
    {
        assert(VirtualAlloc(game + (kAtLists[list].ids & ~0xFFFu), 0x1000, MEM_COMMIT, PAGE_READWRITE) != NULL);
        for (uint32_t k = 0; k < kAtLists[list].count; k++)
        {
            uint32_t label = 0x1000u * (list + 1) + k;
            memcpy(game + kAtLists[list].ids + 4u * k, &label, 4);
        }
    }
    return game;
}

/* add_armory_tab's refusals, then the tabs the fixture follows: a's and b's on the weapons page, which they fill, and
 * a's two on the cosmetics page, all it has room for. The table is empty when it starts. */
static void AtTestTabs(HfMod* a, HfMod* b, uint32_t* first, uint32_t* second)
{
    static char ua[] = "a", ub[] = "b";
    strcpy(g_build, "1"); /* another game build: refused at the call, so the mod can show its own UI */
    assert(!ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "SUPPORT", AtTestTab, ua));
    strcpy(g_build, "25480438");
    assert(!ApiAddArmoryTab(a, HF_MENU_TABS_LOADOUT, "SUPPORT", AtTestTab, ua) && !ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "", AtTestTab, ua) &&
        !ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "SUPPORT", NULL, ua));
    a->removing = 1; assert(!ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "SUPPORT", AtTestTab, ua)); a->removing = 0;
    g_atState = -1; assert(!ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "SUPPORT", AtTestTab, ua)); g_atState = 1;
    assert(g_atCount == 0);

    *first = ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "SUPPORT", AtTestTab, ua);
    *second = ApiAddArmoryTab(b, HF_ARMORY_TABS_WEAPONS, "GEAR", AtTestTab, ub);
    assert(*first != 0 && *second != 0 && *first != *second);
    assert(ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "T3", AtTestTab, ua) && ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "T4", AtTestTab, ua) &&
        ApiAddArmoryTab(a, HF_ARMORY_TABS_WEAPONS, "T5", AtTestTab, ua) && !ApiAddArmoryTab(b, HF_ARMORY_TABS_WEAPONS, "T6", AtTestTab, ub));
    assert(ApiAddArmoryTab(a, HF_ARMORY_TABS_COSMETICS, "C1", AtTestTab, ua) && ApiAddArmoryTab(a, HF_ARMORY_TABS_COSMETICS, "C2", AtTestTab, ua) &&
        !ApiAddArmoryTab(a, HF_ARMORY_TABS_COSMETICS, "C3", AtTestTab, ua));
}

/* HellForge's own pages: SKINS and two mod pages fill the categories' free places, a page's label shows only while a mod
 * has a tab there, and each page shows its own tabs, calls its own mod and keeps to itself. */
static void AtTestPages(HfMod* a, HfMod* b, uint8_t* screen)
{
    static char ua[] = "a", ub[] = "b";
    uint8_t* bar = screen + kAtBars[AT_ARMORY].bar;
    const uintptr_t at = (uintptr_t)bar;
    const int categories = HF_ARMORY_TABS_CATEGORIES;
    AtTab tabs[AT_LABELS];
    uint32_t count, ids[AT_LABELS];
    assert(!ApiAddArmoryTab(a, HF_ARMORY_TABS_SKINS + 1, "CLUBS", AtTestTab, ua)); /* no such page yet */
    assert(!ApiAddArmoryPage(a, "") && !ApiAddArmoryPage(a, NULL) && ApiAddArmoryPage(a, "SKINS") == HF_ARMORY_TABS_SKINS);
    const uint32_t melee = ApiAddArmoryPage(a, "MELEE"), drones = ApiAddArmoryPage(b, "DRONES");
    assert(melee == HF_ARMORY_TABS_SKINS + 1 && drones == melee + 1 && ApiAddArmoryPage(b, "MELEE") == melee);
    assert(!ApiAddArmoryPage(b, "HATS") && !ApiAddArmoryPage(b, "BOOTS") && g_atPages[3].label[0] == 0); /* the bar is full */
    assert(AtTabsOf(categories, tabs) == 0); /* empty pages: no labels */
    const uint32_t clubs = ApiAddArmoryTab(a, melee, "CLUBS", AtTestTab, ua), knives = ApiAddArmoryTab(b, melee, "KNIVES", AtTestTab, ub);
    const uint32_t guard = ApiAddArmoryTab(b, drones, "GUARD", AtTestTab, ub);
    assert(clubs && knives && guard && AtTabsOf(categories, tabs) == 2 && tabs[0].text == g_atPages[1].text && tabs[1].text == g_atPages[2].text);

    /* on the overview, from MELEE to DRONES: the page that opens is the one picked last */
    const uint32_t labels[2] = {tabs[0].text, tabs[1].text};
    AtTestBar(bar, categories, labels, 2, 5);
    AtFollow(AT_ARMORY, at);
    assert(g_atOwn == 1 && g_atPage == 1);
    AtTestBar(bar, categories, labels, 2, 6);
    AtFollow(AT_ARMORY, at);
    assert(g_atOwn == 1 && g_atPage == 2);
    AtTestBar(bar, categories, labels, 2, 0);
    AtFollow(AT_ARMORY, at);
    assert(g_atOwn == 0);

    /* the MELEE page up: its tabs alone, followed and asked again; DRONES's label there is not its own */
    g_atOwn = 2; g_atPage = 1;
    const int page = (int)AT_PAGE_LIST + 1;
    assert(AtTabsOf(page, tabs) == 2 && tabs[0].handle == clubs && tabs[1].handle == knives);
    const uint32_t shown[2] = {tabs[0].text, tabs[1].text};
    AtTestBar(bar, page, shown, 2, 1);
    assert(AtShown(AT_ARMORY, at, &count, ids) == page && count == 2 && !AtGameIndex(AT_ARMORY, at, 0));
    g_atTestCalls[0] = 0;
    AtFollow(AT_ARMORY, at);
    char want[64];
    snprintf(want, sizeof want, "b%u+b%u+", knives, knives);
    assert(g_atActive == knives && AtPageRepick() && !strcmp(g_atTestCalls, want));
    g_atPage = 2;
    assert(AtShown(AT_ARMORY, at, &count, ids) == -1 && !AtPageRepick());
    AtForget(b);
    assert(AtTabsOf(categories, tabs) == 1 && tabs[0].text == labels[0]); /* DRONES lost its only tab */
    g_atOwn = 0; g_atPage = 0; g_atActive = 0;
}

static void ArmoryTabsFixture(void)
{
    HfMod a = {0}, b = {0}; strcpy(a.id, "test.a"); strcpy(b.id, "test.b");
    char build[sizeof g_build], want[64];
    strcpy(build, g_build);
    static AtTab saved[AT_TABS];
    memcpy(saved, g_atTabs, sizeof saved);
    const uint32_t savedCount = g_atCount, savedActive = g_atActive;
    const int state = g_atState, skins = g_atOwn;
    uintptr_t game = g_atGame;
    AtSelectFn select = g_atSelect;
    LONG ticking = InterlockedExchange(&g_atTicking, 1); /* no tick is registered: the fixture follows the bar itself */
    LONG texts = g_apiTextCount;
    AtPage pages[AT_PAGES];
    memcpy(pages, g_atPages, sizeof pages);
    for (uint32_t i = 0; i < AT_PAGES; i++) g_atPages[i] = (AtPage){.label = {0}};
    strcpy(g_atPages[0].label, "SKINS");
    g_atCount = 0; g_atActive = 0; g_atState = 0; g_atOwn = 0;
    uint32_t first, second, count, ids[AT_LABELS];
    AtTab tabs[AT_LABELS];
    AtTestTabs(&a, &b, &first, &second);
    assert(AtTabsOf(HF_ARMORY_TABS_WEAPONS, tabs) == 5 && tabs[0].handle == first && tabs[1].handle == second && tabs[0].mod == &a && tabs[1].mod == &b);
    assert(AtTabsOf(HF_ARMORY_TABS_ARMOUR, tabs) == 0 && AtTabsOf(HF_ARMORY_TABS_COSMETICS, tabs) == 2);
    AtTabsOf(HF_ARMORY_TABS_WEAPONS, tabs);
    uint32_t labels[2] = {tabs[0].text, tabs[1].text}, strange[2] = {tabs[0].text, 0x9999u};
    assert(labels[0] != 0 && labels[1] != 0 && labels[0] != labels[1]);

    /* the list a bar shows: by its vanilla labels, with or without mods' after them; none for an empty or unknown bar */
    g_atGame = (uintptr_t)AtTestGame();
    uint8_t* screen = calloc(1, kAtBars[AT_ARMORY].bar + AT_BAR_INDEX + 8);
    assert(screen != NULL);
    uint8_t* bar = screen + kAtBars[AT_ARMORY].bar;
    const uintptr_t at = (uintptr_t)bar;
    assert(AtShown(AT_ARMORY, at, &count, ids) == -1);
    AtTestBar(bar, HF_ARMORY_TABS_WEAPONS, NULL, 0, 0);
    assert(AtShown(AT_ARMORY, at, &count, ids) == HF_ARMORY_TABS_WEAPONS && count == 3);
    assert(AtShown(AT_LOADOUT, at, &count, ids) == -1); /* another screen's bar has other lists */
    AtTestBar(bar, HF_ARMORY_TABS_COSMETICS, labels, 2, 0);
    assert(AtShown(AT_ARMORY, at, &count, ids) == HF_ARMORY_TABS_COSMETICS && count == 8 && ids[7] == labels[1]);
    count = AT_LABELS + 1; memcpy(bar + AT_BAR_COUNT, &count, 4);
    assert(AtShown(AT_ARMORY, at, &count, ids) == -1);
    AtTestBar(bar, HF_ARMORY_TABS_WEAPONS, labels, 2, 0);
    bar[AT_BAR_IDS] ^= 0xFF; /* a first label that is no list's */
    assert(AtShown(AT_ARMORY, at, &count, ids) == -1);

    /* the selection: nothing on a vanilla label; onto a mod's tab, its callback; from one to another, off then on; the
     * Armory closed, off */
    AtTestBar(bar, HF_ARMORY_TABS_WEAPONS, labels, 2, 1);
    g_atTestCalls[0] = 0;
    AtFollow(AT_ARMORY, at);
    assert(g_atActive == 0 && !g_atTestCalls[0]);
    AtTestBar(bar, HF_ARMORY_TABS_WEAPONS, labels, 2, 3);
    AtFollow(AT_ARMORY, at); AtFollow(AT_ARMORY, at);
    snprintf(want, sizeof want, "a%u+", first);
    assert(g_atActive == first && !strcmp(g_atTestCalls, want));
    AtTestBar(bar, HF_ARMORY_TABS_WEAPONS, labels, 2, 4);
    g_atTestCalls[0] = 0;
    AtFollow(AT_ARMORY, at);
    snprintf(want, sizeof want, "a%u-b%u+", first, second);
    assert(g_atActive == second && !strcmp(g_atTestCalls, want));
    g_atTestCalls[0] = 0;
    AtFollow(-1, 0);
    snprintf(want, sizeof want, "b%u-", second);
    assert(g_atActive == 0 && !strcmp(g_atTestCalls, want));
    AtTestBar(bar, HF_ARMORY_TABS_WEAPONS, strange, 2, 4); /* a label there that is not the tab's: nobody's */
    g_atTestCalls[0] = 0;
    AtFollow(AT_ARMORY, at);
    assert(g_atActive == 0 && !g_atTestCalls[0]);

    /* the game's select runs for its own labels only: a mod's index is past the game's tab records */
    AtTestBar(bar, HF_ARMORY_TABS_WEAPONS, labels, 2, 3);
    g_atSelect = AtTestSelect; g_atTestSelects = 0;
    AtSelectDetour((uintptr_t)screen, 2);
    assert(g_atTestSelects == 1 && g_atTestSelected == 2 && g_atActive == first);
    AtSelectDetour((uintptr_t)screen, 3); AtSelectDetour((uintptr_t)screen, 7);
    assert(g_atTestSelects == 1);

    /* a mod taken out: its tabs are on no bar and not called again, the selection leaves its label; the other mod's
     * stay, and a new tab gets a handle no tab had */
    AtForget(&a);
    assert(AtTabsOf(HF_ARMORY_TABS_WEAPONS, tabs) == 1 && tabs[0].handle == second && AtTabsOf(HF_ARMORY_TABS_COSMETICS, tabs) == 0);
    g_atTestCalls[0] = 0;
    AtFollow(AT_ARMORY, at);
    assert(g_atActive == 0 && !g_atTestCalls[0]);
    static char again[] = "a";
    uint32_t next = ApiAddArmoryTab(&a, HF_ARMORY_TABS_WEAPONS, "SUPPORT", AtTestTab, again);
    assert(next > second && next != first && AtTabsOf(HF_ARMORY_TABS_WEAPONS, tabs) == 2 && tabs[1].text == labels[0]);

    AtTestPages(&a, &b, screen);

    VirtualFree((void*)g_atGame, 0, MEM_RELEASE); free(screen);
    memcpy(g_atPages, pages, sizeof pages);
    memcpy(g_atTabs, saved, sizeof saved);
    g_atCount = savedCount; g_atActive = savedActive; g_atState = state; g_atOwn = skins; g_atGame = game; g_atSelect = select;
    strcpy(g_build, build);
    InterlockedExchange(&g_apiTextCount, texts);
    InterlockedExchange(&g_atTicking, ticking);
}
