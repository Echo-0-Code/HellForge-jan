/* SDK 102: a walker's body rides on its feet (HfLegsDef.body_sink, docs/modding/legs.md). HellForge carries the body at its
 * standing height over the mean ground under them. The unit's own wheels, under its outer feet, would lift it onto the
 * highest rock instead, so their springs are shortened and slack while it does; they catch it when its feet lose the
 * ground. Included by movers_legs.c. */

#define LG_RIDE 3.0f       /* 1/s: a 1 m rock under one foot of four lifts the body 0.25 m in about a second */
#define LG_RIDE_FALL 6.0f  /* m/s2 it goes down at most: under gravity, so the legs always carry some of it */
#define LG_DROP 2.0f       /* times as quick as LG_RIDE it comes down while a foot can't reach its ground from here */
#define LG_DROP_FALL 0.9f  /* of gravity, at most, then */

/* The most its keel makes it rise from here (m): until its lowest foot is at the end of its reach. Up to SDK 112's first build a
 * quarter of its feet could lose the ground for it, and hung up to 2 m over it (Argo, runs 510 and 511b); now a foot looks for
 * higher ground instead (LgApart). */
static float LgRideMost(const HfLegsDef* d, const float* root, const float p[HF_LEGS_MAX][3], uint32_t n)
{
    float low = INFINITY;
    for (uint32_t i = 0; i < n; i++)
    {
        const float over = p[i][2] - root[14] + (root[8] * (p[i][0] - root[12]) + root[9] * (p[i][1] - root[13])) / fmaxf(root[10], 0.5f);
        low = fminf(low, over);
    }
    return low + LG_BELLY_REACH * d->ground_down;
}

/* How far the body is under where it should ride (m): its standing height over the mean ground under its n feet at p, and so much
 * higher or lower that the highest and the lowest of them reach their ground. need: what its keel needs at least (LgBelly). */
static float LgRideOff(const HfLegsDef* d, const float* root, const float p[HF_LEGS_MAX][3], uint32_t n, float need)
{
    float mean = 0, high = -INFINITY, low = INFINITY;
    const float up = LG_REACH * d->ground_up, down = LG_REACH * d->ground_down;
    for (uint32_t i = 0; i < n; i++)
    {
        /* its ground over the body's own plane, straight up */
        const float over = p[i][2] - root[14] + (root[8] * (p[i][0] - root[12]) + root[9] * (p[i][1] - root[13])) / fmaxf(root[10], 0.5f);
        mean += fminf(fmaxf(over, -d->ground_down), d->ground_up) / (float)n;
        high = fmaxf(high, over); low = fminf(low, over);
    }
    /* `off` in low + down .. high - up keeps both within reach; with no such place it is halfway */
    const float least = high - up, most = low + down;
    const float off = least > most ? 0.5f * (least + most) : fminf(fmaxf(mean, least), most);
    return need > off ? fmaxf(off, fminf(need, LgRideMost(d, root, p, n))) : off;
}

#define LG_ASKEW 0.15f /* rise per metre its body tilts past the lean its feet give it (LgLean) that still counts */

/* A walker's root as its ride height is found from. Tipped by something under its hull, its low feet would be metres in the ground,
 * and the push that frees them throws it up: so its plane is taken near the lean it is held at. */
static void LgUpright(const LgUnit* s, const HfLegsDef* d, const float* root, float out[16])
{
    float by[2];
    memcpy(out, root, 16 * sizeof *out);
    if (!(d->level > 0)) return;
    for (int k = 0; k < 2; k++) by[k] = -root[8 + k] / fmaxf(root[10], 0.1f) - s->lean[k];
    const float l = hypotf(by[0], by[1]);
    if (l <= LG_ASKEW) return;
    for (int k = 0; k < 2; k++) out[8 + k] = -(s->lean[k] + by[k] * LG_ASKEW / l);
    out[10] = 1;
    LgNorm(out + 8);
}

/* HfLegsDef.body_sink: the push up (m/s2, its weight in it) that brings a body moving at v to where it rides (LgRideOff), a
 * swinging foot counted where it lands. It rises and falls with the slope it walks on, or it would trail it. 0 returned with
 * fewer than three feet on known ground: then only its wheels hold it. */
static int LgRidePush(const LgUnit* s, const HfLegsDef* d, const float* root, const float v[3], float* push)
{
    float slope[2], p[HF_LEGS_MAX][3], flat[16];
    if (!LgSlope(s, d, root, slope)) return 0;
    LgUpright(s, d, root, flat);
    const float need = d->belly_over > 0 && s->bellyAge > 0 ? s->belly - root[14] - d->body_over : -INFINITY;
    const float miss = LgRideOff(d, flat, p, LgSpots(s, d, flat, p), need) + d->body_over, rate = slope[0] * v[0] + slope[1] * v[1];
    /* a foot it can't reach from here hangs in the air until the body is down: then it drops (run836, the Jericho) */
    const int out = miss < 0 && LgRideMost(d, flat, p, LgSpots(s, d, flat, p)) < 0;
    const float quick = out ? LG_DROP * LG_RIDE : LG_RIDE, fall = out ? LG_DROP_FALL * MV_G : LG_RIDE_FALL;
    *push = MV_G + fminf(fmaxf(quick * quick * miss + 2 * quick * (rate - v[2]), -fall), MV_G);
    return 1;
}

#define LG_CUT_MPS 1.0f /* how fast its springs shorten once its feet carry it, and lengthen again */
#define LG_SLACK_S 0.5f /* s in which they go slack then, and take its weight again */
#define LG_TRY_S 1.0f   /* s its springs may not read before HellForge leaves it on them for good */
#define LG_SAG 0.15f    /* m a vehicle's springs give under its weight: shortened by less, they still carry the rest of it */

/* The push up a walker's body needs to ride on its feet, m/s2, 0 when only its wheels hold it; and its wheels' springs shortened
 * meanwhile. Without known ground, or springs it can shorten, they carry it at their full length. */
static float LgRide(MvUnit* m, const MvDef* def, const LgDef* g, const float w[16], const float v[3], float dt)
{
    float push = 0;
    int known = 0;
    if (g != NULL && g->def.body_sink > 0)
    {
        AcquireSRWLockExclusive(&g_lgLock);
        known = LgRidePush(LgUnitAt((int)(m - g_mvUnits), m, g), &g->def, w, v, &push);
        ReleaseSRWLockExclusive(&g_lgLock);
    }
    m->springs.cut = MvToward(m->springs.cut, known ? g->def.body_sink : 0, LG_CUT_MPS * dt);
    m->springs.slack = MvToward(m->springs.slack, known && m->springs.cut > LG_SAG ? 1.0f : 0, dt / LG_SLACK_S);
    const int read = WhSprings(m, m->springs.cut, m->springs.slack);
    m->springs.tried = read ? 0 : m->springs.tried + dt;
    m->springs.off = !m->springs.told && m->springs.tried > LG_TRY_S;
    if (m->springs.off) ApiLog(def->mod, "mover: unit %u: its wheels' springs don't read as reviewed (%s): it rests on them, not on its feet",
        m->entity, m->springs.fault);
    else if (read && known && !m->springs.told++) ApiLog(def->mod, "mover: unit %u rides on its feet; its wheels catch it %.1f m lower", m->entity, (double)g->def.body_sink);
    return read ? push * fminf(m->springs.cut / LG_SAG, 1.0f) : 0;
}

/* Its springs as its file has them again, while entity_set_down keeps its pose and its feet don't carry it. */
static void LgUnride(MvUnit* m, float dt)
{
    if (m->springs.struts || (m->springs.cut <= 0 && m->springs.slack <= 0)) return;
    m->springs.cut = MvToward(m->springs.cut, 0, LG_CUT_MPS * dt);
    m->springs.slack = MvToward(m->springs.slack, 0, dt / LG_SLACK_S);
    WhSprings(m, m->springs.cut, m->springs.slack);
}

/* MvBodyTick's push j given to the body, with what carries it on its feet. */
static void LgPushBody(MvUnit* m, const MvDef* def, const float w[16], const float v[3], float mass, float dt, float j[3])
{
    const LgDef* g = g_lgDefCount ? LgDefOfUnit(m) : NULL;
    if (!m->springs.off && !m->springs.struts && ((g != NULL && g->def.body_sink > 0) || m->springs.cut > 0 || m->springs.slack > 0)) j[2] += LgRide(m, def, g, w, v, dt) * mass * dt;
    HvPush(m, j, NULL);
}
