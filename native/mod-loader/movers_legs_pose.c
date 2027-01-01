/* SDK 68/83 legs maths (docs/modding/movers.md "Legs"): the gait, where each foot stands and the joint poses that put
 * it there. Reads no game state, so the fixtures run it (test/movers_test.c). Included by movers_legs.c.
 * Axes are rows (each row an axis in the parent's frame), as HfJointPose and joint_pose HF_POSE_LOCAL give them. */

#define LG_POSES (1 + 3 * HF_LEGS_MAX)
#define LG_SDK68_SIZE offsetof(HfLegsDef, flags) /* an SDK 68 mod's sizeof(HfLegsDef) */
#define LG_SDK83_END offsetof(HfLegsDef, lost_lift) /* where an SDK 83 mod's fields end; its sizeof has 4 bytes of padding more */
#define LG_SDK99_END offsetof(HfLegsDef, ground_up) /* the same for an SDK 99 mod's, also with 4 bytes of padding */
#define LG_SDK101_END offsetof(HfLegsDef, body_sink) /* an SDK 101 mod's */
#define LG_SDK102_END offsetof(HfLegsDef, break_lie) /* an SDK 102 mod's */
#define LG_SDK103_END offsetof(HfLegsDef, crush) /* an SDK 103 mod's */
#define LG_SDK106_END offsetof(HfLegsDef, belly_wide) /* an SDK 106 mod's */
#define LG_SDK112_END offsetof(HfLegsDef, on_leg) /* an SDK 112 mod's */
#define LG_STRUCK 16 /* things a walker's feet struck last (movers_legs_crush.c) */
#define LG_LOST_S 0.5f /* seconds a lost leg takes to rise, and to come back */

static float LgLen(const float a[3]) { return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
static float LgDot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void LgSub(const float a[3], const float b[3], float o[3]) { o[0] = a[0] - b[0]; o[1] = a[1] - b[1]; o[2] = a[2] - b[2]; }
static void LgCross(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static void LgNorm(float a[3]) { const float l = LgLen(a); if (l > 1e-6f) { a[0] /= l; a[1] /= l; a[2] /= l; } }

#include "movers_legs_break.c" /* SDK 103: a leg that breaks off (LgPiece) */
/* The legs' own points may have x forward and y left (HF_LEGS_X_FORWARD); the root's rows, and every speed and way, are
 * right and ahead. These two turn one into the other. */
static void LgToRoot(const HfLegsDef* d, const float p[2], float* right, float* ahead)
{
    const int fwd = (d->flags & HF_LEGS_X_FORWARD) != 0;
    *right = fwd ? -p[1] : p[0]; *ahead = fwd ? p[0] : p[1];
}
static void LgToOwn(const HfLegsDef* d, const float push[2], float out[2])
{
    const int fwd = (d->flags & HF_LEGS_X_FORWARD) != 0;
    out[0] = fwd ? push[1] : push[0]; out[1] = fwd ? -push[0] : push[1];
}

#include "movers_legs_topple.c" /* SDK 116: a walker that falls over (LgTip) */

typedef struct LgDef
{
    HfLegsDef def;
    HfMod* mod;
    uint32_t body, rise, coxa[HF_LEGS_MAX], femur[HF_LEGS_MAX], tibia[HF_LEGS_MAX], beats[2];
    float bend[HF_LEGS_MAX][3], c0[HF_LEGS_MAX][9], f0[HF_LEGS_MAX][9], t0[HF_LEGS_MAX][9]; /* rest axes in the body frame */
    int gone;            /* its mod was taken out */
    struct LgDef* next;  /* a new version's, waiting (live_slots.c) */
} LgDef;
#define LG_PEAKS 16
typedef struct LgUnit
{
    uint32_t entity, unit, disabled, kind; /* kind: 0 the first gait, 1 gait2 */
    float phase, gait, raise, speed, brace, fold, braceWant, foldWant, braceRate, last[3], lastFwd[2], bodyRest[16];
    float push[2];                         /* SDK 105, legs_push: m the body stands right and ahead of its place, over its feet */
    float legOff[HF_LEGS_MAX];             /* each leg's phase now, moving to its gait's */
    float early[HF_LEGS_MAX];              /* how far ahead of that a grounded leg is that had to step early (LgEarly) */
    float lost[HF_LEGS_MAX];               /* 0 walking .. 1 held up as a lost leg (disabled), moving there */
    float ahead[HF_LEGS_MAX], under[HF_LEGS_MAX], land[HF_LEGS_MAX]; /* SDK 101: world height of the ground under each foot and where it steps to */
    float miss[HF_LEGS_MAX];               /* seconds since a ray last found it (LG_MISS_S and over: no ground known) */
    uint32_t on[HF_LEGS_MAX];              /* the unit each foot was last found to stand on (0: the ground, or none known) */
    float ground[HF_LEGS_MAX];             /* m each foot stands over its level point */
    float from[HF_LEGS_MAX];               /* world height each foot stood at as it lifted off */
    float let[HF_LEGS_MAX];                /* how far its swing was as a lifting foot let go of its spot, 0 before (LgHeld) */
    float way[3];                          /* grounded: the body's speed ahead, to its right (m/s) and turn rate (rad/s, + left), smoothed */
    float step[HF_LEGS_MAX][2], off[HF_LEGS_MAX][2]; /* grounded: each foot from its standing point (root frame), and as it lifted off */
    float dodge[HF_LEGS_MAX][2], dodgeTo[HF_LEGS_MAX][2]; /* its step's shift off what stands there (root frame): now, and as it comes down */
    float aim[HF_LEGS_MAX][2];             /* the place in the world a swinging foot was last seen to come down on */
    float pin[HF_LEGS_MAX][2];             /* the place in the world a planted foot stands on (LgPin) */
    uint32_t picking, aimed, pinned;       /* a bit for each foot whose swing began, that has its aim, that has its pin */
    int bar, barSign[3], barTold;          /* LgBar: 1 no foothold ahead, 2 none in the turn; for the way it looked */
    uint32_t barLeg, boxed;                /* boxed: the ways found barred, from boxAt (LgBoxed) */
    float barAge, boxAt[3];
    int barHull;                           /* it is the hull that finds no way ahead, over what stands at barAt (LgBellyBars) */
    float barAt[3], belly, bellyAge;       /* belly: world height the root needs at least for its keel to clear the ground (LgBelly) */
    float bellyIn, bellyNear, bellyAt[3];  /* m the highest ground under the hull stands over its keel; the same with its way, and where */
    float peak[LG_PEAKS][3], peakAge[LG_PEAKS]; /* what stands as high as its keel, world, and s it stays known (LgPeakNote) */
    float waited; int barWait;             /* s it has waited for its body to rise over what is ahead; it does now (LgBellyBars) */
    float hullAge;                         /* s to its hull's next look for what it breaks (LgCrushHull) */
    float heldAt[2], heldFor, heldWent, heldWant; /* LgStuck's */
    int heldTold, roundTold;               /* for the log, as the two below */
    int bellyIs, bellyTold;                /* for the log: 1 it rises for that, 2 its keel is in it (LgBellyLog) */
    int round;                             /* the side it goes round what bars its hull by: 1 right, -1 left, 0 none yet (LgRoundWay) */
    float aside[2], asideTo[2];            /* m/s ahead and to its right it steps aside to turn on (LgAside): now, and wanted */
    uint32_t inLeg, inUnit, inTold;        /* the leg + 1 whose standing foot is inside something, and that unit (LgFeet) */
    float inOver, inAt[2];                 /* m that rises over its sole, and where */
    float listAge;                         /* since the moving units round it were listed for its feet's rays */
    float lean[2];                         /* level: the gradient the body leans with now */
    float leanSum[2];                      /* level: the held turn, 1/s2 about world x and y */
    float tilt[2];                         /* how far along the root frame's x and y straight up in the world leads, per metre along its up (LgSole) */
    float slope[2], leanMore;               /* its ground's gradient, and the share of it its way needs it to lean with, 0 .. 1 (LgLeanOn) */
    float leanMost;                        /* and the most of it */
    uint8_t cut[HF_LEGS_MAX];              /* SDK 103: HF_LEG_OFF_KNEE or HF_LEG_OFF_HIP once it broke off */
    LgPiece piece[HF_LEGS_MAX];            /* and what came off */
    LgTip tip;                             /* SDK 116, legs_topple: how far it has fallen over */
    float toe[HF_LEGS_MAX][3];             /* SDK 106, crush: where each foot was at the last update, world; toed: a bit for each that is known */
    uint32_t toed, crushTurn, struck[LG_STRUCK]; /* the sole's spot looked through next; what was struck last, and how long it is left alone, s */
    float struckAge[LG_STRUCK];
    int struckTold;
    int haveLast, bodyRead, count, phased, rayed;
    uint32_t node[LG_POSES];
    HfJointPose pose[LG_POSES];
} LgUnit;

static float LgWrap(float a) { return a - MV_TAU * floorf((a + MV_PI) / MV_TAU); }

/* Rotation matrix R (R[i][j]) applied to a vector, and to every row of a set of axes. */
static void LgRotV(const float R[3][3], const float v[3], float o[3])
{
    const float t[3] = {v[0], v[1], v[2]};
    for (int i = 0; i < 3; i++) o[i] = R[i][0] * t[0] + R[i][1] * t[1] + R[i][2] * t[2];
}
static void LgRotRows(const float R[3][3], const float in[9], float out[9]) { for (int r = 0; r < 3; r++) LgRotV(R, in + 3 * r, out + 3 * r); }
static void LgYaw(float yaw, float R[3][3])
{
    const float c = cosf(yaw), s = sinf(yaw);
    const float Y[3][3] = {{c, -s, 0}, {s, c, 0}, {0, 0, 1}};
    memcpy(R, Y, sizeof Y);
}

/* The shortest turn from direction a to direction b. Frames built against "up" flipped their side axis when a segment
 * passed vertical, a half-turn twist of the joint once a stride. */
static void LgTurn(const float from[3], const float to[3], float R[3][3])
{
    float a[3] = {from[0], from[1], from[2]}, b[3] = {to[0], to[1], to[2]}, v[3];
    LgNorm(a); LgNorm(b);
    LgCross(a, b, v);
    const float c = LgDot(a, b), k = c > -0.999f ? 1.0f / (1.0f + c) : 0.0f;
    const float V[3][3] = {{0, -v[2], v[1]}, {v[2], 0, -v[0]}, {-v[1], v[0], 0}};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            R[i][j] = (i == j) + V[i][j] + k * (V[i][0] * V[0][j] + V[i][1] * V[1][j] + V[i][2] * V[2][j]);
}

/* A child's axes (local rows) in its parent's frame given as rows: row j = sum_i local[j][i] * parent row i. */
static void LgCompose(const float parent[9], const float local[9], float out[9])
{
    for (int j = 0; j < 3; j++)
        for (int k = 0; k < 3; k++)
            out[3 * j + k] = local[3 * j] * parent[k] + local[3 * j + 1] * parent[3 + k] + local[3 * j + 2] * parent[6 + k];
}

/* A joint's local pose from its body-frame pose and its parent's (rows pa at pat). */
static void LgLocal(HfJointPose* p, const float pa[9], const float pat[3], const float rows[9], const float at[3])
{
    float d[3];
    memset(p, 0, sizeof *p);
    LgSub(at, pat, d);
    for (int i = 0; i < 3; i++)
    {
        p->position[i] = LgDot(pa + 3 * i, d);
        for (int j = 0; j < 3; j++) p->axes[3 * j + i] = LgDot(pa + 3 * i, rows + 3 * j);
    }
    p->scale[0] = p->scale[1] = p->scale[2] = 1.0f;
}

/* The knee of hip -> knee -> foot with segment lengths la and lb, bent toward `bend` (the rest knee's side of the rest
 * hip-foot line). A fixed bend side keeps a knee from flipping where the foot passes under the hip, as a mammal's legs
 * do; the old "upward" rule (the fallback) flipped there. */
static void LgKnee(const float hip[3], const float foot[3], float la, float lb, const float bend[3], float knee[3])
{
    static const float up[3] = {0, 0, 1};
    float u[3], side[3], perp[3];
    LgSub(foot, hip, u);
    const float d = fminf(fmaxf(LgLen(u), fabsf(la - lb) + 0.001f), la + lb - 0.001f);
    LgNorm(u);
    const float x = (la * la - lb * lb + d * d) / (2.0f * d), h = sqrtf(fmaxf(la * la - x * x, 0.0f));
    const float along = LgDot(bend, u);
    for (int k = 0; k < 3; k++) perp[k] = bend[k] - along * u[k];
    if (LgLen(perp) > 0.05f) LgNorm(perp);
    else
    {
        LgCross(u, up, side); LgNorm(side); LgCross(side, u, perp); LgNorm(perp);
        if (perp[2] < 0) { perp[0] = -perp[0]; perp[1] = -perp[1]; perp[2] = -perp[2]; }
    }
    for (int k = 0; k < 3; k++) knee[k] = hip[k] + u[k] * x + perp[k] * h;
}

/* A leg's bend side: its rest knee's offset from the rest hip-foot line, as a unit vector; up when the leg rests straight. */
static void LgBend(const HfLeg* L, float bend[3])
{
    float u[3], k[3];
    LgSub(L->foot, L->hip, u); LgNorm(u);
    LgSub(L->knee, L->hip, k);
    const float along = LgDot(k, u);
    for (int c = 0; c < 3; c++) bend[c] = k[c] - along * u[c];
    if (LgLen(bend) < 1e-3f) { bend[0] = bend[1] = 0; bend[2] = 1; }
    LgNorm(bend);
}

/* The gait now: duty, lift and bob of the first gait or gait2 (SDK 83). */
static float LgPhaseOf(const HfLegsDef* d, uint32_t kind, uint32_t i) { return kind ? d->gait2.phase[i] : d->legs[i].phase; }
static float LgDutyOf(const HfLegsDef* d, uint32_t kind) { return kind ? d->gait2.duty : d->duty; }
static float LgLiftOf(const HfLegsDef* d, uint32_t kind) { return kind ? d->gait2.lift : d->lift; }
static float LgBobOf(const HfLegsDef* d, uint32_t kind) { return kind ? d->gait2.bob : d->bob; }

#define LG_REPHASE 0.8f /* of its gait's pace: how much faster or slower a leg goes until it has the other gait's phase */

/* A leg's place in its cycle under another duty: as far through its stance, or its swing, as it was. */
static float LgReduty(float lp, float from, float to) { return lp < from ? lp / from * to : to + (lp - from) / (1.0f - from) * (1.0f - to); }

/* Gait2 above from_speed (0.2 m/s either way). A leg goes on from where it is in its step, so no foot jumps, and comes into the
 * other gait's phase by the shorter way, as fast as its steps allow: a small walker in a few tenths of a second, a big one in a step or two. */
static void LgPhases(LgUnit* s, const HfLegsDef* d, float dt)
{
    const uint32_t was = s->kind;
    if (d->gait2.duty > 0)
    {
        const float v = fabsf(s->speed);
        if (s->kind == 0 && v > d->gait2.from_speed + 0.2f) s->kind = 1;
        else if (s->kind == 1 && v < d->gait2.from_speed - 0.2f) s->kind = 0;
    }
    const float duty = LgDutyOf(d, s->kind);
    const float step = fmaxf(fabsf(s->speed), fmaxf(hypotf(s->way[0], s->way[1]), fabsf(s->way[2]) * d->turn_reach));
    const float most = LG_REPHASE * step * duty / d->stride * dt;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        const float want = LgPhaseOf(d, s->kind, i);
        if (!s->phased) { s->legOff[i] = want; continue; }
        float lp = s->phase + s->legOff[i] + s->early[i];
        lp -= floorf(lp);
        if (was != s->kind)
        {
            const float to = LgReduty(lp, LgDutyOf(d, was), duty);
            s->legOff[i] += to - lp;
            lp = to;
        }
        float g = want - s->legOff[i];
        g -= floorf(g + 0.5f);
        /* only a planted leg waits: one that has just lifted would hang low over the ground, and its body carry it along. It waits no
         * longer than it has stood, or it is back at its swing's end and its foot jumps to where that would land now */
        const float wait = lp < duty ? fminf(most, fmaxf(lp - 1e-3f, 0)) : 0;
        s->legOff[i] += fminf(fmaxf(g, -wait), most);
        s->legOff[i] -= floorf(s->legOff[i]);
    }
    s->phased = 1;
}

#include "movers_legs_step.c" /* SDK 101: how grounded feet step (LgGrounded, LgSwings, LgStep, LgLanding) */

/* Legs that don't find the ground: the foot covers a stride while planted (duty of the cycle), and backward walking runs the
 * cycle backward. */
static void LgCycle(LgUnit* s, const HfLegsDef* d, float turn, float k, float dt)
{
    const float step = fmaxf(fabsf(s->speed), fabsf(turn) * d->turn_reach), dir = s->speed < -0.05f ? -1.0f : 1.0f;
    s->gait += ((step > 0.15f ? fminf(step / d->speed, 1.0f) : 0.0f) - s->gait) * k;
    s->raise = s->gait;
    s->phase += dir * (step > 0.15f ? fmaxf(step, 0.6f) : 0.0f) * LgDutyOf(d, s->kind) * dt / d->stride;
}

static void LgWorld(const HfLegsDef* d, const float* root, const float p[3], float out[3]);

#define LG_SLIP 1.0f /* m its body moved a planted foot off its spot in one update: it was put elsewhere */

/* The step that puts a foot (x, y: m its spot lies from it, world) back on its spot; 0 when that is no step of this leg. */
static int LgPinned(const HfLegsDef* d, const float* root, float x, float y, float step[2])
{
    const int fwd = (d->flags & HF_LEGS_X_FORWARD) != 0;
    const float det = root[0] * root[5] - root[1] * root[4];
    if (hypotf(x, y) >= LG_SLIP || det <= 0.5f) return 0;
    const float right = (x * root[5] - y * root[4]) / det, ahead = (y * root[0] - x * root[1]) / det;
    const float to[2] = {step[0] + (fwd ? ahead : right), step[1] + (fwd ? -right : ahead)};
    if (hypotf(to[0], to[1]) > LG_DRAG * d->stride) return 0;
    memcpy(step, to, sizeof to);
    return 1;
}

/* LgPlant counts the body's way over level ground. A body that leans or rises moves its feet too: each planted foot is brought back to its spot in the world. One dragged along (LG_DRAG) has a new spot. */
static void LgPin(LgUnit* s, const HfLegsDef* d, const float* root)
{
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        const float* base = (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot;
        const uint32_t bit = 1u << i, was = s->pinned & bit;
        float at[3], u;
        s->pinned &= ~bit;
        if (LgSwings(s, d, i, &u) || s->lost[i] > 0) continue;
        LgWorld(d, root, (const float[3]){base[0] + s->step[i][0], base[1] + s->step[i][1], base[2]}, at); /* its sole is straight over or under that */
        s->pinned |= bit;
        if (was && LgPinned(d, root, s->pin[i][0] - at[0], s->pin[i][1] - at[1], s->step[i])) memcpy(s->off[i], s->step[i], sizeof s->off[i]);
        else memcpy(s->pin[i], at, sizeof s->pin[i]);
    }
}

/* Forward speed and turn rate from the root's motion (its world pose, 16 floats) since the last update; the gait follows. */
static void LgGait(LgUnit* s, const HfLegsDef* d, const float* root, float dt)
{
    float fwd = 0, side = 0, turn = 0;
    if (s->haveLast)
    {
        const float m[3] = {root[12] - s->last[0], root[13] - s->last[1], root[14] - s->last[2]};
        const float da = LgWrap(atan2f(root[5], root[4]) - atan2f(s->lastFwd[1], s->lastFwd[0]));
        fwd = (m[0] * root[4] + m[1] * root[5] + m[2] * root[6]) / dt;
        side = (m[0] * root[0] + m[1] * root[1] + m[2] * root[2]) / dt;
        turn = da / dt;
        if (fabsf(fwd) > 30.0f || fabsf(side) > 30.0f) fwd = side = 0; /* a teleport or a drop, not a step */
    }
    memcpy(s->last, root + 12, 12); s->lastFwd[0] = root[4]; s->lastFwd[1] = root[5]; s->haveLast = 1;
    const float k = 1.0f - expf(-dt * 4.0f);
    s->speed += (fwd - s->speed) * k;
    LgPhases(s, d, dt);
    if (LgGrounded(d)) { LgStep(s, d, (const float[3]){fwd * dt, side * dt, turn * dt}, k, dt); LgPin(s, d, root); }
    else LgCycle(s, d, turn, k, dt);
    s->phase -= floorf(s->phase);
    const float by = s->braceRate > 0 ? dt / s->braceRate : 1.0f;
    s->brace = s->brace < s->braceWant ? fminf(s->brace + by, s->braceWant) : fmaxf(s->brace - by, s->braceWant);
    s->fold = s->fold < s->foldWant ? fminf(s->fold + by, s->foldWant) : fmaxf(s->fold - by, s->foldWant);
    for (uint32_t i = 0; i < d->leg_count; i++)
        s->lost[i] = ((s->disabled >> i) & 1) ? fminf(s->lost[i] + dt / LG_LOST_S, 1) : fmaxf(s->lost[i] - dt / LG_LOST_S, 0);
}

/* The body's height change now: the bob of the footfalls, less the brace. */
static float LgBodyOff(const LgUnit* s, const LgDef* g)
{
    const HfLegsDef* d = &g->def;
    const float beats = (float)g->beats[s->kind], p2 = s->phase * beats - floorf(s->phase * beats), bob = LgBobOf(d, s->kind);
    return s->gait * (bob * powf(fmaxf(0.0f, sinf(MV_PI * p2)), 0.7f) - bob * 0.5f) - s->brace * d->brace_drop;
}

/* Where one foot stands now, in the body frame (before the body's own height change). A lost leg's goes to lost_lift over
 * its standing point (0: the gait's lift) and lost_out from the body, and steps no more. */
static void LgFoot(const LgUnit* s, const HfLegsDef* d, uint32_t i, float foot[3])
{
    const float* base = (d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot;
    const float duty = LgDutyOf(d, s->kind);
    float lp = s->phase + s->legOff[i] + s->early[i], dy, dz = 0;
    lp -= floorf(lp);
    if (lp < duty) dy = d->stride * (0.5f - lp / duty);
    else
    {
        const float u = (lp - duty) / (1.0f - duty);
        dy = -0.5f * d->stride * cosf(MV_PI * u);
        dz = LgArc(d, s->kind, u);
    }
    const float out[2] = {base[0] - d->body_at[0], base[1] - d->body_at[1]}, ol = sqrtf(out[0] * out[0] + out[1] * out[1]);
    const float widen = ol > 1e-3f ? s->brace * d->brace_widen / ol : 0;
    const float w = s->lost[i] * s->lost[i] * (3 - 2 * s->lost[i]), away = ol > 1e-3f && !s->cut[i] ? w * fmaxf(d->lost_out / ol, -1) : 0;
    const float high = s->cut[i] ? 0 : d->lost_lift > 0 ? d->lost_lift : LgLiftOf(d, s->kind); /* a stump stays as the leg stood */
    foot[0] = base[0] + out[0] * (widen + away);
    foot[1] = base[1] + out[1] * (widen + away);
    foot[2] = base[2] + (dz * s->raise + s->ground[i]) * (1 - w) + high * w;
    foot[(d->flags & HF_LEGS_X_FORWARD) ? 0 : 1] += LgGrounded(d) ? 0 : dy * s->gait * (1 - w);
    for (int k = 0; k < 2; k++) foot[k] += s->step[i][k] * (1 - w); /* 0 unless they find the ground */
    if (s->fold > 0 && (d->flags & HF_LEGS_FOLDS))
        for (int k = 0; k < 3; k++) foot[k] += (d->fold[i][k] - foot[k]) * s->fold;
}

/* ---- SDK 101: feet on the ground ---- */

#define LG_MISS_S 0.25f /* a ray can go unanswered for an update or two (the AI casts its own): its last height holds this long */

/* A root-frame point's world place on a root pose (16 floats, rows right, forward, up, position). */
static void LgWorld(const HfLegsDef* d, const float* root, const float p[3], float out[3])
{
    const int fwd = (d->flags & HF_LEGS_X_FORWARD) != 0;
    const float right = fwd ? -p[1] : p[0], ahead = fwd ? p[0] : p[1];
    for (int k = 0; k < 3; k++) out[k] = root[12 + k] + right * root[k] + ahead * root[4 + k] + p[2] * root[8 + k];
}

static void LgTilt(LgUnit* s, const HfLegsDef* d, const float* root)
{
    const int fwd = (d->flags & HF_LEGS_X_FORWARD) != 0;
    const float up = fmaxf(root[10], 0.5f);
    s->tilt[0] = (fwd ? root[6] : root[2]) / up; s->tilt[1] = (fwd ? -root[2] : root[6]) / up;
}

/* LgFoot, where the leg puts it. Its ground is looked for straight over or under its level place, so in a body that leans the foot goes
 * straight up or down in the world, not along the body: 7 m up at 10 degrees that is 1.2 m aside, on other ground. */
static void LgSole(const LgUnit* s, const HfLegsDef* d, uint32_t i, float foot[3])
{
    LgFoot(s, d, i, foot);
    const float up = (foot[2] - ((d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot)[2]) * (1 - s->fold) * (1 - s->lost[i]);
    if (LgGrounded(d)) for (int k = 0; k < 2; k++) foot[k] += s->tilt[k] * up;
}

/* How far over its level standing height a foot at p (root frame) is on ground at world height z, within its reach. */
static float LgOver(const HfLegsDef* d, const float* root, const float p[3], float base, float z)
{
    float at[3];
    const float level[3] = {p[0], p[1], base};
    LgWorld(d, root, level, at);
    const float over = (z - at[2]) * root[10]; /* straight up (LgSole) */
    return fminf(fmaxf(over, -d->ground_down), d->ground_up);
}

#define LG_RISEN 0.4f /* of the swing */

/* The height over its level point one foot should have now: on the ground under it while planted, from there to the ground
 * it steps to while it swings, never through ground in between. Standing still it is on the ground under it. */
static float LgWants(const LgUnit* s, const HfLegsDef* d, uint32_t i, const float* root, float base)
{
    float foot[3], there[3], u;
    LgFoot(s, d, i, foot);
    const float under = LgOver(d, root, foot, base, s->under[i]);
    if (!LgSwings(s, d, i, &u)) return under;
    LgLanding(s, d, i, foot, there);
    const float land = LgOver(d, root, there, base, s->land[i]);
    const float arc = LgArc(d, s->kind, u);
    /* from its spot in the world: the body often sinks as feet lift, and would take them down with it */
    const float from = LgOver(d, root, foot, base, s->from[i]);
    const float path = from + (land - from) * u * u * (3 - 2 * u);
    /* up first: by then it is as high as the highest ground still before it (LgAhead) */
    const float high = fmaxf(land, LgOver(d, root, foot, base, s->ahead[i])), up = fminf(u / LG_RISEN, 1);
    const float over = high > from ? from + (high - from) * up * up * (3 - 2 * up) : path;
    return under + (fmaxf(fmaxf(path, over), under - 0.5f * arc) - under) * s->gait;
}

/* Each foot's height moved on. Lost ground (a drop, a cliff) brings it back level. */
static void LgTread(LgUnit* s, const HfLegsDef* d, const float* root, float dt)
{
    LgTilt(s, d, root);
    for (uint32_t i = 0; LgGrounded(d) && i < d->leg_count; i++)
    {
        float u;
        s->miss[i] += dt;
        const int known = s->rayed && s->miss[i] < LG_MISS_S;
        const float base = ((d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot)[2];
        const float want = known ? LgWants(s, d, i, root, base) : 0;
        s->ground[i] += (want - s->ground[i]) * (1.0f - expf(-dt * 15.0f));
        if (LgSwings(s, d, i, &u)) continue;
        float foot[3], at[3];
        LgFoot(s, d, i, foot);
        LgWorld(d, root, (const float[3]){foot[0], foot[1], base}, at);
        s->from[i] = at[2] + s->ground[i] / fmaxf(root[10], 0.5f);
    }
}

/* The slope of the ground under the feet, as a world gradient (rise per metre along world x and y), from the heights known
 * now. 0 with fewer than three feet on known ground. */
static int LgSlope(const LgUnit* s, const HfLegsDef* d, const float* root, float slope[2])
{
    float p[HF_LEGS_MAX][3], mean[3] = {0}, xx = 0, xy = 0, yy = 0, xz = 0, yz = 0;
    uint32_t n = 0;
    slope[0] = slope[1] = 0;
    for (uint32_t i = 0; s->rayed && i < d->leg_count; i++)
    {
        float foot[3];
        if (s->miss[i] >= LG_MISS_S || ((s->disabled >> i) & 1)) continue;
        LgFoot(s, d, i, foot);
        LgWorld(d, root, foot, p[n]);
        p[n][2] = s->under[i];
        for (int k = 0; k < 3; k++) mean[k] += p[n][k];
        n++;
    }
    if (n < 3) return 0;
    for (int k = 0; k < 3; k++) mean[k] /= (float)n;
    for (uint32_t i = 0; i < n; i++)
    {
        const float x = p[i][0] - mean[0], y = p[i][1] - mean[1], z = p[i][2] - mean[2];
        xx += x * x; xy += x * y; yy += y * y; xz += x * z; yz += y * z;
    }
    const float det = xx * yy - xy * xy;
    if (det < 1e-3f * (xx + yy) * (xx + yy)) return 0; /* feet in a line */
    slope[0] = (xz * yy - yz * xy) / det; slope[1] = (yz * xx - xz * xy) / det;
    return 1;
}

#define LG_REACH 0.9f  /* of ground_up and ground_down: the body leans to keep its feet within this */
#define LG_LEAN_S 0.4f /* s in which it takes up a new lean, so a rock under one foot doesn't jerk it */

/* Where the feet on known ground stand, a swinging one where it lands: world places, z the height the root has
 * where it stands on that ground. Their number. */
static uint32_t LgSpots(const LgUnit* s, const HfLegsDef* d, const float* root, float p[HF_LEGS_MAX][3])
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        float foot[3], there[3], u;
        if (s->miss[i] >= LG_MISS_S || ((s->disabled >> i) & 1)) continue;
        LgFoot(s, d, i, foot); LgLanding(s, d, i, foot, there);
        const int swings = s->gait > 0.1f && LgSwings(s, d, i, &u);
        LgWorld(d, root, swings ? there : foot, p[n]);
        p[n++][2] = (swings ? s->land[i] : s->under[i]) - ((d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot)[2] * root[10];
    }
    return n;
}

/* The least share of the slope a body that rides on its feet (body_sink) must lean with for all of them to reach their ground,
 * the lowest and the highest at once: it rides higher or lower for that too (LgRideOff). */
static float LgReachShare(const LgUnit* s, const HfLegsDef* d, const float* root, const float slope[2])
{
    float p[HF_LEGS_MAX][3], share = 0;
    const uint32_t n = LgSpots(s, d, root, p);
    const float most = LG_REACH * (d->ground_up + d->ground_down);
    for (uint32_t i = 0; i < n; i++)
        for (uint32_t k = 0; k < n; k++)
        {
            const float by = slope[0] * (p[i][0] - p[k][0]) + slope[1] * (p[i][1] - p[k][1]); /* what leaning fully takes off their difference */
            const float past = p[i][2] - p[k][2] - most;
            if (past > 0 && by > 0) share = fmaxf(share, past / by);
        }
    return share;
}

/* HfLegsDef.level: the gradient the body leans with on ground of this slope: what is over `level`, and no more than
 * its feet, or what lies ahead (LgLeanOn), need. */
static void LgLean(LgUnit* s, const HfLegsDef* d, const float* root, const float slope[2], float dt)
{
    const float steep = sqrtf(slope[0] * slope[0] + slope[1] * slope[1]), free = tanf(d->level * MV_DEG);
    float share = steep > free ? 1.0f - free / steep : 0;
    if (share > 0 && d->body_sink > 0) share = fminf(share, fmaxf(LgReachShare(s, d, root, slope), share * s->leanMore));
    s->slope[0] = slope[0]; s->slope[1] = slope[1];
    for (int k = 0; k < 2; k++) s->lean[k] += (slope[k] * share - s->lean[k]) * (1.0f - expf(-dt / LG_LEAN_S));
}

/* The turn (1/s2, about world x and y) that holds a body whose up is `up` and which turns at `om` at its lean (LgLean). The
 * body's own springs push it along the ground, so what holds against them is summed up, at most the turn its weight on the
 * feet of one side gives (leanMost): more would lift it off them. */
static void LgLevelTurn(LgUnit* s, const float up[3], const float om[3], float dt, float out[2])
{
    float n[3] = {-s->lean[0], -s->lean[1], 1}, miss[3];
    LgNorm(n);
    LgCross(up, n, miss);
    for (int k = 0; k < 2; k++)
    {
        s->leanSum[k] = fminf(fmaxf(s->leanSum[k] + 130.0f * miss[k] * dt, -s->leanMost), s->leanMost);
        out[k] = s->leanSum[k] + 40.0f * fminf(fmaxf(miss[k], -0.2f), 0.2f) - 6.0f * om[k];
    }
}

static void LgKeep(LgUnit* s, uint32_t node, const HfJointPose* p)
{
    if (s->count < LG_POSES && node) { s->node[s->count] = node; s->pose[s->count] = *p; s->count++; }
}

/* A stump's thigh hangs lower than it stood: its knee end turned down about the hip by `sag` (radians). */
static void LgSag(const float hip[3], float sag, float knee[3])
{
    float t[3];
    LgSub(knee, hip, t);
    const float flat = hypotf(t[0], t[1]), c = cosf(sag), n = sinf(sag);
    if (flat < 1e-3f) return;
    const float out = flat * c + t[2] * n;
    knee[0] = hip[0] + t[0] * out / flat; knee[1] = hip[1] + t[1] * out / flat; knee[2] = hip[2] + t[2] * c - flat * n;
}

/* A rest point turned by R about its pivot, which stood at `origin` at rest. */
static void LgTurned(const float R[3][3], const float at[3], const float origin[3], const float pivot[3], float out[3])
{
    float rest[3], t[3];
    LgSub(at, origin, rest);
    LgRotV(R, rest, t);
    for (int k = 0; k < 3; k++) out[k] = pivot[k] + t[k];
}

#define LG_FOLD 0.17f /* a thigh leans this much of its length back over the body at most, 10 degrees */

/* A foot drawn in and lifted high, as under a body something tips, would fold its thigh back over the body: the foot stays that far
 * from its hip. Only for legs that rest with the knee out and over the hip; `rest` is where the foot stands then. */
static void LgUnfold(const float hip[3], const float knee[3], const float rest[3], float la, float lb, float foot[3])
{
    const float out[2] = {rest[0] - hip[0], rest[1] - hip[1]}, l = hypotf(out[0], out[1]);
    if (l < 1e-3f || knee[2] <= hip[2] || (knee[0] - hip[0]) * out[0] + (knee[1] - hip[1]) * out[1] <= 0) return;
    const float high = hip[2] + la * sqrtf(1 - LG_FOLD * LG_FOLD) - foot[2];
    const float least = fminf(sqrtf(fmaxf(lb * lb - high * high, 0)) - la * LG_FOLD, l);
    const float x = foot[0] - hip[0], y = foot[1] - hip[1], on = (x * out[0] + y * out[1]) / l;
    if (least <= 0 || hypotf(x, y) >= least) return;
    const float by = sqrtf(on * on + least * least - x * x - y * y) - on;
    for (int k = 0; k < 2; k++) foot[k] += out[k] / l * by;
}

/* One leg's joints, solved in the body frame, kept as local poses. The body sits at body_at raised by off and moved by s->push,
 * and takes the hip with it; the foot stays. A coxa yaws
 * about z toward the foot and carries the rest of the leg; the femur and tibia then turn by the shortest turns that take
 * their rest segments onto the solved ones (an SDK 68 leg: no coxa, both children of the body). */
static void LgLeg(LgUnit* s, const LgDef* g, uint32_t i, float off)
{
    static const float kI[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    const HfLegsDef* d = &g->def;
    const HfLeg* L = &d->legs[i];
    const int coxa = (d->flags & HF_LEGS_COXAE) != 0, chain = (d->flags & HF_LEGS_CHAINED) != 0;
    float push[2]; /* right and ahead, as the legs' own points have them */
    LgToOwn(d, s->push, push);
    const float bodyAt[3] = {d->body_at[0] + push[0], d->body_at[1] + push[1], d->body_at[2] + off};
    float foot[3], R[3][3], T[3][3], pivot[3] = {push[0], push[1], off}, t[3], hip[3], knee0[3], foot0[3], knee[3], bend[3];
    LgSole(s, d, i, foot);
    LgYaw(0, R);
    if (coxa)
    {
        const float* c = d->coxa[i].at;
        LgYaw(LgWrap(atan2f(foot[1] - c[1] - push[1], foot[0] - c[0] - push[0]) - atan2f(L->foot[1] - c[1], L->foot[0] - c[0])), R);
        for (int k = 0; k < 3; k++) pivot[k] += c[k];
    }
    const float* origin = coxa ? d->coxa[i].at : (const float[3]){0, 0, 0};
    LgTurned(R, L->hip, origin, pivot, hip);
    LgTurned(R, L->knee, origin, pivot, knee0);
    LgTurned(R, L->foot, origin, pivot, foot0);
    LgRotV(R, g->bend[i], bend);
    LgSub(L->knee, L->hip, t); const float la = LgLen(t);
    LgSub(L->foot, L->knee, t); const float lb = LgLen(t);
    if (LgGrounded(d) && !s->fold) LgUnfold(hip, knee0, foot0, la, lb, foot);
    LgKnee(hip, foot, la, lb, bend, knee);
    if (s->cut[i]) LgSag(hip, d->stump_sag * s->lost[i] * MV_DEG, knee);
    float cRows[9], fRows[9], tRows[9], tmp[9], a[3], b[3];
    HfJointPose p;
    LgRotRows(R, g->c0[i], cRows);
    if (coxa) { LgLocal(&p, kI, bodyAt, cRows, pivot); LgKeep(s, g->coxa[i], &p); }
    if (s->cut[i] == HF_LEG_OFF_HIP) return; /* what came off is posed by its LgPiece */
    LgSub(knee0, hip, a); LgSub(knee, hip, b); LgTurn(a, b, T);
    LgRotRows(R, g->f0[i], tmp); LgRotRows(T, tmp, fRows);
    if (chain && coxa) LgLocal(&p, cRows, pivot, fRows, hip);
    else LgLocal(&p, kI, bodyAt, fRows, hip);
    LgKeep(s, g->femur[i], &p);
    if (s->cut[i]) return;
    LgSub(foot0, knee0, a); LgSub(foot, knee, b); LgTurn(a, b, T);
    LgRotRows(R, g->t0[i], tmp); LgRotRows(T, tmp, tRows);
    if (chain) LgLocal(&p, fRows, hip, tRows, knee);
    else LgLocal(&p, kI, bodyAt, tRows, knee);
    LgKeep(s, g->tibia[i], &p);
}

/* The def's rest axes in the body frame, the bend sides and node names, once at add_legs. */
static void LgRest(LgDef* g)
{
    static const float kI[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    const HfLegsDef* d = &g->def;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        const HfLeg* L = &d->legs[i];
        LgBend(L, g->bend[i]);
        memcpy(g->c0[i], (d->flags & HF_LEGS_COXAE) ? d->coxa[i].axes : kI, sizeof g->c0[i]);
        if (d->flags & HF_LEGS_CHAINED)
        {
            LgCompose((d->flags & HF_LEGS_COXAE) ? g->c0[i] : kI, L->femur_axes, g->f0[i]);
            LgCompose(g->f0[i], L->tibia_axes, g->t0[i]);
        }
        else { memcpy(g->f0[i], L->femur_axes, sizeof g->f0[i]); memcpy(g->t0[i], L->tibia_axes, sizeof g->t0[i]); }
    }
}

/* A leg's hip, knee and foot from its two joints' poses (4x4, rows): the foot sits in the tibia's frame as it does at rest. */
static void LgPathOf(const LgDef* g, uint32_t i, const float femur[16], const float tibia[16], float path[3][3])
{
    float shin[3];
    LgSub(g->def.legs[i].foot, g->def.legs[i].knee, shin);
    for (int k = 0; k < 3; k++) { path[0][k] = femur[12 + k]; path[1][k] = path[2][k] = tibia[12 + k]; }
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++) path[2][k] += LgDot(shin, g->t0[i] + 3 * r) * tibia[4 * r + k];
}

/* Metres from p to the nearest point of a leg's path hip, knee, foot; half: HF_LEG_UPPER or HF_LEG_LOWER, the one it is on. */
static float LgFromPath(const float path[3][3], const float p[3], uint32_t* half)
{
    float best = INFINITY;
    for (int i = 0; i < 2; i++)
    {
        float ab[3], ap[3], bb = 0, along = 0, dd = 0;
        for (int k = 0; k < 3; k++) { ab[k] = path[i + 1][k] - path[i][k]; ap[k] = p[k] - path[i][k]; bb += ab[k] * ab[k]; along += ab[k] * ap[k]; }
        const float t = bb > 1e-9f ? fminf(fmaxf(along / bb, 0), 1) : 0;
        for (int k = 0; k < 3; k++) { const float d = ap[k] - t * ab[k]; dd += d * d; }
        if (sqrtf(dd) < best) { best = sqrtf(dd); *half = i ? HF_LEG_LOWER : HF_LEG_UPPER; }
    }
    return best;
}

/* How many times a cycle a foot lands in a gait: its distinct phases (two for tripods, four for a four-beat crawl). */
static uint32_t LgBeats(const HfLegsDef* d, uint32_t kind)
{
    uint32_t beats = 0;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        int seen = 0;
        for (uint32_t j = 0; j < i; j++) seen |= fabsf(LgPhaseOf(d, kind, j) - LgPhaseOf(d, kind, i)) < 0.01f;
        beats += !seen;
    }
    return beats ? beats : 1;
}

/* Why an SDK 83 def's own fields are refused, or NULL. */
static const char* LgRefusal83(const HfLegsDef* d, uint32_t (*node)(const char*))
{
    if (d->flags & ~63u) return "flags: HF_LEGS_X_FORWARD, _CHAINED, _COXAE, _STANCES, _FOLDS, _CARRIES only";
    for (uint32_t i = 0; (d->flags & HF_LEGS_COXAE) && i < d->leg_count; i++)
        if (!node(d->coxa[i].name)) return "HF_LEGS_COXAE: a leg's coxa name";
    const HfLegsGait* g = &d->gait2;
    if (g->duty == 0) return NULL;
    if (!(g->from_speed > 0.2f && g->duty > 0.05f && g->duty < 0.95f && g->lift >= 0 && g->bob >= 0)) return "gait2: from_speed > 0.2, duty 0.05 .. 0.95";
    for (uint32_t i = 0; i < d->leg_count; i++)
        if (!(g->phase[i] >= 0 && g->phase[i] < 1)) return "gait2: a leg's phase (0 .. 1)";
    return NULL;
}

/* The same for the fields of SDK 99 and 101, each only in a def that has them. */
static const char* LgRefusal99(const HfLegsDef* d)
{
    if (d->size >= LG_SDK99_END && !(d->lost_lift >= 0 && d->lost_lift < 100 && fabsf(d->lost_out) < 100)) return "lost_lift 0 .. 100 m, lost_out -100 .. 100 m";
    if (d->size < LG_SDK101_END) return NULL;
    if (!AiIn(d->ground_up, 0, 20) || !AiIn(d->ground_down, 0, 20) || !AiIn(d->level, 0, 30)) return "ground_up and ground_down 0 .. 20 m, level 0 .. 30 degrees";
    return d->level > 0 && !LgGrounded(d) ? "level needs ground_up or ground_down" : NULL;
}

/* The same for an SDK 102 def's, and for an SDK 103 one's. */
static const char* LgRefusal102(const HfLegsDef* d)
{
    if (d->size < LG_SDK102_END) return NULL;
    if (!(d->body_sink >= 0 && d->body_sink <= 20 && fabsf(d->body_over) <= 10)) return "body_sink 0 .. 20 m, body_over -10 .. 10 m";
    if (d->body_sink > 0 && !LgGrounded(d)) return "body_sink needs ground_up or ground_down";
    return d->body_sink <= 0 && d->body_over != 0 ? "body_over needs body_sink" : NULL;
}
static const char* LgRefusal103(const HfLegsDef* d)
{
    if (d->size < LG_SDK103_END) return NULL;
    return AiIn(d->break_lie, 0, 600) && AiIn(d->break_radius, 0, 5) && AiIn(d->break_fling, 0, 30) && AiIn(d->stump_sag, 0, 60) ? NULL
        : "break_lie 0 .. 600 s, break_radius 0 .. 5 m, break_fling 0 .. 30 m/s, stump_sag 0 .. 60 degrees";
}

static const char* LgRefusal106(const HfLegsDef* d)
{
    if (d->size < LG_SDK106_END) return NULL;
    if (d->crush > 255 || !AiIn(d->crush_reach, 0, 5)) return "crush 0 .. 255, crush_reach 0 .. 5 m";
    return d->crush && !LgGrounded(d) ? "crush needs ground_up or ground_down" : NULL;
}

static const char* LgRefusal112(const HfLegsDef* d)
{
    if (d->size < LG_SDK112_END || d->belly_over == 0) return NULL;
    if (!AiIn(d->belly_over, 0, 10) || !AiIn(d->belly_z, 0, 50)) return "belly_over 0 .. 10 m, belly_z 0 .. 50 m";
    if (!(d->belly_wide > 0) || !AiIn(d->belly_wide, 0, 50)) return "belly_wide over 0, to 50 m";
    if (!AiIn(d->belly_rear, -100, 100) || !AiIn(d->belly_front, -100, 100) || d->belly_rear >= d->belly_front) return "belly_rear before belly_front, -100 .. 100 m";
    return d->body_sink > 0 ? NULL : "belly_over needs body_sink";
}

/* The first of those that refuses it. */
static const char* LgRefusalLater(const HfLegsDef* d)
{
    const char* why = LgRefusal99(d);
    if (why == NULL) why = LgRefusal102(d);
    if (why == NULL) why = LgRefusal103(d);
    if (why == NULL) why = LgRefusal106(d);
    return why ? why : LgRefusal112(d);
}

/* Why a def is refused, or NULL. An SDK 68 def (its smaller size) is whole up to brace_widen, an SDK 83 one up to rise_z. */
static const char* LgRefusal(const HfLegsDef* d, uint32_t (*node)(const char*))
{
    if (d == NULL || d->size < LG_SDK68_SIZE || d->entity == 0) return "no HfLegsDef, its size or its entity";
    if (d->leg_count == 0 || d->leg_count > HF_LEGS_MAX) return "leg_count 1 .. 8";
    if (!(d->stride > 0 && d->speed > 0 && d->duty > 0.05f && d->duty < 0.95f)) return "stride, speed > 0 and duty 0.05 .. 0.95";
    for (uint32_t i = 0; i < d->leg_count; i++)
        if (!node(d->legs[i].femur) || !node(d->legs[i].tibia) || !(d->legs[i].phase >= 0 && d->legs[i].phase < 1)) return "a leg's femur, tibia or phase (0 .. 1)";
    const char* later = LgRefusalLater(d);
    if (later != NULL) return later;
    return d->size < LG_SDK83_END ? NULL : LgRefusal83(d, node);
}
