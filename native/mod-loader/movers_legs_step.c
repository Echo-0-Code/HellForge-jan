/* SDK 101: how the feet of legs that find the ground step (docs/modding/legs.md "Feet on the ground"). A planted foot stays on
 * its spot in the world while the body moves and turns over it; a swinging one goes to where the body will want it. Legs
 * without ground_up or ground_down keep the gait's fixed sweep (LgFoot). Included by movers_legs_pose.c. */

#define LG_SHORT 0.25f /* the shortest step, as a share of the stride: slower than this a walker steps less often */
#define LG_LOW 0.35f   /* the lowest step, as a share of the lift: a short first step still clears the ground, or it looks dragged */
#define LG_DRAG 0.75f  /* of the stride: farther from its standing point a planted foot is dragged along */
#define LG_HASTE 1.8f  /* times its gait's pace it steps at most, to lift a foot that falls behind (LgHurry) */
#define LG_DODGE 3.0f  /* strides a second a swinging foot's way moves aside for what stands on its spot (movers_legs_way.c) */

static int LgGrounded(const HfLegsDef* d) { return d->ground_up > 0 || d->ground_down > 0; }

/* A leg's place in its cycle: 0 .. 1 of its swing in *u, or 0 returned while it is planted. */
static int LgSwings(const LgUnit* s, const HfLegsDef* d, uint32_t i, float* u)
{
    const float duty = LgDutyOf(d, s->kind);
    float lp = s->phase + s->legOff[i];
    lp -= floorf(lp);
    *u = lp < duty ? 0 : (lp - duty) / (1.0f - duty);
    return lp >= duty;
}

/* How far ahead of its standing point p (root frame) a foot comes down, in half steps, along the frame's x and y: the way the
 * body goes over it, its turn in it. */
static void LgSweep(const float way[3], const HfLegsDef* d, const float p[3], float e[2])
{
    const int fwd = (d->flags & HF_LEGS_X_FORWARD) != 0;
    const float step = fmaxf(fmaxf(hypotf(way[0], way[1]), fabsf(way[2]) * d->turn_reach), 0.15f);
    const float right = fwd ? -p[1] : p[0], ahead = fwd ? p[0] : p[1];
    const float a = (way[0] + way[2] * right) / step, r = (way[1] - way[2] * ahead) / step;
    e[0] = fwd ? a : r; e[1] = fwd ? -r : a;
}

/* A planted foot kept on its spot: `gone` is what its root moved since, ahead and to the right (m), and turned (radians). */
static void LgPlant(const HfLegsDef* d, const float base[3], const float gone[3], float step[2])
{
    const int fwd = (d->flags & HF_LEGS_X_FORWARD) != 0;
    const float x = base[0] + step[0], y = base[1] + step[1], c = cosf(gone[2]), n = sinf(gone[2]);
    const float right = fwd ? -y : x, ahead = fwd ? x : y;
    const float r = right * c + ahead * n - gone[1], a = ahead * c - right * n - gone[0];
    step[0] = (fwd ? a : r) - base[0]; step[1] = (fwd ? -r : a) - base[1];
    const float l = hypotf(step[0], step[1]), most = LG_DRAG * d->stride;
    if (l > most) { step[0] *= most / l; step[1] *= most / l; }
}

/* How much faster it steps than its gait has it, 1 .. LG_HASTE: a planted foot whose turn to swing would come only after the
 * body has left it LG_DRAG behind, as when a turn is flipped in full walk, gets it in time. */
static float LgHurry(const LgUnit* s, const HfLegsDef* d)
{
    const float duty = LgDutyOf(d, s->kind), most = 0.95f * LG_DRAG * d->stride, cycle = d->stride * fmaxf(s->gait, LG_SHORT) / duty;
    float haste = 1;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        float u, e[2], lp = s->phase + s->legOff[i];
        if (((s->disabled >> i) & 1) || LgSwings(s, d, i, &u)) continue;
        lp -= floorf(lp);
        LgSweep(s->way, d, (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot, e);
        /* it goes -e a metre walked: how far until it is `most` from its standing point */
        const float x = s->step[i][0], y = s->step[i][1], b = -(x * e[0] + y * e[1]), a = e[0] * e[0] + e[1] * e[1];
        if (a < 1e-4f) continue;
        const float room = (sqrtf(fmaxf(b * b + a * (most * most - x * x - y * y), 0)) - b) / a;
        haste = fmaxf(haste, (duty - lp) * cycle / fmaxf(room, 0.01f));
    }
    return fminf(haste, LG_HASTE);
}

/* The cycle moved on, and each foot with it. It steps at the rate that suits the length of its steps now, and stands as it
 * stopped. The cycle always runs forward: where a foot steps to follows the body's way. */
static void LgStep(LgUnit* s, const HfLegsDef* d, const float gone[3], float k, float dt)
{
    for (int i = 0; i < 3; i++) s->way[i] += (gone[i] / dt - s->way[i]) * k;
    const float step = fmaxf(hypotf(s->way[0], s->way[1]), fabsf(s->way[2]) * d->turn_reach);
    s->gait += ((step > 0.15f ? fminf(step / d->speed, 1.0f) : 0.0f) - s->gait) * k;
    s->raise += ((step > 0.15f ? fmaxf(fminf(step / d->speed, 1.0f), LG_LOW) : 0.0f) - s->raise) * k;
    s->phase += (step > 0.15f ? step : 0.0f) * LgDutyOf(d, s->kind) * dt / (d->stride * fmaxf(s->gait, LG_SHORT)) * LgHurry(s, d);
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        const float* base = (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot;
        float u, e[2];
        if (!LgSwings(s, d, i, &u)) { LgPlant(d, base, gone, s->step[i]); memcpy(s->off[i], s->step[i], sizeof s->off[i]); continue; }
        LgSweep(s->way, d, base, e);
        for (int c = 0; c < 2; c++)
        {
            const float by = s->dodgeTo[i][c] - s->dodge[i][c], most = LG_DODGE * d->stride * dt;
            s->dodge[i][c] += fminf(fmaxf(by, -most), most);
            s->step[i][c] = s->off[i][c] + (0.5f * e[c] * d->stride * s->gait + s->dodge[i][c] - s->off[i][c]) * u * u * (3 - 2 * u);
        }
    }
}

/* Where a swinging foot comes down, in the root frame as it is now: half a step on from its standing point, and the way the
 * body still travels until then. */
static void LgLanding(const LgUnit* s, const HfLegsDef* d, uint32_t i, const float foot[3], float out[3])
{
    const float* base = (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot;
    float u, e[2];
    memcpy(out, foot, 12);
    if (!LgSwings(s, d, i, &u)) return;
    const float duty = LgDutyOf(d, s->kind), left = (1.0f - u) * (1.0f - duty) / duty;
    LgSweep(s->way, d, base, e);
    for (int k = 0; k < 2; k++) out[k] = base[k] + e[k] * d->stride * (0.5f + left) * s->gait + s->dodgeTo[i][k];
}
