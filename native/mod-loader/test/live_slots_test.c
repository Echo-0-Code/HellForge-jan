/* What a mod sets up once and holds by place (live_slots.c): movers with their guns, zones and legs, turrets, status
 * effects, menu tabs, WEAPONRY boxes; and what it sets over the game's: texts, tips, preview fits, trait lines, render
 * callbacks. Each through a refused update, a made one, and the mod taken out and set up again. Included by stats_test.c. */

enum { LST_ENTITY = 0x51075107 };
static const HfMod* g_lstRendered;
static void LstRender(HfMod* mod, void* user) { (void)user; g_lstRendered = mod; }
static void LstDrive(HfMod* mod, uint32_t entity, const HfMoverState* state, float dt, HfMoverPush* push, void* user)
{
    (void)mod, (void)entity, (void)state, (void)dt, (void)push, (void)user;
}
static void LstPicked(HfMod* mod, uint32_t tab, int shown, void* user) { (void)mod, (void)tab, (void)shown, (void)user; }

static void LstOut(HfMod* mod)
{
    InterlockedExchange(&mod->removing, 1);
    ForgetOnGameThread(mod);
}

/* The mod's hellforge_mod_init: value tells its versions apart. */
static uint32_t g_lstEffect, g_lstTab, g_lstBox, g_lstGun, g_lstZone;
static void LstSetup(HfMod* mod, float value, int live)
{
    g_liveSetup = live ? mod : NULL;
    const HfMoverDef mover = {.size = sizeof mover, .entity = LST_ENTITY, .mode = HF_MOVE_WALK, .drive.speed = value, .control.drive = LstDrive};
    assert(ApiAddMover(mod, &mover) == 0);
    assert(ApiMoverClosedSeats(mod, LST_ENTITY, (uint32_t)value) == 0);
    const HfFixedGunDef gun = {.size = sizeof gun, .entity = LST_ENTITY, .projectile = 1, .rounds = (uint32_t)value};
    g_lstGun = ApiAddFixedGun(mod, &gun);
    const HfDamageZoneDef zone = {.size = sizeof zone, .entity = LST_ENTITY, .health = (int32_t)value};
    g_lstZone = ApiAddDamageZone(mod, &zone);
    HfLegsDef legs = {.size = sizeof legs, .entity = (uint32_t)LST_ENTITY, .leg_count = 1, .stride = 1, .speed = value, .duty = 0.5f};
    legs.legs[0].femur = "f", legs.legs[0].tibia = "t";
    ApiAddLegs(mod, &legs);
    const HfTurretDef turret = {.size = sizeof turret, .entity = LST_ENTITY, .aimer = HF_AIM_CUSTOM, .yaw_speed = value};
    assert(ApiAddTurret(mod, &turret) == 0);
    const HfStatusEffect effect = {.size = sizeof effect, .name = "chill", .full = value, .level_count = 1, .levels = {{.enter = 1}}};
    g_lstEffect = ApiAddStatusEffect(mod, &effect);
    g_lstTab = ApiAddMenuTab(mod, HF_MENU_TABS_ARMORY_COSMETICS, "LST", LstPicked, NULL);
    const HfLoadoutBoxDef box = {.size = sizeof box, .label = "LST", .tab = g_lstTab, .user = mod};
    g_lstBox = ApiAddLoadoutBox(mod, &box);
    const HfPreviewFit fit = {.size = sizeof fit, .scale = value};
    assert(ApiSetPreviewFit(mod, 0x7E57u, &fit) == 0);
    const HfMoverCrashDef crash = {.size = sizeof crash, .entity = LST_ENTITY, .safe_speed = value, .wreck_speed = 20};
    assert(ApiAddMoverCrash(mod, &crash) == 0);
    const DrRow drop = {mod, {.entity = LST_ENTITY, .speed = value}};
    const FiRow fly = {mod, {.entity = LST_ENTITY, .speed = value}};
    const SlRow sling = {.mod = mod, .def = {.entity = LST_ENTITY, .line = value}};
    assert(SlotRowPut(mod, &g_drRows[0], &drop, sizeof drop, &g_drRowsNext[0]) && SlotRowPut(mod, &g_fiRows[0], &fly, sizeof fly, &g_fiRowsNext[0]) &&
        SlotRowPut(mod, &g_slRows[0], &sling, sizeof sling, &g_slRowsNext[0]));
    g_drCount = g_fiCount = 1, g_slRowCount = 1;
    const uint32_t trait = (uint32_t)value;
    const char* other;
    assert(ItStore(mod, 0x7E57u, &trait, 1, &other));
    assert(ApiOnRender(mod, LstRender, NULL));
    g_liveSetup = NULL;
}

/* What serves is mod's version `value`, in the first version's places. */
static void LstServes(const HfMod* mod, float value)
{
    const LONG m = MvSlotOf(LST_ENTITY, g_mvDefCount);
    assert(m >= 0 && g_mvDefs[m].mod == mod && !g_mvDefs[m].gone && g_mvDefs[m].def.speed == value && g_mvDefs[m].def.drive != NULL);
    int seats = 0;
    for (LONG i = 0; i < g_seatsCount; i++) seats += g_seats[i].entity == LST_ENTITY && g_seats[i].closed == (uint32_t)value;
    assert(seats == 1);
    const KitGun* gun = &g_kitGuns[g_kitGunCount - 1];
    assert(gun->mod == mod && !gun->orphan && gun->slot == 0 && gun->def.rounds == (uint32_t)value);
    const KitZone* zone = &g_kitZones[g_kitZoneCount - 1];
    assert(zone->mod == mod && !zone->orphan && zone->slot == 0 && zone->def.health == (int32_t)value);
    const LgDef* legs = LgDefOf((uint32_t)LST_ENTITY);
    assert(legs != NULL && legs->mod == mod && !legs->gone && legs->def.speed == value);
    const TrDef* turret = &g_trDefs[g_trDefCount - 1];
    assert(turret->mod == mod && !turret->gone && turret->def.yaw_speed == value);
    const SeEffect* effect = &g_se[g_seCount - 1];
    assert(effect->mod == mod && !effect->gone && effect->def.full == value && effect->def.name == effect->name && !strcmp(effect->name, "chill"));
    assert(g_lbBoxes[g_lbCount - 1].mod == mod && g_lbBoxes[g_lbCount - 1].user == mod);
    const CrRow* crash = CrRowOf(LST_ENTITY);
    const FiRow* fly = FiRowOf(LST_ENTITY);
    const SlRow* sling = SlRowOf(LST_ENTITY);
    assert(crash && crash->mod == mod && crash->def.safe_speed == value && fly && fly->mod == mod && fly->def.speed == value);
    assert(DrRowOf(LST_ENTITY) == 0 && g_drRows[0].mod == mod && g_drRows[0].def.speed == value && sling && sling->mod == mod && sling->def.line == value);
    PreviewFitRow fit;
    assert(PreviewFitFind(0x7E57u, &fit) && fit.scale == value);
    assert(ItCardOf(0x7E57u) != NULL && ItCardOf(0x7E57u)->ids[0] == (uint32_t)value);
}

static void LiveTakeoverFixture(void)
{
    static HfMod mods[3];
    for (int i = 0; i < 3; i++) { strcpy(mods[i].id, "lst"); mods[i].loaded = 1; mods[i].log = INVALID_HANDLE_VALUE; }
    HfMod *was = &mods[0], *refused = &mods[1], *now = &mods[2];
    const LONG saved[] = {g_mvDefCount, g_kitGunCount, g_kitZoneCount, g_lgDefCount, g_trDefCount, g_seCount, g_jpCallbackCount, g_seatsCount};
    const LONG savedTicking[] = {g_mvTicking, g_hvHooked, g_trTicking, g_seTicking, g_atTicking}, savedLoaded = g_fired[HF_EVENT_GAME_LOADED];
    const uint32_t savedTabs = g_atCount, savedBoxes = g_lbCount, savedFits = g_previewFitCount, savedCards = g_itCardCount;
    const int savedEdits = g_editCount;
    const LONG savedRows[] = {g_drCount, g_fiCount, (LONG)g_slRowCount, (LONG)g_crCount};
    assert(savedRows[0] == 0 && savedRows[1] == 0 && savedRows[2] == 0);
    g_mvTicking = g_hvHooked = g_trTicking = g_seTicking = g_atTicking = 1; /* no ticks and hooks of the real ones here */
    g_fired[HF_EVENT_GAME_LOADED] = 0;

    LstSetup(was, 3, 0);
    const uint32_t effect = g_lstEffect, tab = g_lstTab, box = g_lstBox, gun = g_lstGun, zone = g_lstZone;
    assert(effect && tab && box && gun == 1 && zone == 1);
    LstServes(was, 3);
    g_fired[HF_EVENT_GAME_LOADED] = 1;

    /* an update that is refused after its set-up: the running version keeps all of it */
    LstSetup(refused, 4, 1);
    assert(g_lstEffect == effect && g_lstBox == box && g_lstGun == 1 && g_lstZone == 1 && g_lstTab == tab + 1);
    assert(SeOwn(refused, effect, "fixture") != SeOwn(was, effect, "fixture"));
    LstOut(refused);
    LstServes(was, 3);
    assert(g_mvDefs[MvSlotOf(LST_ENTITY, g_mvDefCount)].next == NULL && g_se[effect - 1].next == NULL);
    assert(!g_drRowsNext[0] && !g_fiRowsNext[0] && !g_slRowsNext[0] && !g_crRowsNext[g_crCount - 1]);

    /* one that is made: the new version's take the same places when the old one goes, and nothing calls the old one */
    LstSetup(now, 5, 1);
    assert(g_lstEffect == effect && g_lstBox == box && g_lstGun == 1 && g_lstZone == 1 && g_lstTab == tab + 2);
    LstOut(was);
    LstServes(now, 5);
    assert(g_atTabs[tab - 1].kind == AT_KIND_GONE && g_atTabs[tab + 1].mod == now);
    for (LONG i = 0; i < g_jpCallbackCount; i++) assert(g_jpCallbacks[i].mod != was && g_jpCallbacks[i].mod != refused);

    /* taken out: the places stay and do nothing; set up again, the mod has them back */
    LstOut(now);
    assert(!CrRowOf(LST_ENTITY) && !FiRowOf(LST_ENTITY) && DrRowOf(LST_ENTITY) < 0 && !SlRowOf(LST_ENTITY));
    const LONG mover = MvSlotOf(LST_ENTITY, g_mvDefCount);
    assert(g_mvDefs[mover].gone && g_mvDefs[mover].def.drive == NULL && g_kitGuns[g_kitGunCount - 1].orphan && g_kitZones[g_kitZoneCount - 1].orphan);
    assert(g_trDefs[g_trDefCount - 1].gone && g_se[effect - 1].gone && g_lbBoxes[g_lbCount - 1].tab == 0);
    assert(g_previewFitCount == savedFits && g_itCardCount == savedCards);
    InterlockedExchange(&now->removing, 0);
    LstSetup(now, 6, 1);
    assert(g_lstEffect == effect && g_lstBox == box && g_lstGun == 1 && g_lstZone == 1 && g_lstTab == tab + 3);
    LstServes(now, 6);
    assert(g_mvDefCount == saved[0] + 1 && g_kitGunCount == saved[1] + 1 && g_kitZoneCount == saved[2] + 1 && g_lgDefCount == saved[3] + 1);
    assert(g_trDefCount == saved[4] + 1 && g_seCount == saved[5] + 1 && g_atCount == savedTabs + 4 && g_lbCount == savedBoxes + 1);
    LstOut(now);
    g_atCount = AT_TABS; /* the table used up: the mod's own old places serve again, another mod's do not */
    assert(AtPlace(now, HF_MENU_TABS_ARMORY_COSMETICS, AT_TABS) == tab - 1);
    static HfMod other = {.id = "lst.other"};
    assert(AtPlace(&other, HF_MENU_TABS_ARMORY_COSMETICS, AT_TABS) == AT_TABS);

    g_mvDefCount = saved[0], g_kitGunCount = saved[1], g_kitZoneCount = saved[2], g_lgDefCount = saved[3];
    g_trDefCount = saved[4], g_seCount = saved[5], g_jpCallbackCount = saved[6], g_seatsCount = saved[7];
    g_drCount = savedRows[0], g_fiCount = savedRows[1], g_slRowCount = (uint32_t)savedRows[2], g_crCount = (uint32_t)savedRows[3];
    g_atCount = savedTabs, g_lbCount = savedBoxes, g_editCount = savedEdits;
    g_mvTicking = savedTicking[0], g_hvHooked = savedTicking[1], g_trTicking = savedTicking[2], g_seTicking = savedTicking[3], g_atTicking = savedTicking[4];
    g_fired[HF_EVENT_GAME_LOADED] = savedLoaded;
    puts("PASS live slots: a refused update leaves the running version's movers, guns, zones, legs, turrets, effects and boxes; a made one takes their places; "
        "off and on has them back");
}

static const char* LstText(uint32_t id)
{
    for (int i = g_textCount - 1; i >= 0; i--) if (g_texts[i].id == id) return g_texts[i].text;
    return NULL;
}

static int OptionsChanged(HfMod* mod, const char* id, double want)
{
    double v = -1;
    return ApiGetOption(mod, id, &v) && v == want;
}

/* A live update adds the options again: the version before keeps them until it is out, also when the update is refused. */
static void LiveOptionsUpdate(HfMod* mod, HfOption* def, uint32_t at)
{
    static HfMod newer;
    strcpy(newer.id, mod->id), newer.log = INVALID_HANDLE_VALUE;
    assert(ApiAddOption(mod, def) == 2 && g_options[at].mod == mod);
    def->value = 3;
    for (int made = 0; made < 2; made++)
    {
        g_liveSetup = &newer;
        assert(ApiAddOption(&newer, def) == 2 && g_options[at].mod == mod && g_options[at].fallback == 2);
        g_liveSetup = NULL;
        OptionsForget(made ? mod : &newer);
        assert(!g_options[at].gone && g_options[at].next.mod == NULL && g_options[at].mod == (made ? &newer : mod));
    }
    assert(g_options[at].fallback == 3);
    OptionsForget(&newer);
    assert(g_options[at].gone);
}

/* A mod's options: back to what they were added with, unlisted while the mod is out, listed again with their values. */
static void LiveOptionsFixture(void)
{
    static HfMod mod;
    strcpy(mod.id, "lst.options"), mod.log = INVALID_HANDLE_VALUE;
    HfOption def = {.size = sizeof def, .kind = HF_OPTION_SLIDER, .id = "size", .label = "Size", .value = 2, .min = 0, .max = 5, .step = 0.5};
    assert(ApiAddOption(&mod, &def) == 1);
    ApiResetOptions(&mod);
    assert(OptionsChanged(&mod, "size", 2) && ApiSetOption(&mod, "size", 3.5) && OptionsChanged(&mod, "size", 3.5));
    assert(ApiResetOptions(&mod) == 1 && ApiResetOptions(&mod) == 0 && OptionsChanged(&mod, "size", 2));
    const uint32_t at = (uint32_t)g_optionCount - 1;
    const LONG lists = g_optionLists;
    HfLuaOption out = {.size = sizeof out};
    assert(hellforge_lua_option(at, &out) && ApiSetOption(&mod, "size", 4) && g_optionLists == lists);
    g_options[at].user = &mod;
    OptionsForget(&mod);
    assert(g_options[at].onChange == NULL && g_options[at].user == NULL);
    assert(!hellforge_lua_option(at, &out) && g_optionLists == lists + 1);
    assert(ApiAddOption(&mod, &def) == 2 && hellforge_lua_option(at, &out) && out.value == 4 && g_optionLists == lists + 2);
    ApiResetOptions(&mod);
    OptionsForget(&mod);
    LiveOptionsUpdate(&mod, &def, at);
    assert(MtDecimals(0, 1) == 0 && MtDecimals(0, 0.25) == 2 && MtDecimals(0.125, 0.5) == 3 && MtDecimals(0, 0.00001) == 5);
    puts("PASS live options: reset to the values they were added with, and unlisted while their mod is out");
}

/* Texts over the game's: the one set last shows, and one taken out uncovers the one below; tips taken out come back. */
static void LiveTextsForgetFixture(void)
{
    static HfMod mods[2];
    strcpy(mods[0].id, "lst.a"); strcpy(mods[1].id, "lst.b");
    const uint32_t id = 0x7E570001u, removed = g_tipsRemovedCount;
    assert(AddTextAs(&mods[0], "a", id) == id && AddTextAs(&mods[1], "b", id) == id && !strcmp(LstText(id), "b"));
    const int count = g_textCount;
    TipsForget(&mods[1]);
    assert(!strcmp(LstText(id), "a"));
    assert(AddTextAs(&mods[1], "b2", id) == id && g_textCount == count && !strcmp(LstText(id), "b2")); /* its place again */
    /* the newest set_text shows, whoever set one first, and adds no entry */
    assert(AddTextAs(&mods[0], "a2", id) == id && g_textCount == count && !strcmp(LstText(id), "a2"));
    assert(AddTextAs(&mods[1], "b2", id) == id && g_textCount == count && !strcmp(LstText(id), "b2"));
    assert(TipTakeOut(&mods[0], 0x7E570002u) && TipTakeOut(&mods[1], 0x7E570002u) && g_tipsRemovedCount == removed + 2);
    TipsForget(&mods[0]);
    assert(!strcmp(LstText(id), "b2") && g_tipsRemovedCount == removed + 1);
    TipsForget(&mods[1]);
    assert(LstText(id) == NULL && g_tipsRemovedCount == removed);
    puts("PASS live texts: a mod's texts over the game's and the tips it took out go with it");
}
