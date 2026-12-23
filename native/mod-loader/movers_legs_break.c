/* SDK 103: a leg that breaks off (legs_disable HF_LEG_OFF_KNEE, HF_LEG_OFF_HIP; docs/modding/legs.md). The part that comes
 * off stays the walker's own joints, mesh and hit shapes: they leave the leg and follow three points that fall, tumble and
 * lie on the ground. Every machine works its own copy out from the same leg. Reads no game state, so the fixtures run it.
 * Included by movers_legs_pose.c. */

#define LG_STEP_S 0.005f    /* one step of a falling part */
#define LG_SIDE 1.0f        /* m a shin's third point stands beside it, so its roll is known */
#define LG_GRIP 0.5f        /* friction of steel on soil */
#define LG_SHOVE 3.5f       /* m/s a whole leg is pushed out of its socket: it lands beside the hull, not under it */
#define LG_TIP 1.2f         /* and its knee to one side */
#define LG_CALM 0.15f       /* m/s: slower than this for LG_CALM_S, it lies */
#define LG_CALM_S 0.4f
#define LG_FALL_S 12.0f     /* the longest fall, down a cliff */
#define LG_LIE_S 20.0f      /* HfLegsDef.break_lie's default */
#define LG_THICK 0.3f       /* and break_radius's */
#define LG_SINK_MPS 0.7f    /* how fast a part goes into the ground at the end */
#define LG_FAR 40.0f        /* m from its walker: past this it sinks at once (its mesh is culled with the walker) */
#define LG_UNDER 25.0f      /* m under the walker a part that is gone waits, where nothing sees or hits it */

typedef struct LgPiece
{
    float at[3][3], v[3][3];   /* the break, the knee or the foot, and the foot or a point beside the shin (world) */
    float apart[3];            /* their distances: 0-1, 1-2, 2-0 */
    float part[2][12];         /* the femur's and tibia's rows and point in the piece's frame */
    float ground[3], rise[3];  /* the ground's height under each point, and how high over it the point lies at rest */
    float age, calm, lay, sunk;
    uint8_t live, gone;
} LgPiece;

/* The piece's frame from its points: rows (along 0-1, square to it toward 2, the third), then point 0. */
static void LgPieceFrame(const float at[3][3], float f[12])
{
    float to[3];
    LgSub(at[1], at[0], f); LgNorm(f);
    LgSub(at[2], at[0], to);
    LgCross(f, to, f + 6); LgNorm(f + 6);
    LgCross(f + 6, f, f + 3);
    memcpy(f + 9, at[0], 12);
}

/* A pose (4x4, rows and point) in the frame f, as rows and point, and back. */
static void LgInto(const float f[12], const float w[16], float out[12])
{
    float d[3];
    for (int r = 0; r < 3; r++) for (int k = 0; k < 3; k++) out[3 * r + k] = LgDot(w + 4 * r, f + 3 * k);
    LgSub(w + 12, f + 9, d);
    for (int k = 0; k < 3; k++) out[9 + k] = LgDot(d, f + 3 * k);
}
static void LgOutOf(const float f[12], const float p[12], float w[16])
{
    memset(w, 0, 64);
    w[15] = 1;
    for (int r = 0; r < 4; r++)
        for (int k = 0; k < 3; k++) w[4 * r + k] = p[3 * r] * f[k] + p[3 * r + 1] * f[3 + k] + p[3 * r + 2] * f[6 + k] + (r == 3 ? f[9 + k] : 0);
}

/* How fast the break end must go for a part standing on its foot to topple over it, away from the walker (m/s): what
 * lifts its middle over the foot, and half as much again. */
static float LgTopple(const float at[3][3], const float foot[3], float reach)
{
    float mid[3], sum = 0;
    for (int k = 0; k < 3; k++) mid[k] = (at[0][k] + at[1][k] + at[2][k]) / 3 - foot[k];
    for (int i = 0; i < 3; i++)
    {
        float arm[3];
        LgSub(at[i], foot, arm);
        sum += LgDot(arm, arm) / (reach * reach);
    }
    return 1.4f * sqrtf(6 * MV_G * fmaxf(LgLen(mid) - mid[2], 0) / fmaxf(sum, 0.1f));
}

/* The three points of what comes off a leg (path: hip, knee and foot; out: away from the walker), and how high each lies. */
static void LgPoints(LgPiece* p, int hip, const float path[3][3], const float out[3], float thick)
{
    memcpy(p->at, path[hip ? 0 : 1], 24);
    if (hip) memcpy(p->at[2], path[2], 12);
    else
    {
        float along[3], side[3];
        LgSub(path[2], path[1], along); LgNorm(along);
        for (int k = 0; k < 3; k++) side[k] = out[k] - LgDot(out, along) * along[k];
        LgNorm(side);
        for (int k = 0; k < 3; k++) p->at[2][k] = 0.5f * (path[1][k] + path[2][k]) + LG_SIDE * side[k];
    }
    for (int i = 0; i < 3; i++)
    {
        float d[3];
        LgSub(p->at[(i + 1) % 3], p->at[i], d);
        p->apart[i] = LgLen(d);
        p->rise[i] = thick;
        p->ground[i] = -INFINITY;
    }
    if (!hip) p->rise[2] = 0; /* the point beside a shin is no part of it */
}

/* A whole leg is shoved out and drops, its knee pushed to one side so it doesn't stay standing as an arch: a front leg's to
 * the front, a rear one's to the rear. */
static void LgShove(LgPiece* p, const float out[3], const float over[3], const float from[3], float speed)
{
    float side[3];
    LgSub(p->at[0], from, side);
    const float tip = LgDot(over, side) < 0 ? -LG_TIP : LG_TIP;
    for (int k = 0; k < 3; k++)
    {
        p->v[0][k] = p->v[1][k] = p->v[2][k] = out[k] * speed;
        p->v[1][k] += over[k] * tip;
    }
}

/* A leg as it stands: its hip, knee and foot, and its joints' poses, world. */
typedef struct LgStands { float path[3][3], femur[16], tibia[16]; } LgStands;

/* A part comes off a leg. from: the walker's middle, world; v: the walker's speed; fling: HfLegsDef.break_fling. A shin topples outward over its foot. */
static void LgBreak(LgPiece* p, int hip, const LgStands* leg, const float from[3], const float v[3], float fling, float thick)
{
    const float (*path)[3] = leg->path;
    float out[3], f[12], arm[3];
    memset(p, 0, sizeof *p);
    LgSub(path[2], from, out); out[2] = 0; LgNorm(out);
    LgPoints(p, hip, path, out, thick);
    LgPieceFrame(p->at, f);
    LgInto(f, leg->femur, p->part[0]); LgInto(f, leg->tibia, p->part[1]);
    LgSub(p->at[0], path[2], arm);
    const float over[3] = {-out[1], out[0], 0}, reach = fmaxf(LgLen(arm), 0.1f), pace = 0.5f * LgLen(v); /* harder at a walk, out of the way of the legs behind it */
    if (hip) LgShove(p, out, over, from, (fling > 0 ? fling : LG_SHOVE) + pace);
    const float turn = ((fling > 0 ? fling : LgTopple(p->at, path[2], reach)) + pace) / reach;
    for (int i = 0; i < 3; i++)
    {
        float spin[3];
        LgSub(p->at[i], path[2], arm);
        LgCross(over, arm, spin);
        for (int k = 0; k < 3; k++) p->v[i][k] += (hip ? 0 : spin[k] * turn) + (LgLen(arm) > 0.01f ? v[k] : 0); /* its foot stood still */
    }
    p->live = 1;
}

/* Two points moved half way each to their distance. */
static void LgHold(float a[3], float b[3], float apart)
{
    float d[3];
    LgSub(b, a, d);
    const float l = fmaxf(LgLen(d), 1e-3f), by = 0.5f * (l - apart) / l;
    for (int k = 0; k < 3; k++) { a[k] += by * d[k]; b[k] -= by * d[k]; }
}

/* One step: fall, keep the three points apart as they were, stay on the ground and rub on it. */
static void LgFallStep(LgPiece* p, float h)
{
    float to[3][3], down[3] = {0};
    for (int i = 0; i < 3; i++)
    {
        p->v[i][2] -= MV_G * h;
        for (int k = 0; k < 3; k++) to[i][k] = p->at[i][k] + p->v[i][k] * h;
    }
    for (int pass = 0; pass < 24; pass++)
    {
        const int i = pass % 3;
        LgHold(to[i], to[(i + 1) % 3], p->apart[i]);
        /* a foot stands with its sole on the ground: its rise comes in as it falls over */
        const float least = p->ground[i] + p->rise[i] * fminf(p->age, 1);
        if (to[i][2] < least) { to[i][2] = least; down[i] = 1; }
    }
    const float rub = 3 * LG_GRIP * MV_G * h / fmaxf(down[0] + down[1] + down[2], 1); /* the points on the ground share its weight */
    for (int i = 0; i < 3; i++)
    {
        LgSub(to[i], p->at[i], p->v[i]);
        const float keep = fmaxf(0, 1 - down[i] * rub * h / fmaxf(hypotf(p->v[i][0], p->v[i][1]), 1e-6f));
        p->v[i][0] *= keep / h; p->v[i][1] *= keep / h; p->v[i][2] /= h;
        if (p->v[i][2] > 0) p->v[i][2] *= 1 - 0.5f * down[i];
        memcpy(p->at[i], to[i], 12);
    }
}

/* Its fall over dt. Once it has been slow for LG_CALM_S, or after LG_FALL_S, it lies. */
static void LgTumble(LgPiece* p, float dt)
{
    const int n = (int)ceilf(dt / LG_STEP_S);
    for (int s = 0; s < n; s++) LgFallStep(p, dt / (float)n);
    p->calm = fmaxf(fmaxf(LgLen(p->v[0]), LgLen(p->v[1])), LgLen(p->v[2])) < LG_CALM ? p->calm + dt : 0;
}

/* A part moved on by dt: it falls, lies for `lie` seconds, then goes into the ground. away: it is LG_FAR from its walker. */
static void LgPieceMove(LgPiece* p, float dt, float lie, int away)
{
    dt = p->live && !p->gone ? fminf(dt, 0.1f) : 0;
    if (dt <= 0) return;
    p->age += dt;
    if (p->calm < LG_CALM_S && p->age < LG_FALL_S) LgTumble(p, dt);
    else p->lay += dt;
    if (p->lay < lie && !away) return;
    p->sunk += LG_SINK_MPS * dt;
    const float top = fmaxf(fmaxf(p->at[0][2] - p->ground[0], p->at[1][2] - p->ground[1]), p->at[2][2] - p->ground[2]);
    p->gone = !isfinite(top) || p->sunk > fminf(top + 1.5f, 12);
}

/* A part's femur (0) or tibia (1) in the world now; root: its walker's pose. */
static void LgPieceAt(const LgPiece* p, int tibia, const float* root, float w[16])
{
    float f[12];
    LgPieceFrame(p->at, f);
    LgOutOf(f, p->part[tibia], w);
    w[14] -= p->sunk;
    if (p->gone) { memcpy(w + 12, root + 12, 12); w[14] -= LG_UNDER; }
}

/* A world pose as a local one under its parent's world pose. */
static void LgUnderParent(const float parent[16], const float w[16], HfJointPose* out)
{
    float f[12], in[12];
    for (int r = 0; r < 4; r++) memcpy(f + 3 * r, parent + 4 * r, 12);
    for (int r = 0; r < 3; r++) LgNorm(f + 3 * r);
    LgInto(f, w, in);
    memset(out, 0, sizeof *out);
    memcpy(out->axes, in, sizeof out->axes);
    memcpy(out->position, in + 9, 12);
    out->scale[0] = out->scale[1] = out->scale[2] = 1;
}
