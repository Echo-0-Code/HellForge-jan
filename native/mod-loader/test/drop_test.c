/* SDK 93, add_orbital_drop (movers_drop.c): where a vehicle lands and how it falls and brakes. Included by movers_test.c,
 * after fly_in_test.c. */

static float DropFlat(float x, float y, float top) { (void)x; (void)y; (void)top; return 20; }
static float DropUnread(float x, float y, float top) { (void)x; (void)y; (void)top; return -1e9f; }
static float DropHill(float x, float y, float top) { (void)y; (void)top; return x < 25 ? 20 + 0.5f * (25 - x) : 20; } /* level from x = 25 on */
static float DropRock(float x, float y, float top) { (void)top; return hypotf(x - 3, y) < 1.5f ? 24 : 20; }
static float DropRoof(float x, float y, float top) { (void)y; (void)top; return x > 4 ? 45 : 20; }
static float DropRough(float x, float y, float top) { (void)top; return 20 + 3 * sinf(x) * cosf(y); }

static float DropGap(float x, float y, float top) { (void)y; (void)top; return fabsf(x - 9) > 13 ? 28 : 20; } /* cliffs either side: it fits only 8 to 10 m along x */
static float DropShelf(float x, float y, float top) { (void)top; return hypotf(x - 10, y) < 14 ? 20 : hypotf(x + 30, y) < 14 ? 20 : 20 + 5 * (sinf(x) > 0); } /* two level places, 10 and 30 m off */

static float DropDish(float x, float y, float top) { (void)top; return 20 + 0.3f * fmaxf(hypotf(x - 5, y - 5) - 2, 0); } /* least rough at 5, 5: between the grid's places */

static HfOrbitalDropDef DropDef(void)
{
    const MvConf c = {.mode = HF_MOVE_TRACKS, .hover.mass = 400000};
    const HfOrbitalDropDef in = {.size = sizeof in, .entity = 1, .radius = 12};
    HfOrbitalDropDef d;
    assert(DrRefusal(&in, &c, &d) == NULL);
    return d;
}

static void DropPlaceFixture(void)
{
    const HfOrbitalDropDef d = DropDef();
    float at[3] = {0, 0, 20};
    assert(d.uneven == 3 && d.search == 40 && DrPlan(&d, at, NULL, DropFlat) == 0 && at[2] == 20);
    assert(DrPlan(&d, at, NULL, DropHill) > 20 && at[0] >= 25 && at[0] < 40); /* off the slope, no farther than it needs */
    float rock[3] = {0, 0, 20};
    const float moved = DrPlan(&d, rock, NULL, DropRock);
    assert(moved > 5 && moved < 25 && hypotf(rock[0] - 3, rock[1]) >= 12);
    float gap[3] = {0, 0, 20};
    assert(DrPlan(&d, gap, NULL, DropGap) < 10.1f && fabsf(gap[0] - 9) <= 1.1f && g_drGrid.rough == 0); /* a narrow place near by, not a wide one far off */
    float shelf[3] = {0, 0, 20};
    assert(DrPlan(&d, shelf, NULL, DropShelf) < 12.5f && shelf[0] > 7 && g_drGrid.rough <= d.uneven);
    float roof[3] = {0, 0, 20};
    DrPlan(&d, roof, NULL, DropRoof);
    assert(roof[0] <= 4 - 12 + 0.1f && roof[0] > -20); /* never on the roof beside it */
    float rough[3] = {0, 0, 20};
    DrPlan(&d, rough, NULL, DropRough); /* nowhere level: somewhere all the same */
    assert(hypotf(rough[0], rough[1]) <= 41);
    HfOrbitalDropDef flat = d;
    flat.uneven = 2.9f;
    float dish[3] = {0, 0, 20};
    DrPlan(&flat, dish, NULL, DropDish); /* 3.0 m there at best, 3.4 at the grid's nearest place */
    assert(hypotf(dish[0] - 5, dish[1] - 5) < 0.9f && g_drGrid.rough < 3.3f);
    float none[3] = {7, 8, 20};
    assert(DrPlan(&d, none, NULL, DropUnread) == 0 && none[0] == 7 && none[1] == 8 && none[2] == 20);
    const BrMap map = {0, 560, 60};
    float edge[3] = {30, 0, 20};
    DrPlan(&d, edge, &map, DropFlat);
    assert(edge[0] + 12 <= 60 - FI_EDGE + 0.1f);
}

/* A place on or against a vehicle is no place, however level (run 367: the second Anansi landed on the first one's deck). */
static void DropVehiclesFixture(void)
{
    const HfOrbitalDropDef d = DropDef();
    float beside[3] = {100, 50, 20};
    g_drVehicleCount = 0;
    DrVehicle(106, 50, 9);
    const float moved = DrPlan(&d, beside, NULL, DropFlat), away = hypotf(beside[0] - 106, beside[1] - 50);
    assert(moved > 14 && moved < 19 && away >= 12 + 9 && beside[0] < 100 && g_drGrid.crowd == 0); /* the near side, and only as far as it must */
    float rough[3] = {0, 0, 20};
    g_drVehicleCount = 0;
    DrVehicle(6, 0, 9);
    DrPlan(&d, rough, NULL, DropRough); /* nowhere level: still not on the vehicle */
    assert(hypotf(rough[0] - 6, rough[1]) >= 12 + 9 && g_drGrid.crowd == 0);
    float full[3] = {0, 0, 20};
    g_drVehicleCount = 0;
    DrVehicle(3, 0, 60);
    assert(DrPlan(&d, full, NULL, DropFlat) > 35 && full[0] < -35 && g_drGrid.crowd > 25); /* none free: as far off as it can */
    while (g_drVehicleCount < DR_VEHICLES) DrVehicle(500, 500, 9);
    DrVehicle(0, 0, 9);
    assert(g_drVehicleCount == DR_VEHICLES);
    g_drVehicleCount = 0;
}

typedef struct DropEnd { int down; float time, hit, most, leap; } DropEnd; /* leap: the most its speed changed in one update in the air */

/* A body of its own, `kg` times the mass HellForge was told, falls onto ground `rise` metres over its middle's. */
static DropEnd DropRun(const HfOrbitalDropDef* d, float rate, float kg, float rise)
{
    DropEnd e = {0};
    MvDrop s = {0};
    DrNow now = {0, d->from_height};
    const float dt = 1 / rate, step = fminf(dt, HV_STEP_MOST); /* the game's physics drops the rest of a long frame */
    for (; e.time < 100 && !e.down; e.time += dt)
    {
        const float before = now.v, more = s.pushed ? 0 : DrStart(d, now.gap, s.given);
        s.pushed = more <= 0;
        s.given += fmaxf(more, 0);
        now.v -= fmaxf(more, 0);
        e.down = s.pushed && DrStands(&s, d, &now, dt);
        const float up = s.pushed ? DrStep(d, &now, dt) : 0;
        assert(up >= 0 && up <= MV_G + 3 * d->brake);
        e.most = fmaxf(e.most, up);
        now.v += (up / kg - MV_G) * step;
        now.gap += now.v * step;
        e.leap = fmaxf(e.leap, fabsf(now.v - before));
        if (now.gap < rise) { e.hit = fmaxf(e.hit, -now.v); now.gap = rise; now.v = 0; }
    }
    return e;
}

static void DropFallFixture(void)
{
    const HfOrbitalDropDef d = DropDef();
    for (float rate = 15; rate < 200; rate += 37)
        for (float kg = 0.8f; kg < 1.3f; kg += 0.2f)
            for (float rise = 0; rise < 3.1f; rise += 1.5f)
            {
                const DropEnd e = DropRun(&d, rate, kg, rise);
                assert(e.down && e.hit < d.land_speed + 1.5f && e.leap < 5 && (rate < 20 || (e.time > 9 && e.time < 15)));
            }
    assert(DrPace(&d, 700) == 90 && fabsf(DrPace(&d, 0) - 3) < 1e-3f);
    assert(DrBurn(&d, 700) == 0 && DrBurn(&d, 100) == 1 && DrBurn(&d, 1) > 0.2f && DrBurn(&d, 1) < 0.5f);
}

/* A slow last stretch: braked to approach_speed by approach_height, then eased to land_speed, at any frame rate. */
static void DropApproachFixture(void)
{
    const MvConf c = {.mode = HF_MOVE_WALK, .hover.mass = 237000};
    HfOrbitalDropDef in = {.size = sizeof in, .entity = 1, .radius = 10.5f, .land_speed = 1.5f, .approach_height = 20, .approach_speed = 5}, d, plain;
    assert(DrRefusal(&in, &c, &d) == NULL && d.approach_height == 20 && d.approach_speed == 5);
    assert(fabsf(DrPace(&d, 20) - 5) < 0.01f && fabsf(DrPace(&d, 20.001f) - 5) < 0.01f && fabsf(DrPace(&d, 0) - 1.5f) < 0.01f && DrPace(&d, 700) == 90);
    assert(DrBurn(&d, 100) == 1 && DrBurn(&d, 12) > 0.35f && DrBurn(&d, 12) < 0.4f && DrBurn(&d, 1) < DrBurn(&d, 12));
    for (float rate = 15; rate < 200; rate += 37)
        for (float kg = 0.8f; kg < 1.3f; kg += 0.2f)
            for (float rise = 0; rise < 3.1f; rise += 1.5f)
            {
                const DropEnd e = DropRun(&d, rate, kg, rise);
                assert(e.down && e.hit < d.land_speed + 1.5f && e.leap < 5 && (rate < 20 || (e.time > 14 && e.time < 22)));
            }
    /* an older def ends before the two new fields: they are not read */
    in.size = offsetof(HfOrbitalDropDef, approach_height); in.approach_height = 1000; in.land_speed = 0;
    assert(DrRefusal(&in, &c, &plain) == NULL && plain.approach_height == 0 && plain.land_speed == 3);
    in.size = sizeof in; assert(DrRefusal(&in, &c, &d) != NULL); /* 1000 m is no last stretch */
    in.approach_height = 20; in.approach_speed = 0.6f; assert(DrRefusal(&in, &c, &d) != NULL); /* under land_speed */
    in.approach_speed = 0; assert(DrRefusal(&in, &c, &d) == NULL && d.approach_speed == 5);
}

/* Its first updates bring it to its speed in steps the game doesn't take for an impact, at any frame rate. */
static void DropStartFixture(void)
{
    HfOrbitalDropDef d = DropDef();
    float given = 0;
    int updates = 0;
    for (; updates < 100; updates++)
    {
        const float more = DrStart(&d, 700, given);
        if (!(more > 0)) break;
        assert(more <= 4); /* two pushes in one update stay below the 10 m/s that hurt a vehicle */
        given += more;
    }
    assert(given == 90 && updates == 23);
    d.speed = 95; d.brake = 60; /* it brakes before it is that fast: no faster than its height allows */
    assert(DrStart(&d, 20, 0) == 4 && DrStart(&d, 20, DrPace(&d, 20)) <= 0);
}

/* Down, it is let go and its explosion waits for the lock; another machine only follows it. Its mover starts at once, as on
 * a unit a mod set down (MvPlaced): on wheels that roll freely the Anansi slid 7.4 m in the 8 s MvLanded waited (run 340). */
static void DropLandedFixture(void)
{
    MvUnit* m = calloc(1, sizeof *m);
    MvDef* def = calloc(1, sizeof *def);
    HfOrbitalDropDef d = DropDef();
    const float w[16] = {[12] = 5, 6, 27};
    assert(m != NULL && def != NULL);
    d.explosion = 7; d.stand = 2;
    m->drop = (MvDrop){.phase = HF_DROP_BRAKING, .height = 0.5f, .speed = 3, .burn = 0.3f};
    m->vz = -2.25f;
    DrLanded(m, def, &d, w);
    assert(m->drop.phase == HF_DROP_DOWN && m->drop.burn == 0 && m->vz == 0 && g_drBlastCount == 0 && !m->placed);
    m->drop.phase = HF_DROP_BRAKING; m->drop.mine = 1; m->driver = HF_DRIVER_ARRIVE;
    DrLanded(m, def, &d, w);
    assert(m->placed == 1 && m->landWait == 0);
    assert(m->driver == HF_DRIVER_NONE && g_drBlastCount == 1 && g_drBlasts[0].type == 7 && fabsf(g_drBlasts[0].at[2] - 24.5f) < 1e-3f);
    g_drBlastCount = 0;
    free(def);
    free(m);
}

static void DropRefusalFixture(void)
{
    MvConf c = {.mode = HF_MOVE_WALK, .hover.mass = 30000};
    HfOrbitalDropDef in = {.size = sizeof in, .entity = 1}, d;
    assert(DrRefusal(&in, &c, &d) == NULL && d.from_height == 800 && d.speed == 90 && d.uneven == 2);
    assert(DrRefusal(&in, NULL, &d) != NULL && DrRefusal(NULL, &c, &d) != NULL);
    in.speed = 95; in.brake = 5; assert(DrRefusal(&in, &c, &d) != NULL); /* 900 m to stop */
    in.speed = 0; in.brake = 0; in.radius = 40; assert(DrRefusal(&in, &c, &d) != NULL);
    in.radius = 0; c.hover.mass = 0; assert(DrRefusal(&in, &c, &d) != NULL);
    c.hover.mass = 1240; c.mode = HF_MOVE_HELI; assert(DrRefusal(&in, &c, &d) != NULL);
    c.mode = HF_MOVE_BOAT; assert(DrRefusal(&in, &c, &d) != NULL);
}

/* HF_LEGS_CARRIES: a braced walker's guns and zones stand as much lower as its body, along its own up. */
static void CarryFixture(void)
{
    const uint32_t defs = (uint32_t)g_mvDefCount, legs = (uint32_t)g_lgDefCount;
    MvUnit* m = &g_mvUnits[MV_UNITS - 1];
    LgUnit* s = &g_lgUnits[MV_UNITS - 1];
    const MvUnit kept = *m;
    const LgUnit keptLegs = *s;
    assert(defs < MV_DEFS && legs < MV_DEFS);
    memset(&g_lgDefs[legs], 0, sizeof g_lgDefs[legs]);
    g_mvDefs[defs].def.entity = 0x77; g_lgDefs[legs].def.entity = 0x77; g_lgDefs[legs].def.brace_drop = 2;
    m->entity = s->entity = 900; m->def = defs + 1; s->brace = 0.5f;
    InterlockedIncrement(&g_lgDefCount);
    float w[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0.6f, 0.8f, 0, 5, 6, 7, 1};
    LgCarry(m, w);
    assert(w[14] == 7); /* not asked for */
    g_lgDefs[legs].def.flags = HF_LEGS_CARRIES;
    LgCarry(m, w);
    assert(w[12] == 5 && fabsf(w[13] - 5.4f) < 1e-4f && fabsf(w[14] - 6.2f) < 1e-4f);
    InterlockedDecrement(&g_lgDefCount);
    g_mvDefs[defs].def.entity = 0;
    *m = kept; *s = keptLegs;
    assert(LgNode("#62792650") == 0x62792650u && LgNode("hips") == (uint32_t)(Murmur64A("hips", 4) >> 32) && LgNode("") == 0);
}

static void DropFixture(void)
{
    CarryFixture();
    DropPlaceFixture();
    DropVehiclesFixture();
    DropFallFixture();
    DropApproachFixture();
    DropStartFixture();
    DropLandedFixture();
    DropRefusalFixture();
}
