/* SDK 91, add_sling: a helicopter with a load on its line (movers_sling.c), and what the calls refuse
 * (movers_sling_api.c). Included by movers_test.c, after fly_in_test.c (FlyInCraft: the LH-2 Courier's numbers). */

#define SLING_BODY 0xA0000001u

/* The craft as the engine moves it: a point with its mass. HellForge's pushes land here. */
static struct { float p[3], v[3], mass, pushed[3]; } g_slingCraft;
static float g_slingPut[3]; /* where the load was placed last, in its parent's frame */

static void SlingImpulse(uint32_t actor, const float* push, const float* at)
{
    (void)at;
    assert(actor == SLING_BODY);
    for (int k = 0; k < 3; k++) { g_slingCraft.v[k] += push[k] / g_slingCraft.mass; g_slingCraft.pushed[k] += push[k]; }
}
static void SlingPut(uint32_t unit, int node, const float* p) { (void)unit; (void)node; memcpy(g_slingPut, p, 12); }

static const HfSlingCargo kSlingRack = {.entity = 0x5052, .mass = 544, .top = 1.5f, .drag_area = 1};

typedef struct SlingEnd { float drop, over, swing, thrust, climbed, worst; } SlingEnd;

/* The craft hovers at 40 m, takes the load (NULL: none), flies off at 20 m/s, stops and hovers; then `up` seconds of climb. */
static SlingEnd SlingRun(const HfSlingCargo* cargo, float rate, float up)
{
    static MvUnit m;
    const MvConf d = FlyInCraft();
    const float dt = 1.0f / rate;
    SlingEnd end = {0};
    memset(&m, 0, sizeof m);
    memset(g_slLoads, 0, sizeof g_slLoads);
    memset(&g_slingCraft, 0, sizeof g_slingCraft);
    g_mvDefs[0].def = d;
    g_slRows[0] = (SlRow){.mod = &g_mvMod, .def = {.entity = d.entity, .cargo_count = 1, .hook = {0, 0.1f, -0.5f}, .line = 8, .reach = 10, .max_mass = 544, .climb_rate = 1.3f}};
    g_slRowCount = 1;
    m.def = 1; m.entity = 5; m.body = SLING_BODY; m.driver = HF_DRIVER_SEAT; m.flPitch = 1; m.flWant = 40;
    g_slingCraft.mass = d.hover.mass; g_slingCraft.p[2] = 40;
    if (cargo != NULL)
        g_slLoads[0] = (SlLoad){.cargo = 9, .craft = 5, .unit = 3, .kind = *cargo, .line = 8, .want = 8, .p = {0, 0.1f, 40 - 0.5f - 7.9f}, .par = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}}};
    const SlLoad* l = &g_slLoads[0];
    const float hoverFrom = 75, climbTo = hoverFrom + up;
    float before = 0;
    for (float t = 0; t < climbTo; t += dt)
    {
        float* v = g_slingCraft.v, * p = g_slingCraft.p;
        const float w[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, p[0], p[1], p[2], 1}, om[3] = {0}, at[3] = {v[0], v[1], v[2]};
        const float want = t > 10 && t < 25 ? 20.0f : 0;
        if (t >= hoverFrom && m.lift == 0) { before = p[2]; m.lift = 1; }
        SlCarry(&m, w, at, om, d.hover.mass, dt);
        const float az = FlHeliHeave(&m, &d, p, p[2], at[2], dt);
        v[1] += MvClamp(want - at[1], -4.5f, 4.5f) * dt;
        v[0] += MvClamp(-at[0], -4.5f, 4.5f) * dt;
        v[2] += (az - (1 - d.hover.carried) * MV_G) * dt;
        for (int k = 0; k < 3; k++) p[k] += v[k] * dt;
        if (t < hoverFrom) end.drop = fmaxf(end.drop, fabsf(p[2] - 40));
        end.thrust = fmaxf(end.thrust, az);
        end.worst = fmaxf(end.worst, fabsf(v[0]) + fabsf(v[2]));
        assert(isfinite(p[2]) && isfinite(l->p[2]));
        if (cargo == NULL) continue;
        const float r[3] = {l->p[0] - p[0], l->p[1] - p[1] - 0.1f, l->p[2] - p[2] + 0.5f};
        end.over = fmaxf(end.over, sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]) - 8);
        if (t > hoverFrom - 5 && t < hoverFrom) end.swing = fmaxf(end.swing, hypotf(r[0], r[1]));
        assert(fabsf(g_slingPut[2] - (l->p[2] - 1.5f)) < 1e-3f);
    }
    end.climbed = g_slingCraft.p[2] - before;
    for (int k = 0; k < 3; k++) assert(fabsf(m.crash.push[k] - g_slingCraft.pushed[k]) < 1); /* its line's pull is no impact */
    return end;
}

/* 544 kg, the most its rotor lifts, at every frame rate; and the same flight with an empty hook. */
static void SlingFlightFixture(void)
{
    static const float kRates[] = {30, 60, 120, 240};
    for (size_t i = 0; i < sizeof kRates / sizeof kRates[0]; i++)
    {
        const SlingEnd full = SlingRun(&kSlingRack, kRates[i], 8), empty = SlingRun(NULL, kRates[i], 3);
        printf("sling %3.0f/s: height off %.2f m, line over %.3f m, swing left %.3f m, thrust %.2f g, climbed %.1f m; empty: off %.4f m, climbed %.1f m\n",
            (double)kRates[i], (double)full.drop, (double)full.over, (double)full.swing, (double)(full.thrust / MV_G), (double)full.climbed,
            (double)empty.drop, (double)empty.climbed);
        assert(full.drop < 2.5f);
        assert(full.over < 0.15f);
        assert(full.swing < 0.3f);
        assert(full.thrust <= 1.5f * MV_G * 1.05f);
        assert(full.climbed > 2 && full.climbed < 10.4f);
        assert(empty.drop < 0.01f && empty.climbed > 1);
    }
}

/* A loose box: the game's body of 5 kg goes as a load of 100 kg does, the craft another machine's. */
static void SlingBodyFixture(void)
{
    SlLoad l = {.cargo = 9, .kind = {.mass = 100, .body_mass = 5}, .line = 8, .want = 8, .p = {3, 0, 33}};
    const float hook[3] = {0, 0, 40}, hv[3] = {0}, dt = 1.0f / 60;
    float p[3] = {3, 0, 33}, v[3] = {0}, far_off = 0;
    for (int i = 0; i < 60 * 40; i++)
    {
        float dir[3], push[3];
        memcpy(l.p, p, 12); memcpy(l.v, v, 12);
        if (SlSwing(&l, hook, hv, 0, dt, dir) > 0)
        {
            SlBodyPush(&l, v, dt, push);
            for (int k = 0; k < 3; k++) v[k] += push[k] / 5;
        }
        v[2] -= MV_G * dt;
        for (int k = 0; k < 3; k++) p[k] += v[k] * dt;
        far_off = fmaxf(far_off, sqrtf(p[0] * p[0] + (p[2] - 40) * (p[2] - 40)));
    }
    assert(far_off < 8.1f && fabsf(p[0]) < 0.05f && fabsf(p[2] - 32) < 0.1f);
}

/* Let go it falls, slides out and lies still on the ground; a wall stops it; a line from further off is reeled in. */
static void SlingGroundFixture(void)
{
    SlLoad l = {.cargo = 9, .kind = kSlingRack, .p = {0, 0, 10}, .v = {6, 0, 0}};
    const float dt = 1.0f / 60;
    int steps = 0;
    while (l.still <= SL_REST_S && steps++ < 1200) { SlWeigh(&l, dt); SlMove(&l, 0, 2, dt); }
    assert(steps < 400 && l.p[2] == 2 + 1.5f && l.p[0] > 5 && l.p[0] < 15);
    l.v[0] = 5;
    SlMove(&l, 1, 2, dt);
    assert(l.v[0] == 0);
    const float shelf[3] = {l.p[0] + 0.4f, l.p[1] - 0.4f, l.p[2] - 1.0f}, under[3] = {l.p[0], l.p[1], l.p[2] - 1.8f}, beside[3] = {l.p[0] + 1.5f, l.p[1], l.p[2] - 1.0f};
    assert(SlStandsOn(&l, shelf) && !SlStandsOn(&l, under) && !SlStandsOn(&l, beside)); /* a rack's own box; what it comes down on; a crate */
    l = (SlLoad){.kind = kSlingRack, .line = 9.5f, .want = 8, .p = {0, 0, 0}};
    const float hook[3] = {0, 0, 5}, hv[3] = {0};
    float dir[3];
    assert(SlPull(hook, hv, 1240, &l, dt, dir) == 0); /* slack */
    l.v[2] = -400;
    assert(SlPull(hook, hv, 1240, &l, dt, dir) > 0 && dir[2] == 1);
}

static void SlingRefusalFixture(void)
{
    const MvConf heli = FlyInCraft();
    MvConf plane = heli;
    plane.mode = HF_MOVE_PLANE;
    HfSlingCargo cargo = kSlingRack;
    const HfSlingDef good = {.size = sizeof good, .entity = 0x1234, .cargo = &cargo, .cargo_count = 1, .max_mass = 544};
    HfSlingDef in = good;
    SlRow row = {0};
    assert(SlRefusal(&in, &heli, &row) == NULL);
    assert(row.def.line == 8 && row.def.reach == 10 && row.def.climb_rate == 1.3f && row.def.cargo == NULL && row.cargo[0].mass == 544);
    assert(SlRefusal(&in, &plane, &row) != NULL && SlRefusal(&in, NULL, &row) != NULL && SlRefusal(NULL, &heli, &row) != NULL);
    in.max_mass = 700; /* over the rotor's spare 620 kg */
    assert(SlRefusal(&in, &heli, &row) != NULL);
    in = good; in.line = 50;
    assert(SlRefusal(&in, &heli, &row) != NULL);
    in = good; in.cargo_count = 0;
    assert(SlRefusal(&in, &heli, &row) != NULL);
    static HfSlingCargo many[HF_SLING_CARGO + 1];
    for (unsigned i = 0; i <= HF_SLING_CARGO; i++) { many[i] = cargo; many[i].entity = 0x100 + i; }
    in = good; in.cargo = many; in.cargo_count = HF_SLING_CARGO;
    assert(SlRefusal(&in, &heli, &row) == NULL && row.cargo[HF_SLING_CARGO - 1].entity == 0x100 + HF_SLING_CARGO - 1);
    in.cargo_count++;
    assert(SlRefusal(&in, &heli, &row) != NULL);
    in = good; in.size = 8;
    assert(SlRefusal(&in, &heli, &row) != NULL);
    cargo.mass = 0;
    in = good;
    assert(SlRefusal(&in, &heli, &row) != NULL);
}

/* A word from another machine: broken ones are dropped, and a load it let go is let go here where it says. */
static void SlingWordFixture(void)
{
    SlWord word = {1, SL_LIES, 0xFFFF, 0xFFFF, {1, 2, 3}, {0, 0, 0}};
    g_slInboxCount = 0;
    SlReceive(0, (const uint8_t*)&word, sizeof word - 1);
    word.p[0] = NAN;
    SlReceive(0, (const uint8_t*)&word, sizeof word);
    word.p[0] = 1; word.what = 9;
    SlReceive(0, (const uint8_t*)&word, sizeof word);
    assert(g_slInboxCount == 0);
    word.what = SL_LIES;
    SlReceive(0, (const uint8_t*)&word, sizeof word);
    assert(g_slInboxCount == 1);
    SlTake(); /* no such load here */
    assert(g_slInboxCount == 0);
}

/* The Courier sinks onto a rack on its line: before its skids are down at the rack's 1.9 m (the hook at 2.2 m), the rack
 * is clear of the hull, on the side it was on. */
static void SlingClearFixture(void)
{
    static const float kPose[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    static const float kRates[] = {30, 60, 120}, kSinks[] = {1, 4.5f}, kSides[] = {0, -0.2f, 0.6f, -1.2f, 3.0f};
    for (int r = 0; r < 3; r++) for (int s = 0; s < 2; s++) for (int n = 0; n < 5; n++)
    {
        const float dt = 1.0f / kRates[r], side = kSides[n], way = side < -0.3f ? -1.0f : 1.0f;
        SlLoad l = {.cargo = 9, .kind = kSlingRack, .line = 8, .want = 8, .p = {side, 0.3f, 1.5f}};
        float hook[3] = {0, 0, 9};
        for (int i = 0; i < 20 * 120; i++)
        {
            hook[2] = fmaxf(hook[2] - kSinks[s] * dt, 0.25f);
            SlWeigh(&l, dt);
            SlClear(&l, kPose, hook, dt);
            SlMove(&l, 0, 0, dt);
            if (hook[2] <= 2.2f) assert(l.p[0] * way > 1.7f);
        }
        assert(l.p[0] * way < 3.2f && l.p[1] == 0.3f && l.v[0] * way < 0.05f && l.still > SL_REST_S);
    }
    float hook[3] = {0, 0, 9};
    SlLoad l = {.cargo = 9, .kind = kSlingRack, .p = {0.5f, 0, 1.5f}};
    assert(!SlClear(&l, kPose, hook, 1.0f / 60)); /* the hook well over it */
    hook[2] = 1;
    l.p[1] = -6;
    assert(!SlClear(&l, kPose, hook, 1.0f / 60)); /* trailing behind the craft */
}

static uint8_t SlingUnitAlive(uint32_t unit) { return unit == 3; } /* only the low byte is the game's answer */

/* A load destroyed on its line goes before its craft moves it: by its entity, or by its unit alone. */
static void SlingGoneFixture(void)
{
    static uint8_t gens[16], manager[0x90];
    const uint32_t size = sizeof gens;
    uintptr_t p = (uintptr_t)gens;
    memcpy(manager + 0x80, &size, 4); memcpy(manager + 0x88, &p, 8);
    uint8_t* exe = (uint8_t*)VirtualAlloc(NULL, EVP_EXE_ENTITIES + 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(exe != NULL);
    p = (uintptr_t)manager; memcpy(exe + EVP_EXE_ENTITIES, &p, 8);
    const uintptr_t was = g_evpExe;
    g_evpExe = (uintptr_t)exe; g_mvAlive = SlingUnitAlive;
    memset(g_slLoads, 0, sizeof g_slLoads);
    const SlLoad load = {.cargo = 9, .craft = 5, .unit = 3, .kind = kSlingRack};
    g_slLoads[0] = load;
    SlSweep();
    assert(SlLoadOf(5) == &g_slLoads[0]); /* it is there */
    gens[9] = 1; /* the entity's place holds another now */
    SlSweep();
    assert(SlLoadOf(5) == NULL && SlLoadFor(9) == NULL);
    gens[9] = 0;
    g_slLoads[0] = load; g_slLoads[0].unit = 4;
    SlSweep();
    assert(SlLoadOf(5) == NULL);
    g_evpExe = was; g_mvAlive = NULL;
    VirtualFree(exe, 0, MEM_RELEASE);
}

static void SlingFixture(void)
{
    const HvImpulseFn impulse = g_hvImpulse;
    const MvPosFn put = g_mvPos;
    const MvConf was = g_mvDefs[0].def;
    g_hvImpulse = SlingImpulse; g_mvPos = SlingPut;
    SlingRefusalFixture();
    SlingGroundFixture();
    SlingClearFixture();
    SlingBodyFixture();
    SlingFlightFixture();
    SlingWordFixture();
    SlingGoneFixture();
    g_hvImpulse = impulse; g_mvPos = put; g_mvDefs[0].def = was;
    g_slRowCount = 0;
    memset(g_slRows, 0, sizeof g_slRows);
    memset(g_slLoads, 0, sizeof g_slLoads);
}
