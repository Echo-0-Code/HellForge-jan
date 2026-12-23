/* SDK 90, add_fly_in: where a called-in craft starts (movers_fly_in.c) and how it flies to its spot and lands
 * (movers_arrive.c). Included by movers_test.c. */

/* The LH-2 Courier's numbers. */
static MvConf FlyInCraft(void)
{
    HfMoverDef in = {.size = sizeof(HfMoverDef), .mode = HF_MOVE_HELI, .entity = 0x1234, .body.mass = 1240, .drive.speed = 60, .drive.acceleration = 4.5f,
        .turn.rate = 60, .heli.thrust_max = 1.5f, .heli.ceiling = 60, .heli.climb_rate = 10, .heli.gear_height = 0.3f};
    MvConf d;
    assert(MvRefusal(&in, &d) == NULL);
    return d;
}

static float FlyInFlat(float x, float y, float top) { (void)x; (void)y; (void)top; return 20; }
static float FlyInHill(float x, float y, float top) { (void)x; (void)top; return y < -150 ? 120.0f : 20.0f; } /* a ridge to the south */
static float FlyInValley(float x, float y, float top) { (void)top; return x * x + y * y > 150 * 150 ? 150.0f : 20.0f; } /* ridges all round */
static float FlyInUnread(float x, float y, float top) { (void)x; (void)y; (void)top; return -1e9f; }

static void FlyInPlanFixture(void)
{
    const HfFlyInDef def = {.size = sizeof def, .entity = 1, .from_distance = 400, .from_height = 60, .speed = 60, .land_rate = 1.5f};
    const float spot[3] = {10, 0, 20}, north[2] = {0, 1};
    const BrMap map = {0, 560, 1024};
    float start[3];
    MvArrive a;
    FiPlan(&def, spot, north, &map, FlyInFlat, &a, start);
    assert(a.phase == FA_COMING && a.spot[0] == 10 && a.spot[2] == 20 && a.cruise == 80 && a.speed == 60 && a.sink == 1.5f);
    assert(fabsf(start[0] - 10) < 0.1f && fabsf(start[1] + 400) < 0.1f && start[2] == 80); /* it comes from behind the way the drop faces */
    FiPlan(&def, spot, north, &map, FlyInHill, &a, start);
    assert(a.cruise == 80 && start[1] > -150); /* round the ridge, no higher */
    FiPlan(&def, spot, north, &map, FlyInValley, &a, start);
    assert(a.cruise >= 150 + 10 && start[2] == a.cruise); /* no way round: over it */
    FiPlan(&def, spot, north, &map, FlyInUnread, &a, start);
    assert(a.cruise == 80 && fabsf(start[1] + 400) < 0.1f);
    const float south[3] = {0, -900, 20};
    FiPlan(&def, south, north, &map, FlyInFlat, &a, start);
    assert(start[1] > -1000 && fabsf(start[0]) < 1000); /* never past the map's edge */
    const BrMap small = {0, 60, 100};
    FiPlan(&def, spot, north, &small, FlyInFlat, &a, start);
    assert(fabsf(start[0]) < 100 && fabsf(start[1]) < 100 && start[2] == 80);
}

/* The spot the game chose is in the beacon's record, exactly 800 m under the point it spawns at. */
static void FlyInSpotFixture(void)
{
    static uint8_t record[0x700];
    const float at[3] = {150, 80, 830}, chosen[3] = {30, 10, 30}, beacon[3] = {28, 12, 31}, stale[3] = {30, 10, 200};
    float spot[3];
    memcpy(record + 0x610, chosen, 12); memcpy(record + 0x3A8, beacon, 12);
    assert(FiSpot(at, record, spot) && memcmp(spot, chosen, 12) == 0);
    memcpy(record + 0x610, stale, 12); /* left from another call: the beacon itself */
    assert(FiSpot(at, record, spot) && memcmp(spot, beacon, 12) == 0);
    memset(record, 0, sizeof record);
    const float far_away[3] = {5000, 80, 830};
    assert(!FiSpot(far_away, record, spot) && !FiSpot(at, NULL, spot));
}

typedef struct FlyInEnd { int landed; float time, off, sink, lowest, top; } FlyInEnd;

/* Flies the plan with a body of its own at `rate` updates a second; `ground` gives the height under it. `held`: its engine
 * gives no horizontal push. */
static FlyInEnd FlyInRun(const float start[3], MvArrive a, float (*ground)(float, float, float), float rate, int held)
{
    const MvConf d = FlyInCraft();
    FlyInEnd e = {0, 0, 0, 0, 1e9f, 0};
    FaNow now = {{start[0], start[1], start[2]}, {0, 0, 0}, 0, 0};
    now.yaw = atan2f(-(a.spot[0] - start[0]), a.spot[1] - start[1]);
    const float dt = 1 / rate;
    for (; e.time < 200 && !e.landed; e.time += dt)
    {
        FaPush push;
        const float under = ground(now.p[0], now.p[1], 0);
        now.gap = now.p[2] - under;
        a.ahead = fmaxf(under, ground(now.p[0] + now.v[0] * 2, now.p[1] + now.v[1] * 2, 0));
        e.landed = FaStep(&a, &d, &now, d.thrust_max, dt, &push);
        if (held) push.a[0] = push.a[1] = 0;
        assert(push.a[2] <= MV_G * d.thrust_max + 1e-3f && push.a[2] >= 0);
        now.v[0] += push.a[0] * dt; now.v[1] += push.a[1] * dt; now.v[2] += (push.a[2] - MV_G) * dt;
        now.yaw += push.yawRate * dt;
        for (int k = 0; k < 3; k++) now.p[k] += now.v[k] * dt;
        const float off = hypotf(now.p[0] - a.spot[0], now.p[1] - a.spot[1]);
        if (off > 40) e.lowest = fminf(e.lowest, now.p[2] - ground(now.p[0], now.p[1], 0));
        e.top = fmaxf(e.top, hypotf(now.v[0], now.v[1]));
        if (now.p[2] < under + 0.3f) { e.sink = fmaxf(e.sink, -now.v[2]); now.p[2] = under + 0.3f; now.v[2] = 0; }
    }
    e.sink = fmaxf(e.sink, -now.v[2]);
    e.off = hypotf(now.p[0] - a.spot[0], now.p[1] - a.spot[1]);
    return e;
}

static void FlyInFlightFixture(void)
{
    const HfFlyInDef def = {.size = sizeof def, .entity = 1, .from_distance = 400, .from_height = 60, .speed = 60, .land_rate = 1.5f};
    const float spot[3] = {10, 0, 20}, north[2] = {0, 1};
    const BrMap map = {0, 560, 1024};
    float start[3];
    MvArrive a;
    for (float rate = 30; rate < 200; rate += 38)
    {
        FiPlan(&def, spot, north, &map, FlyInFlat, &a, start);
        const FlyInEnd flat = FlyInRun(start, a, FlyInFlat, rate, 0);
        assert(flat.landed && flat.off < 1 && flat.sink < 2 && flat.time > 10 && flat.time < 45 && flat.lowest > 8);
        assert(flat.top <= 61);
        FiPlan(&def, spot, north, &map, FlyInValley, &a, start);
        const FlyInEnd valley = FlyInRun(start, a, FlyInValley, rate, 0);
        assert(valley.landed && valley.off < 1 && valley.sink < 2 && valley.lowest > 3);
        const FlyInEnd stuck = FlyInRun(start, a, FlyInFlat, rate, 1); /* it can't get there: down where it is */
        assert(stuck.landed && stuck.off > 300 && stuck.sink < 2);
    }
}

/* Its pilot never arms crash damage or its rotors' strikes; whoever takes the seat gets the craft as it flies. */
static void FlyInTakeFixture(void)
{
    MvUnit* m = calloc(1, sizeof *m);
    assert(m != NULL);
    m->arrive.phase = FA_COMING; m->driver = HF_DRIVER_NONE; m->pos[2] = 50; m->arrive.spot[2] = 20;
    FaDriver(m);
    assert(m->driver == HF_DRIVER_ARRIVE && m->arrive.phase == FA_COMING);
    m->driver = HF_DRIVER_AI;
    FaDriver(m);
    assert(m->driver == HF_DRIVER_ARRIVE);
    m->driver = HF_DRIVER_SEAT;
    FaDriver(m);
    assert(m->driver == HF_DRIVER_SEAT && m->arrive.phase == 0);
    free(m);
}

static void FlyInRefusalFixture(void)
{
    const MvConf heli = FlyInCraft();
    MvConf plane = heli;
    plane.mode = HF_MOVE_PLANE;
    HfFlyInDef in = {.size = sizeof in, .entity = 0x1234}, d;
    assert(FiRefusal(&in, &heli, &d) == NULL);
    assert(d.from_distance == 400 && d.from_height == 60 && d.speed == 60 && d.land_rate == 1.5f);
    assert(FiRefusal(&in, &plane, &d) != NULL && FiRefusal(&in, NULL, &d) != NULL && FiRefusal(NULL, &heli, &d) != NULL);
    in.speed = 61;
    assert(FiRefusal(&in, &heli, &d) != NULL);
    in.speed = 30; in.from_distance = 20;
    assert(FiRefusal(&in, &heli, &d) != NULL);
    in.from_distance = 0; in.from_height = 500;
    assert(FiRefusal(&in, &heli, &d) != NULL);
    in.from_height = 0; in.land_rate = 9;
    assert(FiRefusal(&in, &heli, &d) != NULL);
    in.land_rate = 0; in.size = 8;
    assert(FiRefusal(&in, &heli, &d) != NULL);
}

/* The game's spawn block gets the start pose, facing the spot; a cargo spawned inside its transport's spawn, a spawn on
 * another thread's call and one outside a call-in keep theirs. */
static void FlyInSpawnFixture(void)
{
    static uint8_t record[0x700];
    const float at[3] = {0, 0, 820}, chosen[3] = {0, 0, 20};
    memcpy(record + 0x610, chosen, 12);
    _Alignas(16) uint8_t info[0x58] = {1}, was[0x58];
    const float pose[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 820, 1};
    memcpy(info + 8, pose, 64); memcpy(was, info, sizeof was);
    g_fiRows[0] = (FiRow){NULL, {.size = sizeof(HfFlyInDef), .entity = 0x77, .from_distance = 400, .from_height = 60, .speed = 60, .land_rate = 1.5f}};
    g_fiCount = 1;
    FiSpawnBegin(5, 0x77, info); FiSpawnEnd();
    assert(memcmp(info, was, sizeof was) == 0);
    FiCallBegin(at, record);
    FiSpawnBegin(4, 0x11, info); /* its Pelican, which spawns the cargo inside its own spawn */
    FiSpawnBegin(5, 0x77, info); FiSpawnEnd();
    FiSpawnEnd();
    assert(memcmp(info, was, sizeof was) == 0);
    FiSpawnBegin(6, 0x77, info); FiSpawnEnd();
    FiCallEnd();
    float to[16];
    memcpy(to, info + 8, 64);
    assert(fabsf(hypotf(to[12], to[13]) - 400) < 0.5f && to[14] == 80);
    assert(fabsf(to[12] + to[4] * 400) < 0.5f && fabsf(to[13] + to[5] * 400) < 0.5f); /* its nose at the spot */
    MvUnit* m = calloc(1, sizeof *m);
    assert(m != NULL);
    m->entity = 5;
    FiSpawned(m);
    assert(m->arrive.phase == 0);
    m->entity = 6;
    FiSpawned(m);
    assert(m->arrive.phase == FA_COMING && m->arrive.spot[2] == 20);
    m->arrive.phase = 0;
    FiSpawned(m); /* taken once */
    assert(m->arrive.phase == 0);
    free(m);
    g_fiCount = 0;
}

static void FlyInFixture(void)
{
    FlyInRefusalFixture();
    FlyInSpotFixture();
    FlyInPlanFixture();
    FlyInTakeFixture();
    FlyInSpawnFixture();
    FlyInFlightFixture();
}
