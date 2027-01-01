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
