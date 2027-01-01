/* Movers defined again: by the mod that has them (SDK 54), and by a mod set up or taken out while the game runs
 * (live_slots.c). Included by movers.c after movers_conf.c. */

/* SDK 54: what a redefinition changed, as "speed 12 -> 14, hover.height 2 -> 3" (or "nothing"). */
static void MvChanges(const MvConf* was, const MvConf* now, char* out, size_t size)
{
    static const struct { const char* name; size_t at; } kFields[] = {
        {"drive.speed", offsetof(MvConf, speed)}, {"drive.reverse_speed", offsetof(MvConf, reverse_speed)},
        {"drive.acceleration", offsetof(MvConf, acceleration)}, {"drive.brake", offsetof(MvConf, brake)},
        {"turn.rate", offsetof(MvConf, turn_rate)}, {"turn.radius", offsetof(MvConf, turn_radius)}, {"turn.rate_top", offsetof(MvConf, turn_rate_top)},
        {"ground.grip", offsetof(MvConf, grip)}, {"ground.max_slope", offsetof(MvConf, max_slope)}, {"body.tilt_limit", offsetof(MvConf, tilt_limit)},
        {"drive.boost_speed", offsetof(MvConf, boost_speed)}, {"drive.strafe_speed", offsetof(MvConf, strafe_speed)},
        {"plane.stall_speed", offsetof(MvConf, stall_speed)}, {"plane.takeoff_speed", offsetof(MvConf, takeoff_speed)},
        {"plane.landing_speed", offsetof(MvConf, landing_speed)}, {"plane.wheel_brake", offsetof(MvConf, wheel_brake)},
        {"plane.bank_max", offsetof(MvConf, bank_max)}, {"heli.thrust_max", offsetof(MvConf, thrust_max)},
        {"body.side_grip", offsetof(MvConf, side_grip)}, {"hover.vent_tilt", offsetof(MvConf, vent_tilt)}, {"hover.nose_follow", offsetof(MvConf, nose_follow)},
        {"hover.rest_height", offsetof(MvConf, rest_height)}, {"hover.rest_friction", offsetof(MvConf, rest_friction)}, {"hover.half_width", offsetof(MvConf, half_width)},
        {"body.unit_inertia yaw", offsetof(MvConf, unit_inertia[0])}, {"body.unit_inertia roll", offsetof(MvConf, unit_inertia[1])},
        {"body.unit_inertia pitch", offsetof(MvConf, unit_inertia[2])}, {"hover.height", offsetof(MvConf, hover.height)},
        {"gear_height / hover.height_min", offsetof(MvConf, hover.height_min)}, {"ceiling / hover.height_max", offsetof(MvConf, hover.height_max)},
        {"climb_rate", offsetof(MvConf, hover.climb_rate)}, {"body.mass", offsetof(MvConf, hover.mass)}, {"body.buoyancy", offsetof(MvConf, hover.carried)},
        {"body.stiffness", offsetof(MvConf, hover.stiffness)}, {"body.damping", offsetof(MvConf, hover.damping)},
        {"control.auto_land_s", offsetof(MvConf, auto_land_s)}, {"control.land_rate", offsetof(MvConf, land_rate)},
        {"tracks.tread", offsetof(MvConf, tread)}, {"tracks.contact", offsetof(MvConf, contact)},
        {"tracks.side_friction", offsetof(MvConf, side_mu)}, {"tracks.power", offsetof(MvConf, power)}, {"tracks.rolling", offsetof(MvConf, crr)}};
    size_t n = 0;
    out[0] = 0;
    for (size_t i = 0; i < sizeof kFields / sizeof kFields[0] && n + 1 < size; i++)
    {
        float a = *(const float*)((const char*)was + kFields[i].at), b = *(const float*)((const char*)now + kFields[i].at);
        if (a == b) continue;
        int w = snprintf(out + n, size - n, "%s%s %g -> %g", n ? ", " : "", kFields[i].name, (double)a, (double)b);
        n = w > 0 && (size_t)w < size - n ? n + (size_t)w : size - 1;
    }
    if (n == 0) snprintf(out, size, "nothing it logs");
}

/* SDK 54: add_mover again for an entity the mod moves already, on the game thread: its definition replaced in its slot,
 * so its units keep their state. Its mode stays (a hover's body and a walker's steps are not swapped live). Under the
 * add lock. NULL done, else why refused. */
static const char* MvRedefine(HfMod* mod, LONG slot, const MvConf* d, uint32_t asked, uint32_t axles, char* changes, size_t size)
{
    MvDef* m = &g_mvDefs[slot];
    if (m->mod != mod) return "it has a mover already (another mod's)";
    if (g_gameThread == 0 || GetCurrentThreadId() != g_gameThread) return "it has a mover already (redefine it on the game thread)";
    if (m->asked != asked) return "a redefinition keeps its mode";
    MvChanges(&m->def, d, changes, size);
    m->def = *d;
    m->slopeTan = d->max_slope >= 89.9f ? 1e9f : tanf(d->max_slope * MV_DEG);
    m->axles = axles;
    MvOwnAgain(slot, 0);
    return NULL;
}

/* The slot of the entity's mover among the first count, or -1. */
static LONG MvSlotOf(uint64_t entity, LONG count)
{
    for (LONG i = 0; i < count; i++) if (g_mvDefs[i].def.entity == entity) return i;
    return -1;
}

/* add_mover's answer to a redefinition, logged: 0 done, 1 refused. */
static int MvRedefined(HfMod* mod, uint64_t entity, const char* why, const char* changes)
{
    if (why) { ApiLog(mod, "add_mover(%016llx): refused: %s", (unsigned long long)entity, why); return 1; }
    ApiLog(mod, "add_mover(%016llx): redefined: %s", (unsigned long long)entity, changes);
    return 0;
}

/* The definition add_mover makes. */
static MvDef MvMade(HfMod* mod, const MvConf* d, uint32_t asked, uint32_t axles)
{
    return (MvDef){mod, *d, 0, 3.0f, d->max_slope >= 89.9f ? 1e9f : tanf(d->max_slope * MV_DEG), axles, asked, 0, 0, NULL};
}

/* 1 when the slot's mod was taken out, or is the version before of the one being set up. */
static int MvTakeable(const MvDef* m, const HfMod* mod) { return m->gone || ModGone(m->mod) || SlotWaits(m->mod, mod); }

/* Such a slot taken by `mod`: at once, or once the version before is taken out. Its mode stays (MvRedefine). NULL, or why not. */
static const char* MvTake(HfMod* mod, LONG slot, const MvDef* fresh)
{
    MvDef* m = &g_mvDefs[slot];
    if (m->asked != fresh->asked) return "a redefinition keeps its mode";
    if (g_mvPushThread == GetCurrentThreadId()) return "not inside a drive function";
    if (m->gone || ModGone(m->mod)) return SlotPut(mod, m, fresh, sizeof *m, &g_mvLock);
    MvDef* next = (MvDef*)SlotKeep(m->next, fresh, sizeof *fresh);
    if (next == NULL) return "out of memory";
    m->next = next;
    return NULL;
}

/* The definition `mod` may still set up in this slot: the one waiting there when it is the mod's, else the slot's. */
static MvDef* MvDefFor(const HfMod* mod, LONG slot)
{
    MvDef* m = &g_mvDefs[slot];
    return m->next != NULL && m->next->mod == mod ? m->next : m;
}

static void SeatsSet(HfMod* mod, uint64_t entity, uint32_t seats); /* movers_seats.c */

/* MvForget's part for the movers: a new version's waiting definition moves in (or goes, when it is the one taken out).
 * Without one the mover keeps its place but starts no unit, and nothing in the mod's DLL is called. Under g_mvLock. */
static void MvDefsForget(const HfMod* mod)
{
    for (LONG i = 0; i < g_mvDefCount; i++)
    {
        MvDef* m = &g_mvDefs[i];
        MvDef* next = m->next;
        if (next != NULL && next->mod == mod) { free(next); m->next = next = NULL; }
        if (m->mod != mod || m->gone) continue;
        MvOwnAgain(i, 1);
        SeatsSet(m->mod, m->def.entity, next != NULL ? next->seats : 0);
        if (next != NULL) { *m = *next; free(next); continue; }
        m->def.drive = NULL;
        m->ai = 0;
        m->gone = 1;
    }
}
