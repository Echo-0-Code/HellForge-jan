/* Speeds, holds and the way apart of movers (movers.c, movers_grade.c, movers_apart.c, movers_walk.c). Included by movers_test.c. */

/* Flat ground at height 0, nothing else. */
static uint32_t SpeedSight(HfMod* mod, const float from[3], const float to[3], const HfSight* how, HfSightHit* hit, uint32_t query)
{
    (void)mod; (void)how; (void)query;
    if (from[2] < 0 || to[2] > 0 || from[2] == to[2]) return HF_SIGHT_CLEAR;
    const float t = from[2] / (from[2] - to[2]);
    for (int k = 0; k < 3; k++) hit->position[k] = from[k] + (to[k] - from[k]) * t;
    return HF_SIGHT_BLOCKED;
}
static float SpeedNoWater(float x, float y, float z) { (void)x; (void)y; (void)z; return -500; }

static MvDef SpeedWalker(void)
{
    MvDef def = {.mod = &g_mvMod, .asked = HF_MOVE_WALK, .slopeTan = 1};
    def.def.mode = HF_MOVE_WALK; def.def.speed = 4; def.def.reverse_speed = 2; def.def.strafe_speed = 2; def.def.acceleration = 0.4f; def.def.brake = 4;
    def.def.step_up = 0.4f; def.def.step_down = 0.4f; def.def.reach = 1; def.def.max_slope = 45; def.def.turn_rate = 90;
    return def;
}

static void SpeedPush(HfMod* mod, uint32_t entity, const HfMoverState* now, float dt, HfMoverPush* push, void* user)
{
    (void)mod; (void)entity; (void)now; (void)dt; (void)user;
    push->forward = 5; push->side = 5; push->turn = 1;
}

/* Sidesteps build up at any frame rate, a held one brakes whatever drives it, and a lost top speed is braked down to. */
static void SpeedStepFixture(void)
{
    for (int fps = 30; fps <= 240; fps *= 2)
    {
        const float dt = 1.0f / (float)fps;
        MvDef def = SpeedWalker();
        MvUnit m = {.entity = 1, .def = 1, .strafe = 1};
        for (int f = 0; f < 8 * fps; f++) MvStrafe(&m, &def, dt);
        assert(fabsf(m.side - 2) < 1e-3f && m.pos[0] < -5.5f);
        def.def.drive = SpeedPush;
        m.speed = 3;
        for (int f = 0; f < 2 * fps; f++) MvDrive(&m, &def, dt);
        assert(m.speed > 3.5f && m.turning > 0);
        m.hold = 1; m.strafe = 0;
        for (int f = 0; f < 2 * fps; f++) MvDrive(&m, &def, dt);
        assert(m.speed == 0 && m.side == 0 && m.turning == 0);
        m.hold = 0; m.speed = 8; def.def.drive = NULL;
        m.speed = MvSpeedToward(&m, &def, 4, 4, dt);
        assert(fabsf(m.speed - (8 - 4 * dt)) < 1e-4f);
    }
    assert(MvDrivenShare(HF_AXLE_REAR, 0.3f, 0) > 0.5f && MvDrivenShare(HF_AXLE_FRONT, 0.3f, 0) < 0.5f);
    const MvDef front = {.def = {.grip = 0.8f}, .axles = HF_AXLE_FRONT}, rear = {.def = {.grip = 0.8f}, .axles = HF_AXLE_REAR};
    /* backing up a hill its tail climbs (grade < 0 ahead): the weight is on the front axle */
    assert(MvGripAccel(&front, -0.2f, 0, -2, 9, 0) > MvGripAccel(&rear, -0.2f, 0, -2, 9, 0));
}

/* The stiffest tilt a mover may have settles at a low frame rate. */
static void SpeedSettleFixture(void)
{
    MvConf d = {0};
    for (float hz = 0.2f; hz <= 10; hz *= 1.5f)
        for (int fps = 8; fps <= 240; fps *= 2)
        {
            float angle = 0, rate = 0, most = 0;
            d.hover.stiffness = hz; d.hover.damping = 1;
            for (int f = 0; f < 20 * fps; f++) { MvSettle(&angle, &rate, 0.3f, &d, 1.0f / (float)fps); most = fmaxf(most, fabsf(angle)); }
            assert(fabsf(angle - 0.3f) < 0.01f && most < 0.4f);
        }
}

/* A walker of the AI keeps clear of one a player drives, all of the way; two of the AI share it; one with decks is no obstacle. */
static void SpeedApartFixture(void)
{
    static const MvUnit none;
    float out[2];
    const MvDef kept[2] = {g_mvDefs[0], g_mvDefs[1]};
    g_mvDefs[0] = g_mvDefs[1] = SpeedWalker();
    g_mvDefs[0].ai = 1;
    g_mvUnits[0] = (MvUnit){.entity = 1, .def = 1, .started = 1};
    g_mvUnits[1] = (MvUnit){.entity = 2, .def = 2, .started = 1, .pos = {1, 0, 0}};
    MvApartOverlap(&g_mvUnits[0], out);
    assert(fabsf(out[0] + 1.4f) < 1e-4f && out[1] == 0);
    g_mvUnits[1].def = 1;
    MvApartOverlap(&g_mvUnits[0], out);
    assert(fabsf(out[0] + 0.7f) < 1e-4f);
    g_dk[0].entity = 2;
    MvApartOverlap(&g_mvUnits[0], out);
    assert(out[0] == 0);
    memset(&g_dk[0], 0, sizeof g_dk[0]);
    g_mvUnits[0] = g_mvUnits[1] = none;
    g_mvDefs[0] = kept[0]; g_mvDefs[1] = kept[1];
}

/* The same walker with x forward (HF_LEGS_X_FORWARD) falls over the same edge, and what stands ahead of it is ahead. */
static void SpeedForwardFixture(void)
{
    HfLegsDef d = {.size = sizeof d, .leg_count = 4, .body_at = {0, 0, 6},
        .legs = {{.hip = {3, 5, 8}, .foot = {7, 9, 0}}, {.hip = {-3, 5, 8}, .foot = {-7, 9, 0}},
                 {.hip = {3, -5, 8}, .foot = {7, -9, 0}}, {.hip = {-3, -5, 8}, .foot = {-7, -9, 0}}}}, x = d;
    x.flags = HF_LEGS_X_FORWARD;
    for (int i = 0; i < 4; i++)
    {
        LgToOwn(&x, d.legs[i].hip, x.legs[i].hip); LgToOwn(&x, d.legs[i].foot, x.legs[i].foot);
        float right, ahead;
        LgToRoot(&x, x.legs[i].foot, &right, &ahead);
        assert(right == d.legs[i].foot[0] && ahead == d.legs[i].foot[1]);
    }
    LgTip a, b;
    LgTipStart(&a, &d, 0x3, 0.3f, 1, 0); LgTipStart(&b, &x, 0x3, 0.3f, 1, 0);
    assert(a.stop > 0 && fabsf(a.stop - b.stop) < 1e-5f && fabsf(a.pivot - b.pivot) < 1e-5f);
}

/* A gun added once the unit is out starts full, and fixed_gun_set changes only what it names. */
static void SpeedKitFixture(void)
{
    static const MvUnit none;
    const LONG guns = g_kitGunCount, zones = g_kitZoneCount;
    const MvDef kept = g_mvDefs[0];
    const KitGun first = g_kitGuns[0], second = g_kitGuns[1];
    g_mvDefs[0] = SpeedWalker(); g_mvDefs[0].def.entity = 77;
    g_mvUnits[0] = (MvUnit){.entity = 5, .def = 1, .started = 1};
    g_kitZoneCount = 0;
    g_kitGuns[0] = (KitGun){.mod = &g_mvMod, .def = {.entity = 77, .rounds = 50, .projectile = 3, .sound_shot = 8}};
    g_kitGuns[1] = (KitGun){.mod = &g_mvMod, .def = {.entity = 77, .rounds = 20}, .slot = 1};
    g_kitGunCount = 1;
    KitInit(&g_mvUnits[0]);
    g_mvUnits[0].gunRounds[0] = 7;
    g_kitGunCount = 2;
    KitInit(&g_mvUnits[0]);
    assert(g_mvUnits[0].gunRounds[0] == 7 && g_mvUnits[0].gunRounds[1] == 20);
    HfFixedGunSet set = {.size = sizeof set, .what = HF_GUN_SET_ROUNDS | HF_GUN_SET_PROJECTILE | HF_GUN_SET_SOUND, .rounds = 99, .projectile = 4, .sound_shot = 9, .rate = 5};
    assert(!ApiFixedGunSet(&g_mvMod, 5, 1, &set));
    const MvUnit* m = &g_mvUnits[0];
    assert(m->gunRounds[0] == 50 && m->gunRounds[1] == 20 && m->gunRound[0] == 4 && !m->gunRound[1] && m->gunRate[0] == 0);
    assert(KitShotSound(m, &g_kitGuns[0]) == 9);
    assert(!ApiFixedGunSpread(&g_mvMod, 5, 0, 2) && m->gunSpread[0] == 3 && m->gunSpread[1] == 3 && !ApiFixedGunSpread(&g_mvMod, 5, 0, -1) && m->gunSpread[0] == 0);
    assert(ApiFixedGunRate(&g_mvMod, 5, 1, 7000) && ApiFixedGunSet(&g_mvMod, 5, 3, &set));
    set.what = 0; assert(ApiFixedGunSet(&g_mvMod, 5, 1, &set));
    assert(!ApiFixedGunSetRounds(&g_mvMod, 5, 1, 0) && m->gunRounds[0] == 0 && !ApiFixedGunRefill(&g_mvMod, 5, 1, 12) && m->gunRounds[0] == 12);
    g_kitGuns[0] = first; g_kitGuns[1] = second; g_kitGunCount = guns; g_kitZoneCount = zones;
    g_mvUnits[0] = none; g_mvDefs[0] = kept;
}

/* An arc that holds fire inside it, beside the seat's allowed one; a mod taken out takes its arcs with it. */
static void SpeedArcFixture(void)
{
    const HfSeatArc mast = {sizeof mast, 2, 0, 10, -90, 90, HF_ARC_BLOCKED};
    assert(SaOutside(&mast, 5, 0, 0) && !SaOutside(&mast, 12, 0, 0) && SaOutside(&mast, 10.5f, 0, 1) && !SaOutside(&mast, 11.5f, 0, 1));
    HfMod other = g_mvMod;
    SaRow row = {&g_mvMod, 9, {sizeof row.arc, 2, 0, 60, -90, 90, 0}}, block = {&other, 9, mast};
    assert(!SaPut(&row) && !SaPut(&block) && !SaPut(&row) && g_saCount == 2);
    block.arc.center = 90; assert(!SaPut(&block) && g_saCount == 3);
    block.arc.yaw = 0; assert(!SaPut(&block) && g_saCount == 1);
    SaForget(&g_mvMod); assert(g_saCount == 0);
}

/* Another machine's craft says so and takes no inputs; handed over in the air it flies on, and goes to an asked height. */
static void SpeedCraftFixture(void)
{
    static const MvUnit none;
    const MvDef kept = g_mvDefs[0];
    const DWORD thread = g_gameThread;
    MvUnit* m = &g_mvUnits[0];
    g_gameThread = GetCurrentThreadId();
    g_mvDefs[0] = (MvDef){.mod = &g_mvMod, .def = {.entity = 77, .mode = HF_MOVE_HELI, .speed = 50, .thrust_max = 1.3f, .spool_time = 3, .land_rate = 2, .auto_land_s = 3,
        .hover = {.height_min = 1, .height_max = 200, .climb_rate = 5, .mass = 2500, .damping = 1, .stiffness = 1}}};
    *m = (MvUnit){.entity = 5, .def = 1, .status = HF_MOVER_REMOTE, .pos = {0, 0, 110}, .height = 80, .rideWant = -1};
    HfMoverState s = {.size = sizeof s};
    const HfMoverInput in = {.size = sizeof in, .throttle = 1};
    assert(ApiMoverState(&g_mvMod, 5, &s) == HF_MOVER_REMOTE && ApiMoverInput(&g_mvMod, 5, &in) && ApiMoverHeight(&g_mvMod, 5, 20) && ApiMoverHold(&g_mvMod, 5, 1));
    m->status = HF_MOVER_WAITING;
    assert(!ApiMoverInput(&g_mvMod, 5, &in));
    m->inputAge = MV_INPUT_S; m->throttle = 0;
    assert(ApiMoverState(&g_mvMod, 5, &s) == HF_MOVER_WAITING);
    FlTakeOver(m, &g_mvDefs[0], m->pos, 80);
    assert(!m->engaged); /* never another's: it waits for the ground */
    m->zSeenOk = 1;
    FlTakeOver(m, &g_mvDefs[0], m->pos, 80);
    assert(m->engaged && m->flDatum == 30 && m->flWant == 80 && m->flPitch == 1);
    m->started = 1;
    assert(!ApiMoverHeight(&g_mvMod, 5, 120));
    for (int i = 0; i < 600; i++) FlHeliHeave(m, &g_mvDefs[0].def, m->pos, 80, 0, 1 / 60.0f); /* nobody aboard for 10 s */
    assert(fabsf(m->flWant - 120) < 0.1f);
    assert(!ApiMoverHeight(&g_mvMod, 5, -1));
    FlHeliHeave(m, &g_mvDefs[0].def, m->pos, 80, 0, 1);
    assert(m->flWant < 119); /* now it comes down */
    g_mvUnits[0] = none; g_mvDefs[0] = kept; g_gameThread = thread;
}

/* Nozzles held past 90 brake once, then stay down until something asks for 90 or less. */
static void SpeedNozzleFixture(void)
{
    const MvConf d = {.mode = HF_MOVE_PLANE, .stall_speed = 50, .auto_land_s = -1, .vtol = {.thrust = 1.1f, .nozzle_rate = 90, .nozzle_max = 98.5f, .brake_time = 2}};
    MvUnit m = {.entity = 5, .def = 1};
    int past = 0;
    for (int i = 0; i < 1200; i++)
    {
        m.jet.want = 98.5f;
        JtNozzles(&m, &d, 0, 1 / 60.0f);
        if (i == 60) assert(m.jet.nozzle > 98);
        if (i > 300 && m.jet.nozzle > 90.01f) past++;
    }
    assert(past == 0);
    m.jet.want = 80; JtNozzles(&m, &d, 0, 1 / 60.0f);
    m.jet.want = 98.5f;
    for (int i = 0; i < 30; i++) JtNozzles(&m, &d, 0, 1 / 60.0f);
    assert(m.jet.nozzle > 95);
}

static void SpeedPushBack(HfMod* mod, uint32_t entity, const HfMoverState* state, float dt, HfMoverPush* push, void* user)
{
    (void)mod; (void)entity; (void)state; (void)dt; (void)user;
    push->forward = -5; push->side = 5;
}

/* A slowed mover is slower backward and sideways too; a broken plate lets a hit through to the zone behind it. */
static void SpeedShareFixture(void)
{
    MvDef def = SpeedWalker();
    MvUnit m = {.entity = 1, .def = 1, .throttle = -1, .strafe = 1};
    m.jet.speedCut = 0.5f;
    for (int f = 0; f < 600; f++) MvDrive(&m, &def, 1 / 60.0f);
    assert(fabsf(m.speed + 0.5f * def.def.reverse_speed) < 1e-3f && fabsf(m.side - 0.5f * def.def.strafe_speed) < 1e-3f);

    /* a drive function's push too, and a share that falls brakes it instead of stopping it at once */
    def.def.drive = SpeedPushBack;
    m.speed = -def.def.reverse_speed; m.side = def.def.strafe_speed;
    MvSpeedTurn(&m, &def, 0, 1 / 60.0f);
    assert(m.speed < -0.9f * def.def.reverse_speed && m.side > 0.9f * def.def.strafe_speed);
    for (int f = 0; f < 600; f++) MvSpeedTurn(&m, &def, 0, 1 / 60.0f);
    assert(fabsf(m.speed + 0.5f * def.def.reverse_speed) < 1e-3f && fabsf(m.side - 0.5f * def.def.strafe_speed) < 1e-3f);
    def.def.drive = NULL;

    /* drivers read the walk block, with a drivetrain or without; tracks have their own */
    HfMoverDef in = {.size = sizeof in, .entity = 5, .mode = HF_MOVE_DRIVE, .walk.lateral = 3};
    MvConf conf;
    MvFromDef(&in, &conf); assert(conf.walk_lateral == 3);
    in.ground.drivetrain = HF_AXLE_REAR;
    MvFromDef(&in, &conf); assert(conf.walk_lateral == 3);
    in.mode = HF_MOVE_TRACKS; in.ground.drivetrain = 0;
    MvFromDef(&in, &conf); assert(conf.walk_lateral == 0);

    const KitZone first = g_kitZones[0], second = g_kitZones[1];
    const LONG zones = g_kitZoneCount;
    const MvDef kept = g_mvDefs[0];
    g_mvDefs[0] = def; g_mvDefs[0].def.entity = 77;
    g_kitZones[0] = (KitZone){.mod = &g_mvMod, .def = {.entity = 77, .radius = 1}};
    g_kitZones[1] = (KitZone){.mod = &g_mvMod, .def = {.entity = 77, .radius = 2}, .slot = 1};
    g_kitZoneCount = 2;
    m.znHealth[0] = m.znHealth[1] = 10;
    const float at[3] = {0, 0, 0};
    uint32_t half;
    assert(ZnAt(&m, at, at, &half) == &g_kitZones[0]);
    m.znHealth[0] = 0; assert(ZnAt(&m, at, at, &half) == &g_kitZones[1]);
    m.znHealth[1] = 0; assert(ZnAt(&m, at, at, &half) == &g_kitZones[0]);
    g_kitZones[0] = first; g_kitZones[1] = second; g_kitZoneCount = zones; g_mvDefs[0] = kept;
}

/* The seats that hold a turret's fire; ai_drive's fight settings are only checked until the rest is accepted. */
static void SpeedTurretFixture(void)
{
    HfTurretDef d, in = {.size = sizeof in, .entity = 9, .host = 8, .aimer = HF_AIM_BOTH, .seat = 2, .hold_seats = 1};
    assert(TrRefusal(&in, &d) == NULL && TsSeats(&d) == 3);
    d.aimer = HF_AIM_AI; assert(TsSeats(&d) == 0);
    in.face_yaw = 90; assert(TrRefusal(&in, &d) != NULL); /* not with a host */
    in = (HfTurretDef){.size = offsetof(HfTurretDef, face_yaw), .entity = 9, .face = HF_FACE_AWAY, .face_yaw = 90};
    assert(TrRefusal(&in, &d) == NULL && d.face_yaw == 0);
    const LONG fights = g_acDefCount;
    const HfAiDrive ai = {.size = sizeof ai, .leash = 30};
    assert(AcSet(0xABCD, &ai, 0) == NULL && g_acDefCount == fights);
    assert(AcSet(0xABCD, &ai, 1) == NULL && g_acDefCount == fights + 1);
    g_acDefCount = fights;
}

static void MoversSpeedFixture(void)
{
    __typeof__(g_mvSight) const sight = g_mvSight;
    __typeof__(g_mvWaterAt) const water = g_mvWaterAt;
    g_mvSight = SpeedSight; g_mvWaterAt = SpeedNoWater;
    SpeedStepFixture();
    SpeedSettleFixture();
    SpeedApartFixture();
    SpeedForwardFixture();
    SpeedKitFixture();
    SpeedArcFixture();
    SpeedCraftFixture();
    SpeedNozzleFixture();
    SpeedShareFixture();
    SpeedTurretFixture();
    g_mvSight = sight; g_mvWaterAt = water;
}
