/* SDK 116: a walker that falls over (legs_topple; docs/modding/legs.md). Its body turns about the edge its standing feet
 * make on the side it falls to, as a rigid body under its own weight, and comes to lie where its hull's lower edge meets
 * the ground. The legs are its children and go with it. Poses only: the physics body stays as it stood. Every machine
 * works its own copy out. Reads no game state, so the fixtures run it. Included by movers_legs_pose.c. */

#define LG_TIP_ARM 0.5f /* m its weight stands past the edge at least, so it falls even with a foot out that way */

typedef struct LgTip
{
    float dir[2];      /* the way it falls, root frame (x right, y ahead), unit length; 0, 0: it stands */
    float pivot;       /* m from the root along dir: the edge it turns about */
    float high;        /* m its weight stands over the ground */
    float stop;        /* radians it comes to lie at */
    float angle, rate; /* now */
} LgTip;

/* lost: a bit for each leg that carries nothing. sunk: m the body stands lower than at rest (braced). */
static void LgTipStart(LgTip* t, const HfLegsDef* d, uint32_t lost, float right, float ahead, float sunk)
{
    const float l = hypotf(right, ahead);
    memset(t, 0, sizeof *t);
    if (!(l > 1e-3f)) return;
    const float x = right / l, y = ahead / l;
    float edge = -INFINITY, hips = 0;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        float hip[2], foot[2];
        LgToRoot(d, d->legs[i].hip, &hip[0], &hip[1]); LgToRoot(d, d->legs[i].foot, &foot[0], &foot[1]);
        hips = fmaxf(hips, hip[0] * x + hip[1] * y);
        if (!((lost >> i) & 1)) edge = fmaxf(edge, foot[0] * x + foot[1] * y);
    }
    const float reach = d->belly_wide > 0 ? fabsf(x) * d->belly_wide + fmaxf(y * d->belly_front, y * d->belly_rear) : hips;
    const float low = fmaxf((d->belly_wide > 0 ? d->belly_z : d->body_at[2]) - sunk, 0.5f);
    t->dir[0] = x; t->dir[1] = y;
    t->pivot = isfinite(edge) ? fminf(edge, -LG_TIP_ARM) : -LG_TIP_ARM;
    t->high = fmaxf(d->body_at[2] - sunk, low);
    t->stop = atan2f(low, fmaxf(reach - t->pivot, 0.5f));
}

static void LgTipStep(LgTip* t, float dt)
{
    if (!(t->stop > 0) || t->angle >= t->stop || !(dt > 0)) return;
    const float out = -t->pivot, lever = out * cosf(t->angle) + t->high * sinf(t->angle);
    t->rate += MV_G * lever / (out * out + t->high * t->high) * dt;
    t->angle = fminf(t->angle + t->rate * dt, t->stop);
    if (t->angle >= t->stop) t->rate = 0;
}

/* v turned the angle it has fallen, about the edge `from` m along dir. */
static void LgTipTurn(const LgTip* t, float v[3], float from)
{
    const float along = v[0] * t->dir[0] + v[1] * t->dir[1] - from, up = v[2], c = cosf(t->angle), s = sinf(t->angle);
    const float by = along * c + up * s - along;
    v[0] += by * t->dir[0]; v[1] += by * t->dir[1];
    v[2] = up * c - along * s;
}

/* The body joint's pose, in the root's frame, as far over as the walker has fallen. */
static void LgTipPose(const LgTip* t, HfJointPose* body)
{
    if (!(t->angle > 0)) return;
    LgTipTurn(t, body->position, t->pivot);
    for (int r = 0; r < 3; r++) LgTipTurn(t, body->axes + 3 * r, 0);
}
