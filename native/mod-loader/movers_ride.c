/* SDK 72 ride heights (docs/modding/movers.md "Ride height"): a root-writing mover held over the ground it travels on,
 * for a drone flying low along a walker's path. Included by movers.c before MvUnitTick. */

/* SDK 72, ride: a root-writing mover's root rides def ride.height (or mover_height's) over the ground it travels on. Its
 * height in the air eases toward that over the ground under it now, up at climb_rate and down at sink_rate, so a step in
 * the ground under it is climbed over, not stepped; it never sinks under the ground. */
static void MvRide(MvUnit* m, const MvDef* def, float dt)
{
    const float want = m->rideWant >= 0 ? m->rideWant : def->def.ride_height;
    if (want <= 0 && m->rideOff <= 0) { m->rideOff = 0; return; }
    const float wasZ = m->put[2], goal = m->pos[2] + want; /* its height in the air before this update's move */
    float z = m->written ? wasZ : m->pos[2] + m->rideOff;
    z = goal > z ? fminf(goal, z + def->def.ride_climb * dt) : fmaxf(goal, z - def->def.ride_sink * dt);
    if (z < m->pos[2]) z = m->pos[2];
    m->rideOff = z - m->pos[2];
    m->height = m->rideOff;
}

/* A flier's: over the ground under it now; from there it holds that altitude, as a pilot would. 1 taken. */
static int FlAskHeight(MvUnit* m, const MvConf* d, float metres)
{
    if (!m->engaged || (d->mode != HF_MOVE_HELI && !(JtVtol(d) && m->jet.hover > 0.5f))) return 0;
    m->flAskOn = metres >= 0;
    m->flAsk = MvClamp(m->pos[2] - m->height + metres - m->flDatum, -500, d->hover.height_max);
    return 1;
}

/* SDK 72: one unit's ride or hover height. A hover's target height is the one its lift input moves, so this sets it. */
static int ApiMoverHeight(HfMod* mod, uint32_t entity, float metres)
{
    if (!WcGameThread(mod, "mover_height") || !isfinite(metres) || g_mvPushThread == GetCurrentThreadId()) return 1;
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = MvUnitOf(entity);
    const MvConf* d = m != NULL && !MvElsewhere(m) ? &g_mvDefs[m->def - 1].def : NULL;
    int done = 0;
    if (d != NULL && d->mode == HF_MOVE_HOVER)
    {
        m->targetHeight = metres < 0 ? d->hover.height : MvClamp(metres, RsLowest(d), d->hover.height_max);
        done = 1;
    }
    else if (d != NULL && MvFlier(d->mode)) done = FlAskHeight(m, d, metres);
    else if (d != NULL && !MvPhysical(d->mode) && (d->ride_height > 0 || metres > 0 || m->rideWant >= 0)) /* one raised before may go back to 0 */
    {
        m->rideWant = metres < 0 ? -1.0f : MvClamp(metres, 0, 25);
        done = 1;
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    return !done;
}

/* SDK 66. A vehicle the game moves (HF_MOVE_GAME) takes no inputs from HellForge, so there is nothing to hold. */
static int ApiMoverHold(HfMod* mod, uint32_t entity, uint32_t hold)
{
    int done = 1;
    if (!WcGameThread(mod, "mover_hold") || g_mvPushThread == GetCurrentThreadId()) return 1;
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = MvUnitOf(entity);
    if (m != NULL && !MvElsewhere(m) && g_mvDefs[m->def - 1].def.mode != HF_MOVE_GAME) { m->hold = hold ? 1 : 0; done = 0; }
    ReleaseSRWLockExclusive(&g_mvLock);
    return done;
}
