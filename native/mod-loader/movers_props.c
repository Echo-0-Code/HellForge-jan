/* SDK 126: one unit's values, set and read by property (mover_set, mover_get; docs/modding/mover-values.md),
 * and the calls for one value each that came before them. A new value is one row here; the guards, the range check and the
 * log line are the table's. Included by movers.c after movers_kit.c. */

#define MP_NOT_NOW "" /* refused with no line: it is not the time for it, or another machine's to set */
#define MP_ALL (~JT_BIT(HF_MOVE_GAME))
#define MP_DRIVEN (MP_ALL & ~JT_BIT(HF_MOVE_WHEELS)) /* not the game's own wheels, whose engine and steering are the game's */

typedef struct MpRow
{
    const char* name;
    uint32_t id, modes;   /* modes: a bit per HF_MOVE_ it is for */
    float least, most;    /* 0, 0: the setter's own clamp */
    float own;            /* what HF_MOVER_OWN stands for (def rows: the def's) */
    int def;              /* kMvOwn's index + 1; only the mover's mod sets it */
    size_t cut;           /* a share, kept in MvUnit as what it has lost */
    uint32_t gun;         /* HF_GUN_SET_ bit */
    int (*read)(const MvUnit* m, uint32_t part, float* value); /* only read, part by part */
    const char* (*set)(MvUnit* m, const MvConf* d, float value);
    float (*get)(const MvUnit* m);
} MpRow;

/* SDK 66 and 72 */
static const char* MpHold(MvUnit* m, const MvConf* d, float hold)
{
    (void)d;
    if (MvElsewhere(m)) return MP_NOT_NOW;
    m->hold = hold != 0;
    return NULL;
}
static float MpHeld(const MvUnit* m) { return m->hold; }

/* A hover's target height is the one its lift input moves, so this sets it. */
static const char* MpHeight(MvUnit* m, const MvConf* d, float metres)
{
    if (MvElsewhere(m)) return MP_NOT_NOW;
    if (d->mode == HF_MOVE_HOVER) m->targetHeight = metres < 0 ? d->hover.height : MvClamp(metres, RsLowest(d), d->hover.height_max);
    else if (MvFlier(d->mode)) return FlAskHeight(m, d, metres) ? NULL : MP_NOT_NOW;
    else if (MvPhysical(d->mode)) return "it has no height to set";
    else if (d->ride_height > 0 || metres > 0 || m->rideWant >= 0) m->rideWant = metres < 0 ? -1.0f : MvClamp(metres, 0, 25); /* one raised before may go back to 0 */
    else return MP_NOT_NOW;
    return NULL;
}
static float MpHeightNow(const MvUnit* m) { return m->height; }

/* SDK 86. HellForge sends it to the others (g_mpSend), when it is not the angle last asked: HellForge may have turned `want`
 * down since (nobody aboard). The same angle goes out again after a second: the machine that moves it put its nozzles down
 * while nobody sat in it, and would keep them so. */
#define MP_TELL_MS 1000u
static int g_mpSend;
static const char* MpNozzles(MvUnit* m, const MvConf* d, float degrees)
{
    if (!JtVtol(d)) return "its plane.vtol has no thrust";
    degrees = MvClamp(degrees, 0, d->vtol.nozzle_max);
    const ULONGLONG now = GetTickCount64();
    g_mpSend = !m->jet.asked || fabsf(degrees - m->jet.told) > 0.05f || now - m->jet.toldAt >= MP_TELL_MS;
    if (g_mpSend) m->jet.toldAt = now;
    m->jet.want = m->jet.told = degrees;
    m->jet.asked = 1;
    return NULL;
}
static float MpNozzlesNow(const MvUnit* m) { return m->jet.nozzle; }

static const MpRow kMpRows[] = {
    {"hold", HF_MOVER_HOLD, MP_ALL, 0, 1, 0, .set = MpHold, .get = MpHeld},
    {"height", HF_MOVER_HEIGHT, MP_ALL, 0, 0, -1, .set = MpHeight, .get = MpHeightNow},
    {"nozzles", HF_MOVER_NOZZLES, JT_BIT(HF_MOVE_PLANE), 0, 0, 0, .set = MpNozzles, .get = MpNozzlesNow},
    {"thrust share", HF_MOVER_THRUST_SHARE, JT_BIT(HF_MOVE_HELI) | JT_BIT(HF_MOVE_PLANE) | JT_BIT(HF_MOVE_HOVER) | JT_BIT(HF_MOVE_BOAT), 0, 1, 1, .cut = offsetof(MvUnit, flThrustCut)},
    {"speed share", HF_MOVER_SPEED_SHARE, MP_ALL, 0, 1, 1, .cut = offsetof(MvUnit, jet.speedCut)},
    {"hover thrust share", HF_MOVER_HOVER_THRUST_SHARE, JT_BIT(HF_MOVE_PLANE), 0, 1, 1, .cut = offsetof(MvUnit, jet.hoverCut)},
    /* its def's: MvConfRefusal has their ranges */
    {"speed", HF_MOVER_SPEED, MP_ALL, .def = 1},
    {"reverse speed", HF_MOVER_REVERSE_SPEED, MP_ALL, .def = 2},
    {"strafe speed", HF_MOVER_STRAFE_SPEED, JT_BIT(HF_MOVE_WALK) | JT_BIT(HF_MOVE_HOVER), .def = 3},
    {"acceleration", HF_MOVER_ACCELERATION, MP_DRIVEN, .def = 4},
    {"brake", HF_MOVER_BRAKE, MP_DRIVEN & ~JT_BIT(HF_MOVE_PLANE), .def = 5},
    {"turn rate", HF_MOVER_TURN_RATE, MP_DRIVEN, .def = 6},
    {"camera back", HF_MOVER_CAMERA_BACK, MP_ALL, .def = 7},
    {"camera up", HF_MOVER_CAMERA_UP, MP_ALL, .def = 8},
    /* its guns': KitGunSetAs has theirs */
    {"gun rounds", HF_MOVER_GUN_ROUNDS, ~0u, .own = 1e6f, .gun = HF_GUN_SET_ROUNDS},
    {"gun lock", HF_MOVER_GUN_LOCKED, ~0u, .own = 0, .gun = HF_GUN_SET_LOCKED},
    {"gun rate", HF_MOVER_GUN_RATE, ~0u, .own = 0, .gun = HF_GUN_SET_RATE},
    {"gun spread", HF_MOVER_GUN_SPREAD, ~0u, .own = -1, .gun = HF_GUN_SET_SPREAD},
    /* SDK 128, only read */
    {"strut", HF_MOVER_STRUT, JT_BIT(HF_MOVE_WALK) | JT_BIT(HF_MOVE_DRIVE), .read = StTravel},
    {"catapult", HF_MOVER_CATAPULT, JT_BIT(HF_MOVE_PLANE), .read = CtState},
};

static const MpRow* MpRowOf(uint32_t property)
{
    for (size_t i = 0; i < sizeof kMpRows / sizeof kMpRows[0]; i++) if (kMpRows[i].id == property) return &kMpRows[i];
    return NULL;
}

static float* MpCut(const MvUnit* m, const MpRow* p) { return (float*)(void*)((char*)(uintptr_t)m + p->cut); }

/* The value put on the unit, in its range. NULL, or why not. g_mvLock held. */
static const char* MpPut(const HfMod* mod, MvUnit* m, const MpRow* p, float value, int own)
{
    const MvDef* def = &g_mvDefs[m->def - 1];
    if (!(p->modes >> def->def.mode & 1u)) return "its mover's mode has no such value";
    if (p->def && (def->mod != mod || def->gone)) return "only the mod that added its mover sets it";
    if (p->def) return MvOwnSet(m, (uint32_t)p->def - 1, value, !own);
    if (own) value = p->own;
    else if (p->most > p->least && !(value >= p->least && value <= p->most)) return "its range is 0 .. 1";
    if (p->set != NULL) return p->set(m, MV_CONF(m), value);
    *MpCut(m, p) = 1.0f - value;
    return NULL;
}

/* A mod may ask each update, for several units in turn: a refusal is said again only after MP_SAID others. Game thread. */
#define MP_SAID 64u
static int MpUnsaid(uint32_t entity, const MpRow* p, const char* why)
{
    static struct { uint32_t entity; const MpRow* row; const char* why; } said[MP_SAID];
    static uint32_t next;
    for (uint32_t i = 0; i < MP_SAID; i++) if (said[i].row == p && said[i].entity == entity && said[i].why == why) return 0;
    said[next].entity = entity; said[next].row = p; said[next].why = why;
    next = (next + 1) % MP_SAID;
    return 1;
}

/* 0 done, 1 refused. */
static int MpSet(HfMod* mod, const char* call, uint32_t entity, const MpRow* p, float value)
{
    if (!WcGameThread(mod, call) || MvInDrive(mod, call)) return 1;
    if (!isfinite(value)) { ApiLog(mod, "%s(%u, %s): refused: not a number", call, entity, p->name); return 1; }
    const int own = value == HF_MOVER_OWN;
    AcquireSRWLockExclusive(&g_mvLock);
    g_mpSend = 0;
    MvUnit* m = MvUnitOf(entity);
    const char* why = m != NULL ? MpPut(mod, m, p, value, own) : "not a unit here of a mover";
    const int send = why == NULL && g_mpSend;
    const float told = send ? m->jet.told : 0;
    ReleaseSRWLockExclusive(&g_mvLock);
    if (why != NULL && why[0] && MpUnsaid(entity, p, why)) ApiLog(mod, "%s(%u, %s): refused: %s", call, entity, p->name, why);
    if (send) JtSend(entity, told, 0);
    return why != NULL;
}

static int MpGunSet(HfMod* mod, const char* call, uint32_t entity, uint32_t gun, const MpRow* p, float value)
{
    if (!isfinite(value)) { ApiLog(mod, "%s(%u, %s): refused: not a number", call, entity, p->name); return 1; }
    if (value == HF_MOVER_OWN) value = p->own;
    const HfFixedGunSet set = {sizeof set, p->gun, .rounds = (uint32_t)MvClamp(value, 0, 1e6f), .locked = value != 0, .rate = value, .spread = value};
    return KitGunSetAs(mod, call, entity, gun, &set);
}

/* A gun's value as it is now. g_mvLock held. */
static int MpGunGet(const MvUnit* m, uint32_t gun, const MpRow* p, float* value)
{
    for (LONG i = 0; i < g_kitGunCount; i++)
    {
        const HfFixedGunDef* d = &g_kitGuns[i].def;
        const uint32_t s = g_kitGuns[i].slot;
        if (d->entity != MV_CONF(m)->entity || s != gun - 1) continue;
        *value = p->gun == HF_GUN_SET_ROUNDS ? (float)KitStateOf(m, d, s).rounds : p->gun == HF_GUN_SET_LOCKED ? m->gunLock[s]
            : p->gun == HF_GUN_SET_RATE ? m->gunRate[s] > 0 ? m->gunRate[s] : d->fire_rate : m->gunSpread[s] > 0 ? m->gunSpread[s] - 1.0f : d->spread;
        return 1;
    }
    return 0;
}

/* SDK 126 */
static int ApiMoverSet(HfMod* mod, uint32_t entity, uint32_t property, uint32_t part, float value)
{
    const MpRow* p = MpRowOf(property);
    if (p != NULL && p->gun) return MpGunSet(mod, "mover_set", entity, part, p, value);
    if (p != NULL && p->read) { ApiLog(mod, "mover_set(%u, %s): refused: it is only read", entity, p->name); return 1; }
    if (p != NULL && part == 0) return MpSet(mod, "mover_set", entity, p, value);
    ApiLog(mod, "mover_set(%u): refused: %s %u", entity, p ? "its values have part 0, not" : "no HF_MOVER_ value", p ? part : property);
    return 1;
}

static int ApiMoverGet(HfMod* mod, uint32_t entity, uint32_t property, uint32_t part, float* value)
{
    const MpRow* p = MpRowOf(property);
    if (p == NULL || value == NULL || (p->gun ? part == 0 || part > MV_KIT_SLOTS : p->read == NULL && part != 0) || MvInDrive(mod, "mover_get")) return 0;
    AcquireSRWLockShared(&g_mvLock);
    const MvUnit* m = MvUnitOf(entity);
    int read = m != NULL && (p->modes >> MV_CONF(m)->mode & 1u);
    if (read && p->gun) read = MpGunGet(m, part, p, value);
    else if (read && p->read) read = p->read(m, part, value);
    else if (read) *value = p->def ? MvOwnRead(m, (uint32_t)p->def - 1) : p->get ? p->get(m) : 1.0f - *MpCut(m, p);
    ReleaseSRWLockShared(&g_mvLock);
    return read;
}

/* ---- one value each, from before ---- */

static int MpSetBy(HfMod* mod, const char* call, uint32_t entity, uint32_t property, float value) { return MpSet(mod, call, entity, MpRowOf(property), value); }
static int ApiMoverHold(HfMod* mod, uint32_t entity, uint32_t hold) { return MpSetBy(mod, "mover_hold", entity, HF_MOVER_HOLD, hold != 0); }
static int ApiMoverHeight(HfMod* mod, uint32_t entity, float metres) { return MpSetBy(mod, "mover_height", entity, HF_MOVER_HEIGHT, metres); }
static int ApiMoverThrust(HfMod* mod, uint32_t entity, float share) { return MpSetBy(mod, "mover_thrust", entity, HF_MOVER_THRUST_SHARE, share); }
static int ApiMoverSpeed(HfMod* mod, uint32_t entity, float share) { return MpSetBy(mod, "mover_speed", entity, HF_MOVER_SPEED_SHARE, share); }
static int ApiMoverHoverThrust(HfMod* mod, uint32_t entity, float share) { return MpSetBy(mod, "mover_hover_thrust", entity, HF_MOVER_HOVER_THRUST_SHARE, share); }
static int ApiMoverNozzles(HfMod* mod, uint32_t entity, float degrees) { return MpSetBy(mod, "mover_nozzles", entity, HF_MOVER_NOZZLES, degrees); }
