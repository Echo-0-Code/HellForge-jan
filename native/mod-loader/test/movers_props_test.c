/* One unit's values: mover_set, mover_get and the calls for one value each (movers_props.c, movers_own.c). Included by
 * movers_test.c. */

static float PropGet(uint32_t property, uint32_t part)
{
    float value = -99;
    return ApiMoverGet(&g_mvMod, 5, property, part, &value) ? value : -99;
}

/* Every row has an id of its own and one way to be set; a unit has room for each def value. */
static void PropsTableFixture(void)
{
    uint32_t defs = 0;
    for (size_t i = 0; i < sizeof kMpRows / sizeof kMpRows[0]; i++)
    {
        const MpRow* p = &kMpRows[i];
        assert(MpRowOf(p->id) == p && p->name && p->modes);
        assert((p->set != NULL) + (p->def != 0) + (p->cut != 0) + (p->gun != 0) + (p->read != NULL) == 1 && (p->set == NULL) == (p->get == NULL));
        if (p->def) defs |= 1u << (p->def - 1);
    }
    assert(defs == (1u << MV_OWN) - 1);
}

static void PropsUnitFixture(void)
{
    static const MvUnit none;
    static HfMod other = {.id = "other"};
    const MvDef kept = g_mvDefs[0];
    const LONG count = g_mvDefCount;
    HfMoverDef in = {sizeof in, HF_MOVE_WALK, 77, .drive = {.speed = 4, .acceleration = 2, .brake = 5}, .turn = {.rate = 60}};
    MvConf conf;
    assert(MvRefusal(&in, &conf) == NULL);
    g_mvDefs[0] = MvMade(&g_mvMod, &conf, HF_MOVE_WALK, 0);
    if (count < 1) g_mvDefCount = 1;
    g_mvUnits[0] = (MvUnit){.entity = 5, .def = 1, .started = 1, .rideWant = -1};
    g_mvUnits[1] = (MvUnit){.entity = 6, .def = 1, .started = 1};
    MvUnit* m = &g_mvUnits[0];

    /* a def value: this unit's alone, in add_mover's range, for the mover's mod only */
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_TURN_RATE, 0, 120) && PropGet(HF_MOVER_TURN_RATE, 0) == 120);
    assert(MvDefOf(m)->def.turn_rate == 120 && MvDefOf(m)->def.turn_rate_top == 120 && MvDefOf(&g_mvUnits[1])->def.turn_rate == 60);
    assert(ApiMoverSet(&g_mvMod, 5, HF_MOVER_TURN_RATE, 0, 5000) && ApiMoverSet(&g_mvMod, 5, HF_MOVER_ACCELERATION, 0, NAN));
    assert(ApiMoverSet(&other, 5, HF_MOVER_TURN_RATE, 0, 90) && PropGet(HF_MOVER_TURN_RATE, 0) == 120);
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_BRAKE, 0, 9) && MvDefOf(m)->def.brake == 9 && MvDefOf(m)->def.turn_rate == 120);
    /* the mover defined again: the unit keeps its own values over the new ones */
    char changes[512];
    conf.acceleration = 3;
    assert(MvRedefine(&g_mvMod, 0, &conf, HF_MOVE_WALK, 0, changes, sizeof changes) == NULL);
    assert(MvDefOf(m)->def.acceleration == 3 && MvDefOf(m)->def.brake == 9 && MvDefOf(&g_mvUnits[1])->def.brake == 5);
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_BRAKE, 0, HF_MOVER_OWN) && MvDefOf(m)->def.brake == 5 && m->ownSet);
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_TURN_RATE, 0, HF_MOVER_OWN) && !m->ownSet && MvDefOf(m) == &g_mvDefs[0]);

    /* the shares and holds of any mod, and the calls that came before */
    assert(!ApiMoverSpeed(&other, 5, 0.25f) && PropGet(HF_MOVER_SPEED_SHARE, 0) == 0.25f && m->jet.speedCut == 0.75f);
    assert(ApiMoverSpeed(&other, 5, 1.5f) && ApiMoverThrust(&other, 5, 1) && ApiMoverNozzles(&other, 5, 10)); /* a walker has no thrust */
    assert(!ApiMoverSet(&other, 5, HF_MOVER_SPEED_SHARE, 0, HF_MOVER_OWN) && m->jet.speedCut == 0);
    assert(!ApiMoverHold(&other, 5, 7) && m->hold == 1 && PropGet(HF_MOVER_HOLD, 0) == 1 && !ApiMoverHold(&other, 5, 0) && !m->hold);
    assert(ApiMoverHeight(&other, 5, 0) && !ApiMoverHeight(&other, 5, 90) && m->rideWant == 25 && !ApiMoverHeight(&other, 5, -1) && m->rideWant == -1);
    m->remote = 1;
    assert(ApiMoverHold(&other, 5, 1) && !m->hold && !ApiMoverSpeed(&other, 5, 1));
    m->remote = 0;

    /* ai_drive reaches a unit with values of its own too */
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_BRAKE, 0, 9) && MvDefOf(m)->ai == 0);
    g_mvDefs[0].ai = 1; g_mvDefs[0].arrive = 7; MvOwnAi(0);
    assert(MvDefOf(m)->ai == 1 && MvDefOf(m)->arrive == 7 && MvDefOf(m)->def.brake == 9);
    g_mvDefs[0].def.entity = 77;
    assert(!ApiAiDrive(&g_mvMod, 77, NULL) && MvDefOf(m)->ai == 0);
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_BRAKE, 0, HF_MOVER_OWN));

    /* a refusal for two units in turn is logged once each */
    static const char kWhy[] = "why";
    assert(MpUnsaid(91, MpRowOf(HF_MOVER_HOLD), kWhy) && MpUnsaid(92, MpRowOf(HF_MOVER_HOLD), kWhy));
    assert(!MpUnsaid(91, MpRowOf(HF_MOVER_HOLD), kWhy) && !MpUnsaid(92, MpRowOf(HF_MOVER_HOLD), kWhy) && MpUnsaid(91, MpRowOf(HF_MOVER_HEIGHT), kWhy));

    /* no such value, unit or part */
    assert(ApiMoverSet(&g_mvMod, 5, 999, 0, 1) && ApiMoverSet(&g_mvMod, 9, HF_MOVER_HOLD, 0, 1) && ApiMoverSet(&g_mvMod, 5, HF_MOVER_HOLD, 1, 1));
    assert(PropGet(999, 0) == -99 && PropGet(HF_MOVER_HOLD, 1) == -99 && PropGet(HF_MOVER_NOZZLES, 0) == -99);

    /* its mod is taken out */
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_SPEED, 0, 6) && m->ownSet);
    MvOwnAgain(0, 1);
    assert(!m->ownSet && MvDefOf(m)->def.speed == 4);

    g_mvDefs[0] = kept; g_mvDefCount = count;
    g_mvUnits[0] = g_mvUnits[1] = none;
}

static void PropsGunFixture(void)
{
    static const MvUnit none;
    const LONG guns = g_kitGunCount;
    const MvDef kept = g_mvDefs[0];
    const KitGun first = g_kitGuns[0];
    g_mvDefs[0] = SpeedWalker(); g_mvDefs[0].def.entity = 77;
    g_mvUnits[0] = (MvUnit){.entity = 5, .def = 1, .started = 1};
    g_kitGuns[0] = (KitGun){.mod = &g_mvMod, .def = {.entity = 77, .rounds = 50, .projectile = 3, .fire_rate = 300, .spread = 1}};
    g_kitGunCount = 1;
    assert(PropGet(HF_MOVER_GUN_RATE, 1) == 300 && PropGet(HF_MOVER_GUN_SPREAD, 1) == 1 && PropGet(HF_MOVER_GUN_ROUNDS, 1) == 50 && PropGet(HF_MOVER_GUN_RATE, 0) == -99);
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_GUN_RATE, 1, 900) && PropGet(HF_MOVER_GUN_RATE, 1) == 900 && ApiMoverSet(&g_mvMod, 5, HF_MOVER_GUN_RATE, 1, 9000));
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_GUN_SPREAD, 0, 4) && PropGet(HF_MOVER_GUN_SPREAD, 1) == 4);
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_GUN_ROUNDS, 1, 7) && PropGet(HF_MOVER_GUN_ROUNDS, 1) == 7);
    assert(!ApiMoverSet(&g_mvMod, 5, HF_MOVER_GUN_LOCKED, 1, 1) && PropGet(HF_MOVER_GUN_LOCKED, 1) == 1);
    for (uint32_t p = HF_MOVER_GUN_ROUNDS; p <= HF_MOVER_GUN_SPREAD; p++) assert(!ApiMoverSet(&g_mvMod, 5, p, 1, HF_MOVER_OWN));
    assert(PropGet(HF_MOVER_GUN_RATE, 1) == 300 && PropGet(HF_MOVER_GUN_SPREAD, 1) == 1 && PropGet(HF_MOVER_GUN_ROUNDS, 1) == 50 && PropGet(HF_MOVER_GUN_LOCKED, 1) == 0);
    g_kitGuns[0] = first; g_kitGunCount = guns;
    g_mvDefs[0] = kept; g_mvUnits[0] = none;
}

static void MoversPropsFixture(void)
{
    const DWORD thread = g_gameThread;
    g_gameThread = GetCurrentThreadId();
    PropsTableFixture();
    PropsUnitFixture();
    PropsGunFixture();
    g_gameThread = thread;
}
