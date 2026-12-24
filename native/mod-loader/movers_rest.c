/* SDK 92: a skirted hover sets down when nobody drives it (hover.rest_height; docs/modding/movers.md "Hover vehicles").
 * With the lift fan off the skirt goes flat and carries the weight, so friction holds it on a slope or drags it to a
 * stop. Without this an empty one hovers on: its brake holds it only under 1.5 m/s, and past that it slides downhill
 * until something stops it (run 113: 170 m into the sea). Included by movers_hover.c before HvPlan. */

#define RS_FAN_S 2.0f   /* seconds a lift fan takes to run down, or up again for its next driver */
#define RS_NEAR 0.1f    /* metres over where it wants to be its skirt still sits full on the ground (its springs lift it) */
#define RS_TOUCH 0.2f   /* metres more, and it has left the ground */
#define RS_STILL 0.3f   /* m/s under which, set down, it keeps its spot */
#define RS_SPOT 2.0f    /* m/s per metre it is drawn back to it */
#define RS_SET 8.0f     /* 1/s: how fast one entity_set_down put there is drawn back to its pose */
#define RS_SET_TURN 0.05f /* rad/s, at most */
#define RS_SET_SHARE 0.5f /* the share of what is missing one update makes up */
#define RS_CALM 1.0f    /* seconds a tracked vehicle swings out after its drive, then */
#define RS_MEAN 2.5f    /* seconds whose middle pose it keeps from there on (its swing on rocks takes 1 to 3 s) */
#define RS_LOOSE 1.0f   /* m/s: faster than that it falls or slides, and doesn't stand yet */
#define RS_HUNG 0.5f    /* the share of its weight the hold may carry; more for RS_CALM, and the ground under it is gone */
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
 * after HellForge did, so on a slope a craft whose speed alone is cancelled creeps down it. On a deck DkStay holds it. */
static void RsSpot(MvUnit* m, const float v[3], int stands, float back[2])
{
    if (m->deck.share > 0) stands = 0;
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

static int RsDriven(const MvUnit* m)
{
    return m->throttle != 0 || m->steer != 0 || m->strafe != 0 || m->speed != 0 || m->side != 0 || m->turning != 0;
}
/* The small turn, in world axes, from the pose w to the pose s. */
static void RsTurnTo(const float w[16], const float s[16], float turn[3])
{
    for (int i = 0; i < 3; i++) turn[i] = 0;
    for (int a = 0; a < 3; a++)
        for (int i = 0; i < 3; i++) turn[i] += 0.5f * (w[4 * a + (i + 1) % 3] * s[4 * a + (i + 2) % 3] - w[4 * a + (i + 2) % 3] * s[4 * a + (i + 1) % 3]);
}
/* How long the hold of a vehicle that stopped by itself (RsStand) has carried it, `lift` m/s in this update: for RS_CALM, and
 * it lets go. A set-down's hold (Gabriel's Ark) keeps its pose whatever is under it, as before. */
static void RsHung(MvUnit* m, float lift, float dt)
{
    if (!m->stand.own) return;
    m->stand.hung = lift > RS_HUNG * MV_G * dt ? m->stand.hung + dt : fmaxf(m->stand.hung - dt, 0);
}

/* A unit a mod set down with entity_set_down keeps that pose, height and lean too, until it is first driven; 1 while it does.
 * A long body on four stiff wheels stands on two opposite ones on uneven ground and rocks onto a third: the Ark went from
 * 0.5 to 5.8 degrees in 10 s that way (simulated). Held between the two, its wheels carry it and the hold needs little force. */
static int RsSetDown(MvUnit* m, const float w[16], const float v[3], const float om[3], float mass, float dt)
{
    if (!m->set.on) return 0;
    if (RsDriven(m) || m->stand.hung > RS_CALM) { memset(&m->stand, 0, sizeof m->stand); m->set.on = 0; return 0; }
    const float* s = m->set.pose;
    const float k = fminf(RS_SET_SHARE, 30.0f * dt);
    float off[3], turn[3], arm[3] = {0};
    RsTurnTo(w, s, turn);
    for (int i = 0; i < 3; i++)
    {
        off[i] = s[12 + i] - w[12 + i];
        for (int a = 0; a < 3; a++) arm[i] += w[4 * a + i] * m->set.balance[a];
    }
    const float away = sqrtf(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]), wide = sqrtf(turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2]);
    const float pull = away * RS_SET > RS_STILL ? RS_STILL / away : RS_SET, wind = wide * RS_SET > RS_SET_TURN ? RS_SET_TURN / wide : RS_SET;
    float j[3], t[3] = {0};
    for (int i = 0; i < 3; i++) /* v is the balance point's, the pose the root's */
        j[i] = mass * k * (pull * off[i] - (v[i] - (om[(i + 1) % 3] * arm[(i + 2) % 3] - om[(i + 2) % 3] * arm[(i + 1) % 3])));
    for (int a = 0; a < 3; a++)
    {
        const float* e = w + 4 * a; /* right: pitch, ahead: roll, up: yaw */
        float spin = 0;
        for (int i = 0; i < 3; i++) spin += e[i] * k * (wind * turn[i] - om[i]);
        for (int i = 0; i < 3; i++) t[i] += e[i] * spin * mass * m->set.inertia[2 - a];
    }
    RsHung(m, j[2] / mass, dt);
    HvPush(m, j, NULL);
    g_hvAngular(m->body, t);
    return 1;
}

/* The middle of the poses it swung through: its mean directions made square, and its mean place. */
static void RsMiddle(const MvStand* n, float s[16])
{
    const float *u = n->up, *a = n->ahead, uu = u[0] * u[0] + u[1] * u[1] + u[2] * u[2], ua = (u[0] * a[0] + u[1] * a[1] + u[2] * a[2]) / uu;
    const float f[3] = {a[0] - ua * u[0], a[1] - ua * u[1], a[2] - ua * u[2]}, fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]), ul = sqrtf(uu);
    memset(s, 0, 16 * sizeof *s);
    for (int i = 0; i < 3; i++) { s[4 + i] = f[i] / fl; s[8 + i] = u[i] / ul; s[12 + i] = n->from[i] + n->off[i] / n->time; }
    for (int i = 0; i < 3; i++) s[i] = s[4 + (i + 1) % 3] * s[8 + (i + 2) % 3] - s[4 + (i + 2) % 3] * s[8 + (i + 1) % 3];
    s[15] = 1;
}

/* A tracked vehicle that stands keeps the middle of its last swings, as one set down does, until it is driven. Its wheels are
 * thin rays on stiff springs: at a rock's edge one is on the rock or beside it and nothing between, so a long hull has no pose
 * to rest in and rocks for good (the 22 m Bastille by 2 to 8 degrees, run 207d). */
static void RsStand(MvUnit* m, const MvDef* def, const float w[16], const float v[3], float dt)
{
    MvStand* n = &m->stand;
    if (def->asked != HF_MOVE_TRACKS) return;
    if (RsDriven(m) || v[0] * v[0] + v[1] * v[1] + v[2] * v[2] > RS_LOOSE * RS_LOOSE) { memset(n, 0, sizeof *n); return; }
    if ((n->age += dt) < RS_CALM) return;
    if (!n->own) { memcpy(n->from, w + 12, 12); n->own = 1; }
    for (int i = 0; i < 3; i++) { n->ahead[i] += w[4 + i] * dt; n->up[i] += w[8 + i] * dt; n->off[i] += (w[12 + i] - n->from[i]) * dt; }
    if ((n->time += dt) < RS_MEAN) return;
    memset(&m->set, 0, sizeof m->set);
    RsMiddle(n, m->set.pose);
    for (int i = 0; i < 3; i++) m->set.inertia[i] = def->def.unit_inertia[i] > 0 ? def->def.unit_inertia[i] : 2.0f;
    m->set.on = 1;
    ApiLog(def->mod, "mover: unit %u stands: it keeps this pose until it is driven (leaning %.1f degrees)", m->entity,
        (double)(acosf(MvClamp(m->set.pose[10], -1, 1)) * MV_RAD));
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
