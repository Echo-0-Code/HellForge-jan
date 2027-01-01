/* SDK 128, deck_launch (movers_catapult.c): a Wren on the Ark's catapult. Included by movers_test.c, after deck_test.c. */

static HfDeckLaunch CatapultArk(void) { return (HfDeckLaunch){sizeof(HfDeckLaunch), DECK_CARRIER, 0, {-12, 44}, 0, 30, 0}; }

/* A Wren stood `x`, `y` and `turned` off the track's start, its pilot aboard with the engine idling, then hooked. */
static void CatapultHook(DeckRun* r, int drives, float x, float y, float turned, float fps)
{
    DeckStart(r, 0, -12 + x, 44 + y, 0, 0);
    r->m.deck.toYaw = turned;
    DeckGo(r, drives, 4, 1 / fps);
    r->m.driver = HF_DRIVER_SEAT;
    const HfDeckLaunch l = CatapultArk();
    assert(CtRefusal(&l) == NULL);
    const char* why = CtHook(&r->m, &l);
    if (why) printf("catapult: %s\n", why);
    assert(why == NULL && r->m.thrown.state == HF_LAUNCH_RAIL);
}

static float CatapultOff(const DeckRun* r) { float a, l; CtTrack(&r->m, &a, &l); return hypotf(a, l); }

/* Drawn into place, held through the Ark's moves, thrown, and flying with nobody at the keys but W. */
static void CatapultThrows(int drives, float fps)
{
    static DeckRun r;
    CatapultHook(&r, drives, 2, -2, 10 * MV_DEG, fps);
    DeckGo(&r, drives, 8, 1 / fps);
    const float off = CatapultOff(&r), turned = fabsf(r.m.deck.yaw);
    assert(r.m.thrown.state == HF_LAUNCH_RAIL && off < CT_READY && turned < CT_READY_YAW);
    r.m.throttle = 1;
    float side = 0, t = 0, low = 1e9f, out = 0, burn = 0;
    const float start = r.ark.w[14];
    for (; t < 12; t += 1 / fps)
    {
        r.m.throttle = 1; r.m.lift = 0;
        DeckTick(&r, drives, 1 / fps);
        float a, l;
        CtTrack(&r.m, &a, &l);
        if (r.m.thrown.state == HF_LAUNCH_BURN) { side = fmaxf(side, fabsf(l)); burn = t; }
        else if (out == 0) out = hypotf(g_deckCraft.v[0] - r.ark.v[0], g_deckCraft.v[1] - r.ark.v[1]);
        if (r.m.deck.carrier) low = fminf(low, r.m.deck.gap);
    }
    printf("catapult: Wren at %.0f fps, the Ark %s: in place within %.2f m and %.1f deg, %.1f s on the track, %.2f m off its line, off at %.1f m/s, never under %.2f m over the deck, %.0f m up after 12 s\n",
        (double)fps, drives ? "drives" : "stands", (double)off, (double)(turned * MV_RAD), (double)burn, (double)side, (double)out, (double)low, (double)(g_deckCraft.w[14] - start - 16));
    assert(r.m.thrown.state == HF_LAUNCH_DONE && side < 0.5f && out > 25 && out < 32 && burn > 1.5f && burn < 3.5f && low > 0.3f && g_deckCraft.w[14] - start - 16 > 8);
}

/* Hooked while it still rolls at 5 m/s: stopped within the reach of the hook, and drawn back. */
static void CatapultCatches(float fps)
{
    static DeckRun r;
    const HfDeckLaunch l = CatapultArk();
    float most = 0;
    DeckStart(&r, 0, -12, 41, 0, 0);
    DeckGo(&r, 0, 3, 1 / fps);
    g_deckCraft.v[1] = 5; r.m.driver = HF_DRIVER_SEAT;
    while (r.m.deck.at[1] < 48) DeckTick(&r, 0, 1 / fps);
    assert(CtHook(&r.m, &l) == NULL);
    for (float t = 0; t < 8; t += 1 / fps) { DeckTick(&r, 0, 1 / fps); most = fmaxf(most, CatapultOff(&r)); }
    printf("catapult: Wren caught at 5 m/s at %.0f fps: %.1f m off at most, then %.2f m\n", (double)fps, (double)most, (double)CatapultOff(&r));
    assert(r.m.thrown.state == HF_LAUNCH_RAIL && most < CT_HOOK_M && CatapultOff(&r) < CT_READY);
}

/* What lets it go again, and that only a throttle closed since it was hooked fires it. */
static void CatapultLetsGo(void)
{
    static DeckRun r;
    const float dt = 1.0f / 30;
    CatapultHook(&r, 0, 0, 0, 0, 30);
    for (int k = 0; k < 90; k++) { r.m.throttle = 1; DeckTick(&r, 0, dt); } /* W still down from driving up */
    assert(r.m.thrown.state == HF_LAUNCH_RAIL && CatapultOff(&r) < CT_READY);
    r.m.throttle = 0; DeckTick(&r, 0, dt);
    r.m.throttle = -1; DeckTick(&r, 0, dt);
    assert(r.m.thrown.state == HF_LAUNCH_NONE && r.m.throttle == -1);

    CatapultHook(&r, 0, 0, 0, 0, 30);
    r.m.driver = HF_DRIVER_NONE;
    for (int k = 0; k < 60; k++) { r.m.throttle = 0; DeckTick(&r, 0, dt); }
    assert(r.m.thrown.state == HF_LAUNCH_NONE);
    CatapultHook(&r, 0, 0, 0, 0, 30);
    r.m.driver = HF_DRIVER_NONE; r.m.throttle = 0; r.m.thrown.run = 30; /* no key for a while, but the seat is taken */
    CtHeld(&r.m, 0, 0, 1);
    assert(r.m.thrown.state == HF_LAUNCH_RAIL);

    CatapultHook(&r, 0, 0, 0, 0, 30);
    r.m.throttle = 0; DeckTick(&r, 0, dt);
    for (int k = 0; k < 240 && r.m.thrown.state != HF_LAUNCH_NONE; k++)
    {
        r.m.throttle = 1;
        DeckTick(&r, 0, dt);
        memset(g_deckCraft.v, 0, 12); /* against something */
    }
    assert(r.m.thrown.state == HF_LAUNCH_NONE);
}

static void CatapultCalls(void)
{
    static DeckRun r;
    HfDeckLaunch l = CatapultArk();
    l.stroke = 2; assert(CtRefusal(&l) != NULL);
    l = CatapultArk(); l.speed = 300; assert(CtRefusal(&l) != NULL);
    l = CatapultArk(); l.index = HF_DECKS; assert(CtRefusal(&l) != NULL);
    l = CatapultArk(); l.at[0] = NAN; assert(CtRefusal(&l) != NULL);
    l = CatapultArk(); l.size = 8; assert(CtRefusal(&l) != NULL);
    l = CatapultArk();
    DeckStart(&r, 0, -2, 44, 0, 0);
    DeckGo(&r, 0, 3, 1.0f / 30);
    assert(CtHook(&r.m, &l) != NULL); /* 10 m aside */
    l.at[0] = -2; l.yaw = 1;
    assert(CtHook(&r.m, &l) != NULL); /* across the track */
    l.yaw = 0; l.speed = 60; l.stroke = 20;
    assert(CtHook(&r.m, &l) == NULL && r.m.thrown.accel == CT_PUSH_MOST);
}

static void CatapultFixture(void)
{
    const HvImpulseFn impulse = g_hvImpulse;
    const HvAngularFn angular = g_hvAngular;
    const MvDef was = g_mvDefs[0];
    static const float kFps[3] = {60, 30, 25}; /* the game steps physics by 50 ms at most, and the frames here differ by a fifth */
    g_hvImpulse = DeckImpulse; g_hvAngular = DeckAngular;
    for (int i = 0; i < 3; i++) for (int drives = 0; drives < 2; drives++) CatapultThrows(drives, kFps[i]);
    CatapultCatches(60); CatapultCatches(25);
    CatapultLetsGo();
    CatapultCalls();
    memset(g_dk, 0, sizeof g_dk);
    g_mvDefs[0] = was; g_hvImpulse = impulse; g_hvAngular = angular;
}
