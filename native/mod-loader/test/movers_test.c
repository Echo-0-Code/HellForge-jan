/* The movers' mode table and config (movers_conf.h, movers_conf.c), and drive maths that read no game state
 * (movers.c MvDrivenShare, MvTracksLimit). Included by stats_test.c. */

/* Every row a mod may pass is complete, and the rows agree with what the shared code assumes of them. */
static void MoversModesFixture(void)
{
    for (uint32_t mode = 0; mode <= MV_MODE_LAST; mode++)
    {
        const MvMode* k = &kMvModes[mode];
        assert(k->kind < sizeof kMvKind / sizeof kMvKind[0]);
        if (k->taken && mode) assert(k->log[0]);
        if (k->flier || k->vessel) assert(k->body == MV_BODY_PUSHED);
        if (k->axles) assert(k->body == MV_BODY_ROOT);
    }
    assert(MvModeOf(MV_MODE_LAST + 1) == &kMvModes[0]);
    assert(MvFlier(HF_MOVE_HELI) && MvFlier(HF_MOVE_PLANE) && !MvFlier(HF_MOVE_HOVER) && !MvFlier(HF_MOVE_BOAT));
    assert(MvVessel(HF_MOVE_BOAT) && !MvVessel(HF_MOVE_HOVER));
    assert(!MvPhysical(HF_MOVE_WALK) && !MvPhysical(HF_MOVE_DRIVE) && !MvPhysical(HF_MOVE_TRACKS) && !MvPhysical(HF_MOVE_DRIVE_4WD));
    assert(MvPhysical(HF_MOVE_HOVER) && MvPhysical(HF_MOVE_WHEELS) && MvPhysical(HF_MOVE_GAME) && MvPhysical(HF_MOVE_BOAT));
    assert(kMvModes[HF_MOVE_DRIVE_FWD].axles == HF_AXLE_FRONT && kMvModes[HF_MOVE_DRIVE_RWD].axles == HF_AXLE_REAR);
}

/* A mode with nothing else set gets its kind's defaults and passes; a retired or unknown mode number is refused. */
static void MoversRefusalFixture(void)
{
    static const uint32_t kOk[] = {0, HF_MOVE_WALK, HF_MOVE_DRIVE, HF_MOVE_HOVER, HF_MOVE_HELI, HF_MOVE_PLANE, HF_MOVE_BOAT, HF_MOVE_TRACKS,
        HF_MOVE_WHEELS, HF_MOVE_GAME};
    for (size_t i = 0; i < sizeof kOk / sizeof kOk[0]; i++)
    {
        HfMoverDef in = {.size = sizeof(HfMoverDef), .mode = kOk[i], .entity = 0x1234};
        MvConf d;
        assert(MvRefusal(&in, &d) == NULL);
        assert(d.entity == 0x1234 && d.mode == (kOk[i] ? kOk[i] : HF_MOVE_WALK));
        if (kOk[i] != HF_MOVE_GAME && kOk[i] != HF_MOVE_PLANE) assert(d.speed == kMvKind[MvModeOf(d.mode)->kind][0]);
    }
    static const uint32_t kNo[] = {4, 5, 6, 10, 11, MV_MODE_LAST + 1, 99};
    for (size_t i = 0; i < sizeof kNo / sizeof kNo[0]; i++)
    {
        HfMoverDef in = {.size = sizeof(HfMoverDef), .mode = kNo[i], .entity = 1};
        MvConf d;
        assert(MvRefusal(&in, &d) != NULL);
    }
    /* a drivetrain picks the internal mode with those axles */
    HfMoverDef fwd = {.size = sizeof(HfMoverDef), .mode = HF_MOVE_DRIVE, .entity = 1, .ground.drivetrain = HF_AXLE_FRONT};
    MvConf d;
    assert(MvRefusal(&fwd, &d) == NULL && d.mode == HF_MOVE_DRIVE_FWD && MvModeOf(d.mode)->axles == HF_AXLE_FRONT);
    /* a speed out of range is refused, not clamped */
    HfMoverDef fast = {.size = sizeof(HfMoverDef), .mode = HF_MOVE_DRIVE, .entity = 1, .drive.speed = 41};
    assert(MvRefusal(&fast, &d) != NULL);
    /* a walking mine of a few kg is a mover too; half a kilogram is the least */
    static const struct { float kg; int taken; } kMass[] = {{0.4f, 0}, {0.5f, 1}, {3.5f, 1}, {5000000, 1}, {5000004, 0}};
    for (size_t i = 0; i < sizeof kMass / sizeof kMass[0]; i++)
    {
        HfMoverDef light = {.size = sizeof(HfMoverDef), .mode = HF_MOVE_WALK, .entity = 1, .body.mass = kMass[i].kg};
        assert((MvRefusal(&light, &d) == NULL) == kMass[i].taken);
        if (kMass[i].taken) assert(d.hover.mass == kMass[i].kg);
    }
}

/* Every mover there is room for gets its guns, zones and closed seats; one more is refused. */
static void MoversRoomFixture(void)
{
    static HfMod mod = {.id = "room", .loaded = 1, .log = INVALID_HANDLE_VALUE};
    const LONG saved[] = {g_mvDefCount, g_kitGunCount, g_kitZoneCount, g_seatsCount, g_mvTicking, g_hvHooked};
    g_mvTicking = g_hvHooked = 1; /* no ticks and hooks of the real ones here */
    assert(MV_DEFS >= 40);
    const uint64_t first = 0x700000000ull;
    for (LONG i = saved[0]; i < MV_DEFS; i++)
    {
        const HfMoverDef mover = {.size = sizeof mover, .entity = first + (uint64_t)i, .mode = HF_MOVE_WALK, .drive.speed = 1 + (float)i / 16};
        assert(ApiAddMover(&mod, &mover) == 0 && g_mvDefCount == i + 1);
        assert(ApiMoverClosedSeats(&mod, mover.entity, 1) == 0);
        const HfFixedGunDef gun = {.size = sizeof gun, .entity = mover.entity, .projectile = 1, .rounds = 1};
        for (uint32_t k = 1; k <= MV_KIT_SLOTS; k++) assert(saved[1] || ApiAddFixedGun(&mod, &gun) == k);
        const HfDamageZoneDef zone = {.size = sizeof zone, .entity = mover.entity, .health = 1};
        for (uint32_t k = 1; k <= 16; k++) assert(saved[2] || ApiAddDamageZone(&mod, &zone) == k);
    }
    for (LONG i = saved[0]; i < MV_DEFS; i++)
        assert(MvSlotOf(first + (uint64_t)i, g_mvDefCount) == i && KitDefOf(first + (uint64_t)i) == (uint32_t)i + 1 && g_mvDefs[i].def.speed == 1 + (float)i / 16);
    const HfMoverDef over = {.size = sizeof over, .entity = first + MV_DEFS, .mode = HF_MOVE_WALK};
    assert(ApiAddMover(&mod, &over) == 1 && g_mvDefCount == MV_DEFS);
    memset(&g_mvDefs[saved[0]], 0, sizeof g_mvDefs[0] * (size_t)(MV_DEFS - saved[0]));
    g_mvDefCount = saved[0]; g_kitGunCount = saved[1]; g_kitZoneCount = saved[2]; g_seatsCount = saved[3];
    g_mvTicking = saved[4]; g_hvHooked = saved[5];
}

/* Drive share on a grade, and the tracks' turn limit. */
static void MoversMathFixture(void)
{
    /* level ground: both drivetrains give the full push */
    assert(MvDrivenShare(HF_AXLE_FRONT | HF_AXLE_REAR, 0, 5) == 1.0f);
    const float fwdUp = MvDrivenShare(HF_AXLE_FRONT, 0.3f, 5), rwdUp = MvDrivenShare(HF_AXLE_REAR, 0.3f, 5);
    assert(fwdUp < rwdUp); /* uphill the load moves back: front drive loses grip, rear drive gains it */
    HfMoverDef in = {.size = sizeof(HfMoverDef), .mode = HF_MOVE_TRACKS, .entity = 1};
    MvConf c;
    assert(MvRefusal(&in, &c) == NULL);
    MvUnit m = {.grade = 0};
    float v = 5, w = 0;
    MvTracksLimit(&m, &c, &v, &w);
    assert(v == 5 && w == 0); /* straight on level ground: nothing to limit */
    /* long tracks on a narrow tread, asked to pivot hard: side friction widens the turn until the grip holds it */
    c.tread = 1.5f; c.contact = 6; c.side_mu = 0.6f; c.hover.mass = 40000; c.power = 0;
    v = 5; w = 2;
    MvTracksLimit(&m, &c, &v, &w);
    assert(v == 5 && w > 0 && w < 2);
}

/* The speed after `seconds` at this throttle, on a slope of `degrees` toward the nose. */
static float TestTracksSpeed(MvUnit* m, const MvDef* def, float degrees, float throttle, float seconds)
{
    const float a = degrees * MV_DEG, dt = 1 / 60.0f;
    const float w[16] = {1, 0, 0, 0, 0, cosf(a), sinf(a), 0, 0, -sinf(a), cosf(a), 0, 0, 0, 0, 1};
    m->throttle = throttle;
    for (float t = 0; t < seconds; t += dt) { MvBodyGrade(m, def, w, dt); MvSpeedTurn(m, def, def->def.speed, dt); }
    return m->speed;
}

/* A 400 t tank with 2.8 MW, pushed through its physics body: its power sets its speed uphill, forward and backward; level,
 * downhill and braking stay as they were. A walker's body and a tank HellForge steps over the ground get no slope here. */
static void MoversBodyGradeFixture(void)
{
    MvDef def = {.asked = HF_MOVE_TRACKS, .axles = HF_AXLE_FRONT | HF_AXLE_REAR};
    MvConf* c = &def.def;
    c->mode = HF_MOVE_DRIVE; c->speed = 5; c->reverse_speed = 2.5f; c->acceleration = 0.8f; c->brake = 2; c->turn_rate = 12;
    c->grip = 0.7f; c->crr = 0.05f; c->power = 2.8e6f; c->tread = 8.2f; c->contact = 16; c->side_mu = 0.4f; c->hover.mass = 400000;
    MvUnit m = {.physics = 1};
    assert(fabsf(TestTracksSpeed(&m, &def, 0, 1, 10) - 5) < 0.01f);
    assert(fabsf(TestTracksSpeed(&m, &def, 10, 1, 10) - 3.2f) < 0.1f);  /* 2.8 MW / (400 t x g x (sin 10 + 0.05 cos 10)) */
    assert(fabsf(TestTracksSpeed(&m, &def, 20, 1, 10) - 1.83f) < 0.1f);
    assert(fabsf(TestTracksSpeed(&m, &def, -20, 1, 10) - 5) < 0.01f);
    assert(TestTracksSpeed(&m, &def, -20, 0, 2.6f) == 0);               /* 5 m/s at 2 m/s2, as on the level */
    assert(fabsf(TestTracksSpeed(&m, &def, -20, -1, 10) + 1.83f) < 0.1f); /* backward up the same slope */
    assert(fabsf(TestTracksSpeed(&m, &def, 20, -1, 10) + 2.5f) < 0.01f);
    MvUnit stepped = {.physics = 0};
    assert(fabsf(TestTracksSpeed(&stepped, &def, 20, 1, 10) - 5) < 0.01f && stepped.grade == 0);
    def.asked = HF_MOVE_WALK;
    MvUnit walker = {.physics = 1};
    TestTracksSpeed(&walker, &def, 20, 1, 1);
    assert(walker.grade == 0);
}

/* The turn a body reaches on the spot, asked for `want` rad/s, held by what takes `held` rad/s2 from it. */
static float TestHeldTurn(const MvDef* def, float want, float inertia, float held)
{
    const float dt = 1 / 60.0f, k = 8 * dt, mass = def->def.hover.mass, most = held * dt;
    MvUnit m = {.physics = 1, .turning = want};
    float rate = 0, before = 0;
    for (int i = 0; i < 360; i++)
    {
        const float gap = (want - rate) * mass * inertia;
        rate += (gap * k + MvSkid(&m, def, gap * (1 - k) + MvHeld(&m, def, rate) * mass * inertia, mass, dt)) / (mass * inertia);
        m.turnPushed = before = rate;
        rate = MvToward(rate, 0, most);
    }
    return def->def.walk_lever > 0 ? 0.5f * (before + rate) : rate; /* what it turned over the update */
}

/* The same for a tank whose tyres drag with `drag` of its tracks' grip. */
static float TestTracksTurn(const MvDef* def, float want, float inertia, float drag)
{
    return TestHeldTurn(def, want, inertia, drag * def->def.grip * MV_G * 0.5f * def->def.tread / inertia);
}

/* A 1,750 t tank that wants 4 degrees/s gets it, as a quick one does, without turning faster than asked; more drag than
 * its tracks can push holds it, and a tank that wants no turn gets no push. */
static void MoversSkidFixture(void)
{
    MvDef def = {.asked = HF_MOVE_TRACKS};
    def.def.grip = 0.7f; def.def.tread = 11.2f; def.def.hover.mass = 1750000;
    const float slow = 4 * MV_DEG, quick = 40 * MV_DEG;
    const float got = TestTracksTurn(&def, slow, 48, 0.5f);
    assert(got > 0.85f * slow && got <= slow);
    assert(TestTracksTurn(&def, -slow, 48, 0.5f) == -got);
    assert(TestTracksTurn(&def, slow, 48, 0) <= slow * 1.001f);
    const float fast = TestTracksTurn(&def, quick, 48, 0.5f);
    assert(fast > 0.95f * quick && fast <= quick);
    assert(TestTracksTurn(&def, slow, 48, 2) == 0);
    /* the Ark: dips hold its wheels with 1.5 rad/s2, more than its soft push has at 3.6 degrees/s, less than its grip */
    MvDef ark = {.asked = HF_MOVE_WALK};
    ark.def.grip = 0.6f; ark.def.hover.mass = 200000;
    const float turn = 3.6f * MV_DEG;
    assert(MvSkid(&(MvUnit){.turning = turn}, &ark, 1e6f, 200000, 1 / 60.0f) == 0); /* no lever: as before SDK 110 */
    ark.def.walk_lever = 64;
    assert(TestHeldTurn(&ark, turn, 84.36f, 1.5f) > 0.55f * turn && TestHeldTurn(&ark, turn, 84.36f, 0) <= turn * 1.001f);
    ark.def.grip = 0.85f; /* its hull on a rock takes more in an update than the turn it wants */
    assert(fabsf(TestHeldTurn(&ark, turn, 84.36f, 5) - turn) < 0.01f * turn && TestHeldTurn(&ark, turn, 84.36f, 0) <= turn * 1.001f);
    assert(TestHeldTurn(&ark, -turn, 84.36f, 5) == -TestHeldTurn(&ark, turn, 84.36f, 5));
    ark.def.walk_lever = 0;
    assert(TestHeldTurn(&ark, turn, 84.36f, 1.5f) == 0);
    const MvUnit still = {.physics = 1};
    assert(MvSkid(&still, &def, 1e6f, 1750000, 1 / 60.0f) == 0);
}

/* A body-frame pose (rows pa at pat) composed with a local one: the child's body-frame rows and point. */
static void MoversLegsCompose(const float pa[9], const float pat[3], const HfJointPose* p, float rows[9], float at[3])
{
    LgCompose(pa, p->axes, rows);
    for (int k = 0; k < 3; k++) at[k] = pat[k] + p->position[0] * pa[k] + p->position[1] * pa[3 + k] + p->position[2] * pa[6 + k];
}

/* A big walker goes from a walk with six of eight feet down into one with four down and back: no foot jumps, and within two steps each leg
 * has the other gait's phase. */
static void MoversGaitSwitchFixture(void)
{
    LgDef g = {0};
    LgUnit s = {0};
    HfLegsDef* d = &g.def;
    d->size = sizeof *d; d->leg_count = 8; d->stride = 12; d->speed = 2; d->lift = 3; d->duty = 0.75f; d->turn_reach = 36;
    d->ground_up = d->ground_down = 4;
    d->gait2 = (HfLegsGait){.from_speed = 2.4f, .duty = 0.5f, .lift = 3};
    for (int i = 0; i < 8; i++)
    {
        d->legs[i].phase = 0.25f * (float)(i % 4); d->gait2.phase[i] = 0.5f * (float)((i + i / 4) % 2);
        d->legs[i].foot[0] = i < 4 ? -28.0f : 28.0f; d->legs[i].foot[1] = 35.0f - 23.0f * (float)(i % 4);
    }
    float was[8][3], jump = 0;
    const float dt = 1.0f / 60;
    for (int f = 0; f < 60 * 40; f++)
    {
        const float v = f < 600 ? 2.0f : f < 1500 ? 5.0f : 2.0f;
        s.speed += (v - s.speed) * dt;
        LgPhases(&s, d, dt);
        LgStep(&s, d, (const float[3]){s.speed * dt, 0, 0}, 1.0f - expf(-dt * 4), dt);
        s.phase -= floorf(s.phase);
        for (uint32_t i = 0; i < 8; i++)
        {
            float at[3];
            LgFoot(&s, d, i, at);
            if (f) for (int k = 0; k < 3; k++) jump = fmaxf(jump, fabsf(at[k] - was[i][k]));
            memcpy(was[i], at, sizeof at);
        }
        if (f == 1499 || f == 60 * 40 - 1)
            for (uint32_t i = 0; i < 8; i++)
            {
                float off = s.legOff[i] - LgPhaseOf(d, s.kind, i);
                off -= floorf(off + 0.5f);
                assert(s.kind == (f == 1499) && fabsf(off) < 0.01f);
            }
    }
    assert(jump < 0.4f); /* m a sixtieth of a second: 24 m/s, a hurried swing */
}

/* SDK 83 legs: a chained coxa-femur-tibia leg (a spider's) puts its foot where the gait says, at rest it is the rest
 * pose, an SDK 68 def is still taken, and gait2 takes over above its speed. movers_legs_pose.c. */
static void MoversLegsFixture(void)
{
    static const float kI[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    HfLegsDef d = {.size = sizeof d, .entity = 9, .body = "b", .body_at = {0, 0, 0.4f}, .leg_count = 2, .stride = 0.3f, .speed = 1,
                   .lift = 0.1f, .bob = 0.02f, .duty = 0.6f, .flags = HF_LEGS_CHAINED | HF_LEGS_COXAE | HF_LEGS_X_FORWARD | HF_LEGS_FOLDS};
    for (int i = 0; i < 2; i++)
    {
        const float s = i ? -1.0f : 1.0f; /* left and right, x forward */
        HfLeg* L = &d.legs[i];
        L->femur = "f"; L->tibia = "t"; L->phase = 0.5f * (float)i;
        const float hip[3] = {0.1f, 0.15f * s, 0.4f}, knee[3] = {0.1f, 0.35f * s, 0.5f}, foot[3] = {0.1f, 0.5f * s, 0};
        memcpy(L->hip, hip, 12); memcpy(L->knee, knee, 12); memcpy(L->foot, foot, 12);
        memcpy(L->femur_axes, kI, 36); memcpy(L->tibia_axes, kI, 36);
        d.coxa[i].name = "c"; d.coxa[i].at[0] = 0.1f; d.coxa[i].at[1] = 0.05f * s; d.coxa[i].at[2] = 0.4f;
        memcpy(d.coxa[i].axes, kI, 36);
        d.fold[i][0] = 0.1f; d.fold[i][1] = 0.2f * s; d.fold[i][2] = 0.3f;
        d.gait2.phase[i] = 0.5f * (float)i;
    }
    assert(LgRefusal(&d, LgNode) == NULL);
    HfLegsDef old = d;
    old.size = (uint32_t)LG_SDK68_SIZE;
    assert(LgRefusal(&old, LgNode) == NULL);
    old.size = (uint32_t)LG_SDK68_SIZE - 4;
    assert(LgRefusal(&old, LgNode) != NULL);
    old = d; old.lost_lift = NAN; old.gait2.duty = 2; /* an SDK 83 def ends before lost_lift, in 4 bytes of padding of any value */
    assert(LgRefusal(&old, LgNode) != NULL);
    old.size = (uint32_t)LG_SDK83_END + 4;
    assert(LgRefusal(&old, LgNode) != NULL); /* its own fields still count */
    old.gait2.duty = 0; old.rise = "r";
    assert(LgRefusal(&old, LgNode) == NULL);
    static LgDef made;
    LgMake(NULL, &old, &made);
    assert(made.def.lost_lift == 0 && made.def.lost_out == 0 && made.rise == LgNode("r"));
    d.gait2.duty = 0.4f; d.gait2.lift = 0.15f; d.gait2.from_speed = 1.0f;
    assert(LgRefusal(&d, LgNode) == NULL);
    static LgDef g;
    memset(&g, 0, sizeof g);
    g.def = d;
    for (int i = 0; i < 2; i++) { g.coxa[i] = 1 + 3 * i; g.femur[i] = 2 + 3 * i; g.tibia[i] = 3 + 3 * i; }
    LgRest(&g);
    g.beats[0] = LgBeats(&d, 0); g.beats[1] = LgBeats(&d, 1);
    assert(g.beats[0] == 2 && g.beats[1] == 2);
    static LgUnit s;
    memset(&s, 0, sizeof s);
    float root[16] = {0}, lo = 9, hi = -9;
    root[0] = 1; root[5] = 1; root[10] = 1;
    for (int f = 0; f < 240; f++)
    {
        const float dt = 1.0f / 60, v = f < 120 ? 0.6f : 2.0f;
        root[13] += v * dt;
        LgGait(&s, &d, root, dt);
        s.count = 0;
        s.push[0] = 0.04f * sinf((float)f * 0.1f); s.push[1] = -0.03f * sinf((float)f * 0.07f);
        const float off = LgBodyOff(&s, &g), L0y = d.legs[0].foot[1];
        for (uint32_t i = 0; i < 2; i++)
        {
            LgLeg(&s, &g, i, off);
            float want[3], body[3] = {d.body_at[0], d.body_at[1], d.body_at[2] + off}, cr[9], ca[3], fr[9], fa[3], tr[9], ta[3];
            LgFoot(&s, &d, i, want);
            body[0] += s.push[1]; body[1] -= s.push[0]; /* SDK 105: a pushed body (right, ahead) takes the hips along, the foot stays */
            if (i == 0 && f > 60) { lo = fminf(lo, want[0]); hi = fmaxf(hi, want[0]); assert(fabsf(want[1] - L0y) < 1e-5f); }
            const HfJointPose* p = &s.pose[s.count - 3];
            MoversLegsCompose(kI, body, p, cr, ca);
            MoversLegsCompose(cr, ca, p + 1, fr, fa);
            MoversLegsCompose(fr, fa, p + 2, tr, ta);
            /* the rest foot, in the tibia's rest frame (identity here), carried by the posed tibia */
            const HfLeg* L = &d.legs[i];
            const float q[3] = {L->foot[0] - L->knee[0], L->foot[1] - L->knee[1], L->foot[2] - L->knee[2]};
            for (int k = 0; k < 3; k++)
                assert(fabsf(ta[k] + q[0] * tr[k] + q[1] * tr[3 + k] + q[2] * tr[6 + k] - want[k]) < 2e-3f);
            assert(fabsf(p[1].position[0] - (L->hip[0] - d.coxa[i].at[0])) < 1e-5f); /* the femur rides the coxa */
            /* a damage zone on the leg (SDK 97) follows it: hip, knee and the stepping foot, and what lies between them */
            float femur[16] = {0}, tibia[16] = {0}, path[3][3];
            for (int r = 0; r < 3; r++) for (int k = 0; k < 3; k++) { femur[4 * r + k] = fr[3 * r + k]; tibia[4 * r + k] = tr[3 * r + k]; }
            memcpy(femur + 12, fa, 12); memcpy(tibia + 12, ta, 12);
            LgPathOf(&g, i, femur, tibia, path);
            assert(fabsf(path[0][2] - fa[2]) < 1e-6f && fabsf(path[1][2] - ta[2]) < 1e-6f && fabsf(path[2][0] - want[0]) < 2e-3f && fabsf(path[2][2] - want[2]) < 2e-3f);
            const float shin[3] = {(path[1][0] + path[2][0]) / 2, (path[1][1] + path[2][1]) / 2 + 0.05f, (path[1][2] + path[2][2]) / 2};
            uint32_t half;
            assert(LgFromPath(path, shin, &half) <= 0.05f && LgFromPath(path, shin, &half) > 0.01f && half == HF_LEG_LOWER);
            assert(fabsf(LgFromPath(path, (const float[3]){path[2][0], path[2][1], path[2][2] - 1}, &half) - 1) < 0.02f); /* past the foot: from its tip */
        }
        if (f == 100) assert(s.kind == 0);
    }
    assert(s.kind == 1 && s.gait > 0.5f); /* 2 m/s: gait2 */
    assert(hi - lo > 0.5f * d.stride); /* HF_LEGS_X_FORWARD: the feet sweep along x */
    /* a lost leg rises over half a second to its place and stays there while the others step; lost_lift 0 is the gait's lift */
    float at[3], was[3], jump = 0;
    HfLegsDef lost = d;
    lost.lost_lift = 0.4f; lost.lost_out = -0.2f;
    s.disabled = 1;
    LgFoot(&s, &lost, 0, was);
    for (int f = 0; f < 90; f++)
    {
        root[13] += 2.0f / 60;
        LgGait(&s, &lost, root, 1.0f / 60);
        LgFoot(&s, &lost, 0, at);
        jump = fmaxf(jump, fabsf(at[2] - was[2]));
        memcpy(was, at, sizeof was);
        if (f >= 30) assert(fabsf(at[2] - 0.4f) < 1e-5f && fabsf(hypotf(at[0], at[1]) - (hypotf(0.1f, 0.5f) - 0.2f)) < 1e-4f);
    }
    assert(jump > 0.01f && jump < 0.06f);
    LgFoot(&s, &d, 0, at);
    assert(fabsf(at[2] - d.gait2.lift) < 1e-5f && fabsf(at[1] - 0.5f) < 1e-5f);
    s.disabled = 0;
    for (int f = 0; f < 60; f++) { LgGait(&s, &lost, root, 1.0f / 60); LgFoot(&s, &lost, 0, at); }
    assert(s.lost[0] == 0 && at[2] < 0.2f);
    s.foldWant = 1; s.braceRate = 0.1f;
    for (int f = 0; f < 60; f++) LgGait(&s, &d, root, 1.0f / 60);
    float foot[3];
    LgFoot(&s, &d, 0, foot);
    assert(s.fold == 1 && fabsf(foot[2] - d.fold[0][2]) < 1e-5f); /* folded: the feet at their fold points */
}

/* SDK 116: front legs gone, a walker tips onto its nose about its rear feet and comes to lie with its hull's edge on the
 * ground, within two seconds and never faster than it falls; with the right legs gone it rolls that way. */
static void MoversToppleFixture(void)
{
    const HfLegsDef d = {.size = sizeof d, .leg_count = 4, .body_at = {0, 0, 6},
        .legs = {{.hip = {3, 4, 8}, .foot = {7, 7, 0}}, {.hip = {-3, 4, 8}, .foot = {-7, 7, 0}},
                 {.hip = {3, -4, 8}, .foot = {7, -7, 0}}, {.hip = {-3, -4, 8}, .foot = {-7, -7, 0}}},
        .belly_wide = 4, .belly_rear = -6, .belly_front = 6, .belly_z = 7};
    LgTip t;
    LgTipStart(&t, &d, 0x3, 0, 1, 0);
    assert(t.pivot == -7 && t.high == 7 && fabsf(t.stop - atan2f(7, 13)) < 1e-5f);
    float last = 0, seconds = 0;
    for (int f = 0; f < 240 && t.angle < t.stop; f++, seconds += 1.0f / 60)
    {
        LgTipStep(&t, 1.0f / 60);
        assert(t.angle >= last && t.angle - last < 0.05f);
        last = t.angle;
    }
    assert(t.angle == t.stop && seconds > 0.5f && seconds < 2);
    float edge[3] = {0, 6, 7}, foot[3] = {7, -7, 0};
    LgTipTurn(&t, edge, t.pivot);
    LgTipTurn(&t, foot, t.pivot);
    assert(fabsf(edge[2]) < 1e-4f && edge[1] > 6);                                  /* the nose on the ground */
    assert(fabsf(foot[1] + 7) < 1e-5f && fabsf(foot[2]) < 1e-5f && foot[0] == 7);   /* the standing feet where they were */
    HfJointPose body = {.axes = {1, 0, 0, 0, 1, 0, 0, 0, 1}, .position = {0, 0, 6}};
    LgTipPose(&t, &body);
    assert(body.position[1] > 0 && body.position[2] < 6 && body.axes[5] < 0 && body.axes[7] > 0); /* nose down, top forward */
    LgTipStart(&t, &d, 0x5, 1, 0, 0);
    assert(t.pivot == -7 && fabsf(t.stop - atan2f(7, 11)) < 1e-5f);
    LgTipStart(&t, &d, 0xF, 1, 0, 0);
    assert(t.pivot == -LG_TIP_ARM && t.stop > 0);
    LgTipStart(&t, &d, 0, 0, 0, 0);
    LgTipStep(&t, 1);
    assert(t.stop == 0 && t.angle == 0);
}

/* SDK 101: a four-legged crawler over a 1 m rock and up a slope: planted feet stand on the ground, swinging ones clear it
 * and nothing jumps; and its body, on springs that push it along the ground, is held upright up to `level`. */
static float TreadGround(int kind, float x, float y) { return kind == 0 ? (y > 6 && y < 9 && x > 0 ? 1.0f : 0.0f) : 0.1f * y + 0.02f * x; }
static void MoversTreadFixture(void)
{
    HfLegsDef d = {.size = sizeof d, .entity = 9, .body = "b", .body_at = {0, 0, 6}, .leg_count = 4, .stride = 3, .speed = 2.5f, .lift = 1.2f,
                   .duty = 0.75f, .turn_reach = 10, .ground_up = 2, .ground_down = 2, .level = 8};
    static const float phase[4] = {0, 0.5f, 0.75f, 0.25f};
    for (int i = 0; i < 4; i++)
    {
        HfLeg* L = &d.legs[i];
        L->femur = "f"; L->tibia = "t"; L->phase = phase[i];
        L->foot[0] = i & 1 ? -7.3f : 7.3f; L->foot[1] = i & 2 ? -6.9f : 6.9f;
        L->hip[0] = L->foot[0] * 0.4f; L->hip[1] = L->foot[1] * 0.6f; L->hip[2] = 8;
        L->knee[0] = L->foot[0] * 0.8f; L->knee[1] = L->foot[1] * 0.8f; L->knee[2] = 13;
        for (int k = 0; k < 9; k += 4) L->femur_axes[k] = L->tibia_axes[k] = 1;
    }
    assert(LgRefusal(&d, LgNode) == NULL);
    HfLegsDef bad = d; bad.ground_up = bad.ground_down = 0;
    assert(LgRefusal(&bad, LgNode) != NULL); /* level without feet that find the ground */
    bad = d; bad.ground_up = NAN;
    assert(LgRefusal(&bad, LgNode) != NULL);
    bad.size = LG_SDK99_END + 4; /* an SDK 99 mod's: what follows its fields is not read */
    static LgDef made;
    assert(LgRefusal(&bad, LgNode) == NULL);
    LgMake(NULL, &bad, &made);
    assert(made.def.ground_up == 0 && made.def.level == 0);
    for (int run = 0; run < 3; run++) /* the rock, the slope, and the rock backward */
    {
        const float dt = 1.0f / 60, way = run == 2 ? -1.0f : 1.0f;
        const int kind = run == 1;
        LgUnit s;
        memset(&s, 0, sizeof s);
        float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, way * -12, 0, 1}, was[4] = {0}, jump = 0, deep = 0, off = 0;
        if (run == 2) root[13] = 24;
        for (int f = 0; f < 720; f++)
        {
            if (f < 600) root[13] += way * 2.5f * dt; /* then it stands still for 2 s */
            root[14] = kind ? 0.1f * root[13] : 0; /* upright on both */
            for (uint32_t i = 0; i < 4; i++)
            {
                float foot[3], there[3], w[3];
                LgFoot(&s, &d, i, foot); LgLanding(&s, &d, i, foot, there);
                LgWorld(&d, root, foot, w); s.under[i] = TreadGround(kind, w[0], w[1]);
                LgWorld(&d, root, there, w); s.ahead[i] = s.land[i] = TreadGround(kind, w[0], w[1]);
                s.miss[i] = 0;
            }
            s.rayed = 1;
            LgGait(&s, &d, root, dt);
            LgTread(&s, &d, root, dt);
            for (uint32_t i = 0; i < 4; i++)
            {
                float foot[3], w[3], u;
                LgSole(&s, &d, i, foot); LgWorld(&d, root, foot, w);
                const float over = w[2] - TreadGround(kind, w[0], w[1]);
                if (f > 60) { jump = fmaxf(jump, fabsf(foot[2] - was[i])); deep = fminf(deep, over); }
                if (f > 60 && !LgSwings(&s, &d, i, &u) && s.phase + s.legOff[i] - floorf(s.phase + s.legOff[i]) > 0.1f) off = fmaxf(off, fabsf(over));
                was[i] = foot[2];
                if (f == 719) assert(fabsf(over) < 0.02f);
            }
        }
        printf("tread %d: planted feet off the ground %.3f m, deepest %.3f m, most in a frame %.3f m\n", run, (double)off, (double)deep, (double)jump);
        assert(off < 0.08f && deep > -0.25f && jump < 0.3f);
    }
    /* lost ground: level again */
    LgUnit s;
    memset(&s, 0, sizeof s);
    const float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    s.rayed = 1; s.ground[0] = 1; s.under[0] = s.land[0] = s.ahead[0] = 1;
    for (int f = 0; f < 60; f++) LgTread(&s, &d, root, 1.0f / 60);
    assert(fabsf(s.ground[0]) < 1e-3f);
    /* the body: four springs 60/s2 stiff, 6 m travel, at the feet; the ground under them slopes by `rise` along y */
    static const float rises[4] = {0, 0.08f, 0.13f, 0.3f};
    for (int r = 0; r < 4; r++)
        for (int fps = 20; fps <= 60; fps += 40)
        {
            const float rise = rises[r], dt = 1.0f / (float)fps, slope[2] = {0, rise};
            float a = 0, om = 0, z = 0.2f, v = 0, most = 0;
            memset(&s, 0, sizeof s); s.leanMost = 2.3f;
            for (int f = 0; f < 12 * fps; f++)
            {
                const float up[3] = {0, -sinf(a), cosf(a)}, spin[3] = {om, 0, 0}; /* a: about x, nose up */
                float out[2] = {0, 0};
                LgLean(&s, &d, root, slope, dt);
                LgLevelTurn(&s, up, spin, dt, out);
                for (int sub = 0; sub < 8; sub++)
                {
                    const float h = dt / 8;
                    float lift = -MV_G, turn = out[0];
                    for (int k = -1; k <= 1; k += 2)
                    {
                        const float y = 6.9f * (float)k, press = rise * y - (z + y * sinf(a)) , rate = -(v + y * om);
                        const float force = press > 0 ? fmaxf(0, 30.0f * press + 8.0f * rate) : 0;
                        lift += force; turn += force * y / 30.0f;
                    }
                    v += lift * h; z += v * h; om += turn * h; a += om * h;
                }
                if (f > 6 * fps) most = fmaxf(most, fabsf(a));
            }
            const float slopeDeg = atanf(rise) * MV_RAD, over = fmaxf(0, slopeDeg - d.level);
            printf("level: ground %.1f deg at %d fps: body leans %.2f deg\n", (double)slopeDeg, fps, (double)(most * MV_RAD));
            assert(fabsf(most * MV_RAD - over) < 1.0f);
        }
}

/* Planted feet of a walker that finds the ground stay where they are: at full and half speed, sideways, backward, turning on
 * the spot and in a curve, in either axis layout. */
static void MoversSlipFixture(void)
{
    static const float drive[7][3] = {{2.5f, 0, 0}, {1.25f, 0, 0}, {0, 0.8f, 0}, {-1.2f, 0, 0}, {0, 0, 0.14f}, {0, 0, -0.07f}, {2, 0, 0.14f}};
    for (int run = 0; run < 14; run++)
    {
        const int x = run >= 7;
        const float *go = drive[run % 7], dt = 1.0f / 60;
        HfLegsDef d = {.size = sizeof d, .leg_count = 4, .stride = 5, .speed = 2.5f, .lift = 1.5f, .duty = 0.75f, .turn_reach = 10,
                       .ground_up = 2, .ground_down = 3, .flags = x ? HF_LEGS_X_FORWARD : 0};
        for (int i = 0; i < 4; i++)
        {
            const float right = i & 1 ? -7.3f : 7.3f, ahead = i & 2 ? -6.9f : 6.9f;
            d.legs[i].phase = (const float[]){0, 0.5f, 0.75f, 0.25f}[i];
            d.legs[i].foot[0] = x ? ahead : right; d.legs[i].foot[1] = x ? -right : ahead;
        }
        LgUnit s;
        memset(&s, 0, sizeof s);
        float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, yaw = 0, from[4][3] = {{0}}, slip = 0, land = 0, aim[4][3] = {{0}};
        int down[4] = {0}, steps = 0;
        for (int f = 0; f < 1800; f++)
        {
            for (int k = 0; k < 2; k++) root[12 + k] += (root[4 + k] * go[0] + root[k] * go[1]) * dt;
            yaw += go[2] * dt;
            root[0] = root[5] = cosf(yaw); root[1] = sinf(yaw); root[4] = -root[1];
            LgGait(&s, &d, root, dt);
            for (uint32_t i = 0; f > 180 && i < 4; i++)
            {
                float foot[3], w[3], u, there[3];
                LgSole(&s, &d, i, foot); LgWorld(&d, root, foot, w);
                if (LgSwings(&s, &d, i, &u))
                {
                    if (u > 0.5f && down[i] >= 0) { LgLanding(&s, &d, i, foot, there); LgWorld(&d, root, there, aim[i]); down[i] = -1; }
                    if (down[i] > 0) down[i] = 0;
                    continue;
                }
                if (down[i] <= 0) { if (down[i] < 0) { land = fmaxf(land, hypotf(w[0] - aim[i][0], w[1] - aim[i][1])); steps++; } memcpy(from[i], w, 12); down[i] = 1; }
                slip = fmaxf(slip, hypotf(w[0] - from[i][0], w[1] - from[i][1]));
            }
        }
        printf("slip: %.2f m/s ahead, %.2f right, %.2f rad/s%s: a planted foot moves %.2f m, lands %.2f m off its aim, %d steps\n", (double)go[0],
            (double)go[1], (double)go[2], x ? ", x forward" : "", (double)slip, (double)land, steps);
        assert(slip < 0.35f && land < 0.35f && steps > 10);
    }
}

/* The engine's vehicle calls lie in helldivers2.exe, below game.dll in memory (run 307 refused them for that). */
static void MoversWheelCalls(void)
{
    static uintptr_t units[1], vehicles[10], slot[2];
    const uintptr_t exe = 0x7FF6D1170000u, dll = 0x7FF8ACFD0000u, size = 0x39E8000;
    slot[0] = (uintptr_t)units; slot[1] = (uintptr_t)vehicles;
    units[0] = exe + 0x7E1C20; vehicles[8] = exe + 0x7E3CF0; vehicles[9] = exe + 0x7E3E10;
    uintptr_t call[3];
    assert(WhCalls((uintptr_t)&slot[0], (uintptr_t)&slot[1], exe, size, call) && call[0] == units[0] && call[1] == vehicles[8] && call[2] == vehicles[9]);
    vehicles[9] = dll + 0x1000; /* not the engine's */
    assert(!WhCalls((uintptr_t)&slot[0], (uintptr_t)&slot[1], exe, size, call));
}

/* SDK 102: the Jericho's body on its feet and its four springs, over a 1 m rock, up a slope and off its feet's reach: it keeps
 * to the mean ground, the springs carry it only when no ground is known. And the springs' lengths in a vehicle laid out as the game's. */
static void MoversRideFixture(void)
{
    static const float strength[4] = {18, 18, 15, 15};
    HfLegsDef d = {.size = sizeof d, .entity = 9, .body = "b", .leg_count = 4, .stride = 3, .speed = 2.5f, .lift = 1.2f, .duty = 0.75f,
                   .turn_reach = 10, .ground_up = 2, .ground_down = 2, .body_sink = 1.5f};
    for (int i = 0; i < 4; i++)
    {
        HfLeg* L = &d.legs[i];
        L->femur = "f"; L->tibia = "t"; L->phase = (const float[]){0, 0.5f, 0.75f, 0.25f}[i];
        L->foot[0] = i & 1 ? -7.3f : 7.3f; L->foot[1] = i & 2 ? -6.9f : 6.9f; L->hip[2] = 8;
    }
    assert(LgRefusal(&d, LgNode) == NULL);
    HfLegsDef bad = d; bad.ground_up = bad.ground_down = 0;
    assert(LgRefusal(&bad, LgNode) != NULL);
    bad = d; bad.body_sink = 0; bad.body_over = 1;
    assert(LgRefusal(&bad, LgNode) != NULL);
    bad = d; bad.body_sink = NAN;
    assert(LgRefusal(&bad, LgNode) != NULL);
    bad.size = LG_SDK101_END; /* an SDK 101 mod's: what follows its fields is not read */
    static LgDef made;
    assert(LgRefusal(&bad, LgNode) == NULL);
    LgMake(NULL, &bad, &made);
    assert(made.def.ground_up == 2 && made.def.body_sink == 0);
    int worst = 0;
    for (int run = 0; run < 4; run++) /* a rock and a slope, on its feet and on its springs alone */
        for (int fps = 20; fps <= 140; fps += 60)
        {
            const int kind = run & 1, feet = run < 2;
            const float dt = 1.0f / (float)fps;
            LgUnit s;
            memset(&s, 0, sizeof s);
            float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -12, 0, 1}, v[3] = {0, 2.5f, 0}, cut = 0, off = 0, high = 0, fast = 0;
            root[14] = kind ? -1.2f : 0;
            for (int f = 0; f < 14 * fps; f++)
            {
                const int lost = f >= 12 * fps; /* then its rays find nothing */
                float push = 0, mean = 0;
                if (f >= 10 * fps) v[1] = 0;
                for (uint32_t i = 0; i < 4 && !lost; i++)
                {
                    float foot[3], there[3], w[3];
                    LgFoot(&s, &d, i, foot); LgLanding(&s, &d, i, foot, there);
                    LgWorld(&d, root, foot, w); s.under[i] = TreadGround(kind, w[0], w[1]);
                    LgWorld(&d, root, there, w); s.ahead[i] = s.land[i] = TreadGround(kind, w[0], w[1]);
                    s.miss[i] = 0; s.rayed = 1;
                }
                LgGait(&s, &d, root, dt);
                LgTread(&s, &d, root, dt);
                const int known = feet && LgRidePush(&s, &d, root, v, &push);
                assert(!known || !lost || f < 12 * fps + fps / 2);
                cut = MvToward(cut, known ? d.body_sink : 0, LG_CUT_MPS * dt);
                v[2] += push * fminf(cut / LG_SAG, 1.0f) * dt;
                for (int sub = 0; sub < 8; sub++)
                {
                    float lift = -MV_G;
                    for (int i = 0; i < 4; i++)
                    {
                        const float in = TreadGround(kind, root[12] + d.legs[i].foot[0], root[13] + d.legs[i].foot[1]) - (root[14] - 0.193f + cut);
                        const float force = strength[i] * in, damp = (v[2] > 0 ? 5.0f : 1.0f) * v[2];
                        if (in > 0) lift += force - fminf(fmaxf(damp, -force), force);
                    }
                    v[2] += lift * dt / 8; root[14] += v[2] * dt / 8;
                }
                root[13] += v[1] * dt;
                for (int i = 0; i < 4; i++) mean += 0.25f * TreadGround(kind, root[12] + d.legs[i].foot[0], root[13] + d.legs[i].foot[1]);
                if (f < 2 * fps || lost) continue; /* it comes off its springs first, and falls back on them last */
                high = fmaxf(high, root[14]); fast = fmaxf(fast, fabsf(v[2])); off = fmaxf(off, fabsf(root[14] - mean));
            }
            printf("ride: %s, on its %s at %d fps: %.2f m off the mean ground at most, highest %.2f m, %.2f m/s up or down\n", kind ? "slope" : "1 m rock",
                feet ? "feet" : "springs", fps, (double)off, (double)high, (double)fast);
            worst += feet && !(off < (kind ? 0.25f : 0.45f) && fast < 0.6f && (kind || high < 0.45f)); /* on its springs: 0.7 m up, 3 m/s down */
        }
    assert(worst == 0);
    static uint32_t item[2][16], other;
    static struct { const void* base; uint8_t gap[0x14]; uint32_t layout, pad, count, mask, pad2[2], valid; } pool;
    static uintptr_t pools[4], inst[16], spring[8], reviewed;
    static float wheel[2][12], push[2][3] = {{18, 1, 5}, {15, 1, 5}};
    assert(offsetof(__typeof__(pool), layout) == 0x1C && offsetof(__typeof__(pool), valid) == 0x34);
    pool.base = item; pool.layout = 64u | 4u << 16 | 8u << 24; pool.count = 2; pool.mask = 0xFFFF; pool.valid = 0x10000;
    pools[1] = (uintptr_t)&pool;
    const uint32_t vehicle = 0x40010001u;
    item[1][1] = vehicle; const uintptr_t at = (uintptr_t)inst; memcpy(&item[1][8], &at, 8);
    inst[0x68 / 8] = (uintptr_t)spring; spring[0] = (uintptr_t)&reviewed; spring[3] = (uintptr_t)wheel; spring[4] = 2; spring[5] = (uintptr_t)push;
    wheel[0][8] = 5; wheel[1][8] = 1.2f;
    static MvUnit m;
    assert(WhInstance((uintptr_t)pools, vehicle) == at && WhInstance((uintptr_t)pools, vehicle + 0x20000) == 0 && WhInstance((uintptr_t)pools, 0x40010002u) == 0);
    assert(WhCut(&m, vehicle, at, (uintptr_t)&reviewed, 1.5f, 1) && wheel[0][8] == 3.5f && wheel[1][8] == WH_SPRING_LEFT && push[0][0] == 0 && push[1][0] == 0);
    assert(WhCut(&m, vehicle, at, (uintptr_t)&reviewed, 1.0f, 0.5f) && wheel[0][8] == 4.0f && push[0][0] == 9 && push[1][0] == 7.5f); /* from the file's length, not from the last cut */
    assert(WhCut(&m, vehicle, at, (uintptr_t)&reviewed, 0, 0) && wheel[0][8] == 5 && wheel[1][8] == 1.2f && push[0][0] == 18 && push[1][0] == 15 && push[1][2] == 5);
    assert(!WhCut(&m, vehicle, at, (uintptr_t)&other, 1, 1) && wheel[0][8] == 5 && strstr(m.springs.fault, "suspension"));
    MoversWheelCalls();
    static MvDef def;
    memset(&m, 0, sizeof m);
    float w[16] = {0}, v[3] = {0};
    for (int f = 0; f < 50; f++) { m.springs.cut = 1; assert(LgRide(&m, &def, NULL, w, v, 0.0167f) == 0 && !m.springs.off); }
    for (int f = 0; f < 20; f++) LgRide(&m, &def, NULL, w, v, 0.0167f); /* no game here: after a second it stays on its springs */
    assert(m.springs.off && !m.springs.told && strstr(m.springs.fault, "handle"));
}

/* The ground of MoversWallFixture: 1 a building 7 m high from y = 8 on, 2 a boulder 3.5 m high in the left feet's way, 3 rocks 1.5 m
 * high, 4 a slope of 25 degrees from y = 4 on, 5 a wall 12 m high and 0.4 m thin, 6 a drop of 8 m at y = 8, 7 a building beside
 * it, 8 walls all round it, 9 a slope of 15 degrees, 10 a building ahead and a boulder inside its right front foot, 11 WallField's rocks,
 * 12 hills 90 m long and 9 m high with a swell across them, 13 a rock 4.5 m high between its feet, 14 the same one 7 m high, 20 a rock 7 m across in all the right feet's ways. */
static int g_wallKind;
static float g_wallRock[40][4], g_wallTilt; /* where, radius, height */
static float WallGround(float x, float y)
{
    switch (g_wallKind)
    {
    case 1: return y > 8 ? 7.0f : 0;
    case 2: return hypotf(x + 7.3f, y - 10) < 1.2f ? 3.5f : 0;
    case 3: return y > 4 && fabsf(fmodf(y, 5)) < 1.5f && fmodf(x + 30, 6) < 3 ? 1.5f : 0;
    case 4: return y > 4 ? (y - 4) * 0.4663f : 0;
    case 9: return y > 4 ? (y - 4) * 0.268f : 0; /* 25 degrees */
    case 5: return y > 10 && y < 10.4f ? 12.0f : 0;
    case 6: return y > 8 ? -8.0f : 0;
    case 7: return x > 9 ? 7.0f : 0;
    case 8: return hypotf(x, y + 12) > 11.5f ? 7.0f : 0;
    case 11:
    {
        float top = 0;
        for (int i = 0; i < 40; i++) if (hypotf(x - g_wallRock[i][0], y - g_wallRock[i][1]) < g_wallRock[i][2]) top = fmaxf(top, g_wallRock[i][3]);
        return top + g_wallTilt * x;
    }
    case 12: return 4.5f * sinf(0.0698f * y) + 2.0f * sinf(0.11f * x + 0.05f * y);
    case 13: case 14: return hypotf(x, y - 12) < 2 ? g_wallKind == 13 ? 4.5f : 7.0f : 0;
    case 15: return hypotf(x, y - 12) < 2 ? 4.5f : x < -5 && y > 5 && y < 16 ? -2.0f : 0; /* 13's rock beside a dip one foot steps in */
    case 18: return y > 4 ? (y - 4) * 0.268f : 0;
    case 19: return y > 4 ? (4 - y) * 0.268f : 0;
    case 17: return hypotf(x - 1.3f, y - 11.7f) < 0.5f ? 7.0f : 0; /* a spire between two of the rays under a hull */
    case 20: return hypotf(x - 8.3f, y - 12) < 3.5f ? 3.5f : 0;
    case 16: return y < 4 || fabsf(fabsf(x) - 7.3f) > 2 ? 0 : cosf((fabsf(x) - 7.3f) * 0.785f) * (x < 0 ? 2.4f : -3.8f);
    case 10: return y > 2 ? 7.0f : hypotf(x - 4.8f, y + 2.6f) < 1.6f ? 3.5f : 0;
    default: return 0;
    }
}
static int WallRay(const MvUnit* m, const float from[3], const float to[3], float* z)
{
    const int n = 1 + (int)(fmaxf(hypotf(to[0] - from[0], to[1] - from[1]), 0) / 0.05f);
    if (WallGround(from[0], from[1]) > from[2]) return 0; /* from inside: the game's ray meets nothing */
    if (hypotf(to[0] - from[0], to[1] - from[1]) < 1e-3f)
    {
        *z = WallGround(to[0], to[1]);
        return *z >= to[2];
    }
    for (int k = 1; k <= n; k++)
    {
        const float t = (float)k / (float)n, h = from[2] + (to[2] - from[2]) * t, g = WallGround(from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t);
        if (g > h) { *z = h; return 1; }
    }
    return 0;
}

/* A made-up walker's body on its feet and four springs, driven by go (ahead, right, turn). */
typedef struct WallWalk { LgUnit s; float root[16], v[3], om[3], cut, slack, yaw, speed, side; double lean, high; int bar; } WallWalk;
static void WallStart(WallWalk* k, int kind)
{
    memset(k, 0, sizeof *k);
    g_wallKind = kind;
    k->root[0] = k->root[5] = k->root[10] = k->root[15] = 1; k->root[13] = -12;
}
static void WallStep(WallWalk* k, const HfLegsDef* d, const float go[3], float dt)
{
    static const float strength[4] = {18, 18, 15, 15};
    static MvUnit unit;
    float push = 0, slope[2], turn[2] = {0, 0}, want[3] = {MvToward(k->speed, go[0], 0.5f * dt), go[1], go[2]};
    k->bar = LgBarred(&unit, &k->s, d, k->root, want, 1, dt);
    if (k->bar & 1) { want[0] = MvToward(k->speed, 0, 3 * dt); want[1] = MvToward(k->side, 0, 3 * dt); }
    LgAside(&(LgLook){&unit, d, k->root}, &k->s, go[0] != 0 || go[1] != 0, k->bar & 1 ? 3 : 0.5f, dt, want);
    if (k->bar & 2) want[2] = 0;
    k->speed = want[0]; k->side = want[1];
    LgFeet(&unit, &k->s, d, k->root, dt);
    LgGait(&k->s, d, k->root, dt);
    LgTread(&k->s, d, k->root, dt);
    const int known = LgRidePush(&k->s, d, k->root, k->v, &push);
    k->cut = MvToward(k->cut, known ? d->body_sink : 0, LG_CUT_MPS * dt);
    k->slack = MvToward(k->slack, known && k->cut > LG_SAG ? 1.0f : 0, dt / LG_SLACK_S);
    k->s.leanMost = 2.3f;
    if (LgSlope(&k->s, d, k->root, slope)) { LgLean(&k->s, d, k->root, slope, dt); LgLevelTurn(&k->s, k->root + 8, k->om, dt, turn); }
    const float c = cosf(k->yaw), n = sinf(k->yaw);
    k->v[0] = c * want[1] - n * want[0]; k->v[1] = n * want[1] + c * want[0];
    k->v[2] += push * fminf(k->cut / LG_SAG, 1.0f) * dt;
    float up[3] = {k->root[8], k->root[9], k->root[10]};
    for (int sub = 0; sub < 8; sub++)
    {
        const float h = dt / 8;
        float lift = -MV_G, about[2] = {turn[0], turn[1]};
        for (int i = 0; i < 4; i++)
        {
            const float x = d->legs[i].foot[0], y = d->legs[i].foot[1];
            float r[3];
            for (int q = 0; q < 3; q++) r[q] = k->root[q] * x + k->root[4 + q] * y;
            const float in = WallGround(k->root[12] + r[0], k->root[13] + r[1]) - (k->root[14] + r[2] - 0.193f + k->cut);
            const float rate = k->v[2] + k->om[0] * r[1] - k->om[1] * r[0], force = strength[i] * (1 - k->slack) * fminf(in, 5 - k->cut), damp = (rate > 0 ? 5.0f : 1.0f) * rate; /* 5 m long, shortened by cut */
            if (in <= 0) continue;
            const float f = force - fminf(fmaxf(damp, -force), force);
            lift += f; about[0] += f * r[1] / 30; about[1] -= f * r[0] / 30;
        }
        k->v[2] += lift * h; k->root[14] += k->v[2] * h;
        for (int q = 0; q < 2; q++) k->om[q] += about[q] * h;
        const float by[3] = {k->om[1] * up[2] * h, -k->om[0] * up[2] * h, (k->om[0] * up[1] - k->om[1] * up[0]) * h};
        for (int q = 0; q < 3; q++) up[q] += by[q];
        LgNorm(up);
    }
    k->yaw += want[2] * dt;
    float fwd[3] = {-sinf(k->yaw), cosf(k->yaw), 0}, right[3];
    LgCross(fwd, up, right); LgNorm(right); LgCross(up, right, fwd);
    memcpy(k->root, right, 12); memcpy(k->root + 4, fwd, 12); memcpy(k->root + 8, up, 12);
    k->root[12] += k->v[0] * dt; k->root[13] += k->v[1] * dt;
    k->lean = fmax(k->lean, acosf(fminf(up[2], 1)) * MV_RAD); k->high = fmax(k->high, k->root[14]);
}

/* It goes that way for some seconds; how deep a standing foot (*in) and a swinging one were in what is there, at most. */
static void WallGo(WallWalk* k, const HfLegsDef* d, float ahead, float turn, float seconds, float dt, float in[2])
{
    const float go[3] = {ahead, 0, turn};
    for (float t = 0; t < seconds; t += dt)
    {
        WallStep(k, d, go, dt);
        for (uint32_t i = 0; i < 4; i++)
        {
            float foot[3], w[3], u;
            LgSole(&k->s, d, i, foot); LgWorld(d, k->root, foot, w);
            const int swings = LgSwings(&k->s, d, i, &u);
            in[swings] = fmaxf(in[swings], WallGround(w[0], w[1]) - w[2]);
        }
    }
}

/* The Jericho's legs. */
static HfLegsDef WallWalker(void)
{
    HfLegsDef d = {.size = sizeof d, .leg_count = 4, .stride = 5, .speed = 2.5f, .lift = 1.5f, .duty = 0.75f, .turn_reach = 10,
                   .ground_up = 2, .ground_down = 3, .level = 8, .body_sink = 2};
    for (int i = 0; i < 4; i++)
    {
        HfLeg* L = &d.legs[i];
        L->femur = "f"; L->tibia = "t"; L->phase = (const float[]){0, 0.5f, 0.75f, 0.25f}[i];
        L->foot[0] = i & 1 ? -7.3f : 7.3f; L->foot[1] = i & 2 ? -6.9f : 6.9f; L->hip[2] = 8.2f;
    }
    return d;
}

/* What the Jericho does at things higher than its legs step (run 336: it walked onto a roof and leaned 42 degrees): it stops at a
 * building, a wall or a drop, level, and can back off; steps round a boulder, or a rock in one side's way; still goes over rocks and
 * up a slope; turns beside a building; and walls all round don't hold it for good. */
/* What a unit's rays pass: the moving units listed, and what it started in, unless it has a physics body: that can't stand in
 * another solid, so a walker's feet don't go through a prop it landed beside (run 381). */
static int SolidNine(uint32_t unit) { return unit == 9; }
static void MoversSolidFixture(void)
{
    MvUnit m = {0};
    const MvLevelFn level = g_mvLevel, handle = g_mvFromHandle;
    g_mvLevel = NULL; g_mvFromHandle = NULL;
    m.mobile[0] = 5; m.mobileCount = 1;
    m.inside[0] = 7; m.insideCount = 1;
    assert(!MvSolid(&m, 5) && !MvSolid(&m, 7) && MvSolid(&m, 9));
    m.physics = 1;
    assert(!MvSolid(&m, 5) && MvSolid(&m, 7) && MvSolid(&m, 9));
    int (*const moves)(uint32_t) = g_lgMoves; /* a walker's feet pass a unit that slipped past its list */
    g_lgMoves = SolidNine;
    assert(MvSolid(&m, 9));
    m.feet = 1;
    assert(!MvSolid(&m, 9) && MvSolid(&m, 7));
    g_lgMoves = moves;
    LgSeen seen = {0};
    static const float kAt[3][3] = {{4, 5, 0}, {4.3f, 5, 9}, {4, 5.6f, 0}};
    assert(!LgSeenPass(&seen, 9, 0, NULL, 1) && !LgSeenPass(&seen, 9, 0, kAt[0], 2) && !LgSeenPass(&seen, 9, 0, kAt[1], 3)); /* a prop, settling */
    assert(LgSeenPass(&seen, 9, 0, kAt[2], 4) && LgSeenPass(&seen, 9, 0, kAt[2], 5)); /* it walks: passed from now on, also as it stands */
    assert(!LgSeenPass(&seen, 8, 0, kAt[0], 6) && LgSeenPass(&seen, 8, 1, kAt[0], 7));
    g_mvLevel = level; g_mvFromHandle = handle;
}

/* A walker of the Babel's size: eight legs, its feet up to 70 m apart. */
static HfLegsDef LongWalker(void)
{
    static const float at[8][2] = {{-23.1f, 35.3f}, {-28.5f, 13.3f}, {-28.5f, -13.3f}, {-23.1f, -35.3f}, {23.1f, 35.3f}, {28.5f, 13.3f}, {28.5f, -13.3f}, {23.1f, -35.3f}};
    static const float phase[8] = {0, 0.25f, 0.5f, 0.75f, 0.5f, 0.75f, 0, 0.25f};
    HfLegsDef d = {.size = sizeof d, .leg_count = 8, .stride = 12, .speed = 2, .lift = 3, .duty = 0.75f, .turn_reach = 36.5f,
                   .ground_up = 4, .ground_down = 4, .level = 2, .body_sink = 4};
    for (int i = 0; i < 8; i++) { d.legs[i].femur = "f"; d.legs[i].tibia = "t"; d.legs[i].phase = phase[i]; memcpy(d.legs[i].foot, at[i], 8); d.legs[i].hip[2] = 12; }
    return d;
}

/* It turns on the spot and then back the other way, wherever its legs are in their steps: no standing foot is dragged, and at most
 * three of the eight are in the air. */
static void MoversLongFlipFixture(void)
{
    const HfLegsDef d = LongWalker();
    int (*ray)(const MvUnit*, const float*, const float*, float*) = g_lgRay;
    static WallWalk k;
    float worst = 0;
    uint32_t most = 0;
    g_lgRay = WallRay;
    for (int run = 0; run < 8; run++)
    {
        float spot[8][2];
        int stood[8] = {0};
        WallStart(&k, 0);
        for (float t = -5; t < 22 + 0.4f * (float)run; t += 1.0f / 30)
        {
            uint32_t up = 0;
            WallStep(&k, &d, (const float[3]){0, 0, t < 0 ? 0 : t < 10 + 0.4f * (float)run ? 0.0524f : -0.0524f}, 1.0f / 30);
            for (uint32_t i = 0; i < 8; i++)
            {
                float foot[3], w[3], u;
                LgSole(&k.s, &d, i, foot); LgWorld(&d, k.root, foot, w);
                if (LgSwings(&k.s, &d, i, &u)) { stood[i] = 0; up++; continue; }
                if (!stood[i]++) memcpy(spot[i], w, sizeof spot[i]);
                worst = fmaxf(worst, hypotf(w[0] - spot[i][0], w[1] - spot[i][1]));
            }
            most = up > most ? up : most;
        }
    }
    g_lgRay = ray;
    printf("long flip: a planted foot slid %.2f m at most, %u of 8 in the air\n", (double)worst, most);
    assert(worst < 0.3f && most <= 3);
}

/* A foot that has just come down waits for its gait's phase as the walker brakes: it stays down. Back at the end of its swing, its
 * foot jumped by up to 2.9 m (the Argo stopping after its sprint, run 527c). */
static void MoversWaitFixture(void)
{
    const HfLegsDef d = LongWalker();
    LgUnit s = {.phased = 1, .speed = 1, .phase = 0.7f};
    for (int i = 0; i < 8; i++) s.legOff[i] = LgPhaseOf(&d, 0, (uint32_t)i);
    s.legOff[0] = 0.305f;
    for (int f = 0; f < 120; f++)
    {
        float u;
        LgPhases(&s, &d, 1.0f / 60);
        assert(!LgSwings(&s, &d, 0, &u));
    }
}

/* It walks, runs in its other gait and walks again, slowing down wherever its legs are in their steps: a foot that lifts goes up from
 * its spot. Carried along before it is 0.25 m up, it looks dragged. On hills its body sinks as four feet lift, and
 * must not take them down with it (the Argo after its sprint, runs 523b and 527c: 0.46 m). */
static void MoversLiftFixture(void)
{
    static const float phase[8] = {0.125f, 0.125f, 0.625f, 0.625f, 0.625f, 0.625f, 0.125f, 0.125f}; /* an eighth from its walk's: half a cycle off, a leg waits until it is dragged */
    HfLegsDef d = LongWalker();
    int (*ray)(const MvUnit*, const float*, const float*, float*) = g_lgRay;
    static WallWalk k;
    float worst = 0, stood = 0;
    d.gait2 = (HfLegsGait){.from_speed = 2.4f, .duty = 0.5f, .lift = 3};
    memcpy(d.gait2.phase, phase, sizeof phase);
    g_lgRay = WallRay;
    for (int run = 0; run < 24; run++)
    {
        const float dt = 1.0f / 30, slows = 18 + 0.45f * (float)(run % 12);
        float spot[8][3], speed = 0;
        int stands[8] = {0};
        WallStart(&k, run < 12 ? 0 : 12);
        for (float t = -5; t < slows + 12; t += dt)
        {
            speed = MvToward(speed, t < 0 ? 0 : t < 8 || t > slows ? 2.0f : 4.6f, dt);
            k.speed = speed;
            WallStep(&k, &d, (const float[3]){speed, 0, 0}, dt);
            for (uint32_t i = 0; i < 8; i++)
            {
                float foot[3], w[3], u;
                LgSole(&k.s, &d, i, foot); LgWorld(&d, k.root, foot, w);
                const int swings = LgSwings(&k.s, &d, i, &u);
                if (!swings && !stands[i]) { stands[i] = 1; memcpy(spot[i], w, sizeof spot[i]); }
                if (!stands[i]) continue;
                const float off = hypotf(w[0] - spot[i][0], w[1] - spot[i][1]);
                if (!swings) stood = fmaxf(stood, off);
                else if (fmaxf(w[2] - spot[i][2], w[2] - WallGround(w[0], w[1])) < 0.25f) worst = fmaxf(worst, off);
                else stands[i] = 0;
            }
        }
    }
    g_lgRay = ray;
    printf("lift: a foot less than 0.25 m up was carried %.2f m at most, a standing one slid %.2f m\n", (double)worst, (double)stood);
    assert(worst < 0.15f && stood < 0.15f);
}

/* It stops with some feet part way through their swing and sets off again, faster: each foot rises from where it rested. Still in its
 * swing, one was carried along low over the ground until it had risen (the Argo sprinting off after a turn, run 528: 0.57 m). */
static void MoversSetOffFixture(void)
{
    const HfLegsDef d = LongWalker();
    int (*ray)(const MvUnit*, const float*, const float*, float*) = g_lgRay;
    static WallWalk k;
    float worst = 0;
    g_lgRay = WallRay;
    for (int run = 0; run < 24; run++)
    {
        const float dt = 1.0f / 30, stops = 8 + 0.4f * (float)(run % 12), off = stops + 6;
        float spot[8][3], speed = 0;
        int rests[8];
        WallStart(&k, run < 12 ? 0 : 12);
        for (int i = 0; i < 8; i++) rests[i] = 1;
        for (float t = -5; t < off + 4; t += dt)
        {
            speed = MvToward(speed, t < 0 || (t > stops && t < off) ? 0 : 2.0f, dt);
            k.speed = speed;
            WallStep(&k, &d, (const float[3]){speed, 0, 0}, dt);
            for (uint32_t i = 0; i < 8; i++)
            {
                float foot[3], w[3];
                LgSole(&k.s, &d, i, foot); LgWorld(&d, k.root, foot, w);
                if (t < off) { memcpy(spot[i], w, sizeof spot[i]); continue; }
                if (w[2] - spot[i][2] >= 0.25f) rests[i] = 0;
                if (rests[i]) worst = fmaxf(worst, hypotf(w[0] - spot[i][0], w[1] - spot[i][1]));
            }
        }
    }
    g_lgRay = ray;
    printf("set off: a foot less than 0.25 m up was carried %.2f m at most\n", (double)worst);
    assert(worst < 0.25f);
}

/* A long walker on hills no steeper than 20 degrees, its feet up to 70 m apart: ground just past a foot's reach is no cliff. It
 * walks on, comes down and leans for it (the Babel, run 435c: it stopped for good and a foot hung 5 m up). On a crest its front and
 * rear feet lie up to 9.6 m under the middle ones, more than the 8 m its legs take: there a foot may hang a little. */
static void MoversHillFixture(void)
{
    const HfLegsDef d = LongWalker();
    int (*ray)(const MvUnit*, const float*, const float*, float*) = g_lgRay;
    static WallWalk k;
    int worst = 0;
    g_lgRay = WallRay;
    for (int back = 0; back < 2; back++)
    {
        const float dt = 1.0f / 30;
        int bars = 0;
        float off = 0;
        WallStart(&k, 12);
        k.root[14] = WallGround(0, -12) + 1;
        for (int f = 0; f < 30 * 80; f++)
        {
            WallStep(&k, &d, (const float[3]){f < 300 ? 0 : back ? -1.0f : 2.0f, 0, 0}, dt);
            bars += k.bar != 0;
            for (uint32_t i = 0; f > 300 && i < 8; i++)
            {
                float foot[3], w[3], u;
                if (LgSwings(&k.s, &d, i, &u)) continue;
                LgSole(&k.s, &d, i, foot); LgWorld(&d, k.root, foot, w);
                off = fmaxf(off, fabsf(w[2] - WallGround(w[0], w[1])));
            }
        }
        const float gone = hypotf(k.root[12], k.root[13] + 12);
        printf("hills: %s %.0f m, stopped %d times, leaned %.1f deg, a standing foot %.2f m off its ground\n", back ? "back" : "ahead", (double)gone, bars, k.lean, (double)off);
        worst += bars || gone < (back ? 60 : 120) || off > 2.0f || k.lean > 20;
    }
    g_lgRay = ray;
    assert(worst == 0);
}

static void MoversWallFixture(void)
{
    static const char* const name[] = {"flat", "a building", "a boulder", "rocks", "a slope", "a thin wall", "a drop"};
    const HfLegsDef d = WallWalker();
    int (*ray)(const MvUnit*, const float*, const float*, float*) = g_lgRay;
    static WallWalk k;
    int worst = 0;
    g_lgRay = WallRay;
    LgUnit told = {.round = 1, .bar = 1, .asideTo = {0, 1}}; /* the side is told as a step starts or turns about, not while it goes on */
    assert(LgNewsOf(&told, 1, 0, 0).round == 1 && LgNewsOf(&told, 1, 0, 1).round == 0 && LgNewsOf(&told, 1, 0, -1).round == 1);
    told.asideTo[1] = 0;
    assert(LgNewsOf(&told, 1, 0, 1).round == 0);
    for (int fps = 20; fps <= 140; fps += 60)
    {
        const float dt = 1.0f / (float)fps;
        for (int kind = 0; kind <= 6; kind++)
        {
            const int stops = kind == 1 || kind == 5 || kind == 6;
            float in[2] = {0, 0};
            WallStart(&k, kind);
            WallGo(&k, &d, 2.5f, 0, 16, dt, in);
            const float y = k.root[13], side = k.root[12];
            const int bar = k.bar;
            WallGo(&k, &d, -1, 0, 10, dt, in);
            printf("walls: %s at %d fps: %s at %.1f m, back to %.1f m; leaned %.1f deg, its feet %.2f m in it, %.2f m swinging\n", name[kind], fps,
                bar ? "stopped" : "walked on", (double)y, (double)k.root[13], k.lean, (double)in[0], (double)in[1]);
            worst += stops ? !(bar && y > -4 && y < 0 && fabsf(side) < 0.5f && k.root[13] < y - 6) : y < 20; /* no way past a long one: it stays */
            worst += kind == 4 ? k.lean > 15 : k.lean > 0.5 || in[0] > 0.1f || (kind != 3 && in[1] > 0.1f);
        }
        float in[2] = {0, 0};
        WallStart(&k, 20); /* one foot's way is shut and there is room beside: it steps round with the way ahead held (run 598b) */
        WallGo(&k, &d, 2.5f, 0, 30, dt, in);
        printf("walls: round a rock in one side's way at %d fps: at %.1f %.1f, leaned %.1f deg, its feet %.2f m in it\n", fps, (double)k.root[12], (double)k.root[13], k.lean, (double)in[0]);
        worst += k.root[13] < 20 || k.root[12] > -0.25f || k.lean > 0.5 || in[0] > 0.1f;
        in[0] = in[1] = 0;
        WallStart(&k, 7);
        WallGo(&k, &d, 0, 0.14f, 12, dt, in);
        printf("walls: turned %.0f deg beside a building at %d fps, leaned %.1f deg\n", (double)(k.yaw * MV_RAD), fps, k.lean);
        worst += k.yaw < 1.4f || k.lean > 0.5;
        for (int held = 0; held < 2; held++) /* stopped there, it turns on into the boulder, its driver going ahead too or not: it steps aside */
        {
            float on[2] = {0, 0};
            WallStart(&k, 10);
            WallGo(&k, &d, 2.5f, 0, 12, dt, on);
            const float x = k.root[12], y = k.root[13], yaw = k.yaw;
            const int bar = k.bar;
            WallGo(&k, &d, held ? 2.5f : 0, 0.14f, 14, dt, on);
            const float gone = hypotf(k.root[12] - x, k.root[13] - y), turned = (k.yaw - yaw) * MV_RAD;
            printf("walls: stopped beside a boulder at %d fps, turned %.0f deg into it%s and stepped %.1f m aside, leaned %.1f deg, its feet %.2f m in it\n", fps,
                (double)turned, held ? " with the way ahead held" : "", (double)gone, k.lean, (double)on[0]);
            worst += !bar || turned < 45 || (!held && gone > 6) || k.lean > 0.5 || on[0] > 0.1f;
        }
        WallStart(&k, 8);
        for (int way = 0; way < 4; way++) /* it tries every way, an eighth further round each time, and stays in */
        {
            WallGo(&k, &d, 2.5f, 0, 3, dt, in); WallGo(&k, &d, -1, 0, 3, dt, in);
            worst += way < 3 && hypotf(k.root[12], k.root[13] + 12) > 2;
            if (way < 3) WallGo(&k, &d, 0, 0.14f, 5.7f, dt, in);
        }
        WallGo(&k, &d, 2.5f, 0, 14, dt, in); /* then they let it through */
        worst += hypotf(k.root[12], k.root[13] + 12) < 5 || k.lean > 12;
        printf("walls: all round at %d fps: got %.1f m from there, leaned %.1f deg\n", fps, (double)hypotf(k.root[12], k.root[13] + 12), k.lean);
    }
    g_lgRay = ray;
    assert(worst == 0);
}

/* SDK 106, feet that crush: a hut of force 50 (unit 100, 4 m high, y 8 to 14) and a fence of 30 (unit 101, 1 m high, y 20) in front of a
 * building nothing breaks (unit 200, y from 34 on). The Jericho's feet go through the first two and break them, and it stops at
 * the third. With less force, or none, the hut stops it as before. */
static int g_crushGone[2], g_crushBlows;
static float g_crushDeep, g_crushLate;
static uint32_t CrushThing(float x, float y, float* high)
{
    (void)x;
    *high = 0;
    if (y > 8 && y < 14 && !g_crushGone[0]) { *high = 4; return 100; }
    if (y > 20 && y < 20.2f && !g_crushGone[1]) { *high = 1; return 101; }
    if (y > 34) { *high = 7; return 200; }
    return 0;
}
static int CrushSee(const uint32_t past[4], const float from[3], const float to[3], LgHit* hit)
{
    const float l = hypotf(hypotf(to[0] - from[0], to[1] - from[1]), to[2] - from[2]);
    const int n = 1 + (int)(l / 0.04f);
    float high;
    const uint32_t start = CrushThing(from[0], from[1], &high), within = high > from[2] ? start : 0; /* from inside a thing the game's ray meets only others */
    for (int k = 1; k <= n; k++)
    {
        const float t = (float)k / (float)n, p[3] = {from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, from[2] + (to[2] - from[2]) * t};
        const uint32_t unit = CrushThing(p[0], p[1], &high);
        const int out = unit && (unit == within || unit == past[0] || unit == past[1] || unit == past[2] || unit == past[3]);
        if (p[2] > (out ? 0 : high)) continue;
        *hit = (LgHit){out ? 0 : unit, 0, {p[0], p[1], p[2]}};
        return 1;
    }
    return 0;
}
static int CrushYields(uint32_t force, const LgHit* hit) { return hit->unit == 100 ? force >= 50 && !g_crushGone[0] : hit->unit == 101 && force >= 30 && !g_crushGone[1]; }
static void CrushSmash(uint32_t force, const LgHit* hit, const float way[3])
{
    assert(CrushYields(force, hit) && isfinite(way[0]) && LgLen(way) > 0.9f && LgLen(way) < 1.1f);
    g_crushGone[hit->unit - 100] = 1; g_crushBlows++;
}
static void MoversCrushFixture(void)
{
    static const struct { uint32_t force; float back; int gone; float from, to; } kGo[] = {{50, 0, 3, 20, 34}, {255, 0, 3, 20, 34}, {30, 0, 0, -4, 4}, {50, 1, 0, -4, 4}};
    int (*see)(const uint32_t*, const float*, const float*, LgHit*) = g_lgSee;
    int (*yields)(uint32_t, const LgHit*) = g_lgYields;
    void (*smash)(uint32_t, const LgHit*, const float*) = g_lgSmash;
    static WallWalk k;
    static MvUnit unit;
    g_lgSee = CrushSee; g_lgYields = CrushYields; g_lgSmash = CrushSmash;
    for (int fps = 20; fps <= 140; fps += 60)
        for (size_t c = 0; c < sizeof kGo / sizeof *kGo; c++)
        {
            const float dt = 1.0f / (float)fps;
            HfLegsDef d = WallWalker();
            d.crush = kGo[c].force; d.crush_reach = 1;
            memset(g_crushGone, 0, sizeof g_crushGone);
            g_crushBlows = 0; g_crushDeep = g_crushLate = 0;
            unit.remote = kGo[c].back > 0; /* another machine's: its feet pass the hut too, but it strikes nothing */
            WallStart(&k, 0);
            for (float t = 0; t < 30; t += dt)
            {
                WallStep(&k, &d, (const float[3]){2.5f, 0, 0}, dt);
                const LgLook look = {&unit, &d, k.root};
                LgCrushFeet(&look, &k.s, dt);
                LgBlows(&unit, &g_mvMod, d.crush);
                for (uint32_t i = 0; i < 4; i++)
                {
                    float foot[3], w[3], high;
                    LgSole(&k.s, &d, i, foot); LgWorld(&d, k.root, foot, w);
                    const uint32_t in = CrushThing(w[0], w[1], &high);
                    if (in == 100 && w[2] < high - 0.3f) g_crushDeep = fmaxf(g_crushDeep, w[1] - 8);
                    if (in == 200 && w[2] < high) g_crushLate = fmaxf(g_crushLate, w[1] - 34);
                }
            }
            printf("crush: force %u%s at %d fps: %d broken, %d blows, stands at %.1f m%s, a foot %.2f m in the hut at most, leaned %.1f deg\n", d.crush,
                unit.remote ? " elsewhere" : "", fps, g_crushGone[0] + g_crushGone[1], g_crushBlows, (double)k.root[13], k.bar ? ", stopped" : "", (double)g_crushDeep, k.lean);
            assert(g_crushLate < 0.1f && k.lean < 1);
            if (unit.remote) { assert(g_crushBlows == 0 && k.root[13] > 20); continue; } /* the hut's own machine breaks it there too */
            assert(g_crushGone[0] + 2 * g_crushGone[1] == kGo[c].gone && k.bar && k.root[13] > kGo[c].from && k.root[13] < kGo[c].to && g_crushDeep < 0.5f);
        }
    /* A definition of SDK 103's size has no crush, whatever lies behind it. */
    HfLegsDef old = WallWalker();
    old.crush = 50; old.size = LG_SDK103_END;
    LgDef made;
    LgMake(&g_mvMod, &old, &made);
    assert(made.def.crush == 0 && made.def.ground_up == 2);
    old.size = sizeof old; assert(LgRefusal106(&old) == NULL);
    old.crush = 256; assert(LgRefusal106(&old) != NULL);
    old.crush = 50; old.ground_up = old.ground_down = 0; assert(LgRefusal106(&old) != NULL);
    g_lgSee = see; g_lgYields = yields; g_lgSmash = smash;
}

/* A pole and a crate between a walker's feet, on nobody's way but its hull's: the hull breaks both as its feet would, and strikes nothing with too little
 * force, nor on a machine that does not move it. */
static int g_poleGone[2];
static int PoleSee(const uint32_t past[4], const float from[3], const float to[3], LgHit* hit)
{
    static const struct { float at[2], half, high; } kPole[2] = {{{1, 8}, 0.2f, 9}, {{-3, 16}, 0.6f, 4}};
    for (int k = 1; k <= 2000; k++)
    {
        const float t = (float)k / 2000, p[3] = {from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, from[2] + (to[2] - from[2]) * t};
        uint32_t unit = 0;
        for (uint32_t i = 0; i < 2; i++)
            if (!g_poleGone[i] && fabsf(p[0] - kPole[i].at[0]) < kPole[i].half && fabsf(p[1] - kPole[i].at[1]) < kPole[i].half && p[2] < kPole[i].high) unit = 100 + i;
        for (int i = 0; i < 4; i++) if (unit == past[i]) unit = 0;
        if (!unit && p[2] > 0) continue;
        *hit = (LgHit){unit, 0, {p[0], p[1], p[2]}};
        return 1;
    }
    return 0;
}
static int PoleYields(uint32_t force, const LgHit* hit) { return hit->unit >= 100 && force >= 50 && !g_poleGone[hit->unit - 100]; }
static void PoleSmash(uint32_t force, const LgHit* hit, const float way[3])
{
    assert(PoleYields(force, hit) && fabsf(LgLen(way) - 1) < 0.01f && way[1] > 0.9f); /* ahead of it, not once it is in it */
    g_poleGone[hit->unit - 100] = 1;
}
static void MoversHullCrushFixture(void)
{
    int (*see)(const uint32_t*, const float*, const float*, LgHit*) = g_lgSee;
    int (*yields)(uint32_t, const LgHit*) = g_lgYields;
    void (*smash)(uint32_t, const LgHit*, const float*) = g_lgSmash;
    static WallWalk k;
    static MvUnit unit;
    g_lgSee = PoleSee; g_lgYields = PoleYields; g_lgSmash = PoleSmash;
    for (int c = 0; c < 4; c++)
    {
        HfLegsDef d = WallWalker();
        d.crush = c == 1 ? 30 : 50; d.crush_reach = 1; d.belly_wide = 4; d.belly_rear = -5; d.belly_front = 5; d.belly_z = 3; d.belly_over = c == 3 ? 0 : 0.5f;
        memset(g_poleGone, 0, sizeof g_poleGone);
        unit.remote = c == 2;
        WallStart(&k, 0);
        float into = -INFINITY;
        for (float t = 0; t < 20; t += 1 / 60.0f)
        {
            WallStep(&k, &d, (const float[3]){2.5f, 0, 0}, 1 / 60.0f);
            const LgLook look = {&unit, &d, k.root};
            LgCrushFeet(&look, &k.s, 1 / 60.0f); LgCrushHull(&look, &k.s, 1 / 60.0f);
            LgBlows(&unit, &g_mvMod, d.crush);
            if (!g_poleGone[0]) into = k.root[13] + 5 - 7.8f;
        }
        printf("hull crush: force %u%s%s: %d and %d broken, the pole %.2f m past its bow\n", d.crush, unit.remote ? " elsewhere" : "", c == 3 ? ", no belly" : "", g_poleGone[0], g_poleGone[1], (double)into);
        assert(g_poleGone[0] == (c == 0) && g_poleGone[1] == (c == 0) && (c || into < 0));
    }
    unit.remote = 0;
    g_lgSee = see; g_lgYields = yields; g_lgSmash = smash;
}

/* A rock higher than the hip, with a ledge in it: a ray from the hip's height starts inside, finds the ledge and takes it for ground. */
static int LedgeRay(const MvUnit* m, const float from[3], const float to[3], float* z)
{
    (void)m;
    *z = from[2] > 15.2f ? 15.2f : 7.0f;
    return to[2] < *z;
}
/* A made-up pond for MvPastWater: water stands at 0; the ground is 5 cm over it west of x = 0 and 40 cm under it east of
 * there. The sight query ends on the water as the game's does; the aim query passes it. */
static float PondWater(float x, float y, float z) { (void)x; (void)y; (void)z; return 0; }
static uint32_t PondSight(HfMod* mod, const float from[3], const float to[3], const HfSight* how, HfSightHit* hit, uint32_t query)
{
    (void)mod; (void)how;
    const float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    float was[3] = {from[0], from[1], from[2]};
    for (int i = 1; i <= 8000; i++)
    {
        const float p[3] = {from[0] + d[0] * i / 8000, from[1] + d[1] * i / 8000, from[2] + d[2] * i / 8000};
        const float bed = p[0] < 0 ? 0.05f : -0.4f, before = was[0] < 0 ? 0.05f : -0.4f;
        const int ground = (was[2] > before) != (p[2] > bed);
        const int water = query == WS_RAY_C && p[0] >= 0 && (was[2] > 0) != (p[2] > 0);
        if (ground || water)
        {
            hit->position[0] = p[0]; hit->position[1] = p[1]; hit->position[2] = ground ? bed : 0;
            return HF_SIGHT_BLOCKED;
        }
        memcpy(was, p, sizeof was);
    }
    return HF_SIGHT_CLEAR;
}

/* A wading unit walks on the bed; a floating one still sees the surface. */
static void MoversWaterFixture(void)
{
    uint32_t (*const sight)(HfMod*, const float[3], const float[3], const HfSight*, HfSightHit*, uint32_t) = g_mvSight;
    float (*const water)(float, float, float) = g_mvWaterAt;
    const MvDef kept = g_mvDefs[0];
    MvDef* def = &g_mvDefs[0];
    memset(def, 0, sizeof *def);
    def->def.mode = HF_MOVE_WALK; def->def.water = HF_WATER_WADE; def->def.wade_depth = 0.8f;
    def->def.step_up = 0.45f; def->def.step_down = 1.0f;
    static MvUnit m;
    memset(&m, 0, sizeof m);
    m.def = 1;
    g_mvSight = PondSight; g_mvWaterAt = PondWater;
    const float top[3] = {5, 0, 1.2f}, low[3] = {5, 0, -3};
    float z = 9;
    assert(MvRay(&m, top, low, &z) && fabsf(z + 0.4f) < 0.01f);
    def->def.water = HF_WATER_FLOAT;
    assert(MvRay(&m, top, low, &z) && z == 0);
    def->def.water = HF_WATER_WADE;
    assert(MvSurface(&m, &def->def, 5, 0, -0.4f, &z) && fabsf(z + 0.4f) < 0.01f && fabsf(m.waterDepth - 0.4f) < 0.01f);
    def->def.wade_depth = 0.2f;
    assert(!MvSurface(&m, &def->def, 0.1f, 0, 0.05f, &z)); /* too deep to go into */
    assert(MvSurface(&m, &def->def, 5, 0, -0.4f, &z));     /* in it already (it landed there): on its way */
    def->def.water = HF_WATER_DRY;
    assert(!MvSurface(&m, &def->def, 0.1f, 0, 0.05f, &z));
    def->def.water = HF_WATER_WADE; def->def.wade_depth = 0.8f;
    m.pos[0] = 5; m.pos[2] = 0; m.age = 1;
    MvSinkIn(&m, 1);
    assert(fabsf(m.pos[2] + 0.4f) < 0.01f); /* set down on the surface: it goes to the bed */
    m.pos[0] = -5; m.pos[2] = 0.05f; m.age = 2;
    MvSinkIn(&m, 1);
    assert(m.pos[2] == 0.05f);               /* on land at the water's height it stays */
    g_mvSight = sight; g_mvWaterAt = water;
    g_mvDefs[0] = kept;
}

static void MoversLedgeFixture(void)
{
    int (*const ray)(const MvUnit*, const float[3], const float[3], float*) = g_lgRay;
    HfLegsDef d = WallWalker();
    const float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const LgLook k = {NULL, &d, root};
    float z;
    d.ground_up = 7; d.ground_down = 6.5f; d.legs[0].hip[2] = 13.4f;
    g_lgRay = LedgeRay;
    assert(LgFind(&k, 0, d.legs[0].foot, 0, &z) == 1 && z == 7); /* a leg no higher than its hip doesn't know better */
    d.legs[0].knee[2] = 22.4f;
    assert(LgFind(&k, 0, d.legs[0].foot, 0, &z) == -1 && z == 15.2f);
    g_lgRay = ray;
}

/* SDK 112: a hull 3 m over the ground meets a rock between its feet that none of them stands on. With belly_over it rises over
 * it in time, and goes round one its legs can't lift it over. */
static const float* g_bellyRoot; /* WallRay's ground, with a Helldiver who climbs to a seat 5 m over this walker's keel */
static int BellyRay(const MvUnit* m, const float from[3], const float to[3], float* z)
{
    const float* w = g_bellyRoot;
    if (w && hypotf(from[0] - w[12], from[1] - w[13]) < 2.5f && from[2] > w[14] + 7 && to[2] < w[14] + 7) { *z = fminf(from[2], w[14] + 8); return 1; }
    return WallRay(m, from, to, z);
}

/* How far a foot is off its ground that stood for `rest` seconds and more (stood: since when each does), the farthest. */
static float BellyHang(const LgUnit* s, const HfLegsDef* d, const float* root, float rest, float stood[HF_LEGS_MAX], float dt)
{
    float most = 0;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        float foot[3], w[3], u;
        if (LgSwings(s, d, i, &u)) { stood[i] = 0; continue; }
        if ((stood[i] += dt) < rest) continue;
        LgSole(s, d, i, foot); LgWorld(d, root, foot, w);
        most = fmaxf(most, w[2] - WallGround(w[0], w[1]));
    }
    return most;
}

/* A foot over ground deeper than it reaches: the body comes down at nearly free fall, else the foot hangs in the air meanwhile.
 * One it can reach is ridden down as gently as before. */
static void MoversDropFixture(void)
{
    const HfLegsDef d = WallWalker();
    const float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, v[3] = {0};
    for (int deep = 0; deep < 2; deep++)
    {
        static LgUnit s;
        float push = 0;
        memset(&s, 0, sizeof s);
        s.rayed = 1;
        s.under[0] = deep ? -4.0f : -2.0f;
        assert(LgRidePush(&s, &d, root, v, &push));
        assert(deep ? push < MV_G - 8.0f : push > MV_G - 6.1f);
    }
}

static void MoversBellyFixture(void)
{
    static const struct { int kind; float over, from, to; int meets, crew; } kGo[] = {{13, 0, 20, 99, 1, 0}, {13, 0.5f, 20, 99, 0, 0}, {14, 0.5f, 20, 99, 0, 0},
        {0, 0.5f, 20, 99, 0, 0}, {15, 0.5f, -5, 99, 0, 0}, {0, 0.5f, 20, 99, 0, 1}, {17, 0.5f, 20, 99, 0, 0}};
    int (*const ray)(const MvUnit*, const float[3], const float[3], float*) = g_lgRay;
    HfLegsDef d = WallWalker();
    g_lgRay = BellyRay;
    d.belly_wide = 4; d.belly_rear = -5; d.belly_front = 5; d.belly_z = 3;
    for (size_t c = 0; c < sizeof kGo / sizeof *kGo; c++)
        for (int fps = 30; fps <= 60; fps += 30)
        {
            static WallWalk k;
            const float dt = 1.0f / (float)fps;
            float deep = -INFINITY, high = -INFINITY, hang = 0, stood[HF_LEGS_MAX] = {0};
            int told = 0;
            d.belly_over = kGo[c].over;
            assert(LgRefusal112(&d) == NULL);
            WallStart(&k, kGo[c].kind);
            g_bellyRoot = kGo[c].crew ? k.root : NULL;
            for (float t = 0; t < 40; t += dt)
            {
                WallStep(&k, &d, (const float[3]){t > 3 ? 2.5f : 0, 0, 0}, dt);
                told |= 1 << LgBellyTells(&k.s, &d);
                for (int i = 0; t > 3 && i < 99; i++)
                {
                    float w[3];
                    LgWorld(&d, k.root, (const float[3]){-4 + (float)(i % 9), -5 + (float)(i / 9), 3}, w);
                    deep = fmaxf(deep, WallGround(w[0], w[1]) - w[2]);
                }
                high = fmaxf(high, k.root[14]);
                if (t > 3) hang = fmaxf(hang, BellyHang(&k.s, &d, k.root, 0, stood, dt));
            }
            printf("belly: ground %d, belly_over %.1f at %d fps%s: a foot %.2f m off its ground, %.2f m into its keel, body %.2f m up at most, stands at %.1f m%s\n", kGo[c].kind,
                (double)kGo[c].over, fps, kGo[c].crew ? " with crew" : "", (double)hang, (double)deep, (double)high, (double)k.root[13], k.bar ? k.s.barHull ? ", stopped by its hull" : ", stopped" : "");
            assert((deep > 0) == kGo[c].meets && k.root[13] > kGo[c].from && k.root[13] < kGo[c].to);
            assert(!k.bar && (kGo[c].kind == 14 || kGo[c].kind == 17) == (fabsf(k.root[12]) > 3)); /* round what is too high, straight on over the rest */
            assert(((told & 2) != 0) == (kGo[c].kind && kGo[c].over > 0) && !(told & 4));
            assert(hang < 0.35f); /* no foot loses the ground for the hull's sake */
            if (kGo[c].kind == 0) assert(high < 0.1f); /* level ground doesn't lift it */
        }
    static WallWalk held; /* a thing no ray meets holds its hull: it takes it for one it must go round; a walker that does get on doesn't */
    const LgLook look = {NULL, &d, held.root};
    d.belly_over = 0.5f;
    for (int moves = 1; moves >= 0; moves--)
    {
        int found = 0;
        WallStart(&held, 0);
        for (int f = 0; f < 60; f++)
        {
            WallStep(&held, &d, (const float[3]){0, 0, 0}, 1 / 60.0f);
            if (moves) held.root[13] += 2.0f / 60;
            found += LgStuck(&look, &held.s, 2.0f, 1 / 60.0f);
        }
        assert(moves ? !found : found && LgBellyBars(&look, &held.s, (const float[3]){2.5f, 0, 0}, 0) == 2);
    }
    g_lgRay = ray;
    g_bellyRoot = NULL;
    HfLegsDef old = d;
    old.size = LG_SDK106_END;
    LgDef made;
    LgMake(&g_mvMod, &old, &made);
    assert(made.def.belly_over == 0 && made.def.ground_up == 2 && LgRefusal112(&old) == NULL);
    d.belly_front = -6; assert(LgRefusal112(&d) != NULL);
    d.belly_front = 5; d.body_sink = 0; assert(LgRefusal112(&d) != NULL);
    d.body_sink = 2; d.belly_over = NAN; assert(LgRefusal112(&d) != NULL);
}

/* A bank on one side and a ditch on the other, farther apart in height than its legs reach up and down together: with a foot on
 * each, both hung off the ground. It puts them where all reach (LgApart). */
static void MoversApartFixture(void)
{
    int (*const ray)(const MvUnit*, const float[3], const float[3], float*) = g_lgRay;
    const HfLegsDef d = WallWalker();
    g_lgRay = WallRay;
    for (int fps = 30; fps <= 60; fps += 30)
    {
        static WallWalk k;
        float hang = 0, stood[HF_LEGS_MAX] = {0};
        WallStart(&k, 16);
        for (int f = 0; f < 40 * fps; f++)
        {
            WallStep(&k, &d, (const float[3]){f > 3 * fps ? 2.5f : 0, 0, 0}, 1.0f / (float)fps);
            if (f > 3 * fps) hang = fmaxf(hang, BellyHang(&k.s, &d, k.root, 0.5f, stood, 1.0f / (float)fps));
        }
        printf("apart: at %d fps a foot %.2f m off its ground at most, stands at %.1f m\n", fps, (double)hang, (double)k.root[13]);
        assert(hang < 0.1f && k.root[13] > 40);
    }
    g_lgRay = ray;
}

/* A walker tipped by what stands under its hull: its feet's push doesn't throw it up (LgUpright). One that leans as it is held does as ever. */
static void MoversTippedFixture(void)
{
    int (*const ray)(const MvUnit*, const float[3], const float[3], float*) = g_lgRay;
    const HfLegsDef d = WallWalker();
    static WallWalk k;
    g_lgRay = WallRay;
    WallStart(&k, 0);
    k.root[13] = -40;
    for (int f = 0; f < 240; f++) WallStep(&k, &d, (const float[3]){0, 0, 0}, 1.0f / 60);
    const float still[3] = {0};
    float level, tipped, flat[16];
    assert(LgRidePush(&k.s, &d, k.root, still, &level));
    LgUpright(&k.s, &d, k.root, flat);
    assert(memcmp(flat, k.root, sizeof flat) == 0);
    for (int deg = 15; deg <= 60; deg += 15)
    {
        const float c = cosf((float)deg * MV_DEG), n = sinf((float)deg * MV_DEG);
        memcpy(k.root, (const float[]){c, 0, -n}, 12); memcpy(k.root + 8, (const float[]){n, 0, c}, 12);
        assert(LgRidePush(&k.s, &d, k.root, still, &tipped));
        printf("tipped: %d degrees, pushed %.1f m/s2 (%.1f level)\n", deg, (double)tipped, (double)level);
        assert(tipped < level + 3);
    }
    g_lgRay = ray;
}

/* A spider's thigh (the Anansi's: hip 5.3 m up, knee over and out of it) never folds back over its body, wherever its foot goes; a foot it can
 * reach otherwise stays where it is, and a leg whose knee rests lower than its hip is left alone. */
static void MoversUnfoldFixture(void)
{
    static const float hip[3] = {5, 0, 5.3f}, knee[3] = {8.2f, 0, 7.7f}, rest[3] = {12.3f, 0, 0}, low[3] = {8.2f, 0, 5};
    const float la = 4, lb = 8.7f, bend[3] = {0, 0, 1};
    float worst = 0;
    for (float x = 2; x < 15; x += 0.25f)
        for (float y = -4; y <= 4; y += 0.5f)
            for (float z = -1.75f; z <= 2.8f; z += 0.25f)
            {
                float foot[3] = {x, y, z}, at[3], b[3];
                const float was = hypotf(x - hip[0], y);
                LgUnfold(hip, knee, rest, la, lb, foot);
                LgKnee(hip, foot, la, lb, bend, at);
                LgSub(at, hip, b);
                const float lean = -(b[0] * (foot[0] - hip[0]) + b[1] * foot[1]) / hypotf(foot[0] - hip[0], foot[1]) / la;
                worst = fmaxf(worst, lean);
                assert(foot[2] == z && foot[1] == y && foot[0] >= x && hypotf(foot[0] - hip[0], y) >= was - 1e-4f);
                float same[3] = {x, y, z};
                LgUnfold(hip, low, rest, la, lb, same);
                assert(same[0] == x);
            }
    float foot[3] = {12.3f, 0, 0};
    LgUnfold(hip, knee, rest, la, lb, foot);
    assert(foot[0] == 12.3f);
    printf("unfold: a thigh leans %.2f of its length back at most\n", (double)worst);
    assert(worst < LG_FOLD + 0.02f);
}

/* A body that leans and rises over its planted feet leaves each on its spot in the world (LgPin). */
static void MoversPinFixture(void)
{
    HfLegsDef d = WallWalker();
    LgUnit s = {0};
    float root[16] = {0}, was[4][3], most = 0;
    root[0] = root[5] = root[10] = root[15] = 1;
    for (int i = 0; i < 4; i++) s.ground[i] = i < 2 ? 2.0f : -2.0f; /* metres over and under its plane */
    for (int f = 0; f < 120; f++)
    {
        const float a = 8 * MV_DEG * sinf((float)f * 0.05f);
        root[5] = cosf(a); root[6] = sinf(a); root[9] = -sinf(a); root[10] = cosf(a);
        LgGait(&s, &d, root, 1.0f / 60);
        for (uint32_t i = 0; i < 4; i++)
        {
            float w[3], u;
            if (LgSwings(&s, &d, i, &u)) { assert(i == 2); continue; } /* where the gait stopped */
            float sole[3];
            LgTilt(&s, &d, root); LgSole(&s, &d, i, sole); LgWorld(&d, root, sole, w); /* where the leg draws it */
            if (f) most = fmaxf(most, hypotf(w[0] - was[i][0], w[1] - was[i][1]));
            else memcpy(was[i], w, sizeof w);
        }
    }
    printf("pin: its feet moved %.3f m as it leaned 8 degrees\n", (double)most);
    assert(most < 0.01f);
}

/* A low, long hull on 15 degrees, up and down: level it would run its bow into the slope, or its feet would not reach. It leans and walks on. */
static void MoversSlopeFixture(void)
{
    int (*ray)(const MvUnit*, const float*, const float*, float*) = g_lgRay;
    static WallWalk k;
    HfLegsDef d = WallWalker();
    g_lgRay = WallRay;
    d.belly_wide = 4; d.belly_rear = -14; d.belly_front = 14; d.belly_z = 3; d.belly_over = 0.5f;
    for (int down = 0; down < 2; down++)
    {
        float off = 0, stood[HF_LEGS_MAX] = {0};
        WallStart(&k, 18 + down);
        for (float t = 0; t < 40; t += 1 / 60.0f)
        {
            WallStep(&k, &d, (const float[3]){t > 3 ? 2.5f : 0, 0, 0}, 1 / 60.0f);
            for (uint32_t i = 0; t > 5 && i < 4; i++)
            {
                float sole[3], w[3], u;
                if (LgSwings(&k.s, &d, i, &u)) { stood[i] = 0; continue; }
                if ((stood[i] += 1 / 60.0f) < 0.5f) continue;
                LgSole(&k.s, &d, i, sole); LgWorld(&d, k.root, sole, w);
                off = fmaxf(off, fabsf(w[2] - WallGround(w[0], w[1])));
            }
        }
        printf("slope: %s 15 degrees: walked to %.1f m, %.1f m aside, leaned %.1f degrees, a drawn foot %.2f m off its ground\n", down ? "down" : "up", (double)k.root[13], (double)k.root[0 + 12], k.lean, (double)off);
        assert(k.root[13] > 40 && fabsf(k.root[12]) < 1 && off < 0.2f);
    }
    g_lgRay = ray;
}

/* The Jericho in full walk, its turn flipped, and set off back after a stop: no planted foot is dragged (LgEarly). On ground of 15
 * degrees its legs keep the body nearly level (LgReachShare). */
static void MoversFlipFixture(void)
{
    static const float drive[][3] = {{2.5f, 0, 9}, {2.5f, 0.14f, 6}, {2.5f, -0.14f, 6}, {0, 0, 4}, {-1, 0, 6}, {0, 0, 4}, {0, 0.14f, 6}, {0, -0.14f, 6}};
    const HfLegsDef d = WallWalker();
    int (*ray)(const MvUnit*, const float*, const float*, float*) = g_lgRay;
    static WallWalk k;
    g_lgRay = WallRay;
    for (int fps = 30; fps <= 120; fps += 90)
    {
        const float dt = 1.0f / (float)fps;
        float worst = 0, spot[4][2], in[2] = {0, 0};
        int stood[4] = {0};
        WallStart(&k, 0);
        for (size_t p = 0; p < sizeof drive / sizeof *drive; p++)
            for (float t = 0; t < drive[p][2]; t += dt)
            {
                WallStep(&k, &d, (const float[3]){drive[p][0], 0, drive[p][1]}, dt);
                for (uint32_t i = 0; i < 4; i++)
                {
                    float foot[3], w[3], u;
                    LgSole(&k.s, &d, i, foot); LgWorld(&d, k.root, foot, w);
                    if (LgSwings(&k.s, &d, i, &u)) { stood[i] = 0; continue; }
                    if (!stood[i]++) memcpy(spot[i], w, sizeof spot[i]);
                    worst = fmaxf(worst, hypotf(w[0] - spot[i][0], w[1] - spot[i][1]));
                }
            }
        WallStart(&k, 9);
        WallGo(&k, &d, 2.5f, 0, 20, dt, in);
        printf("flip: at %d fps a planted foot slid %.2f m at most; up 15 deg it leaned %.1f deg, a foot %.2f m in it\n", fps, (double)worst, k.lean, (double)in[0]);
        assert(worst < 0.15f && k.lean < 4 && in[0] < 0.3f && k.root[13] > 25);
    }
    g_lgRay = ray;
}

/* 40 rocks low and tall strewn round a walker, half the time on a slope of 7 degrees; the same for the same seed. */
static float WallRandom(unsigned* seed)
{
    *seed = *seed * 1664525u + 1013904223u;
    return (float)(*seed >> 8) / 16777216.0f;
}
static void WallField(unsigned* seed)
{
    for (int i = 0; i < 40; i++)
    {
        float* rock = g_wallRock[i];
        do { rock[0] = -35 + 70 * WallRandom(seed); rock[1] = -45 + 70 * WallRandom(seed); }
        while (hypotf(fabsf(rock[0]) - 7.3f, fabsf(rock[1] + 12) - 6.9f) < 4);
        rock[2] = 0.8f + 2 * WallRandom(seed);
        rock[3] = i & 1 ? 0.5f + 1.5f * WallRandom(seed) : 3 + 4 * WallRandom(seed);
    }
}

/* The Jericho driven about at random among rocks: no planted foot is dragged, or it ends up inside a tall one (runs 381, 381c). */
static void MoversFieldFixture(void)
{
    static const int field[] = {21, 35, 39, 46, 55}; /* where feet are dragged into one without LgEarly. A foot still comes down in a rock in about 1 of 20 such fields */
    const HfLegsDef d = WallWalker();
    int (*ray)(const MvUnit*, const float*, const float*, float*) = g_lgRay;
    static WallWalk k;
    float slid = 0, deep = 0;
    g_lgRay = WallRay;
    for (size_t n = 0; n < sizeof field / sizeof *field; n++)
    {
        unsigned seed = 77u + 1013u * (unsigned)field[n];
        float spot[4][2];
        int stood[4] = {0};
        for (int i = 0; i < 5; i++) WallRandom(&seed);
        g_wallTilt = field[n] & 1 ? 0.12f : 0;
        WallField(&seed);
        WallStart(&k, 11);
        k.root[14] = WallGround(0, -12);
        for (int part = 0; part < 10; part++)
        {
            const float pick = WallRandom(&seed), ahead = pick < 0.55f ? 2.5f : pick < 0.75f ? -1.0f : 0;
            const float side = WallRandom(&seed), turn = 0.14f * (ahead == 0 ? (side < 0.5f ? 1.0f : -1.0f) : (float)((int)(3 * side) - 1));
            for (int f = 0; f < 150; f++)
            {
                WallStep(&k, &d, (const float[3]){ahead, 0, turn}, 1.0f / 30);
                for (uint32_t i = 0; i < 4; i++)
                {
                    float foot[3], w[3], u;
                    if (LgSwings(&k.s, &d, i, &u)) { stood[i] = 0; continue; }
                    LgSole(&k.s, &d, i, foot); LgWorld(&d, k.root, foot, w);
                    if (!stood[i]) memcpy(spot[i], w, sizeof spot[i]);
                    stood[i] = 1;
                    slid = fmaxf(slid, hypotf(w[0] - spot[i][0], w[1] - spot[i][1]));
                    deep = fmaxf(deep, WallGround(w[0], w[1]) - w[2]);
                }
            }
        }
    }
    printf("field: among rocks a planted foot slid %.2f m at most and stood %.2f m in one at most; leaned %.1f deg\n", (double)slid, (double)deep, k.lean);
    assert(slid < 0.3f && deep < 2);
    g_lgRay = ray;
}

/* A full-circle turret crosses astern the short way, a tail gun's aim survives the co-op wire, and a held vehicle brakes. */
static void MoversAimHoldFixture(void)
{
    static MvUnit m;
    memset(&m, 0, sizeof m);
    HfFixedGunDef full = {.aim = HF_GUN_AIM_VIEW, .aim_yaw = 180, .aim_speed = 25, .aim_pitch_min = -10, .aim_pitch_max = 10};
    const float past[2] = {-179, 0};
    m.gunYaw[0] = 179;
    KitSlew(&m, &full, 0, past, 0, 0.04f);
    assert(fabsf(fabsf(m.gunYaw[0]) - 180) < 1e-3f);
    KitSlew(&m, &full, 0, past, 0, 1.0f);
    assert(fabsf(m.gunYaw[0] + 179) < 1e-3f);
    const HfFixedGunDef tail = {.aim = HF_GUN_AIM_VIEW, .aim_center = 180, .aim_yaw = 120};
    assert(fabsf(KitArcYaw(&tail, remainderf(240, 360)) - 240) < 1e-3f && fabsf(KitArcYaw(&tail, remainderf(70, 360)) - 70) < 1e-3f);
    /* only the pilot's own view gun takes the view's pitch: a gunner's leaves the pilot the nose */
    const HfFixedGunDef pilots = {.aim = HF_GUN_AIM_VIEW, .game_seat = 1}, gunners = {.aim = HF_GUN_AIM_VIEW, .game_seat = 5}, fixed = {.game_seat = 1};
    assert(KitPilotViewGun(&full) && KitPilotViewGun(&pilots) && !KitPilotViewGun(&gunners) && !KitPilotViewGun(&fixed));
    MvDef def = {0};
    def.def.wheels.governor_fade = 1;
    m.hold = 1;
    float in[3] = {1, 1, 0};
    WhInputs(&m, &def, in, 10);
    assert(in[0] == 0 && in[1] == 0 && in[2] == 1);
    WhInputs(&m, &def, in, 0);
    assert(in[1] == 0 && in[2] == 0);
}

/* A unit's actors as the engine lists them, and which of them HvChassis asked the body of. */
static uint32_t g_testActors[2], g_testActorAsked;
static uint64_t TestUnitActors(uint32_t unit, uint32_t mask, uint64_t* out)
{
    (void)unit; (void)mask;
    const uint32_t count = 2;
    out[0] = (uint64_t)(uintptr_t)g_testActors;
    memcpy((uint8_t*)out + 0x38, &count, 4);
    return 1;
}
static uint8_t TestActorResolves(uint32_t actor) { (void)actor; return 1; }
static uint32_t TestActorUnit(uint32_t actor) { (void)actor; return 77; }
static const uint8_t* TestActorRecord(uint32_t actor) { g_testActorAsked = actor; return NULL; }

/* A keyframed actor (kind 1 in its handle) never drives its unit: the engine drops pushes on it, so a walking mine
 * taken over by one stood still. A simulated one (kind 2) is still asked for its body. */
static void MoversChassisFixture(void)
{
    const HvActorsFn actors = g_hvActors;
    const HvResolvesFn resolves = g_hvResolves;
    const HvUnitFn owner = g_hvUnit;
    const HvRecordFn record = g_hvRecord;
    MvUnit m = {0};
    m.unit = 77;
    g_hvActors = TestUnitActors; g_hvResolves = TestActorResolves; g_hvUnit = TestActorUnit; g_hvRecord = TestActorRecord;
    g_testActors[0] = 0x9000805Fu; g_testActors[1] = 0x80008060u; /* keyframed, static */
    g_testActorAsked = 0;
    assert(HvChassis(&m) == 0 && g_testActorAsked == 0);
    g_testActors[1] = 0xA0008060u; /* dynamic */
    assert(HvChassis(&m) == 0 && g_testActorAsked == 0xA0008060u);
    g_hvActors = actors; g_hvResolves = resolves; g_hvUnit = owner; g_hvRecord = record;
}

static int g_testHard, g_testMaterials;
static int TestBodyHard(uint32_t actor) { (void)actor; return g_testHard; }
static void TestSetMaterial(uint64_t actor, uint32_t material) { (void)actor; (void)material; g_testMaterials++; }

/* A hull whose file says hard never takes the game's soft material. One that began soft takes every change, also after
 * a hard one the game gave it for a while (the FRV off its wheels). */
static void MoversHullFixture(void)
{
    int (*const read)(uint32_t) = g_huBodyHard;
    const HuSetMaterialFn next = g_huNext;
    g_huBodyHard = TestBodyHard; g_huNext = TestSetMaterial;
    g_testHard = 1;
    HuSetMaterialDetour(0xA0000001u, 0xC93E2789u);
    g_testHard = 0;
    HuSetMaterialDetour(0xA0000001u, 0xE252AA51u);
    assert(g_testMaterials == 0);
    HuSetMaterialDetour(0xA0000002u, 0x12345678u);
    g_testHard = 1;
    HuSetMaterialDetour(0xA0000002u, 0xC93E2789u);
    assert(g_testMaterials == 2);
    for (uint32_t k = 0; k < HU_KNOWN; k++) HuSetMaterialDetour(0xB0000000u + k, 0xC93E2789u);
    g_testHard = 0;
    HuSetMaterialDetour(0xA0000001u, 0xC93E2789u); /* pushed out by 256 others: read afresh */
    assert(g_testMaterials == 3);
    g_huBodyHard = read; g_huNext = next; g_huCount = 0;
}

/* A helicopter lying on its gear is left as it lies up to tilt_limit, and past it asked back to that tilt, no further. */
static void MoversRestFixture(void)
{
    MvUnit m = {0};
    MvConf d = {0};
    d.tilt_limit = 15.0f;
    const float lies = 10 * MV_DEG, tips = 40 * MV_DEG;
    float n[3], w[16] = {1, 0, 0, 0, 0, cosf(lies), -sinf(lies), 0, 0, sinf(lies), cosf(lies), 0, 0, 0, 0, 1};
    FlRestUp(&m, &d, w, n);
    assert(n[0] == w[8] && n[1] == w[9] && n[2] == w[10]); /* nothing to push it round with, whatever it lies on */
    w[9] = sinf(tips); w[10] = cosf(tips);
    FlRestUp(&m, &d, w, n);
    assert(fabsf(n[1] - sinf(15 * MV_DEG)) < 1e-4f && fabsf(n[2] - cosf(15 * MV_DEG)) < 1e-4f && n[0] == 0);
    m.waterDepth = 1; /* afloat: level */
    FlRestUp(&m, &d, w, n);
    assert(n[1] == 0 && n[2] == 1);
}

static void MoversWheelBrakeFixture(void)
{
    MvUnit m = {0};
    MvConf d = {0};
    d.brake = 4.0f;
    m.holding = 1;
    float p[2] = {10, 20}, v[3] = {0.5f, 0, 0}, a[2] = {0, 0};
    FlWheelBrakes(&m, &d, p, v, a); /* still rolling: this is the spot so far */
    assert(m.flSpot[0] == 10 && m.flSpot[1] == 20 && a[0] == 0);
    v[0] = 0.01f; p[0] = 10.02f;
    FlWheelBrakes(&m, &d, p, v, a); /* it stands and crept 2 cm */
    assert(m.flSpot[0] == 10 && fabsf(a[0] + 0.5f) < 1e-3f && a[1] == 0);
    p[0] = 12; a[0] = 0;
    FlWheelBrakes(&m, &d, p, v, a);
    assert(fabsf(a[0] + 4.0f) < 1e-3f); /* no harder than its brake */
    m.holding = 0; a[0] = 1;
    FlWheelBrakes(&m, &d, p, v, a); /* driven: free, and its spot goes with it */
    assert(a[0] == 1 && m.flSpot[0] == 12);
}

/* A landed helicopter stops from any speed with its lever left open, and stays; with its collective up it flies. */
static void MoversLandedFixture(void)
{
    MvUnit m = {0};
    MvDef def = {0};
    def.def.mode = HF_MOVE_HELI;
    def.def.speed = 40; def.def.acceleration = 5.5f; def.def.brake = 4; def.def.turn_rate = 90; def.def.turn_rate_top = 90;
    def.def.hover.height_min = 0.3f;
    m.height = 0.3f; m.targetHeight = -2;
    m.throttle = m.strafe = m.steer = 1;
    const float fl[2] = {0, 1}, v[3] = {0, 12, 0}, still[3] = {0, 0, 0};
    float a[4], yawRate = 9;
    FlHeliPush(&m, &def, fl, v, 0.02f, a, &yawRate);
    assert(fabsf(a[0]) < 1e-4f && fabsf(a[1] + 4) < 1e-4f && yawRate == 0 && m.holding); /* 4 m/s2 of brake, no thrust, no turn */
    FlHeliPush(&m, &def, fl, still, 0.02f, a, &yawRate);
    assert(a[0] == 0 && a[1] == 0);
    m.targetHeight = 0.5f; /* the collective comes up: the lever counts again */
    FlHeliPush(&m, &def, fl, still, 0.02f, a, &yawRate);
    assert(a[1] > 5 && yawRate > 1 && !m.holding);
}

/* A Pelican's cargo is carried until its record lets go of it; a hellpod's never is (it keeps the record once it is down,
 * run 365b); records past the count and a missing manager say nothing. */
static void MoversCargoFixture(void)
{
    static uint8_t records[3 * 0x40], manager[0x48], shuttles[0x48], pelican[0x10], pod[0x10];
    static uint32_t slots[4 * 2] = {~0u, 0, ~0u, 0, ~0u, 0, ~0u, 0}; /* the shuttles' map: entity, index */
    const uint32_t count = 2, tank = 598, mine = 942, none = 0x7FFFFFFFu, map[3] = {4, ~0u, 1}, carriers[2] = {940, 597};
    const uint8_t *at = records, *owners[3] = {pod, pelican, pelican};
    const void *list = owners, *table = slots;
    const uintptr_t m = (uintptr_t)manager, sh = (uintptr_t)shuttles;
    memcpy(manager + 8, &count, 4); memcpy(manager + 0x38, &list, 8); memcpy(manager + 0x40, &at, 8);
    memcpy(pod + 8, &carriers[0], 4); memcpy(pelican + 8, &carriers[1], 4);
    memcpy(shuttles + 0x30, &table, 8); memcpy(shuttles + 0x38, map, 12);
    slots[(597 & 3) * 2] = 597;
    memcpy(records + 8, &mine, 4);
    memcpy(records + 0x40 + 8, &tank, 4);
    assert(MvCargoOf(m, sh, tank) && !MvCargoOf(m, sh, tank + 1) && !MvCargoOf(0, sh, tank) && !MvCargoOf(m, 0, tank));
    assert(!MvCargoOf(m, sh, mine));
    memcpy(records + 0x40 + 8, &none, 4);
    memcpy(records + 0x80 + 8, &tank, 4); /* a freed record */
    assert(!MvCargoOf(m, sh, tank));
}

/* SDK 87: an impact is what the pushes don't explain, also when the engine applies a push one update late. */
/* The impact of a landing on springs: a sink of `sink` m/s stopped in 0.12 s and thrown back at a third, at `rate` updates a second. */
static float CrashLanding(float sink, float rate)
{
    MvCrash c = {.v = {0, 30, -sink}};
    float most = 0;
    for (float t = 0; t < 0.4f; t += 1 / rate)
    {
        const float turn = 1.5708f * t / 0.12f, back = turn < 1.5708f ? 1 : 1.0f / 3;
        const float v[3] = {0, 30, turn < 3.1416f ? -sink * back * cosf(turn) : sink / 3};
        if (CrSum(&c, 1000, 4, v, 1 / rate)) most = fmaxf(most, sqrtf(CrDot(c.hit, c.hit)));
    }
    return most;
}

static void MoversCrashFixture(void)
{
    const float landing = CrashLanding(8, 240);
    assert(landing > 5 && landing < 8 && CrashLanding(2.6f, 240) == 0 && CrashLanding(2.6f, 30) == 0);
    for (float rate = 30; rate < 500; rate += 30) assert(fabsf(CrashLanding(8, rate) - landing) < 0.1f * landing); /* the same on every PC */
    const HfMoverCrashDef d = {.size = sizeof d, .safe_speed = 4, .wreck_speed = 16};
    assert(CrShare(&d, 4) == 0 && CrShare(&d, 16) == 1 && CrShare(&d, 60) == 1);
    assert(fabsf(CrShare(&d, 10) - 84.0f / 240.0f) < 1e-4f);
    MvCrash c = {.v = {0, 60, 0}};
    const float dt = 1.0f / 60;
    float v[3] = {0, 60, 0};
    for (int i = 0; i < 60; i++) /* a 9 g pull, each push felt an update late */
    {
        const float late = c.push[2] / 1000;
        memset(c.push, 0, sizeof c.push);
        c.push[2] = 88.3f * dt * 1000;
        v[2] += late;
        assert(!CrSum(&c, 1000, 4, v, dt));
    }
    memset(&c, 0, sizeof c);
    c.v[1] = 20;
    const float half[3] = {0, 9, 0}, still[3] = {0, 0, 0};
    assert(CrSum(&c, 1000, 4, half, dt) && CrSum(&c, 1000, 4, still, dt)); /* a wall, over two updates */
    assert(fabsf(c.hit[1] + 20) < 1e-3f && c.window > 0);
    memset(&c, 0, sizeof c);
    c.v[1] = 1;
    const float shoved[3] = {0, 9, 0};
    assert(!CrSum(&c, 1000, 4, shoved, dt)); /* pushed along, not stopped */
}

static void MoversZoneEffectFixture(void)
{
    KitZone slow = {.def = {.effect = HF_ZONE_SLOW, .slow = 0.4f}}, fire = {.def = {.effect = HF_ZONE_FIRE, .burn = 50}},
        gun = {.def = {.effect = HF_ZONE_GUN_OUT, .guns = 2}}, plain = {.def = {.effect = HF_ZONE_PLAIN, .sink = 5}};
    MvUnit* m = calloc(1, sizeof *m);
    assert(m != NULL);
    ZnBreak(m, &slow); ZnBreak(m, &slow); ZnBreak(m, &fire); ZnBreak(m, &gun); ZnBreak(m, &plain);
    assert(fabsf(m->znSlow - 0.64f) < 1e-4f && m->znBurn == 50 && m->znGunsOut == 2 && m->znSink == 0);
    gun.def.guns = 0;
    ZnBreak(m, &gun);
    assert(m->znGunsOut == ~0u);
    free(m);
    assert(HF_DAMAGE_ZONE_DEF_SIZE_86 == 72 && HF_FIXED_GUN_DEF_SIZE_86 % 8 == 0); /* an SDK 86 mod's sizeof: no padding before the new fields */
}

static void MoversLockFixture(void)
{
    HfGunLock d = {.range = 0, .cone = 99};
    assert(LkRefusal(&d) == NULL && d.cone == 0); /* no range, no lock */
    d.range = 300;
    assert(LkRefusal(&d) == NULL && d.cone == 10 && d.time == 1.5f);
    d.targets = 3;
    assert(LkRefusal(&d) != NULL);
    float view[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, 0, 0, 1};
    const float ahead[3] = {5, 100, 0}, side[3] = {105, 100, 0}, behind[3] = {5, -10, 0};
    assert(LkOff(view, ahead) < 0.1f && fabsf(LkOff(view, side) - 45) < 0.1f && LkOff(view, behind) > 179);
}

/* SDK 86, a plane's sled and nozzles: what add_mover takes, and the defaults it fills. */
static void MoversJetRefusalFixture(void)
{
    HfMoverDef in = {.size = sizeof(HfMoverDef), .mode = HF_MOVE_PLANE, .entity = 0x1234};
    MvConf d;
    in.drive.speed = 200; in.plane.stall_speed = 30; in.plane.bank_max = 82;
    in.plane.launch.accel = 27;
    assert(MvRefusal(&in, &d) == NULL);
    assert(d.launch.time == 3.0f && d.launch.pitch == 20.0f && d.launch.height == d.hover.height_min && !JtVtol(&d));
    in.plane.vtol.thrust = 1.13f;
    assert(MvRefusal(&in, &d) != NULL); /* a sled or nozzles, not both */
    in.plane.launch.accel = 0;
    assert(MvRefusal(&in, &d) == NULL && JtVtol(&d));
    assert(d.vtol.thrust_dry == d.vtol.thrust && d.vtol.nozzle_max == 98.5f && d.vtol.brake > 1.5f && d.vtol.brake < 1.8f);
    in.plane.vtol.nozzle_max = 130;
    assert(MvRefusal(&in, &d) != NULL);
    in.plane.vtol.nozzle_max = 0;
    in.drive.speed = 201;
    assert(MvRefusal(&in, &d) != NULL);
}

/* A plane's wings carry its weight first, then share what is left between the pull and the turn. */
static void MoversLoadFixture(void)
{
    MvConf d = {.pull_up = 7};
    MvUnit* m = calloc(1, sizeof *m);
    assert(m != NULL);
    assert(fabsf(FlLoad(m, &d, 1, 1, 40, 2) - 1) < 1e-3f && fabsf(m->jet.turn - 2) < 1e-3f); /* room for both */
    const float n = FlLoad(m, &d, 7, 1, 40, 7), t = m->jet.turn;
    assert(fabsf(sqrtf(n * n + t * t) - 7) < 0.01f && n > 1 && t > 1);
    assert(fabsf(FlLoad(m, &d, 1, 1, 40, 11) - 1) < 1e-3f && fabsf(m->jet.turn - sqrtf(48)) < 0.01f); /* level at 7 g */
    FlLoad(m, &d, 1, 1, 1, 5); /* at a stall: its weight, and a shallow turn */
    assert(m->jet.turn > 0.4f && m->jet.turn < 0.6f);
    assert(fabsf(FlLoad(m, &d, 0.5f, 1, 0.5f, 0) - 0.5f) < 1e-3f && m->jet.turn == 0); /* it sinks, it isn't lifted */
    free(m);
}

/* Its nozzles start down, turn at their rate, and give a hover's controls only slow and down. */
static void MoversNozzleFixture(void)
{
    MvConf d = {.mode = HF_MOVE_PLANE, .stall_speed = 30, .auto_land_s = 3, .vtol = {.thrust = 1.1f, .nozzle_rate = 90, .nozzle_max = 98.5f, .brake_time = 2}};
    MvUnit* m = calloc(1, sizeof *m);
    assert(m != NULL);
    JtNozzles(m, &d, 0, 0.1f);
    assert(m->jet.nozzle == 90 && m->jet.hover == 1);
    m->jet.want = 0;
    JtNozzles(m, &d, 0, 0.5f);
    assert(fabsf(m->jet.nozzle - 45) < 0.01f && fabsf(m->jet.hover - 0.5f) < 0.01f);
    JtNozzles(m, &d, 30, 0.1f);
    assert(m->jet.hover == 0);
    m->flIdle = 4; /* nobody has flown it: they swing down */
    JtNozzles(m, &d, 0, 1);
    assert(m->jet.nozzle == 90);
    m->flIdle = 0;
    m->jet.want = 98.5f;
    for (int i = 0; i < 40; i++) JtNozzles(m, &d, 50, 0.1f);
    assert(m->jet.nozzle == 90); /* braked for brake_time, then back */
    free(m);
}

/* A plane its pilot left coasts only with auto_land_s negative and off the ground, on its last bank and trim. */
static void MoversEmptyFixture(void)
{
    MvConf d = {.mode = HF_MOVE_PLANE, .auto_land_s = -1};
    MvUnit* m = calloc(1, sizeof *m);
    assert(m != NULL);
    m->driver = HF_DRIVER_SEAT; m->steer = 0.5f;
    assert(!JtCoasts(m, &d, 0));
    JtTrim(m, 100, 1);
    m->driver = HF_DRIVER_NONE; m->steer = 0;
    assert(!JtCoasts(m, &d, 1) && m->steer == 0);
    assert(JtCoasts(m, &d, 0) && m->steer == 0.5f);
    assert(fabsf(m->jet.trim * 50 * 50 - 0.25f) < 1e-4f); /* half the speed, a quarter of the lift */
    d.auto_land_s = 3;
    assert(!JtCoasts(m, &d, 0));
    /* the seat's last input doesn't fly on one that coasts, but does on its rail, and on any other */
    d.mouse_steer = 1;
    assert(!JtLeft(m, &d));
    d.auto_land_s = -1;
    assert(JtLeft(m, &d));
    m->seatLocal = 1;
    assert(!JtLeft(m, &d));
    m->seatAge = 0.3;
    assert(JtLeft(m, &d));
    m->jet.launch = HF_LAUNCH_RAIL;
    assert(!JtLeft(m, &d));
    /* a copy keeps the trim of the path it flies: 1 g level at its speed */
    m->speed = 100; m->vz = 0;
    JtCopy(m, &d, 0.1f);
    assert(fabsf(m->jet.trim * 100 * 100 - 1) < 1e-4f);
    m->speed = m->vz = 0;
    JtCopy(m, &d, 0.1f);
    assert(m->jet.trim == 0);
    free(m);
}

/* A launch rail (movers_jet.c JtLaunch) with nothing to hit and no mission's map: it looks all round, stays as it stands,
 * rises, and only then takes the pilot's throttle. */
static void MoversRailFixture(void)
{
    const float dt = 1 / 60.0f, up = 20 * MV_DEG;
    MvDef* def = calloc(1, sizeof *def);
    MvUnit* m = calloc(1, sizeof *m);
    assert(def != NULL && m != NULL);
    def->def = (MvConf){.mode = HF_MOVE_PLANE, .launch = {27, 3, 20, 1.8f}, .hover = {.height_min = 0.5f}};
    float w[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0.5f, 1}, a[4], rate, n[3];
    m->driver = HF_DRIVER_SEAT; m->throttle = 1; m->height = 0.5f;
    for (uint32_t i = 0; i < JT_LOOK_WAYS; i++) assert(JtLaunch(m, def, w, dt, a, &rate, n) && m->jet.launch == HF_LAUNCH_NONE);
    assert(m->jet.turnBy == 0 && m->jet.clear == JT_LOOK_M);
    assert(JtLaunch(m, def, w, dt, a, &rate, n) && m->jet.launch == HF_LAUNCH_RAIL && a[2] > MV_G);
    w[5] = w[10] = cosf(up); w[6] = sinf(up); w[9] = -sinf(up);
    assert(JtLaunch(m, def, w, dt, a, &rate, n) && m->jet.launch == HF_LAUNCH_RAIL); /* nose up, still low */
    w[14] = m->height = 1.8f;
    assert(JtLaunch(m, def, w, dt, a, &rate, n) && m->jet.launch == HF_LAUNCH_BURN);
    /* one another machine had on its rail stays there: this machine neither lowers nor turns it */
    memset(&m->jet, 0, sizeof m->jet);
    m->throttle = 0; m->yaw = 1;
    assert(JtLaunch(m, def, w, dt, a, &rate, n) && m->jet.launch == HF_LAUNCH_RAIL && m->jet.looked == 0 && rate == 0);
    /* it turns the way it found, no faster than its rate; one that can't turn is let go after its time, as it stands */
    m->jet = (MvJet){.looked = JT_LOOK_WAYS, .railYaw = 1, .turnBy = 1.5f, .turnLeft = 1.5f / JT_TURN_RATE + JT_TURN_LATE};
    float waited = 0;
    while (JtTurn(m, def, dt, &rate)) { assert(rate == JT_TURN_RATE); waited += dt; assert(waited < 6); }
    assert(waited > 5 && m->jet.railYaw == 1);
    m->jet.railYaw = 1; m->jet.turnLeft = 1; m->yaw = 2.496f;
    assert(!JtTurn(m, def, dt, &rate) && m->jet.railYaw == 2.5f);
    free(m);
    free(def);
}

/* Out of a jet at `speed` along x and `climb` m/s up, under the game's gravity: the time down from `height`, the
 * fastest fall after the first second, and the speed it lands with. */
static void MoversFall(const float start[3], float height, float dt, float* time, float* fastest, float* landing)
{
    HfMoverEject d;
    assert(EjRefusal(NULL, &d) == NULL);
    HfEjectState s = {sizeof s, HF_EJECT_RISING, 0, 0, {0, 0, 0}};
    float v[3] = {start[0], start[1], start[2]};
    for (*fastest = 0; height > 0 && s.time < 200; )
    {
        v[2] -= 9.82f * dt;
        EjDrag(&s, &d, v, dt);
        height += v[2] * dt;
        if (s.time > 1) *fastest = fmaxf(*fastest, -v[2]);
    }
    assert(s.phase == HF_EJECT_CHUTE && s.open == 1);
    *time = s.time; *landing = -v[2];
}

static void MoversEjectFixture(void)
{
    HfMoverEject in = {sizeof in, 0, 0, 0}, d;
    assert(EjRefusal(&in, &d) == NULL && d.up_speed == 15 && d.fall_speed == 6 && d.chute_delay == 1);
    in.fall_speed = 12; /* the game would knock the Helldiver down */
    assert(EjRefusal(&in, &d) != NULL);
    in = (HfMoverEject){4, 0, 0, 0};
    assert(EjRefusal(&in, &d) != NULL);
    for (int rate = 30; rate <= 144; rate += 57)
    {
        float time, fastest, landing;
        MoversFall((const float[3]){120, 0, 15}, 100, 1.0f / (float)rate, &time, &fastest, &landing);
        assert(fabsf(landing - 6) < 0.2f && fastest < 7 && time > 12 && time < 30);
        MoversFall((const float[3]){100, 0, -100}, 300, 1.0f / (float)rate, &time, &fastest, &landing); /* out of a dive */
        assert(fabsf(landing - 6) < 0.2f && fastest <= EJ_DOWN_MOST);
    }
    float w[16] = {0}, way[3];
    w[10] = -1; w[8] = 0.1f; /* on its back: still up */
    EjWay(w, way);
    assert(way[2] > 0.9f);
}

static void MoversBorderFixture(void)
{
    static uint8_t level[0x2B0], layout[0x19B018], grid[0x54], desertion[0xE8];
    const uint8_t* at[] = {level, layout, grid};
    const float size = 2048, share = 0.55f;
    const uint32_t cells = 2048;
    memcpy(desertion + 0x10, &at[0], 8); memcpy(level + 0x2A8, &at[1], 8); memcpy(layout + 0x19B010, &at[2], 8);
    memcpy(level + 0x1E0, &size, 4); memcpy(grid + 0x2C, &cells, 4); memcpy(grid + 0x50, &share, 4);
    BrMap map;
    assert(BrMapOf(desertion, &map) && map.middle == 0 && map.half == 1024 && fabsf(map.radius - 563.2f) < 0.1f);
    level[0] = 1; /* the ship still brings the squad down: the game checks nothing */
    assert(!BrMapOf(desertion, &map));
    const BrRow ride = {NULL, 1, 30, 24};
    const float inside[3] = {500, 0, 50}, outside[3] = {600, 0, 50}, edge[3] = {600, 1005, 50};
    HfBorderState s = {0};
    assert(!BrStep(&s, &map, inside, &ride, 1) && s.status == HF_BORDER_INSIDE && s.distance > 63 && s.edge_distance == 524);
    assert(!BrStep(&s, &map, outside, NULL, 1) && s.status == HF_BORDER_OUTSIDE); /* on foot: the game's own */
    assert(BrStep(&s, &map, outside, &ride, 1) && g_br.left == 30 && s.distance < -36);
    assert(BrStep(&s, &map, outside, NULL, 10) && g_br.left == 20); /* ejected: it keeps the time it had */
    assert(!BrStep(&s, &map, outside, &ride, 21) && !BrStep(&s, &map, outside, &ride, 1)); /* and spent is spent */
    assert(!BrStep(&s, &map, inside, &ride, 1) && BrStep(&s, &map, outside, &ride, 1) && g_br.left == 30);
    assert(!BrStep(&s, &map, edge, &ride, 1) && s.edge_distance < 24);
    memset(&g_br, 0, sizeof g_br);
}

/* Seats a mod closes and opens again: the bit comes back once nobody can be in that seat. */
static void MoversSeatsReopenFixture(void)
{
    MvUnit m = {0};
    assert(SeatsMaskFor(&m, 0xF, 0x4, 0) == 0xB);           /* four seats, the third closed */
    assert(SeatsMaskFor(&m, 0xA, 0x4, 0) == 0xA);           /* the driver got in */
    assert(SeatsMaskFor(&m, 0xA, 0, 2) == 0xA);             /* opened with a second rider, who can only be in it */
    assert(SeatsMaskFor(&m, 0xA, 0, -1) == 0xA);            /* or when the riders don't read */
    assert(SeatsMaskFor(&m, 0xA, 0, 1) == 0xE && m.seatsShut == 0);
    assert(SeatsMaskFor(&m, 0xE, 0, 1) == 0xE);
    memset(&m, 0, sizeof m);
    assert(SeatsMaskFor(&m, 0xF, 0, 0) == 0xF && m.seatsSeen == 0xF); /* new and empty, none closed (SeatsClose's first read) */
    assert(SeatsMaskFor(&m, 0xE, 0x4, 0) == 0xA);           /* the driver is in before the seat is closed */
    assert(SeatsMaskFor(&m, 0xA, 0, 1) == 0xE);             /* and is no reason to keep it shut */
}

/* A turret of a mod that shut its sight (aimed by the player), then gives it to the AI without a range. */
static void TurretSightBackFixture(void)
{
    static HfMod mod, other;
    const SdkComponent* c = SdkComponentNamed("SensorEye");
    const SdkField* f = SdkFieldNamed(c, "range");
    const int saved = g_editCount;
    const float own = 60, game = 75, shut = 0;
    assert(c && f && TrRangeBefore(&mod, 0x77, "range") == 0);
    assert(EditRoom());
    g_edits[g_editCount] = (FieldEdit){.mod = &mod, .kind = EDIT_SET, .entity = 0x77, .component = c, .field = f, .hasBefore = 1};
    memcpy(g_edits[g_editCount].value, &shut, 4), memcpy(g_edits[g_editCount++].before, &game, 4);
    assert(TrRangeBefore(&mod, 0x77, "range") == 75 && TrRangeBefore(&other, 0x77, "range") == 0 && TrRangeBefore(&mod, 0x77, "side_range") == 0);
    g_edits[saved + 1] = g_edits[saved], g_editCount++;
    memcpy(g_edits[saved].value, &own, 4), memcpy(g_edits[saved + 1].before, &own, 4);
    assert(TrRangeBefore(&mod, 0x77, "range") == 60);
    g_editCount = saved;
}

/* A rider switching seats is on the new seat's joint (+0x14 = +0x18) before the game calls them seated (+0x18 = -1): the
 * camera follows from there on, the guns wait. One getting off or waiting for the host's answer is told apart. */
static void MoversSettlingFixture(void)
{
    static uint32_t slots[2], records[0x10];
    static struct { uint8_t head[0x20]; uint32_t* slots; uint32_t capacity, empty, multiplier, pad; uint8_t gap[0x10]; uint32_t* records; } seaters;
    static void* global;
    const uintptr_t game = (uintptr_t)&global - KIT_SEATERS;
    const int reviewed = g_kitSeaters;
    uint32_t node = 9;
    assert(offsetof(__typeof__(seaters), capacity) == 0x28 && offsetof(__typeof__(seaters), records) == 0x48);
    g_kitSeaters = 1; global = &seaters;
    seaters.slots = slots; seaters.capacity = 1; seaters.empty = 0xFFFFFFFFu; seaters.multiplier = 1; seaters.records = records;
    slots[0] = 77; slots[1] = 0; records[0] = 5;
    records[5] = 1; records[6] = 0xFFFFFFFFu; /* in seat 1 */
    assert(KitSeatAt(game, 77, 0, &node) == 5 && node == 1 && KitSeatAt(game, 77, 1, &node) == 5 && node == 1);
    records[6] = 2; /* told to go to seat 2, still on seat 1 */
    assert(KitSeatAt(game, 77, 0, &node) == 0 && KitSeatAt(game, 77, 1, &node) == 0);
    records[5] = 2; /* on seat 2, sitting down */
    assert(KitSeated(game, 77, &node) == 0 && KitSeatAt(game, 77, 1, &node) == 5 && node == 2);
    assert(KitSeatAt(game, 78, 1, &node) == 0); /* nobody of that name */
    g_kitSeaters = reviewed;
}

/* A Helldiver who stands on the vehicle is as near to the seat as one who sits in it: only the second one has it. */
static void MoversStandingOnSeatFixture(void)
{
    const float w[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 30, 1};
    const float onTop[3] = {10, 20.5f, 31.8f}, away[3] = {10, 23, 31};
    HfFixedGunDef d = {sizeof d};
    d.seat[1] = 0.5f; d.seat[2] = 0.8f;
    d.fallback_count = 1; d.fallback_seats[0][1] = 0.5f; d.fallback_seats[0][2] = 1.7f;
    assert(KitNearestSeat(&d, w, onTop) == 2 && KitNearestSeat(&d, w, away) == 0);
    assert(!KitNearCounts(1, 0) && KitNearCounts(1, 1) && KitNearCounts(1, 3)); /* records read: only from a seat */
    assert(KitNearCounts(-1, 0)); /* not the reviewed code: near counts, as before */
}

static void MoversSeatArcFixture(void)
{
    const float w[16] = {0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 50, 60, 70, 1}; /* its nose along the world's x */
    const float ahead[3] = {1, 0, 0}, left[3] = {0, 1, 0}, down[3] = {0, 0.7071f, -0.7071f};
    float yaw, pitch;
    SaAngles(w, ahead, &yaw, &pitch);
    assert(fabsf(yaw) < 0.01f && fabsf(pitch) < 0.01f);
    SaAngles(w, left, &yaw, &pitch);
    assert(fabsf(yaw + 90) < 0.01f);
    SaAngles(w, down, &yaw, &pitch);
    assert(fabsf(yaw + 90) < 0.01f && fabsf(pitch + 45) < 0.01f);
    HfSeatArc door = {sizeof door, 2, -90, 70, -40, 20};
    assert(!SaOutside(&door, -90, 0, 0) && !SaOutside(&door, -21, 0, 0) && SaOutside(&door, -19, 0, 0) && SaOutside(&door, 90, 0, 0));
    assert(!SaOutside(&door, -159, 0, 0) && SaOutside(&door, 179, 0, 0) && SaOutside(&door, -90, 21, 0) && SaOutside(&door, -90, -41, 0));
    assert(SaOutside(&door, -20.5f, 0, 1) && !SaOutside(&door, -22, 0, 1)); /* stopped at the edge: free again 1 degree in */
    HfSeatArc tail = {sizeof tail, 3, 180, 30, -90, 90};
    assert(!SaOutside(&tail, -170, -89, 0) && !SaOutside(&tail, 170, 89, 0) && SaOutside(&tail, 0, 0, 0));
    HfSeatArc all = {sizeof all, 1, 0, 180, -90, 45};
    assert(!SaOutside(&all, 180, 0, 1) && SaOutside(&all, 0, 50, 0));
    door.yaw = 1; assert(SaRefusal(NULL, 1, &door) != NULL);
    door.yaw = 70; door.seat = 22; assert(SaRefusal(NULL, 1, &door) != NULL);
    door.seat = 2; door.pitch_max = -40; assert(SaRefusal(NULL, 1, &door) != NULL);
    assert(SaRefusal(NULL, 1, NULL) != NULL);
}

#include "fly_in_test.c"
#include "sling_test.c"
#include "deck_test.c"
#include "catapult_test.c"
#include "struts_test.c"
#include "drop_test.c"

/* SDK 94: what a long hull climbs for, and how fast */
static void MoversSpanFixture(void)
{
    HfMoverDef in = {.size = sizeof(HfMoverDef), .mode = HF_MOVE_HOVER, .entity = 0x1234, .body.mass = 9700, .ground.reach = 4.2f, .hover.height = 0.95f, .hover.half_width = 5};
    MvConf d;
    assert(MvRefusal(&in, &d) != NULL); /* wider than long */
    in.hover.half_width = 1.8f; assert(MvRefusal(&in, &d) == NULL && d.half_width == 1.8f);
    static MvUnit unit;
    memset(&unit, 0, sizeof unit);
    unit.targetHeight = 0.95f;
    const float p[3] = {0, 0, 0.95f};
    HvPath h = {&unit, &d, p, 0, 1, 2, 5, -1e9f, 0, 0, 0};
    HvSpan(&h); assert(fabsf(h.along - 4.2f) < 0.01f && fabsf(h.side - 1.8f) < 0.01f);
    HvPlanVz(&h, 3, 0, 4); assert(h.best < -1e8f);                              /* a rock 3 m to its side */
    unit.height = 0.95f;
    HvPlanVz(&h, 1, 0, 4); assert(fabsf(h.best - sqrtf(1.2f * 5 * 4.05f)) < 0.01f); /* under it: it can stop at the top */
    /* 0.5 s ahead at 2 m/s: a bank may take half its speed more, a step it rides over not */
    h.best = -1e9f; HvPlanVz(&h, 0, 4.3f, 2); assert(fabsf(h.best - (sqrtf(1.2f * 5 * 2.05f) + 1)) < 0.01f);
    h.best = -1e9f; HvPlanVz(&h, 0, 4.3f, 0.5f); assert(fabsf(h.best - sqrtf(1.2f * 5 * 0.55f)) < 0.01f);
    assert(!HvWalled(&unit, &d, p, 0, 5, 0.4f)); /* no higher than step_up: no rays */
    /* high over the ground its cushion doesn't level it (run 162), and its fans carry it while it pulls itself off a rock */
    const float still[3] = {0, 0, 0}, rising[3] = {0, 0, 2};
    unit.height = d.hover.height + 0.1f; assert(HvLevels(&unit, &d) == 1);
    unit.height = d.hover.height + 0.6f; assert(HvLevels(&unit, &d) == 0);
    assert(fabsf(HvLeast(&unit, &d, 2, still) + 0.55f * MV_G) < 0.01f && fabsf(HvLeast(&unit, &d, 2, rising) + 0.95f * MV_G) < 0.01f);
    unit.throttle = -1; assert(fabsf(HvLeast(&unit, &d, 2, still) + 0.15f * MV_G) < 0.01f); unit.throttle = 0;
    d.half_width = 0; assert(HvLevels(&unit, &d) == 1 && fabsf(HvLeast(&unit, &d, 2, still) + 0.15f * MV_G) < 0.01f); d.half_width = 1.8f;
    unit.yaw = 1.5707963f; HvSpan(&h); assert(fabsf(h.along - 1.8f) < 0.01f && fabsf(h.side - 4.2f) < 0.01f); /* sideways */
    d.half_width = 0; HvSpan(&h); assert(h.along == 4.2f && h.side == 4.2f);
}

/* SDK 92: with its fan off a skirted hover sinks to its rest height and friction stops it on a slope or at speed; with a
 * driver, or without rest_height, nothing changes. */
static void MoversSkirtFixture(void)
{
    HfMoverDef in = {.size = sizeof(HfMoverDef), .mode = HF_MOVE_HOVER, .entity = 0x1234, .body.mass = 9700, .drive.brake = 2, .hover.height = 0.95f};
    MvConf d;
    assert(MvRefusal(&in, &d) == NULL && d.rest_height == 0 && RsLowest(&d) == 0.95f);
    static MvUnit unit;
    MvUnit* m = &unit;
    memset(m, 0, sizeof *m);
    m->engaged = 1; m->targetHeight = 0.95f; m->empty = 1;
    const float v[3] = {7, 0, 0}, dt = 1.0f / 60;
    float a[2] = {1, 0};
    RsFan(m, &d, 0.95f, dt);
    RsSkid(m, &d, v, 1, 0.95f, dt, a);
    assert(m->down == 0 && HvWant(m, &d) == 0.95f && a[0] == 1);

    in.hover.rest_height = 1.0f; assert(MvRefusal(&in, &d) != NULL);
    in.hover.rest_height = 0.01f; assert(MvRefusal(&in, &d) != NULL);
    in.hover.rest_height = 0.02f; assert(MvRefusal(&in, &d) == NULL && RsLowest(&d) == 0.02f); /* skids: its root is their bottom */
    in.hover.rest_height = 0.42f; in.hover.rest_friction = 3; assert(MvRefusal(&in, &d) != NULL);
    in.hover.rest_friction = 0; assert(MvRefusal(&in, &d) == NULL && d.rest_friction == 0.6f && RsLowest(&d) == 0.42f);

    /* left at speed: the propellers brake it first, then the skirt, no more than to a stop */
    RsSkid(m, &d, v, 1, 0.95f, dt, a);
    assert(fabsf(a[0] - (1 - 2)) < 0.01f);
    for (int i = 0; i < 130; i++) RsFan(m, &d, 0.95f, dt);
    assert(m->down == 1 && fabsf(HvWant(m, &d) - 0.42f) < 0.001f);
    a[0] = 1; RsSkid(m, &d, v, 1, 0.42f, dt, a);
    assert(fabsf(a[0] - (1 - 0.6f * MV_G)) < 0.01f);
    a[0] = 1; RsSkid(m, &d, v, 1, 0.42f + RS_NEAR + 2 * RS_TOUCH, dt, a); /* in the air: no friction */
    assert(fabsf(a[0] - (1 - 2)) < 0.01f);
    const float still[3] = {0, 0, 0};
    a[0] = MV_G * 0.5f; RsSkid(m, &d, still, 0.87f, 0.42f, dt, a); /* a 30 degree slope */
    assert(fabsf(a[0]) < 0.01f);

    /* its driver is back: up again; over water the fan runs on */
    m->empty = 0;
    for (int i = 0; i < 130; i++) RsFan(m, &d, 0.42f, dt);
    assert(m->down == 0 && HvWant(m, &d) == 0.95f);
    m->empty = 1; m->waterDepth = 3; RsFan(m, &d, 0.95f, dt); assert(m->down == 0);
    m->waterDepth = 0;

    /* taken over from another machine while it rests; a height set to the rest height counts as down, a torn skirt's not */
    m->downRead = 0; RsFan(m, &d, 0.42f, dt); assert(m->down == 1);
    m->targetHeight = 0.42f; RsLift(m, &d, dt); assert(m->targetHeight == 0.42f);
    m->empty = 0;
    for (int i = 0; i < 130; i++) RsFan(m, &d, 0.42f, dt);
    assert(m->down == 1);
    m->targetHeight = 0.6f;
    for (int i = 0; i < 130; i++) RsFan(m, &d, 0.6f, dt);
    assert(m->down == 0 && HvWant(m, &d) == 0.6f);

    /* its rays down: from HV_SKIP over its root in flight, higher set down, or standing before it is held */
    const MvDef was = g_mvDefs[0];
    m->def = 1; g_mvDefs[0].def = d;
    assert(HvEye(m) == HV_SKIP);
    m->down = 1; assert(HvEye(m) == HV_SKIP + HV_REST);
    m->engaged = 0; assert(HvEye(m) == HV_SKIP + HV_DIP);
    g_mvDefs[0].def.rest_height = 0; assert(HvEye(m) == HV_SKIP);
    g_mvDefs[0] = was;
}

/* HvAttitude in long updates: a stiff craft's righting must settle, not flip it, and 60 FPS stays as it was. */
static float g_rightSpin[3];
static void RightAngular(uint32_t body, const float* t) { (void)body; for (int k = 0; k < 3; k++) g_rightSpin[k] = t[k]; }
static void MoversRightingFixture(void)
{
    MvConf d = {0};
    d.hover.stiffness = 3; d.hover.damping = 0.9f; d.hover.mass = 1; d.tilt_limit = 20;
    for (int k = 0; k < 3; k++) d.unit_inertia[k] = 1;
    const float n[3] = {0, 0, 1};
    const HvAngularFn was = g_hvAngular;
    g_hvAngular = RightAngular;
    for (int fps = 20; fps <= 60; fps += 5)
    {
        MvUnit unit;
        memset(&unit, 0, sizeof unit);
        const float dt = 1.0f / fps;
        float roll = 0.1f, spin = 0; /* about its forward axis (world y) */
        for (int i = 0; i < 4 * fps; i++)
        {
            const float c = cosf(roll), s = sinf(roll), w[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1}, om[3] = {0, spin, 0};
            HvAttitude(&unit, &d, w, om, n, 0, dt);
            if (fps == 60 && i == 0) assert(fabsf(g_rightSpin[1] + s * (MV_TAU * 3) * (MV_TAU * 3) * dt) < 1e-3f);
            spin += g_rightSpin[1]; roll += spin * dt;
            assert(fabsf(roll) < 0.35f);
        }
        assert(fabsf(roll) < 0.001f && fabsf(spin) < 0.01f);
    }
    g_hvAngular = was;
}

/* A walker standing on a slope is drawn back to its spot, never faster than RS_STILL, and lets go of it to drive or when shoved. */
static void MoversParkedFixture(void)
{
    const float still[3] = {0.02f, 0, 0}, shoved[3] = {1.5f, 0, 0};
    float back[2];
    MvUnit m = {0};
    m.pos[0] = 10; m.pos[1] = 20;
    RsParked(&m, still, back);
    assert(m.flSpot[0] == 10 && m.flSpot[1] == 20 && back[0] == 0 && back[1] == 0);
    m.pos[0] = 10.05f;
    RsParked(&m, still, back);
    assert(m.flSpot[0] == 10 && fabsf(back[0] + 0.1f) < 1e-3f && back[1] == 0);
    m.pos[0] = 14; m.pos[1] = 23;
    RsParked(&m, still, back);
    assert(fabsf(back[0] + 0.8f * RS_STILL) < 1e-3f && fabsf(back[1] + 0.6f * RS_STILL) < 1e-3f);
    RsParked(&m, shoved, back);
    assert(m.flSpot[0] == 14 && back[0] == 0 && back[1] == 0);
    m.pos[0] = 15; m.speed = 0.5f;
    RsParked(&m, still, back);
    assert(m.flSpot[0] == 15 && back[0] == 0);
}

static float g_setPush[3];
static void SetPush(uint32_t body, const float push[3], const float* at) { (void)body; (void)at; memcpy(g_setPush, push, 12); }

/* entity_set_down's pose comes back at 20 to 144 updates a second, lean, height and all, with gravity left over; the first drive ends it. */
static void MoversSetDownFixture(void)
{
    const HvAngularFn turn = g_hvAngular;
    const HvImpulseFn push = g_hvImpulse;
    g_hvAngular = RightAngular; g_hvImpulse = SetPush;
    for (int fps = 20; fps <= 144; fps += 31)
    {
        MvUnit unit;
        memset(&unit, 0, sizeof unit);
        const float dt = 1.0f / fps, lean = 0.05f;
        unit.set.on = 1; unit.set.balance[2] = 10;
        for (int k = 0; k < 3; k++) unit.set.inertia[k] = 1;
        const float pose[16] = {cosf(lean), 0, -sinf(lean), 0, 0, 1, 0, 0, sinf(lean), 0, cosf(lean), 0, 5, 6, 7, 1};
        memcpy(unit.set.pose, pose, sizeof pose);
        float roll = 0, spin = 0, mass[3] = {5, 6, 17}, v[3] = {0}, root[3] = {0};
        for (int i = 0; i < 8 * fps; i++)
        {
            const float c = cosf(roll), s = sinf(roll), om[3] = {0, spin, 0};
            root[0] = mass[0] - 10 * s; root[1] = mass[1]; root[2] = mass[2] - 10 * c;
            const float w[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, root[0], root[1], root[2], 1};
            assert(RsSetDown(&unit, w, v, om, 1, dt));
            spin += g_rightSpin[1]; roll += spin * dt;
            for (int k = 0; k < 3; k++) { v[k] += g_setPush[k] - (k == 2 ? 0.1f * dt : 0); mass[k] += v[k] * dt; }
        }
        assert(fabsf(roll - lean) < 0.001f && fabsf(root[0] - 5) < 0.02f && fabsf(root[2] - 7) < 0.02f);
        const float still[3] = {0};
        unit.throttle = 1;
        assert(!RsSetDown(&unit, pose, still, still, 1, dt) && !unit.set.on);
        unit.throttle = 0;
        assert(!RsSetDown(&unit, pose, still, still, 1, dt));
    }
    g_hvAngular = turn; g_hvImpulse = push;
}

/* A tracked vehicle that stands and rocks is held in the middle of its swing, until it drives or the ground under it is gone. A walker isn't. */
static void MoversStandFixture(void)
{
    const HvAngularFn turn = g_hvAngular;
    const HvImpulseFn push = g_hvImpulse;
    g_hvAngular = RightAngular; g_hvImpulse = SetPush;
    HfMod mod = {0};
    static MvDef def;
    memset(&def, 0, sizeof def);
    def.mod = &mod; def.asked = HF_MOVE_TRACKS; def.def.unit_inertia[1] = 10;
    const float still[3] = {0}, falls[3] = {0, 0, -3}, dt = 1 / 60.0f;
    MvUnit unit;
    memset(&unit, 0, sizeof unit);
    float w[16] = {0};
    for (int i = 0; i < 5 * 60 && !unit.set.on; i++)
    {
        const float roll = 0.05f + 0.03f * sinf(MV_TAU * i * dt / 1.25f), c = cosf(roll), s = sinf(roll);
        const float now[16] = {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 500 + s, 6, 7 + c, 1};
        memcpy(w, now, sizeof w);
        assert(!RsSetDown(&unit, w, still, still, 1, dt));
        RsStand(&unit, &def, w, still, dt);
        assert(!unit.set.on || i * dt > 3.4f);
    }
    assert(unit.set.on && fabsf(asinf(unit.set.pose[8]) - 0.05f) < 0.002f && fabsf(unit.set.pose[12] - 500.05f) < 0.003f && fabsf(unit.set.pose[14] - 8) < 0.01f);
    assert(fabsf(unit.set.pose[0] - unit.set.pose[10]) < 1e-4f && unit.set.pose[5] > 0.999f && unit.set.inertia[1] == 10 && unit.set.inertia[0] == 2);
    memcpy(w, unit.set.pose, sizeof w);
    for (int i = 0; i < 600; i++) assert(RsSetDown(&unit, w, still, still, 1, dt)); /* its springs carry it */
    int i = 0;
    const float sinks[3] = {0, 0, -MV_G * dt * 2}; /* nothing does: each update it has gravity's speed again */
    while (i < 300 && RsSetDown(&unit, w, sinks, still, 1, dt)) i++;
    assert(i > 55 && i < 70 && !unit.set.on && !unit.stand.own);
    for (i = 0; i < 600; i++) RsStand(&unit, &def, w, falls, dt);
    assert(!unit.set.on);
    for (i = 0; i < 600 && !unit.set.on; i++) RsStand(&unit, &def, w, still, dt);
    assert(unit.set.on);
    unit.steer = 1;
    assert(!RsSetDown(&unit, w, still, still, 1, dt) && !unit.set.on);
    RsStand(&unit, &def, w, still, dt);
    assert(unit.stand.age == 0 && !unit.stand.own);
    unit.steer = 0; def.asked = HF_MOVE_WALK;
    for (i = 0; i < 600; i++) RsStand(&unit, &def, w, still, dt);
    assert(!unit.set.on);
    g_hvAngular = turn; g_hvImpulse = push;
}

/* The pose of a set-down: square axes whatever length its two directions have, and no pose from one direction. */
static void SetPoseFixture(void)
{
    HfSetDown how = {sizeof how, {1, 2, 3}, {0, 2, 0.2f}, {0, 0, 5}, {0}, {0}};
    float p[16];
    assert(EsSetPose(p, &how) && p[0] == 1 && p[12] == 1 && p[14] == 3 && p[15] == 1);
    assert(fabsf(p[4] * p[8] + p[5] * p[9] + p[6] * p[10]) < 1e-6f && fabsf(p[6] - 0.0995f) < 1e-3f && p[9] < 0 && p[10] > 0.99f);
    how.up[2] = 0; how.up[1] = 1; how.ahead[2] = 0;
    assert(!EsSetPose(p, &how));
}

static MvSet g_setOuter;
static uint32_t g_setSeen;

/* Stands in for the game's spawn: resource 1 spawns resource 2 from its spawn callback, then its own mover reads the marks. */
static uint32_t* SetSpawn(uint32_t* out, uint64_t resource, void* info)
{
    if (resource == 1)
    {
        assert(EsRequest(SetSpawn, 2, info, NULL) == 2);
        assert(g_mvPlacing == 1 && g_mvSetting == &g_setOuter);
    }
    else assert(g_mvPlacing == 1 && g_mvSetting == NULL);
    g_setSeen |= 1u << resource;
    *out = (uint32_t)resource;
    return out;
}

/* A spawn made inside another spawn's callback has its own marks, and the outer one keeps its own. */
static void SetNestedFixture(void)
{
    g_setSeen = 0;
    assert(EsRequest(SetSpawn, 1, NULL, &g_setOuter) == 1 && g_setSeen == 6);
    assert(g_mvPlacing == 0 && g_mvSetting == NULL);
}

/* A unit a mod set down starts once its body is there, one without a body after a landing sample's time. */
static void MoversPlacedFixture(void)
{
    const HvActorsFn actors = g_hvActors;
    const HvResolvesFn resolves = g_hvResolves;
    const HvUnitFn owner = g_hvUnit;
    const HvRecordFn record = g_hvRecord;
    const int state = g_hvState;
    g_hvActors = TestUnitActors; g_hvResolves = TestActorResolves; g_hvUnit = TestActorUnit; g_hvRecord = TestActorRecord;
    g_testActors[0] = 0x9000805Fu; g_testActors[1] = 0x80008060u; /* keyframed, static: no body to push */
    g_hvState = 1;
    MvUnit m = {0};
    m.unit = 77; m.placed = 1;
    assert(!MvPlaced(&m, 0.2f) && !MvPlaced(&m, 0.2f) && MvPlaced(&m, 0.2f) && m.sinceSolid == 0);
    g_hvState = state;
    g_hvActors = actors; g_hvResolves = resolves; g_hvUnit = owner; g_hvRecord = record;
}

/* The moved camera: a rock a fast jet is past in 0.2 s leaves it out (F-4 Shade run 222), one that stays pulls it in, a
 * slow craft's is pulled in at once, and it eases back out at VW_CAM_OUT. */
static void ViewCameraFixture(void)
{
    const float want = 16.49f, dt = 1.0f / 60.0f;
    float now = want, blocked = 0;
    for (int i = 0; i < 12; i++) { blocked += dt; now = ViewCameraStep(now, want, 0, blocked, 68, dt); assert(now == want); }
    now = ViewCameraStep(now, want, want, 0, 68, dt);
    assert(now == want);
    now = ViewCameraStep(want, want, 0, VW_CAM_PASS_S, 68, dt); /* it stays in the way */
    assert(now == 0);
    now = ViewCameraStep(now, want, want, 0, 68, dt);
    assert(fabsf(now - VW_CAM_OUT * dt) < 1e-4f);
    assert(ViewCameraStep(want, want, 3, dt, 5, dt) == 3);   /* slow: at once */
    assert(ViewCameraStep(want, want, 3, dt, -40, dt) == want); /* backwards counts as fast */
}

/* SDK 103: what breaks off starts where the leg stood, keeps its shape, falls away from the walker, lies still on the ground
 * and sinks into it when its time is up. A stump keeps its thigh and nothing under it. movers_legs_break.c. */
static void MoversBreakFixture(void)
{
    static const float kPath[3][3] = {{1.85f, 1, 4.5f}, {4.3f, 2, 7.2f}, {7.4f, 3, 0}}, kFrom[3] = {0, 0, 0}, kStill[3] = {0, 0, 0};
    for (int hip = 0; hip < 2; hip++)
    {
        const float turned = 0.6f, c = cosf(turned), n = sinf(turned);
        const float femur[16] = {c, n, 0, 0, -n, c, 0, 0, 0, 0, 1, 0, 1.85f, 1, 4.5f, 1}, tibia[16] = {1, 0, 0, 0, 0, c, n, 0, 0, -n, c, 0, 4.3f, 2, 7.2f, 1};
        const float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        LgPiece p;
        LgStands leg;
        float w[16], was[3], d[3];
        memcpy(leg.path, kPath, sizeof kPath); memcpy(leg.femur, femur, sizeof femur); memcpy(leg.tibia, tibia, sizeof tibia);
        LgBreak(&p, hip, &leg, kFrom, kStill, 0, 0.3f);
        for (int t = 0; t < 2; t++)
        {
            LgPieceAt(&p, t, root, w);
            for (int k = 0; k < 16; k++) assert(fabsf(w[k] - (t ? tibia : femur)[k]) < 1e-3f);
        }
        for (int i = 0; i < 3; i++) p.ground[i] = 0;
        float slept = 0;
        for (int f = 0; f < 900 && p.lay <= 0; f++)
        {
            memcpy(was, p.at[0], sizeof was);
            LgPieceMove(&p, 1 / 60.0f, 20, 0);
            for (int i = 0; i < 3; i++)
            {
                LgSub(p.at[(i + 1) % 3], p.at[i], d);
                assert(fabsf(LgLen(d) - p.apart[i]) < 0.1f && p.at[i][2] > -1e-3f);
            }
            LgSub(p.at[0], was, d);
            assert(LgLen(d) < 0.35f); /* no jump: under 21 m/s */
            slept = p.age;
        }
        assert(slept < 10 && p.lay > 0 && !p.gone);
        assert(p.at[0][2] < 0.5f && hypotf(p.at[0][0], p.at[0][1]) > (hip ? 2.6f : 8.0f)); /* flat, and clear of the hull */
        LgPieceAt(&p, 1, root, w);
        const float lies = w[14];
        LgPieceMove(&p, 1 / 60.0f, 20, 1); /* its walker is far off */
        LgPieceAt(&p, 1, root, w);
        assert(w[14] < lies);
        for (int f = 0; f < 60 * 20; f++) LgPieceMove(&p, 1 / 60.0f, 20, 1);
        assert(p.gone);
        LgPieceAt(&p, 1, root, w);
        assert(w[14] < -20);
        HfJointPose local;
        LgUnderParent(femur, tibia, &local);
        float rows[9], at[3], f[9];
        for (int r = 0; r < 3; r++) memcpy(f + 3 * r, femur + 4 * r, 12);
        MoversLegsCompose(f, femur + 12, &local, rows, at);
        for (int k = 0; k < 3; k++) assert(fabsf(at[k] - tibia[12 + k]) < 1e-3f && fabsf(rows[3 + k] - tibia[4 + k]) < 1e-3f);
    }
    uint32_t half = 0;
    const float shin[3] = {6, 2.6f, 3.4f}, thigh[3] = {3, 1.5f, 6};
    assert(LgFromPath(kPath, shin, &half) < 0.7f && half == HF_LEG_LOWER);
    assert(LgFromPath(kPath, thigh, &half) < 0.7f && half == HF_LEG_UPPER);
}

/* A walker whose leg broke at the knee poses its body and thigh only, the knee end a little lower; at the hip, neither. */
static void MoversStumpFixture(void)
{
    static LgDef g;
    static LgUnit s;
    HfLegsDef* d = &g.def;
    *d = (HfLegsDef){.size = sizeof *d, .entity = 9, .body = "b", .body_at = {0, 0, 4}, .leg_count = 1, .stride = 3, .speed = 5, .lift = 1.5f, .duty = 0.5f, .lost_lift = 3, .stump_sag = 10};
    HfLeg* L = &d->legs[0];
    static const float kI[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, kHip[3] = {1.85f, 0, 4.5f}, kKnee[3] = {4.3f, 0, 7.2f}, kFoot[3] = {7.4f, 0, 0};
    L->femur = "f"; L->tibia = "t";
    memcpy(L->hip, kHip, 12); memcpy(L->knee, kKnee, 12); memcpy(L->foot, kFoot, 12); memcpy(L->femur_axes, kI, 36); memcpy(L->tibia_axes, kI, 36);
    assert(LgRefusal(d, LgNode) == NULL);
    HfLegsDef bad = *d; bad.stump_sag = 90;
    assert(LgRefusal(&bad, LgNode) != NULL);
    bad.size = (uint32_t)LG_SDK102_END;
    assert(LgRefusal(&bad, LgNode) == NULL);
    LgRest(&g);
    g.femur[0] = 1; g.tibia[0] = 2;
    LgLose(&s, 0, HF_LEG_OFF_KNEE); LgLose(&s, 0, HF_LEG_OFF_HIP);
    assert(s.cut[0] == HF_LEG_OFF_KNEE && s.disabled == 1); /* the first break holds */
    s.lost[0] = 1;
    LgLeg(&s, &g, 0, 0);
    assert(s.count == 1 && s.node[0] == 1);
    const float* r = s.pose[0].axes;
    const float end = 4.5f + 2.45f * r[2] + 2.7f * r[8];
    assert(end < 7.0f && end > 6.0f); /* 10 degrees down from 7.2 m */
    LgLose(&s, 0, HF_LEG_WALKS);
    LgLose(&s, 0, HF_LEG_OFF_HIP);
    s.count = 0;
    LgLeg(&s, &g, 0, 0);
    assert(s.count == 0);
}

#include "movers_speed_test.c"
#include "movers_props_test.c"

static void MoversFixture(void)
{
    MoversSpeedFixture();
    MoversPropsFixture();
    MoversWaterFixture();
    ViewCameraFixture();
    MoversParkedFixture();
    MoversPlacedFixture();
    MoversSetDownFixture();
    MoversStandFixture();
    SetPoseFixture();
    SetNestedFixture();
    FlyInFixture();
    DropFixture();
    SlingFixture();
    DeckFixture();
    CatapultFixture();
    StrutsFixture();
    MoversSettlingFixture();
    MoversSeatsReopenFixture();
    TurretSightBackFixture();
    MoversStandingOnSeatFixture();
    MoversSeatArcFixture();
    MoversEjectFixture();
    MoversBorderFixture();
    MoversEmptyFixture();
    MoversRailFixture();
    MoversJetRefusalFixture();
    MoversLoadFixture();
    MoversNozzleFixture();
    MoversCrashFixture();
    MoversZoneEffectFixture();
    MoversLockFixture();
    MoversCargoFixture();
    MoversRestFixture();
    MoversRightingFixture();
    MoversSkirtFixture(); MoversSpanFixture();
    MoversWheelBrakeFixture();
    MoversLandedFixture();
    MoversChassisFixture();
    MoversHullFixture();
    MoversAimHoldFixture();
    MoversTreadFixture();
    MoversSlipFixture();
    MoversRideFixture();
    MoversSolidFixture();
    MoversWallFixture();
    MoversHullCrushFixture();
    MoversLedgeFixture();
    MoversSlopeFixture();
    MoversDropFixture();
    MoversBellyFixture();
    MoversApartFixture();
    MoversTippedFixture();
    MoversUnfoldFixture();
    MoversPinFixture();
    MoversHillFixture();
    MoversLongFlipFixture();
    MoversWaitFixture();
    MoversLiftFixture();
    MoversSetOffFixture();
    MoversCrushFixture();
    MoversFlipFixture();
    MoversFieldFixture();
    MoversModesFixture();
    MoversRefusalFixture();
    MoversRoomFixture();
    MoversMathFixture();
    MoversBodyGradeFixture();
    MoversSkidFixture();
    MoversLegsFixture();
    MoversToppleFixture();
    MoversGaitSwitchFixture();
    MoversBreakFixture();
    MoversStumpFixture();
}
