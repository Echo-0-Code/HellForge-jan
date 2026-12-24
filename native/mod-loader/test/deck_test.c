/* SDK 107, decks of moving vehicles (movers_deck.c): the Ark's crafts stand on, leave and land on a carrier that drives,
 * turns, leans and climbs. Included by movers_test.c, after fly_in_test.c. */

#define DECK_BODY 0xA0000002u
#define DECK_CARRIER 77u

/* A rigid body as the engine moves it: v its centre of mass's, `up` over its root along its own up axis and `ahead` along
 * its nose; the world's pose of its root in w. */
typedef struct DeckBody { float w[16], v[3], om[3], ahead, up, mass, inertia[3]; } DeckBody;
static DeckBody g_deckCraft;

static void DeckArm(const DeckBody* b, float r[3]) { for (int i = 0; i < 3; i++) r[i] = b->ahead * b->w[4 + i] + b->up * b->w[8 + i]; }

static void DeckImpulse(uint32_t actor, const float* push, const float* at)
{
    (void)at;
    assert(actor == DECK_BODY);
    for (int k = 0; k < 3; k++) { assert(isfinite(push[k])); g_deckCraft.v[k] += push[k] / g_deckCraft.mass; }
}
static void DeckAngular(uint32_t actor, const float* push)
{
    assert(actor == DECK_BODY);
    for (int a = 0; a < 3; a++)
    {
        static const int kOf[3] = {2, 1, 0}; /* the right axis pitches, ahead rolls, up yaws */
        const float* e = g_deckCraft.w + 4 * a;
        const float s = DkDot(e, push) / (g_deckCraft.inertia[kOf[a]] * g_deckCraft.mass);
        for (int i = 0; i < 3; i++) g_deckCraft.om[i] += e[i] * s;
    }
}

/* A physics step: its centre moves by v, it turns by om. */
static void DeckMove(DeckBody* b, float dt)
{
    float r[3], x[3], c[3];
    DeckArm(b, r);
    for (int i = 0; i < 3; i++) c[i] = b->w[12 + i] + r[i] + b->v[i] * dt;
    for (int a = 0; a < 3; a++)
    {
        DkCross(b->om, b->w + 4 * a, x);
        for (int i = 0; i < 3; i++) b->w[4 * a + i] += x[i] * dt;
    }
    float* f = b->w + 4, * u = b->w + 8, l = sqrtf(DkDot(u, u));
    for (int i = 0; i < 3; i++) u[i] /= l;
    l = DkDot(f, u);
    for (int i = 0; i < 3; i++) f[i] -= l * u[i];
    l = sqrtf(DkDot(f, f));
    for (int i = 0; i < 3; i++) f[i] /= l;
    DkCross(f, u, b->w);
    DeckArm(b, r);
    for (int i = 0; i < 3; i++) b->w[12 + i] = c[i] - r[i];
}

/* What the Ark does at t: 0 stands; 1 pulls away at 0.5 m/s2, drives at 4 m/s, turns at 3 deg/s, brakes at 0.5 m/s2, and
 * all the while leans up to 3 deg and goes over hills at up to 0.6 m/s up and down. */
static void DeckDrive(DeckBody* b, int drives, float t, float dt)
{
    const float speed = !drives ? 0 : t < 18 ? fminf(4, 0.5f * t) : fmaxf(0, 4 - 0.5f * (t - 18)), rate = drives && t > 12 && t < 22 ? 3 * MV_DEG : 0;
    const float lean = drives ? 3 * MV_DEG : 0, a = 0.5f * t, yaw = atan2f(-b->w[4], b->w[5]);
    float r[3], x[3];
    /* toward the lean it should have now, about its level axes */
    const float want[3] = {lean * sinf(a), lean * sinf(0.7f * a), 0}, up[3] = {sinf(want[1]) * cosf(yaw) - sinf(want[0]) * -sinf(yaw), sinf(want[1]) * sinf(yaw) - sinf(want[0]) * cosf(yaw), 1};
    DkCross(b->w + 8, up, x);
    for (int i = 0; i < 2; i++) b->om[i] += (2.0f * x[i] - b->om[i]) * fminf(1, 3 * dt);
    b->om[2] += (rate - b->om[2]) * fminf(1, 8 * dt); /* as MvBodyTick turns it */
    DeckArm(b, r);
    DkCross(b->om, r, x);
    b->v[0] = -sinf(yaw) * speed + x[0]; b->v[1] = cosf(yaw) * speed + x[1];
    b->v[2] = (drives ? 0.6f * sinf(0.4f * t) * speed / 4 : 0) + x[2];
}

typedef struct DeckRun
{
    MvUnit m; const MvDef* def; DeckBody ark; float t, lift; uint32_t noise;
    float off, gapLow, gapHigh, turned, lean; /* the worst since DeckRunFrom: off its spot, over the deck, off its heading, off its up */
    float spot[2], yaw;
} DeckRun;

static MvConf DeckConf(const HfMoverDef* in)
{
    MvConf c;
    const char* why = MvRefusal(in, &c);
    if (why) printf("deck: %s\n", why);
    assert(why == NULL);
    return c;
}

/* The Wren, the Bee, the Beater and the Courser as their mods add them. */
static MvConf DeckCraft(int kind)
{
    HfMoverDef m = {.size = sizeof m, .entity = 0x5053};
    static const float kInertia[4][3] = {{4.209f, 4.285f, 3.489f}, {0.371f, 0.32f, 0.481f}, {5.89f, 1.48f, 5.22f}, {0.298f, 0.248f, 0.304f}};
    memcpy(m.body.unit_inertia, kInertia[kind], 12);
    if (kind == 0)
    {
        m.mode = HF_MOVE_PLANE; m.body.mass = 2200; m.body.side_drag = 3; m.drive.speed = 110; m.drive.acceleration = 6; m.drive.strafe_speed = 5;
        m.turn.radius = 8; m.control.mouse_steer = 1; m.plane.stall_speed = 18; m.plane.wheel_brake = 3.4f; m.plane.air_brake = 3.4f;
        m.plane.bank_max = 60; m.plane.climb_rate = 15; m.plane.gear_height = 0.456f; m.plane.ceiling = 200;
    }
    else if (kind == 1)
    {
        m.mode = HF_MOVE_HELI; m.body.mass = 729; m.body.damping = 1; m.drive.speed = 40; m.drive.reverse_speed = -0.3f; m.drive.acceleration = 5.5f;
        m.drive.strafe_speed = 12; m.turn.rate = 90; m.heli.thrust_max = 1.55f; m.heli.ceiling = 40; m.heli.climb_rate = 12; m.heli.gear_height = 0.3f;
    }
    else if (kind == 2)
    {
        m.mode = HF_MOVE_HOVER; m.body.mass = 9700; m.body.stiffness = 1.2f; m.body.damping = 0.7f; m.body.side_drag = 1; m.body.tilt_limit = 35;
        m.drive.speed = 25; m.drive.reverse_speed = -0.4f; m.drive.acceleration = 2; m.drive.brake = 2; m.drive.strafe_speed = 3; m.turn.rate = 45;
        m.ground.reach = 4.2f; m.ground.step_up = 0.8f; m.hover.height = 0.95f; m.hover.climb_max = 6; m.hover.vent_tilt = 45;
        m.hover.rest_height = 0.42f; m.hover.rest_friction = 0.65f; m.hover.half_width = 1.8f;
    }
    else
    {
        m.mode = HF_MOVE_HOVER; m.body.mass = 504; m.body.stiffness = 3; m.body.damping = 0.9f; m.body.side_drag = 1.5f; m.body.tilt_limit = 20;
        m.drive.speed = 30; m.drive.reverse_speed = -0.3f; m.drive.acceleration = 5.5f; m.drive.brake = 5.5f; m.drive.strafe_speed = 8; m.turn.rate = 120;
        m.ground.reach = 1.5f; m.hover.height = 0.2f; m.hover.height_min = 0.2f; m.hover.height_max = 1.5f; m.hover.climb_rate = 1.5f; m.hover.climb_max = 18;
    }
    return DeckConf(&m);
}

/* `kind` put at (x, y) of the Ark's deck by deck_place, `over` metres too high, the Ark already at time t. */
static void DeckStart(DeckRun* r, int kind, float x, float y, float over, float t)
{
    static MvDef def;
    memset(r, 0, sizeof *r); memset(&g_deckCraft, 0, sizeof g_deckCraft); memset(g_dk, 0, sizeof g_dk);
    def.def = DeckCraft(kind); def.mod = &g_mvMod;
    g_mvDefs[0] = def;
    r->def = &g_mvDefs[0]; r->t = t; r->noise = 1; r->ark.mass = 1;
    g_dk[0].entity = DECK_CARRIER; g_dk[0].mod = &g_mvMod; g_dk[0].body = 1;
    g_dk[0].deck[0].def = (HfDeck){sizeof(HfDeck), 0, 0, 1, {0, 1.5f, 16}, {22, 77.5f}};
    for (int i = 0; i < 4; i++) r->ark.w[5 * i] = 1;
    r->ark.w[14] = 30; r->ark.ahead = 3; r->ark.up = 8;
    DeckBody* c = &g_deckCraft;
    for (int i = 0; i < 4; i++) c->w[5 * i] = 1;
    c->up = 0.4f; c->mass = def.def.hover.mass; memcpy(c->inertia, def.def.unit_inertia, 12);
    const float stands = MvFlier(def.def.mode) ? def.def.hover.height_min : def.def.hover.height;
    c->w[12] = x; c->w[13] = y; c->w[14] = 30 + 16 + stands + over;
    MvUnit* m = &r->m;
    m->def = 1; m->entity = 5; m->unit = 6; m->body = DECK_BODY; m->targetHeight = def.def.hover.height; m->inputAge = 1e9; m->seatAge = 1e9;
    m->deck.placed = 1; m->deck.toCarrier = DECK_CARRIER; m->deck.to[0] = x; m->deck.to[1] = y;
    r->spot[0] = x; r->spot[1] = y;
}

static void DeckRunFrom(DeckRun* r)
{
    r->off = r->turned = r->lean = r->gapHigh = 0; r->gapLow = 1e9f;
    memcpy(r->spot, r->m.deck.at, 8); r->yaw = r->m.deck.yaw;
}

/* One update: the Ark and the craft are read, the craft is pushed, then physics steps. Frames differ
 * by up to a fifth. */
static void DeckTick(DeckRun* r, int drives, float mean)
{
    MvUnit* m = &r->m;
    r->noise = r->noise * 1103515245u + 12345u;
    const float dt = mean * (0.8f + 0.4f * (float)((r->noise >> 16) & 0xFF) / 255.0f);
    DkCarrier* c = &g_dk[0];
    DkMotion(c, r->ark.w, r->ark.v, r->ark.om, dt);
    for (uint32_t i = 0; i < 2; i++)
        if (c->deck[i].def.on) { memcpy(c->deck[i].w, r->ark.w, sizeof r->ark.w); c->deck[i].def.centre[2] += i ? r->lift * dt : 0; DkPlace(c, &c->deck[i], dt); }
    float w[16], v[3], om[3];
    memcpy(w, g_deckCraft.w, sizeof w); memcpy(v, g_deckCraft.v, 12); memcpy(om, g_deckCraft.om, 12);
    memcpy(m->pos, w + 12, 12); m->yaw = atan2f(-w[4], w[5]);
    (MvFlier(r->def->def.mode) ? FlStep : HvStep)(m, r->def, w, v, om, dt);
    r->off = fmaxf(r->off, hypotf(m->deck.at[0] - r->spot[0], m->deck.at[1] - r->spot[1]));
    r->gapLow = fminf(r->gapLow, m->deck.gap); r->gapHigh = fmaxf(r->gapHigh, m->deck.gap);
    r->turned = fmaxf(r->turned, fabsf(MvWrap(m->deck.yaw - r->yaw)));
    r->lean = fmaxf(r->lean, acosf(MvClamp(DkDot(w + 8, m->deck.up), -1, 1)));
    DeckDrive(&r->ark, drives, r->t, dt);
    g_deckCraft.v[2] -= (1 - r->def->def.hover.carried) * MV_G * dt;
    DeckMove(&r->ark, dt);
    DeckMove(&g_deckCraft, dt);
    r->t += dt;
}

static void DeckGo(DeckRun* r, int drives, float seconds, float dt) { for (float t = 0; t < seconds; t += dt) DeckTick(r, drives, dt); }

static void DeckPrint(const DeckRun* r, const char* what, float fps)
{
    printf("deck: %s at %.0f fps: %.3f m off its spot, %.3f to %.3f m over the deck, turned %.2f deg, leaned %.2f deg off it\n", what, (double)fps, (double)r->off,
        (double)r->gapLow, (double)r->gapHigh, (double)(r->turned * MV_RAD), (double)(r->lean * MV_RAD));
}

/* Parked, nobody aboard, through all the Ark does. */
static void DeckParked(int kind, float fps, int down)
{
    static const char* const kName[4] = {"Wren parked", "Bee parked", "Beater parked", "Courser parked"};
    static DeckRun r;
    DeckStart(&r, kind, 14, 60, 0.05f, 0);
    if (down) { r.m.engaged = 1; r.m.targetHeight = r.def->def.rest_height; }
    DeckGo(&r, 1, 4, 1 / fps);
    DeckRunFrom(&r);
    r.spot[0] = 14; r.spot[1] = 60; r.yaw = 0;
    DeckGo(&r, 1, 24, 1 / fps);
    DeckPrint(&r, down ? "Beater set down" : kName[kind], fps);
    const float stands = DkStands(&r.m, &r.def->def);
    assert(r.off < 0.15f && r.turned < 2 * MV_DEG && r.lean < 2 * MV_DEG && r.m.deck.held);
    assert(r.gapLow > stands - 0.15f && r.gapHigh < stands + 0.15f);
}

/* Its pilot aboard with the engine idling as the Ark turns in under it: it slides on its wheels, and holds again. */
static void DeckSeated(void)
{
    static DeckRun r;
    DeckStart(&r, 0, 14, 60, 0, 0);
    DeckGo(&r, 1, 3, 1.0f / 30);
    r.m.driver = HF_DRIVER_SEAT;
    DeckRunFrom(&r);
    DeckGo(&r, 1, 25, 1.0f / 30);
    DeckPrint(&r, "Wren with its pilot, idling", 30);
    assert(r.off < 4 && r.m.deck.held && r.m.deck.speed < 0.1f);
}

/* Spawned on an Ark that already drives and turns, with no speed of its own. */
static void DeckPlaced(int kind)
{
    static DeckRun r;
    DeckStart(&r, kind, -10, -50, 0, 13);
    const float at[2] = {-10, -50};
    DeckGo(&r, 1, 6, 1.0f / 30);
    printf("deck: kind %d placed on a driving Ark: %.3f m off its spot at most\n", kind, (double)r.off);
    assert(r.off < 0.5f && hypotf(r.m.deck.at[0] - at[0], r.m.deck.at[1] - at[1]) < 0.05f);
}

/* The Bee rises off the moving deck, stands in the air over it, comes down again and stays. */
static void DeckHeli(float fps)
{
    static DeckRun r;
    DeckStart(&r, 1, 0, 20, 0, 12);
    DeckGo(&r, 1, 3, 1 / fps);
    r.m.driver = HF_DRIVER_SEAT; r.m.lift = 0.15f;
    float high = 0;
    for (float t = 0; t < 10; t += 1 / fps) { if (r.m.deck.gap > 3) r.m.lift = 0; DeckTick(&r, 1, 1 / fps); high = fmaxf(high, r.m.deck.gap); }
    const float drift = hypotf(r.m.deck.at[0], r.m.deck.at[1] - 20);
    printf("deck: Bee took off at %.0f fps: %.1f m up at most, now %.1f m, %.1f m from its spot\n", (double)fps, (double)high, (double)r.m.deck.gap, (double)drift);
    assert(high > 3 && r.m.deck.gap > 2 && drift < 15 && !r.m.deck.held);
    r.m.lift = -0.15f;
    DeckGo(&r, 1, 14, 1 / fps);
    printf("deck: Bee came down: %.1f m up at %.1f %.1f\n", (double)r.m.deck.gap, (double)r.m.deck.at[0], (double)r.m.deck.at[1]);
    r.m.lift = 0; r.m.driver = HF_DRIVER_NONE;
    DeckGo(&r, 1, 2, 1 / fps);
    DeckRunFrom(&r);
    DeckGo(&r, 1, 4, 1 / fps);
    DeckPrint(&r, "Bee landed", fps);
    assert(r.off < 0.1f && r.gapHigh < 0.45f && r.gapLow > 0.2f && r.m.deck.held);
}

/* The Wren rolls along the moving deck, lifts off and flies away over the bow; then one lands and stops on it. */
static void DeckPlane(float fps)
{
    static DeckRun r;
    DeckStart(&r, 0, 0, -65, 0, 12);
    DeckGo(&r, 1, 3, 1 / fps);
    r.m.driver = HF_DRIVER_SEAT; r.m.throttle = 1; r.m.lift = 0.5f;
    float run = 0, low = 1e9f, t = 0;
    for (; t < 12; t += 1 / fps)
    {
        DeckTick(&r, 1, 1 / fps);
        if (r.m.deck.share > 0 && DkOn(&r.m, &r.def->def)) run = r.m.deck.at[1] + 65;
        if (r.m.deck.carrier) low = fminf(low, r.m.deck.gap);
    }
    printf("deck: Wren took off at %.0f fps after %.0f m, never under %.2f m over the deck, now %.0f m up at %.0f m/s\n", (double)fps, (double)run, (double)low,
        (double)(g_deckCraft.w[14] - r.ark.w[14] - 16), (double)hypotf(g_deckCraft.v[0], g_deckCraft.v[1]));
    assert(run > 20 && run < 100 && low > 0.3f && g_deckCraft.w[14] - r.ark.w[14] > 30);
    DeckStart(&r, 0, 0, -70, 1.5f, 12);
    r.m.deck.placed = 0; r.m.engaged = 1; r.m.jet.launch = HF_LAUNCH_DONE;
    r.m.driver = HF_DRIVER_SEAT; r.m.throttle = -1;
    for (int k = 0; k < 2; k++) DeckTick(&r, 1, 1 / fps);
    memcpy(g_deckCraft.v, (float[3]){0, 24, -1.5f}, 12);
    float slam = 0;
    for (t = 0; t < 16; t += 1 / fps)
    {
        if (r.m.deck.speed < 1 && t > 2) r.m.throttle = 0;
        DeckTick(&r, 1, 1 / fps);
        slam = fmaxf(slam, 0.456f - r.m.deck.gap);
    }
    printf("deck: Wren landed at %.0f fps: stands %.0f m on, its gear in by %.2f m at most, %.2f m/s, held %u\n", (double)fps, (double)(r.m.deck.at[1] + 70),
        (double)slam, (double)r.m.deck.speed, r.m.deck.held);
    assert(r.m.deck.held && r.m.deck.speed < 0.1f && r.m.deck.at[1] < 60 && slam < 0.4f);
}

/* A lift with a Courser and with a Wren on it: 10 m down at 2 m/s and up again. */
static void DeckLift(int kind)
{
    static DeckRun r;
    DeckStart(&r, kind, 26, 10, 0, 12);
    g_dk[0].deck[1].def = (HfDeck){sizeof(HfDeck), 1, 0, 1, {26, 10, 16}, {4, 6}};
    r.m.deck.toIndex = 1;
    DeckGo(&r, 1, 2, 1.0f / 30);
    DeckRunFrom(&r);
    r.lift = -2; DeckGo(&r, 1, 5, 1.0f / 30);
    r.lift = 0; DeckGo(&r, 1, 1, 1.0f / 30);
    const float down = r.m.pos[2] - r.ark.w[14];
    r.lift = 2; DeckGo(&r, 1, 5, 1.0f / 30);
    r.lift = 0; DeckGo(&r, 1, 1, 1.0f / 30);
    DeckPrint(&r, kind ? "Courser on the lift" : "Wren on the lift", 30);
    assert(down < 9 && r.off < 0.3f && r.gapLow > -0.1f && r.gapHigh < 1.0f && r.m.deck.index == 1);
}

/* Off the edge nothing holds it; under a deck nothing lifts it; the calls refuse what makes no deck. */
static void DeckEdges(void)
{
    static DeckRun r;
    DeckStart(&r, 1, 0, 0, 0, 0);
    DeckTick(&r, 0, 0.01f);
    assert(DkUnder(&r.m, 0, 0, 100).c != NULL && DkUnder(&r.m, 23, 0, 100).c == NULL && DkUnder(&r.m, 0, 79.5f, 100).c == NULL);
    assert(DkUnder(&r.m, 0, 0, 40).c == NULL && fabsf(DkSurface(&r.m, 5, 5, 100) - 46) < 0.01f);
    r.m.entity = DECK_CARRIER; /* a carrier never stands on its own deck */
    assert(DkUnder(&r.m, 0, 0, 100).c == NULL);
    HfDeck k = {sizeof k, 0, 0, 1, {0, 0, 0}, {5, 5}};
    assert(DkRefusal(&k) == NULL);
    k.index = HF_DECKS; assert(DkRefusal(&k) != NULL); k.index = 0;
    k.half[0] = 0; assert(DkRefusal(&k) != NULL); k.on = 0; assert(DkRefusal(&k) == NULL);
    k.size = 4; assert(DkRefusal(&k) != NULL && DkRefusal(NULL) != NULL);
    memset(g_dk, 0, sizeof g_dk);
    for (uint32_t i = 1; i <= DK_CARRIERS; i++) assert(DkRow(&g_mvMod, i) != NULL);
    assert(DkRow(&g_mvMod, 99) == NULL && DkRow(&g_mvMod, 3) == &g_dk[2]);
}

static void DeckFixture(void)
{
    const HvImpulseFn impulse = g_hvImpulse;
    const HvAngularFn angular = g_hvAngular;
    const MvDef was = g_mvDefs[0];
    g_hvImpulse = DeckImpulse; g_hvAngular = DeckAngular;
    for (int k = 0; k < 4; k++) { DeckParked(k, 30, 0); DeckPlaced(k); }
    DeckParked(0, 120, 0);
    DeckParked(2, 30, 1);
    DeckSeated();
    DeckHeli(30); DeckPlane(30);
    DeckLift(3); DeckLift(0);
    DeckEdges();
    memset(g_dk, 0, sizeof g_dk);
    g_mvDefs[0] = was; g_hvImpulse = impulse; g_hvAngular = angular;
}
