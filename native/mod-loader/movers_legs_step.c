/* SDK 101: how the feet of legs that find the ground step (docs/modding/legs.md "Feet on the ground"). A planted foot stays on
 * its spot in the world while the body moves and turns over it; a swinging one goes to where the body will want it. Legs
 * without ground_up or ground_down keep the gait's fixed sweep (LgFoot). Included by movers_legs_pose.c. */

#define LG_SHORT 0.25f /* the shortest step, as a share of the stride: slower than this a walker steps less often */
#define LG_LOW 0.35f   /* the lowest step, as a share of the lift: a short first step still clears the ground, or it looks dragged */
#define LG_DRAG 0.75f  /* of the stride: farther from its standing point a planted foot is dragged along */
#define LG_HASTE 1.8f  /* times its gait's pace it steps at most, to lift a foot that falls behind (LgEarly) */
#define LG_URGENT 3.6f /* times its gait's pace a leg would need: about to be dragged, so it needn't wait for the others (LgEarly) */
#define LG_DRAGS 30.0f /* the same for one that is dragged in a moment: of six legs or more one over half may lift, or it slides (LgEarly) */
#define LG_EASE_OFF 0.3f   /* of its gait's pace: how much slower a leg goes that stepped early, until it is back in its gait's time (LgEarly) */
#define LG_LET_GO 0.1f /* of its swing: a foot that is clear of its spot lets go of it over this, or its body carries it along low over the ground */
#define LG_CLEAR 0.3f  /* m over its spot a foot is clear of it, or half its lift where that is less (LgHeld) */
#define LG_HOLD 0.3f   /* of its swing: it lets go by then however low it is, to get to its next spot */
#define LG_SET_DOWN 0.03f /* m over the ground a foot of a walker that has stopped is down (LgSettle) */
#define LG_DODGE 3.0f  /* strides a second a swinging foot's way moves aside for what stands on its spot (movers_legs_way.c) */

static int LgGrounded(const HfLegsDef* d) { return d->ground_up > 0 || d->ground_down > 0; }

/* A leg's place in its cycle: 0 .. 1 of its swing in *u, or 0 returned while it is planted. */
static int LgSwings(const LgUnit* s, const HfLegsDef* d, uint32_t i, float* u)
{
    const float duty = LgDutyOf(d, s->kind);
    float lp = s->phase + s->legOff[i] + s->early[i];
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

/* How much faster than its gait has it a leg must step for its planted foot to lift before the body has left it LG_DRAG behind, as
 * when a turn is flipped in full walk; 0 for one that swings. */
static float LgLate(const LgUnit* s, const HfLegsDef* d, uint32_t i)
{
    const float duty = LgDutyOf(d, s->kind), most = 0.95f * LG_DRAG * d->stride, cycle = d->stride * fmaxf(s->gait, LG_SHORT) / duty;
    float u, e[2], lp = s->phase + s->legOff[i] + s->early[i];
    if (((s->disabled >> i) & 1) || LgSwings(s, d, i, &u)) return 0;
    lp -= floorf(lp);
    LgSweep(s->way, d, (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot, e);
    /* it goes -e a metre walked: how far until it is `most` from its standing point */
    const float x = s->step[i][0], y = s->step[i][1], b = -(x * e[0] + y * e[1]), a = e[0] * e[0] + e[1] * e[1];
    if (a < 1e-4f) return 0;
    const float room = (sqrtf(fmaxf(b * b + a * (most * most - x * x - y * y), 0)) - b) / a;
    return (duty - lp) * cycle / fmaxf(room, 0.01f);
}

/* The most legs LgEarly has in the air: one more than the gait, no more than half of many legs. Two are always allowed. With two
 * for any number, eight legs had none to spare as a turn flipped, and dragged their feet. */
static uint32_t LgMostUp(const LgUnit* s, const HfLegsDef* d)
{
    const uint32_t gait = (uint32_t)lroundf((float)d->leg_count * (1.0f - LgDutyOf(d, s->kind))), half = d->leg_count / 2;
    const uint32_t most = gait + 1 < half ? gait + 1 : half;
    return most > 2 ? most : 2;
}

/* The cycle moves on by `pace`, up to LG_HASTE times as fast for a leg that is late. One that this doesn't help lifts out of turn,
 * with at most LgMostUp in the air (half its legs for one that is LG_URGENT, one more for LG_DRAGS), and falls back into its gait's time after. */
static void LgEarly(LgUnit* s, const HfLegsDef* d, float pace)
{
    float late[HF_LEGS_MAX], haste = 1, u;
    uint32_t up = 0;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        late[i] = LgLate(s, d, i);
        haste = fmaxf(haste, late[i]);
        up += (uint32_t)LgSwings(s, d, i, &u);
    }
    haste = fminf(haste, LG_HASTE);
    const uint32_t most = LgMostUp(s, d), half = d->leg_count / 2 > 2 ? d->leg_count / 2 : 2;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        if (late[i] > haste && up < (late[i] > LG_DRAGS && d->leg_count >= 6 ? half + 1 : late[i] > LG_URGENT ? half : most))
        {
            float lp = s->phase + s->legOff[i] + s->early[i];
            lp -= floorf(lp);
            s->early[i] += fminf(pace * (late[i] - haste), LgDutyOf(d, s->kind) - lp);
        }
        else if (late[i] > 0 && late[i] < 1 - LG_EASE_OFF) s->early[i] = fmaxf(s->early[i] - LG_EASE_OFF * pace, 0);
    }
    s->phase += pace * haste;
}

/* How far a foot at u of its swing is over the way from its spot to the next, m. */
static float LgArc(const HfLegsDef* d, uint32_t kind, float u) { return LgLiftOf(d, kind) * powf(fmaxf(0.0f, sinf(MV_PI * u)), 1.2f); }

/* How much of its body's way a lifting foot at u of its swing still makes up for: 1 while it stands or rises straight up over its
 * spot, then less until it swings freely. */
static float LgHeld(LgUnit* s, const HfLegsDef* d, uint32_t i, float u)
{
    const float clear = fminf(LG_CLEAR, 0.5f * LgLiftOf(d, s->kind) * s->raise);
    if (s->let[i] <= 0 && (u >= LG_HOLD || LgArc(d, s->kind, u) * s->raise >= clear)) s->let[i] = fmaxf(u, 1e-3f);
    return s->let[i] > 0 ? fmaxf(1 - (u - s->let[i]) / LG_LET_GO, 0) : 1;
}

/* 1 while a foot is in the air. */
static int LgAloft(const LgUnit* s, const HfLegsDef* d)
{
    float u;
    for (uint32_t i = 0; i < d->leg_count; i++) if (LgSwings(s, d, i, &u)) return 1;
    return 0;
}

/* A walker that stops lets the feet it has in the air down where they are, part way through their swing. Each stands from then on: as
 * at the end of its stance, or at the start of the next one past the middle of its swing. Left in its swing it had let go of its spot
 * already, and as the walker set off again its body carried it along until it had risen. */
static void LgSettle(LgUnit* s, const HfLegsDef* d)
{
    const float duty = LgDutyOf(d, s->kind);
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        float u;
        if (!LgSwings(s, d, i, &u) || LgArc(d, s->kind, u) * s->raise > LG_SET_DOWN) continue;
        const float lp = duty + u * (1 - duty);
        s->legOff[i] += (u < 0.5f ? duty - 0.01f : 1 + 1e-3f) - lp;
        s->legOff[i] -= floorf(s->legOff[i]);
    }
}

/* The cycle moved on, and each foot with it. It steps at the rate that suits the length of its steps now, and stands as it
 * stopped. The cycle always runs forward: where a foot steps to follows the body's way. */
static void LgStep(LgUnit* s, const HfLegsDef* d, const float gone[3], float k, float dt)
{
    for (int i = 0; i < 3; i++) s->way[i] += (gone[i] / dt - s->way[i]) * k;
    const float step = fmaxf(hypotf(s->way[0], s->way[1]), fabsf(s->way[2]) * d->turn_reach);
    s->gait += ((step > 0.15f ? fminf(step / d->speed, 1.0f) : 0.0f) - s->gait) * k;
    s->raise += ((step > 0.15f ? fmaxf(fminf(step / d->speed, 1.0f), LG_LOW) : 0.0f) - s->raise) * k;
    /* from a stand the first foot rises at once: as it grew from nothing, a step went ahead before it went up */
    if (step > 0.15f && s->raise < LG_LOW && !LgAloft(s, d)) s->raise = LG_LOW;
    if (step <= 0.15f) LgSettle(s, d);
    else LgEarly(s, d, step * LgDutyOf(d, s->kind) * dt / (d->stride * fmaxf(s->gait, LG_SHORT)));
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        const float* base = (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot;
        float u, e[2];
        if (!LgSwings(s, d, i, &u)) { LgPlant(d, base, gone, s->step[i]); memcpy(s->off[i], s->step[i], sizeof s->off[i]); s->let[i] = 0; continue; }
        const float held = LgHeld(s, d, i, u), by[3] = {gone[0] * held, gone[1] * held, gone[2] * held};
        if (held > 0) LgPlant(d, base, by, s->off[i]);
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
