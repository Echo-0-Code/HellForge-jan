/* SDK 101: how the feet of legs that find the ground step (docs/modding/legs.md "Feet on the ground"). A planted foot stays on
 * its spot in the world while the body moves and turns over it; a swinging one goes to where the body will want it. Legs
 * without ground_up or ground_down keep the gait's fixed sweep (LgFoot). Included by movers_legs_pose.c. */

#define LG_SHORT 0.25f /* the shortest step, as a share of the stride: slower than this a walker steps less often */
#define LG_DRAG 0.75f  /* of the stride: farther from its standing point a planted foot is dragged along */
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

/* The cycle moved on, and each foot with it. It steps at the rate that suits the length of its steps now, and stands as it
 * stopped. The cycle always runs forward: where a foot steps to follows the body's way. */
static void LgStep(LgUnit* s, const HfLegsDef* d, const float gone[3], float k, float dt)
{
    for (int i = 0; i < 3; i++) s->way[i] += (gone[i] / dt - s->way[i]) * k;
    const float step = fmaxf(hypotf(s->way[0], s->way[1]), fabsf(s->way[2]) * d->turn_reach);
    s->gait += ((step > 0.15f ? fminf(step / d->speed, 1.0f) : 0.0f) - s->gait) * k;
    s->phase += (step > 0.15f ? step : 0.0f) * LgDutyOf(d, s->kind) * dt / (d->stride * fmaxf(s->gait, LG_SHORT));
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
