/* SDK 92: a skirted hover sets down when nobody drives it (hover.rest_height; docs/modding/movers.md "Hover vehicles").
 * With the lift fan off the skirt goes flat and carries the weight, so friction holds it on a slope or drags it to a
 * stop. Without this an empty one hovers on: its brake holds it only under 1.5 m/s, and past that it slides downhill
 * until something stops it (run 113: 170 m into the sea). Included by movers_hover.c before HvPlan. */

#define RS_FAN_S 2.0f   /* seconds a lift fan takes to run down, or up again for its next driver */
#define RS_NEAR 0.1f    /* metres over where it wants to be its skirt still sits full on the ground (its springs lift it) */
#define RS_TOUCH 0.2f   /* metres more, and it has left the ground */
#define RS_STILL 0.3f   /* m/s under which, set down, it keeps its spot */
#define RS_SPOT 2.0f    /* m/s per metre it is drawn back to it */
#define RS_AHEAD 0.1f   /* seconds ahead it reads the slope it slides along */
#define RS_FALL 12.0f   /* m/s over sink_max it may fall with the fan off: nothing holds it up */
#define RS_SAT 0.02f    /* metres over its rest height a height set by mover_height still counts as set down */

static uint32_t* SeatsMask(uint32_t entity); /* movers_seats.c */

/* The height it holds now: its hover height, down to its rest height as its fan runs down. */
static float HvWant(const MvUnit* m, const MvConf* d)
{
    if (d->rest_height <= 0 || d->rest_height >= m->targetHeight) return m->targetHeight;
    return m->targetHeight + (d->rest_height - m->targetHeight) * m->down;
}

/* The lowest height mover_height may set: a skirted one (a torn skirt) goes down to its rest height. */
static float RsLowest(const MvConf* d)
{
    return d->rest_height > 0 ? fminf(d->rest_height, d->hover.height_min) : d->hover.height_min;
}

/* Its lift input, between height_min and height_max. A height mover_height set under height_min stays. */
static void RsLift(MvUnit* m, const MvConf* d, float dt)
{
    const MvHover* h = &d->hover;
    const float low = fmaxf(fminf(m->targetHeight, h->height_min), RsLowest(d));
    const float lift = h->height_max > h->height_min ? m->lift : 0;
    m->targetHeight = MvClamp(m->targetHeight + lift * h->climb_rate * dt, low, h->height_max);
}

/* 1 when nobody can drive it: no mod or AI, and the driver's seat (node 0) is free in the game's own list. Not
 * m->driver, which reads "none" 2 s after a seated driver's last key. Unread, it counts as driven. */
static int RsEmpty(const MvUnit* m, const MvDef* def)
{
    uint32_t seats;
    if (def->def.rest_height <= 0 || def->ai || m->inputAge < MV_INPUT_S) return 0;
    const uint32_t* free = SeatsMask(m->entity);
    return free != NULL && !SafeRead((uintptr_t)free, &seats, 4) && (seats & 1);
}

/* Its fan, down with nobody driving or while its height is set to its rest height; over water it runs on. A machine
 * that takes the craft over reads from its height how far the fan was down. */
static void RsFan(MvUnit* m, const MvConf* d, float gap, float dt)
{
    if (d->rest_height <= 0 || !m->engaged) { m->down = 0; m->downRead = 0; return; }
    const float span = m->targetHeight - d->rest_height;
    if (!m->downRead) m->down = span > RS_SAT ? MvClamp((m->targetHeight - gap) / span, 0, 1) : 1.0f;
    m->downRead = 1;
    const int off = m->waterDepth <= 0 && m->lost <= 0 && (m->empty || span <= RS_SAT);
    m->down = MvClamp(m->down + (off ? dt : -dt) / RS_FAN_S, 0, 1);
}

/* How fast the ground under it falls or rises along its way, as far as its fan is down. A dead skirt drops with the
 * slope; damped against the level instead, it hung 0.2 m over a 5 degree one at 14 m/s, without grip. */
static float RsAlong(const MvUnit* m, const float p[3], const float v[3])
{
    if (m->down <= 0 || v[0] * v[0] + v[1] * v[1] < RS_STILL * RS_STILL) return 0;
    const float here = p[2] - m->height;
    const float next = HvGroundAt(m, p[0] + v[0] * RS_AHEAD, p[1] + v[1] * RS_AHEAD, p[2] + HvEye(m), here);
    return m->down * MvClamp((next - here) / RS_AHEAD, -RS_FALL, 0.5f * RS_FALL);
}

/* The level speed back to the spot it stands on; one that doesn't stand has its spot where it is. The wheels' springs push
 * after HellForge did, so on a slope a craft whose speed alone is cancelled creeps down it. */
static void RsSpot(MvUnit* m, const float v[3], int stands, float back[2])
{
    if (!stands || v[0] * v[0] + v[1] * v[1] >= RS_STILL * RS_STILL || (m->flSpot[0] == 0 && m->flSpot[1] == 0)) memcpy(m->flSpot, m->pos, 8);
    back[0] = RS_SPOT * (m->flSpot[0] - m->pos[0]); back[1] = RS_SPOT * (m->flSpot[1] - m->pos[1]);
}

/* The same for a walker or driver pushed through its body (MvBodyTick), standing still by its own drive. It goes back at
 * most as fast as it may move and still count as standing. The Ark crept 1.2 cm/s down a 1.2 degree slope (run 119f). */
static void RsParked(MvUnit* m, const float v[3], float back[2])
{
    RsSpot(m, v, fabsf(m->speed) < 0.01f && fabsf(m->side) < 0.01f && fabsf(m->turning) < 0.001f, back);
    const float l = hypotf(back[0], back[1]);
    if (l > RS_STILL) { back[0] *= RS_STILL / l; back[1] *= RS_STILL / l; }
}

/* What the skirt's friction takes from its level push a (m/s2, the slope's pull in it): at most what stops it. Empty and
 * not yet down, or on water, its propellers brake it at drive.brake whatever its speed. */
static void RsSkid(MvUnit* m, const MvConf* d, const float v[3], float upZ, float gap, float dt, float a[2])
{
    if (d->rest_height <= 0 || dt <= 0) return;
    const float touch = MvClamp(1.0f - (gap - HvWant(m, d) - RS_NEAR) / RS_TOUCH, 0, 1);
    float grip = d->rest_friction * MV_G * fmaxf(upZ, 0) * m->down * touch;
    if (m->empty && !m->holding) grip = fmaxf(grip, d->brake); /* holding, HvDrive has braked it already */
    float back[2];
    RsSpot(m, v, m->down >= 1.0f && touch > 0, back);
    const float x = v[0] + a[0] * dt - back[0], y = v[1] + a[1] * dt - back[1], l = sqrtf(x * x + y * y);
    if (l < 1e-6f) return;
    const float cut = fminf(grip, l / dt) / l;
    a[0] -= cut * x; a[1] -= cut * y;
}

static void RsLog(MvUnit* m, const MvDef* def)
{
    const uint32_t now = m->down >= 1.0f ? 1 : m->down <= 0 ? 0 : m->downTold;
    if (now == m->downTold) return;
    m->downTold = now;
    ApiLog(def->mod, now ? "mover: unit %u: lift fan off (%s): it rests %.2f m over the ground" : "mover: unit %u: lift fan on (%s): it hovers at %.2f m",
        m->entity, m->empty ? "nobody drives it" : now ? "set to its rest height" : "it has a driver", (double)HvWant(m, &def->def));
}
