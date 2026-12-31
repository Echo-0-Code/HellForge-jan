/* SDK 112: a low hull over high ground (HfLegsDef.belly_over, docs/modding/legs.md). A walker that rides on its feet follows the
 * mean ground under them. A rise or a rock between its legs, with no foot on it, then meets the hull, and holds it. Rays look at
 * the ground under the hull, and where it goes next; the body rides higher for what comes too near its keel, as far as its feet
 * reach. What it can't clear bars its way (LgBarred). Included by movers_legs_way.c. */

#define LG_BELLY_S 3.0f  /* s ahead of the hull it looks: LG_RIDE brings the body most of the way up in that time */
#define LG_BELLY_STEP 4.0f /* m between two rays at most, up to LG_BELLY_RAYS a side: a rock narrower than that may slip through */
#define LG_BELLY_RAYS 24
#define LG_BELLY_REACH 0.8f  /* of ground_down: how deep its feet may stand under a body that rises for its keel; the rest is for a step lower still */
#define LG_BELLY_ROW 1.0f  /* m between two rows of rays across its way, at the keel's height: these find a spire between the rays down */
#define LG_BELLY_ROWS 16   /* rows a side at most */
#define LG_BELLY_LONG 18.0f /* m a row's rays go at most: each sees only the first thing on it */
#define LG_BELLY_IN 1.5f  /* m over the keel, under the hull: ground can't be deeper in a solid hull, what is higher is its crew */

typedef struct LgBox { float lo[2], hi[2]; } LgBox; /* m right and ahead of the root */

/* The part of the ground the hull is over, or will be in LG_BELLY_S on its way (ahead, right: m/s; turn, + left: rad/s). */
static LgBox LgBellyOver(const HfLegsDef* d, const float way[3])
{
    const float w = d->belly_wide, r = d->belly_rear, f = d->belly_front;
    LgBox b = {{-w, r}, {w, f}};
    for (int end = 0; end < 2; end++)
    {
        const float to = (way[1] - way[2] * (end ? f : r)) * LG_BELLY_S;
        b.lo[0] = fminf(b.lo[0], to - w); b.hi[0] = fmaxf(b.hi[0], to + w);
    }
    b.lo[1] += fminf(way[0], 0) * LG_BELLY_S; b.hi[1] += fmaxf(way[0], 0) * LG_BELLY_S;
    return b;
}

#define LG_PEAK_S 5.0f     /* s a peak is known without a ray meeting it again */
#define LG_PEAK_NEAR 3.0f  /* m between two of them, or they are one */
#define LG_HELD_S 0.3f     /* s over which it compares its speed with the way it really makes (LgStuck) */
#define LG_HELD 0.25f      /* of that way, or something holds its hull */
#define LG_HELD_KEEP 15.0f /* s it then goes round what stands there */
#define LG_BELLY_NEXT 1.0f  /* m beside its hull it breaks things (LgCrushHull): more than a sprint makes between two looks */
#define LG_BELLY_HIGH 3.0f  /* m over its keel it looks for them a second time */
#define LG_BELLY_LEAST 3.0f /* m it looks the way it wants even as it stands, or it would sink again before what it rises for */
#define LG_BELLY_ROOM 1.5f /* m from its hull at which it waits for its body to rise */
#define LG_BELLY_WAIT 4.0f /* s it waits, then it takes the thing for one it can't clear */
#define LG_BELLY_CLEAR 1.0f /* m beside its hull that must be free too before it goes on past a thing it went round */
#define LG_BELLY_SURE 0.3f /* m its feet must lift it more than the thing needs */

/* How far the highest ground in a box stands over the plane of the keel, along the body's up (m, negative: under it), -INFINITY with
 * none found, and where in the world. 0: what the hull is over now, 1: the rest. */
typedef struct LgHigh { float over[2], at[2][3]; LgUnit* s; } LgHigh;

/* Rays from a walker on its way meet a rock's flank in one look and its top in the next, so its peaks are kept: noted here, world. */
static void LgPeakNote(LgUnit* s, const float at[3], float z, float keep)
{
    uint32_t to = 0;
    for (uint32_t i = 0; i < LG_PEAKS; i++)
    {
        const float* p = s->peak[i];
        if (s->peakAge[i] > 0 && hypotf(p[0] - at[0], p[1] - at[1]) < LG_PEAK_NEAR)
        {
            s->peakAge[i] = fmaxf(s->peakAge[i], keep);
            if (z <= p[2]) return;
            to = i;
            break;
        }
        if (s->peakAge[i] < s->peakAge[to]) to = i;
    }
    s->peak[to][0] = at[0]; s->peak[to][1] = at[1]; s->peak[to][2] = z; s->peakAge[to] = keep;
}

/* A place of the hull's plane (m right and ahead of the root), `over` m over the keel, in the world. */
static void LgKeel(const LgLook* k, float right, float ahead, float over, float at[3])
{
    const int fwd = (k->d->flags & HF_LEGS_X_FORWARD) != 0;
    LgWorld(k->d, k->root, (const float[3]){fwd ? ahead : right, fwd ? -right : ahead, k->d->belly_z}, at);
    at[2] += over;
}

/* Takes ground at world height z, over the keel's place at[3], into h if it is the highest yet. */
static void LgBellyTake(const LgLook* k, int past, const float at[3], float z, LgHigh* h)
{
    const float over = (z - at[2]) / fmaxf(k->root[10], 0.5f);
    if (over > -k->d->belly_over) LgPeakNote(h->s, at, z, LG_PEAK_S);
    if (over <= h->over[past]) return;
    h->over[past] = over;
    h->at[past][0] = at[0]; h->at[past][1] = at[1]; h->at[past][2] = z;
}

/* Whether a place of the hull's plane is beyond the hull. */
static int LgPast(const HfLegsDef* d, float right, float ahead)
{
    return fabsf(right) > d->belly_wide + 0.01f || ahead < d->belly_rear - 0.01f || ahead > d->belly_front + 0.01f;
}

/* The ground at one place of the hull's plane, taken into h. */
static int LgBellyAt(const LgLook* k, float right, float ahead, LgHigh* h)
{
    const HfLegsDef* d = k->d;
    const float deep = d->belly_over + d->ground_up + d->ground_down; /* under a body that rose for it, it still counts */
    const int past = LgPast(d, right, ahead);
    float keel[3], z;
    LgKeel(k, right, ahead, 0, keel);
    const float top[3] = {keel[0], keel[1], keel[2] + (past ? LgStepUp(d) + d->ground_down : LG_BELLY_IN)}, low[3] = {keel[0], keel[1], keel[2] - deep};
    if (!LgRay(k, top, low, &z)) return 0;
    LgBellyTake(k, past, keel, z, h);
    return 1;
}

/* What stands in the hull's height between two places of its plane (right, ahead). A ray says only how high it hit, so it falls a
 * little on its way, and the height tells where. */
static void LgBellyRow(const LgLook* k, const float a[2], const float b[2], LgHigh* h)
{
    float from[3], to[3], z;
    LgKeel(k, a[0], a[1], -0.1f, from); LgKeel(k, b[0], b[1], -0.8f, to); /* a tip just under its keel counts */
    from[2] = fmaxf(from[2], to[2] + 0.5f);
    if (!LgRay(k, from, to, &z)) return;
    static const float kIn[] = {0.3f, 1.0f, 2.0f}; /* m into the thing: its flank there is lower than its top */
    const float len = fmaxf(hypotf(b[0] - a[0], b[1] - a[1]), 1.0f), hit = (from[2] - z) / (from[2] - to[2]);
    int seen = 0;
    float at[2], keel[3];
    for (int i = 2; i >= 0; i--)
    {
        const float t = fminf(hit + kIn[i] / len, 1);
        for (int q = 0; q < 2; q++) at[q] = a[q] + (b[q] - a[q]) * t;
        seen = LgBellyAt(k, at[0], at[1], h);
    }
    LgKeel(k, at[0], at[1], 0, keel);
    /* no ground from the top down: the ray began in the thing, so it is higher than that */
    LgBellyTake(k, LgPast(k->d, at[0], at[1]), keel, seen ? z : keel[2] + LgStepUp(k->d) + k->d->ground_down, h);
}

/* One row across box b, `at` along `axis`, in parts of LG_BELLY_LONG at most, each looked along both ways. */
static void LgBellyAcross(const LgLook* k, const LgBox* b, int axis, float at, LgHigh* h)
{
    const int o = !axis, parts = (int)ceilf((b->hi[o] - b->lo[o]) / LG_BELLY_LONG);
    const float len = (b->hi[o] - b->lo[o]) / (float)parts;
    for (int part = 0; part < parts; part++)
    {
        float p[2], q[2];
        p[axis] = q[axis] = at;
        p[o] = b->lo[o] + len * (float)part; q[o] = p[o] + len;
        LgBellyRow(k, p, q, h); LgBellyRow(k, q, p, h);
    }
}

/* The rows across the part of box b the hull is not over yet. Axis 0: to its right and left, 1: ahead and back. */
static void LgBellyRows(const LgLook* k, const LgBox* b, int axis, LgHigh* h)
{
    const HfLegsDef* d = k->d;
    const float lo = axis ? d->belly_rear : -d->belly_wide, hi = axis ? d->belly_front : d->belly_wide;
    for (int i = 0; i < LG_BELLY_ROWS; i++)
    {
        const float off = 0.5f + (float)i * LG_BELLY_ROW;
        if (hi + off <= b->hi[axis]) LgBellyAcross(k, b, axis, hi + off, h);
        if (lo - off >= b->lo[axis]) LgBellyAcross(k, b, axis, lo - off, h);
    }
}

/* The peaks it knows of in box b, taken into h. */
static void LgPeaks(const LgLook* k, const LgBox* b, LgHigh* h)
{
    const float* w = k->root;
    const int fwd = (k->d->flags & HF_LEGS_X_FORWARD) != 0;
    for (uint32_t i = 0; i < LG_PEAKS; i++)
    {
        const float* p = h->s->peak[i];
        if (h->s->peakAge[i] <= 0) continue;
        const float x = (p[0] - w[12]) * w[0] + (p[1] - w[13]) * w[1], y = (p[0] - w[12]) * w[4] + (p[1] - w[13]) * w[5];
        const float right = fwd ? -y : x, ahead = fwd ? x : y;
        if (right < b->lo[0] || right > b->hi[0] || ahead < b->lo[1] || ahead > b->hi[1]) continue;
        float keel[3];
        LgKeel(k, right, ahead, 0, keel);
        const float over = (p[2] - keel[2]) / fmaxf(w[10], 0.5f);
        const int past = LgPast(k->d, right, ahead);
        if (over > h->over[past]) { h->over[past] = over; memcpy(h->at[past], p, sizeof h->at[past]); }
    }
}

static LgHigh LgBellyHigh(const LgLook* k, LgUnit* s, const LgBox* b)
{
    LgHigh h = {{-INFINITY, -INFINITY}, {{0}}, s};
    float n[2];
    for (int c = 0; c < 2; c++) n[c] = fminf(fmaxf(ceilf((b->hi[c] - b->lo[c]) / LG_BELLY_STEP), 1), LG_BELLY_RAYS - 1);
    for (int i = 0; i <= (int)n[0]; i++)
        for (int j = 0; j <= (int)n[1]; j++)
            LgBellyAt(k, b->lo[0] + (b->hi[0] - b->lo[0]) * (float)i / n[0], b->lo[1] + (b->hi[1] - b->lo[1]) * (float)j / n[1], &h);
    LgBellyRows(k, b, 0, &h); LgBellyRows(k, b, 1, &h);
    LgPeaks(k, b, &h);
    return h;
}

static float LgRideMost(const HfLegsDef* d, const float* root, const float p[HF_LEGS_MAX][3], uint32_t n);

/* Every LG_ROOM_S: how high the root must be for the keel to clear the ground under it (s->belly, world; -INFINITY: any height). */
static void LgBelly(const LgLook* k, LgUnit* s, float dt)
{
    if (!(k->d->belly_over > 0) || (s->bellyAge -= dt) > 0) return;
    s->bellyAge = LG_ROOM_S;
    for (uint32_t i = 0; i < LG_PEAKS; i++) s->peakAge[i] -= LG_ROOM_S;
    LgBox b = LgBellyOver(k->d, s->way);
    if (s->barSign[0] > 0) b.hi[1] = fmaxf(b.hi[1], k->d->belly_front + LG_BELLY_LEAST);
    if (s->barSign[0] < 0) b.lo[1] = fminf(b.lo[1], k->d->belly_rear - LG_BELLY_LEAST);
    const LgHigh all = LgBellyHigh(k, s, &b);
    const int past = all.over[1] > all.over[0];
    const float high = all.over[past];
    s->bellyIn = all.over[0]; s->bellyNear = high;
    memcpy(s->bellyAt, all.at[past], sizeof s->bellyAt);
    s->belly = isfinite(high) ? k->root[14] + (high + k->d->belly_over) * fmaxf(k->root[10], 0.5f) : -INFINITY;
}

/* What to tell of the ground under its hull, once as it comes near and once as the keel meets it: 0 nothing new, 1, 2. */
static int LgBellyTells(LgUnit* s, const HfLegsDef* d)
{
    if (!(d->belly_over > 0)) return 0;
    const int is = s->bellyIn > 0 ? 2 : s->bellyNear > -d->belly_over + 0.2f ? 1 : 0, was = s->bellyIs;
    if (is == 0 && s->bellyNear > -d->belly_over - 1) return 0; /* held at its height over it: still the same ground */
    s->bellyIs = is;
    return is > was && s->bellyTold++ < 12 ? is : 0;
}

/* Whether what lies on its way (ahead, right, turn) stands higher than the keel can rise on its feet: 2, or its body has yet to
 * rise for it: 1; 0: free. more: m it needs to stop. s->barAt: where. */
static int LgBellyBars(const LgLook* k, LgUnit* s, const float way[3], float more)
{
    float p[HF_LEGS_MAX][3];
    if (!(k->d->belly_over > 0)) return 0;
    const uint32_t n = LgSpots(s, k->d, k->root, p);
    if (n < 3) return 0;
    LgBox b = LgBellyOver(k->d, way);
    if (s->round && way[0] != 0) { b.lo[0] -= LG_BELLY_CLEAR; b.hi[0] += LG_BELLY_CLEAR; } /* clear of it, not along its flank */
    const LgHigh all = LgBellyHigh(k, s, &b);
    memcpy(s->barAt, all.at[1], sizeof s->barAt);
    if (all.over[1] > fmaxf(LgRideMost(k->d, k->root, p, n) - LG_BELLY_SURE, 0)) return 2;
    const float pace = fmaxf(hypotf(way[0], way[1]), 1e-3f), part = (more + LG_BELLY_ROOM) / (pace * LG_BELLY_S);
    if (part >= 1) return all.over[1] > 0;
    b = LgBellyOver(k->d, (const float[3]){way[0] * part, way[1] * part, way[2]});
    LgHigh by = {{-INFINITY, -INFINITY}, {{0}}, s};
    LgPeaks(k, &b, &by);
    return by.over[1] > 0;
}

/* A thing no ray found holds its hull: 1, once, and it is noted as a peak at the hull's end, so the walker steps round it. go: ahead, m/s. */
static int LgStuck(const LgLook* k, LgUnit* s, float go, float dt)
{
    const HfLegsDef* d = k->d;
    const float *w = k->root, *ahead = w + ((d->flags & HF_LEGS_X_FORWARD) ? 0 : 4);
    const float went = (w[12] - s->heldAt[0]) * ahead[0] + (w[13] - s->heldAt[1]) * ahead[1];
    s->heldAt[0] = w[12]; s->heldAt[1] = w[13];
    if (fabsf(went) > 2 || !(d->belly_over > 0) || fabsf(go) < 0.3f || hypotf(s->aside[0], s->aside[1]) > 0) { s->heldFor = s->heldWent = s->heldWant = 0; return 0; }
    s->heldFor += dt; s->heldWant += fabsf(go) * dt; s->heldWent += go > 0 ? went : -went;
    if (s->heldFor < LG_HELD_S) return 0;
    const int held = s->heldWent < LG_HELD * s->heldWant;
    s->heldFor = s->heldWent = s->heldWant = 0;
    if (!held) return 0;
    float keel[3];
    LgKeel(k, 0, go > 0 ? d->belly_front + 0.5f : d->belly_rear - 0.5f, 0, keel);
    LgPeakNote(s, keel, keel[2] + LgStepUp(d) + d->ground_down, LG_HELD_KEEP);
    s->barAge = 0; /* look again now */
    return 1;
}

/* LgFeel's part for a walker this machine moves: its hull breaks what its feet would (HfLegsDef.crush), just before it meets it. Its own
 * looks pass such things, and one between its feet would hold the solid hull. */
static void LgCrushHull(const LgLook* k, LgUnit* s, float dt)
{
    const HfLegsDef* d = k->d;
    if (d->crush == 0 || k->m->remote || !(d->belly_over > 0) || (s->hullAge -= dt) > 0) return;
    s->hullAge = LG_ROOM_S;
    const float x = d->belly_wide + LG_BELLY_NEXT, lo = d->belly_rear - LG_BELLY_NEXT, hi = d->belly_front + LG_BELLY_NEXT;
    const float corner[5][2] = {{-x, lo}, {-x, hi}, {x, hi}, {x, lo}, {-x, lo}};
    for (int i = 0; i < 16; i++) /* four sides, both ways, low and high */
    {
        const int side = i & 3, back = (i >> 2) & 1;
        const float *a = corner[side + back], *b = corner[side + !back], over = i & 8 ? LG_BELLY_HIGH : 0.2f;
        float from[3], to[3], mid[3], z;
        LgKeel(k, a[0], a[1], over, from); LgKeel(k, b[0], b[1], over, to);
        LgKeel(k, 0, 0, over, mid);
        LgMet met = {0};
        LgThrough(k->m, d->crush, from, to, &z, &met);
        /* struck outward, off its middle's line with that side */
        float way[3], along[3];
        for (int q = 0; q < 3; q++) { way[q] = 0.5f * (from[q] + to[q]) - mid[q]; along[q] = to[q] - from[q]; }
        LgNorm(along);
        const float on = way[0] * along[0] + way[1] * along[1] + way[2] * along[2];
        for (int q = 0; q < 3; q++) way[q] -= on * along[q];
        LgNorm(way);
        LgStrike(s, LG_HULL, &met, way);
    }
}
