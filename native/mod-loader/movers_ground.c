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
    float g = z;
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

/* One axis of the body's tilt settling onto the ground's: a spring of body.stiffness Hz damped by body.damping (SDK 62;
 * it was a fixed 0.3 of the gap each update). Under 1 the body sways past it, as a heavy walker or a tank on its
 * suspension does. */
static void MvSettle(float* angle, float* rate, float want, const MvConf* d, float dt)
{
    /* in steps its stiffness allows: one long step at a low frame rate overshoots further each time and never settles */
    const float wn = MV_TAU * d->hover.stiffness, all = fminf(dt, 0.1f);
    const int steps = (int)ceilf(all / fminf(0.02f, 0.5f / (wn * fmaxf(1.0f, d->hover.damping))));
    for (int i = 0; i < steps; i++)
    {
        const float h = all / (float)steps;
        *rate += (wn * wn * (want - *angle) - 2.0f * d->hover.damping * wn * *rate) * h;
        *angle += *rate * h;
    }
}

/* tilt_limit: pitch and roll from the ground half a metre ahead, behind and to either side, within tilt_limit. */
static void MvAlign(MvUnit* m, const MvConf* d, float dt)
{
    const float fx = -sinf(m->yaw), fy = cosf(m->yaw), lim = d->tilt_limit * MV_DEG;
    float z[4];
    static const float kAt[4][2] = {{0.5f, 0}, {-0.5f, 0}, {0, 0.5f}, {0, -0.5f}}; /* ahead, behind, left, right */
    for (int i = 0; i < 4; i++)
    {
        const float x = m->pos[0] + fx * kAt[i][0] - fy * kAt[i][1], y = m->pos[1] + fy * kAt[i][0] + fx * kAt[i][1];
        const float top[3] = {x, y, m->pos[2] + 1.2f}, low[3] = {x, y, m->pos[2] - 2.0f};
        if (!MvRay(m, top, low, &z[i])) z[i] = m->pos[2];
    }
    MvSettle(&m->pitch, &m->pitchRate, MvClamp(atanf(z[0] - z[1]), -lim, lim), d, dt);
    MvSettle(&m->roll, &m->rollRate, MvClamp(atanf(z[2] - z[3]), -lim, lim), d, dt);
}
