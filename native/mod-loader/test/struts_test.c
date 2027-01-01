/* SDK 128, wheels on struts (movers_struts.c): a 150 m carrier on twelve 18 m wheels driven over hills, and the same carrier on
 * its four corner springs. Included by movers_test.c, after deck_test.c (DeckMove). */

#define STRUT_UNIT 78u

typedef struct StrutHill { float x, y, high, wide; } StrutHill; /* a round hill of half a cosine */
typedef struct StrutRun { float fps, seconds, speed, slope, rough, turn; StrutHill hill[3]; } StrutRun;
typedef struct StrutSeen { float rise, corner, lean, jerk, end[3], travel[2]; } StrutSeen; /* the most of each, after 1 s; end: height, pitch, roll */
static const StrutRun* g_strutRun;
static DeckBody g_strutBody;

static float StrutGround(float x, float y)
{
    float z = g_strutRun->slope * fmaxf(y - 80, 0) + g_strutRun->rough * (sinf(0.31f * x + 1) * sinf(0.23f * y) + 0.5f * sinf(0.77f * x) * sinf(0.61f * y + 2));
    for (int i = 0; i < 3; i++)
    {
        const StrutHill* h = &g_strutRun->hill[i];
        const float d = h->wide > 0 ? hypotf(x - h->x, y - h->y) / h->wide : 1;
        if (d < 1) z += h->high * 0.5f * (1 + cosf(MV_PI * d));
    }
    return z;
}

static uint32_t StrutSight(HfMod* mod, const float from[3], const float to[3], const HfSight* how, HfSightHit* hit, uint32_t query)
{
    (void)mod; (void)how; (void)query;
    const float z = StrutGround(from[0], from[1]);
    if (from[2] < z || to[2] > z) return HF_SIGHT_CLEAR;
    hit->position[0] = from[0]; hit->position[1] = from[1]; hit->position[2] = z; hit->unit = 0;
    return HF_SIGHT_BLOCKED;
}

static void StrutImpulse(uint32_t actor, const float* push, const float* at)
{
    (void)actor; (void)at;
    for (int k = 0; k < 3; k++) { assert(isfinite(push[k])); g_strutBody.v[k] += push[k] / g_strutBody.mass; }
}
static void StrutAngular(uint32_t actor, const float* push)
{
    (void)actor;
    for (int a = 0; a < 3; a++)
    {
        const float* e = g_strutBody.w + 4 * a;
        const float s = DkDot(e, push) / (g_strutBody.inertia[2 - a] * g_strutBody.mass); /* right pitches, ahead rolls, up yaws */
        for (int i = 0; i < 3; i++) g_strutBody.om[i] += e[i] * s;
    }
}

static HfStruts StrutArk(void)
{
    HfStruts d = {.size = sizeof d, .count = 12, .radius = 9, .up = 3.5f, .down = 3, .soft = 0.3f, .balance = {0, -0.59f, 10.77f}};
    for (int i = 0; i < 12; i++) { d.at[i][0] = i < 6 ? -13 : 13; d.at[i][1] = -62.5f + 25.0f * (float)(i % 6); d.at[i][2] = 8.544f; }
    return d;
}

/* The four corner springs of arca.physics, sag 0.15 m, as the game pushes with them. */
static void StrutSprings(const HfStruts* d, const float ground[HF_STRUTS_MAX], float dt)
{
    DeckBody* b = &g_strutBody;
    static const int kCorner[4] = {0, 5, 6, 11};
    for (int q = 0; q < 4; q++)
    {
        float c[3], r[3], x[3];
        StPoint(b->w, d->at[kCorner[q]], c);
        for (int i = 0; i < 3; i++) r[i] = c[i] - (b->w[12 + i] + b->ahead * b->w[4 + i] + b->up * b->w[8 + i]);
        DkCross(b->om, r, x);
        const float in = ground[kCorner[q]] - c[2] + 0.15f, rate = b->v[2] + x[2], spring = 16.35f * in, damp = (rate < 0 ? 1.4f : 5.2f) * -rate;
        if (in <= 0) continue;
        const float j[3] = {0, 0, (spring + MvClamp(damp, -spring, spring)) * b->mass * dt}, up[3] = {0, 0, j[2]};
        StrutImpulse(0, j, NULL);
        DkCross(r, up, x);
        StrutAngular(0, x);
    }
}

static StrutSeen StrutDrive(const StrutRun* run, int struts)
{
    static MvDef def;
    static MvUnit m;
    static StUnit s;
    StrutSeen seen = {0};
    const HfStruts d = StrutArk();
    DeckBody* b = &g_strutBody;
    g_strutRun = run;
    memset(&def, 0, sizeof def); memset(&m, 0, sizeof m); memset(&s, 0, sizeof s); memset(b, 0, sizeof *b);
    def.def.unit_inertia[0] = 84.36f; def.def.unit_inertia[1] = 183.82f; def.def.unit_inertia[2] = 972.06f;
    def.def.hover.mass = 200e3f; def.mod = &g_mvMod;
    g_mvDefs[0] = def; m.def = 1; m.entity = STRUT_UNIT;
    for (int i = 0; i < 4; i++) b->w[5 * i] = 1;
    b->ahead = -0.59f; b->up = 10.77f; b->mass = 200e3f; memcpy(b->inertia, def.def.unit_inertia, 12);
    b->w[14] = 0.456f;
    s.share = 1;
    const float dt = 1 / run->fps, step = 1 / 120.0f;
    float vz = 0;
    for (float t = 0; t < run->seconds; t += dt)
    {
        for (uint32_t k = 0; k < (s.read ? ST_AT_ONCE : d.count); k++, s.next = (s.next + 1) % d.count)
        {
            float c[3];
            StPoint(b->w, d.at[s.next], c);
            s.ground[s.next] = StGround(&m, &d, c);
        }
        for (uint32_t i = 0; i < d.count; i++)
        {
            float c[3];
            StPoint(b->w, d.at[i], c);
            s.in[i] = s.ground[i] > ST_NO_GROUND ? (s.ground[i] - c[2]) / b->w[10] : -2 * d.down;
            if (t < 1) continue;
            seen.travel[0] = fminf(seen.travel[0], s.in[i]); seen.travel[1] = fmaxf(seen.travel[1], s.in[i]);
        }
        s.read = 1;
        const float fast = fminf(run->speed, 0.4f * t);
        b->v[0] = b->w[4] * fast; b->v[1] = b->w[5] * fast;
        b->om[2] += (run->turn - b->om[2]) * fminf(1, 8 * dt); /* as MvBodyTick does */
        if (struts) StPushBody(&m, &def.def, &d, &s, &(StBody){b->w, b->v, b->om, b->mass, fminf(dt, HV_STEP_MOST)});
        for (float left = fminf(dt, HV_STEP_MOST); left > 1e-5f; left -= step)
        {
            const float h = fminf(left, step);
            if (!struts) StrutSprings(&d, s.ground, h);
            b->v[2] -= MV_G * h;
            DeckMove(b, h);
        }
        const float middle = b->w[14] + 5.5f * b->w[10] - 5.956f;
        if (t < 1) { vz = b->v[2]; continue; }
        seen.rise = fmaxf(seen.rise, middle);
        for (int q = 0; q < 4; q++) seen.corner = fmaxf(seen.corner, middle + (q & 1 ? 13 : -13) * b->w[2] + (q & 2 ? 62.5f : -62.5f) * b->w[6]);
        seen.lean = fmaxf(seen.lean, acosf(fminf(b->w[10], 1)) * MV_RAD);
        seen.jerk = fmaxf(seen.jerk, fabsf(b->v[2] - vz) / dt);
        vz = b->v[2];
        assert(isfinite(b->w[14]) && b->w[10] > 0.8f);
    }
    seen.end[0] = b->w[14] - 0.456f - StrutGround(b->w[12], b->w[13]); seen.end[1] = asinf(b->w[6]) * MV_RAD; seen.end[2] = asinf(b->w[2]) * MV_RAD;
    return seen;
}

static StrutSeen StrutTold(const char* what, const StrutRun* run, int struts)
{
    const StrutSeen s = StrutDrive(run, struts);
    printf("struts: %s, %s at %.0f fps: middle up %.2f m, a corner up %.2f m, leans %.2f deg, %.1f m/s2 at most, wheels %.2f to %.2f m; ends %.2f m over its ground, pitch %.2f roll %.2f\n",
        what, struts ? "12 struts" : "4 springs", (double)run->fps, (double)s.rise, (double)s.corner, (double)s.lean, (double)s.jerk, (double)s.travel[0], (double)s.travel[1],
        (double)s.end[0], (double)s.end[1], (double)s.end[2]);
    return s;
}

static void StrutHills(void)
{
    static const float kFps[3] = {60, 30, 15};
    StrutRun one = {.seconds = 55, .speed = 4, .hill = {{13, 100, 3, 9}}};
    for (int i = 0; i < 3; i++)
    {
        one.fps = kFps[i];
        const StrutSeen s = StrutTold("one 3 m hill under the right wheels", &one, 1);
        assert(s.corner < 0.6f && s.lean < 0.6f && s.jerk < 3 && s.travel[1] < 3.6f);
    }
    one.fps = 60;
    const StrutSeen was = StrutTold("one 3 m hill under the right wheels", &one, 0);
    assert(was.corner > 1.8f);
    StrutRun more = {.fps = 60, .seconds = 60, .speed = 4, .hill = {{13, 100, 3, 9}, {-13, 130, 3, 9}, {10, 150, 2.5f, 12}}, .rough = 0.3f};
    StrutTold("three hills and bumps", &more, 1);
    StrutTold("three hills and bumps", &more, 0);
    for (int i = 0; i < 3; i++)
    {
        StrutRun turns = {.fps = kFps[i], .seconds = 60, .speed = 4, .rough = 0.5f, .turn = 3.4f * MV_DEG, .hill = {{-40, 60, 3, 9}, {-100, 110, 3.5f, 10}, {-60, 30, 3, 8}}};
        const StrutSeen s = StrutTold("turning over hills and bumps", &turns, 1);
        assert(s.corner < 1.5f && s.lean < 2 && s.jerk < 4);
    }
}

/* Stands on level ground at its rest height; a real slope is climbed, not pushed into. */
static void StrutSlopes(void)
{
    StrutRun still = {.fps = 30, .seconds = 20};
    StrutSeen s = StrutTold("standing", &still, 1);
    assert(fabsf(s.end[0]) < 0.05f && fabsf(s.end[1]) < 0.1f && s.corner < 0.05f);
    StrutRun up = {.fps = 30, .seconds = 90, .speed = 4, .slope = 0.18f};
    s = StrutTold("up a 10 degree slope", &up, 1);
    assert(fabsf(s.end[1] - 10.2f) < 0.5f && fabsf(s.end[0]) < 0.6f && s.travel[1] < 4.0f);
    up.fps = 15;
    s = StrutTold("up a 10 degree slope", &up, 1);
    assert(fabsf(s.end[1] - 10.2f) < 0.5f && fabsf(s.end[0]) < 0.6f);
}

static void StrutCalls(void)
{
    HfStruts d = StrutArk();
    assert(StRefusal(&d) == NULL);
    d.count = 2; assert(StRefusal(&d) != NULL);
    d = StrutArk(); d.soft = 4; assert(StRefusal(&d) != NULL);
    d = StrutArk(); d.at[11][1] = NAN; assert(StRefusal(&d) != NULL);
    memset(g_mvDefs, 0, sizeof g_mvDefs[0]); g_mvDefCount = 1;
    g_mvDefs[0].def.entity = 0x77; g_mvDefs[0].def.mode = HF_MOVE_WALK; g_mvDefs[0].mod = &g_mods[1];
    d = StrutArk(); d.size--; assert(ApiMoverStruts(&g_mods[1], 0x77, &d) == 1);
    d = StrutArk(); d.soft = 0;
    assert(ApiMoverStruts(&g_mods[0], 0x77, &d) == 1 && ApiMoverStruts(&g_mods[1], 0x78, &d) == 1); /* another mod's; no mover */
    assert(ApiMoverStruts(&g_mods[1], 0x77, &d) == 0 && fabsf(g_stDefs[0].def.soft - 0.3f) < 1e-6f);
    MvUnit m = {.entity = STRUT_UNIT, .def = 1};
    float value = 0;
    assert(!StTravel(&m, 1, &value));
    StUnit* s = StRoom(STRUT_UNIT);
    s->read = 1; s->travel[11] = -1.5f;
    assert(StTravel(&m, 12, &value) && value == -1.5f && !StTravel(&m, 13, &value) && !StTravel(&m, 0, &value));
    StForget(&g_mods[1]);
    assert(StDefOf(&m) == NULL);
    memset(g_stUnits, 0, sizeof g_stUnits);
    g_mvDefCount = 0; memset(g_mvDefs, 0, sizeof g_mvDefs[0]);
}

static float StrutDry(float x, float y, float z) { (void)x; (void)y; (void)z; return -1e6f; }

static void StrutsFixture(void)
{
    float (*water)(float, float, float) = g_mvWaterAt;
    const HvImpulseFn impulse = g_hvImpulse;
    const HvAngularFn angular = g_hvAngular;
    uint32_t (*sight)(HfMod*, const float[3], const float[3], const HfSight*, HfSightHit*, uint32_t) = g_mvSight;
    g_hvImpulse = StrutImpulse; g_hvAngular = StrutAngular; g_mvSight = StrutSight; g_mvWaterAt = StrutDry;
    StrutHills();
    StrutSlopes();
    g_hvImpulse = impulse; g_hvAngular = angular; g_mvSight = sight; g_mvWaterAt = water;
    StrutCalls();
}
