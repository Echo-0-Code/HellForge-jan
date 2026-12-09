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

static void MoversFixture(void)
{
    MoversModesFixture();
    MoversRefusalFixture();
    MoversMathFixture();
}
