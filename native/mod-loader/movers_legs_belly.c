/* SDK 112: a low hull over high ground (HfLegsDef.belly_over, docs/modding/legs.md). A walker that rides on its feet follows the
 * mean ground under them. A rise or a rock between its legs, with no foot on it, then meets the hull, and holds it. Rays look at
 * the ground under the hull, and where it goes next; the body rides higher for what comes too near its keel, as far as its feet
 * reach. What it can't clear bars its way (LgBarred). Included by movers_legs_way.c. */

#define LG_BELLY_S 3.0f  /* s ahead of the hull it looks: LG_RIDE brings the body most of the way up in that time */
#define LG_BELLY_STEP 4.0f /* m between two rays at most, up to LG_BELLY_RAYS a side: a rock narrower than that may slip through */
#define LG_BELLY_RAYS 24
#define LG_BELLY_REACH 0.98f /* of ground_down: how deep its feet may stand under a body that rises for its keel */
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

/* How far the highest ground in a box stands over the plane of the keel, along the body's up (m, negative: under it), -INFINITY with
 * none found, and where in the world. 0: what the hull is over now, 1: the rest. */
typedef struct LgHigh { float over[2], at[2][3]; } LgHigh;

/* The ground at one place of the hull's plane (m right and ahead of the root), taken into h if it is the highest yet. */
static void LgBellyAt(const LgLook* k, float right, float ahead, LgHigh* h)
{
    const HfLegsDef* d = k->d;
    const int fwd = (d->flags & HF_LEGS_X_FORWARD) != 0;
    const float deep = d->belly_over + d->ground_up + d->ground_down; /* under a body that rose for it, it still counts */
    const float p[3] = {fwd ? ahead : right, fwd ? -right : ahead, d->belly_z};
    const int past = fabsf(right) > d->belly_wide + 0.01f || ahead < d->belly_rear - 0.01f || ahead > d->belly_front + 0.01f;
    float keel[3], z;
    LgWorld(d, k->root, p, keel);
    const float top[3] = {keel[0], keel[1], keel[2] + (past ? LgStepUp(d) + d->ground_down : LG_BELLY_IN)}, low[3] = {keel[0], keel[1], keel[2] - deep};
    if (!LgRay(k, top, low, &z)) return;
    const float over = (z - keel[2]) / fmaxf(k->root[10], 0.5f);
    if (over <= h->over[past]) return;
    h->over[past] = over;
    h->at[past][0] = keel[0]; h->at[past][1] = keel[1]; h->at[past][2] = z;
}

static LgHigh LgBellyHigh(const LgLook* k, const LgBox* b)
{
    LgHigh h = {{-INFINITY, -INFINITY}};
    float n[2];
    for (int c = 0; c < 2; c++) n[c] = fminf(fmaxf(ceilf((b->hi[c] - b->lo[c]) / LG_BELLY_STEP), 1), LG_BELLY_RAYS - 1);
    for (int i = 0; i <= (int)n[0]; i++)
        for (int j = 0; j <= (int)n[1]; j++)
            LgBellyAt(k, b->lo[0] + (b->hi[0] - b->lo[0]) * (float)i / n[0], b->lo[1] + (b->hi[1] - b->lo[1]) * (float)j / n[1], &h);
    return h;
}

static float LgRideMost(const HfLegsDef* d, const float* root, const float p[HF_LEGS_MAX][3], uint32_t n);

/* Every LG_ROOM_S: how high the root must be for the keel to clear the ground under it (s->belly, world; -INFINITY: any height). */
static void LgBelly(const LgLook* k, LgUnit* s, float dt)
{
    if (!(k->d->belly_over > 0) || (s->bellyAge -= dt) > 0) return;
    s->bellyAge = LG_ROOM_S;
    const LgBox b = LgBellyOver(k->d, s->way);
    const LgHigh all = LgBellyHigh(k, &b);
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

/* Whether what lies on its way (ahead, right, turn) stands higher than the keel can rise on its feet; s->barAt: where. */
static int LgBellyBars(const LgLook* k, LgUnit* s, const float way[3])
{
    float p[HF_LEGS_MAX][3];
    if (!(k->d->belly_over > 0)) return 0;
    const uint32_t n = LgSpots(s, k->d, k->root, p);
    if (n < 3) return 0;
    const LgBox b = LgBellyOver(k->d, way);
    const LgHigh all = LgBellyHigh(k, &b);
    memcpy(s->barAt, all.at[1], sizeof s->barAt);
    return all.over[1] > fmaxf(LgRideMost(k->d, k->root, p, n), 0);
}
