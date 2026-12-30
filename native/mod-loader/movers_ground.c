/* Where a unit stands on the ground (included by movers.c after MvRay). */

/* 1 when the unit is under the ground at height `top`, with *out set to it: that ground is over where it stands as well
 * as over the step's end. A block in front has nothing over where it stands. (More than 1.2 m under, the rays from the sky
 * find it.) */
static int MvUnder(const MvUnit* m, const MvConf* d, float top, float* out)
{
    const float from[3] = {m->pos[0], m->pos[1], m->pos[2] + 1.2f}, to[3] = {m->pos[0], m->pos[1], m->pos[2] + d->step_up};
    float g;
    if (!MvRay(m, from, to, &g) || fabsf(g - top) > d->step_up) return 0;
    *out = top;
    return 1;
}

/* The ground at (x, y) for a unit at height z: within its steps 1, too high or too low 0. No ground in reach keeps
 * its height, or drops it to ground far below (it walked off an edge), or lifts it onto ground above (it sank). */
static int MvGround(const MvUnit* m, const MvConf* d, float x, float y, float z, float* out)
{
    float g;
    const float top[3] = {x, y, z + 1.2f}, low[3] = {x, y, z - 3.0f}, under[3] = {x, y, z + d->step_up + 0.02f};
    if (MvRay(m, top, low, &g) && g - z > d->step_up && !MvRay(m, under, low, &g))
        return MvUnder(m, d, g, out); /* a block, nothing under it; or the unit is under the ground: back onto it */
    if (MvRay(m, g - z > d->step_up ? under : top, low, &g))
    {
        if (g - z > d->step_up || z - g > d->step_down) return 0;
        *out = g;
        return 1;
    }
    const float below[3] = {x, y, z - 1.0f}, deep[3] = {x, y, z - 80.0f}, sky[3] = {x, y, z + 80.0f}, here[3] = {x, y, z};
    if (MvRay(m, below, deep, &g))
    {
        /* Code that drives it (ai_drive, mover_input) stops at an edge deeper than step_down, so the side tries and
         * the detours go round it; a seat's driver may still drive off, and a unit with no ground under it falls. */
        const float at[3] = {m->pos[0], m->pos[1], z + 0.3f}, foot[3] = {m->pos[0], m->pos[1], z - d->step_down - 0.3f};
        float f;
        if (z - g > d->step_down && (m->driver == HF_DRIVER_AI || m->driver == HF_DRIVER_MOD) && MvRay(m, at, foot, &f)) return 0;
        *out = g;
        return 1;
    }
    if (MvRay(m, sky, here, &g) && g > z + 0.5f) { *out = g; return 1; }
    *out = z;
    return 1;
}
