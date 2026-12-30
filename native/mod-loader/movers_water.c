/* Water for units that wade (included by movers.c before MvRay). */

static int MvRay(const MvUnit* m, const float from[3], const float to[3], float* z);

#define MV_WATER_HIT 0.05f /* a hit this close to the water's height may be the water; ground there is hit again */

static float MvWaterAt(float x, float y, float z);
static float (*g_mvWaterAt)(float x, float y, float z) = MvWaterAt; /* the fixtures' own */
static uint32_t (*g_mvSight)(HfMod* mod, const float from[3], const float to[3], const HfSight* how, HfSightHit* hit, uint32_t query) = WsSight;

/* A unit on the ground that does not float walks through water: it is neither its floor nor a wall. */
static int MvWades(const MvUnit* m)
{
    if (m->def == 0) return 0;
    const MvConf* d = &g_mvDefs[m->def - 1].def;
    return d->water != HF_WATER_FLOAT && d->mode != HF_MOVE_HOVER && d->mode != HF_MOVE_HELI && d->mode != HF_MOVE_PLANE && d->mode != HF_MOVE_BOAT;
}

/* The sight query ends on water as on ground. A ray that ends on it, or starts under it, is cast again with the aim query,
 * which passes it. */
static uint32_t MvPastWater(const float from[3], const float to[3], const HfSight* how, HfSightHit* hit)
{
    const uint32_t r = g_mvSight(&g_mvMod, from, to, how, hit, WS_RAY_C);
    if (r == HF_SIGHT_UNKNOWN) return r;
    int wet = from[2] < g_mvWaterAt(from[0], from[1], from[2]);
    if (!wet && r == HF_SIGHT_BLOCKED)
        wet = fabsf(hit->position[2] - g_mvWaterAt(hit->position[0], hit->position[1], hit->position[2])) < MV_WATER_HIT;
    if (!wet) return r;
    memset(hit, 0, sizeof *hit);
    return g_mvSight(&g_mvMod, from, to, how, hit, WS_RAY_AIM);
}

/* A pod rests on water, and a unit finds the bed only as it steps: a wading one that stands on the surface goes down to
 * the ground under it. Looked at four times a second. */
static void MvSinkIn(MvUnit* m, float dt)
{
    if (m->remote || (int)(m->age * 4.0f) == (int)((m->age - dt) * 4.0f) || !MvWades(m)) return;
    const float w = g_mvWaterAt(m->pos[0], m->pos[1], m->pos[2]);
    if (w < -499.0f || m->pos[2] >= w + 0.3f) return;
    const float from[3] = {m->pos[0], m->pos[1], m->pos[2] + 1.2f}, to[3] = {m->pos[0], m->pos[1], m->pos[2] - 60.0f};
    float g;
    if (MvRay(m, from, to, &g) && g < m->pos[2] - 0.05f) m->pos[2] = g;
}
