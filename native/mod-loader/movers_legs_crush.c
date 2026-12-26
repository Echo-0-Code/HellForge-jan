/* SDK 106, HfLegsDef.crush (docs/modding/legs.md "Feet that crush"): a walker's feet go through what the game can destroy and
 * they are heavy enough for, and destroy it there. The game's own giants do it by a demolition force on their feet (a Factory
 * Strider's 50, a Charger's 41, an Exosuit's 30), so this asks and calls what those do (game.dll 0x13D9B60 has the same calls in
 * this order; docs/internals-world.md "Destructibles"). Included by movers_legs_way.c. */

#define LG_CRUSH_SYSTEM 0x346D528u /* game.dll: the destruction system (hf_global_DestructionRecords) */
#define LG_CRUSH_THROUGH 12        /* things one ray passes at most */
#define LG_CRUSH_AGAIN 0.25f       /* s until the same thing is struck again: the game breaks it an update later */
#define LG_CRUSH_TOLD 40           /* blows of one walker the log names */
#define LG_CRUSH_KNEE 0.6f         /* m over its sole a foot meets a wall */
#define LG_CRUSH_SOLE 0.3f         /* m under its sole a foot still breaks something */

/* Asks: does it still have a stage to break, and does this force break it. Then the blow. `Prop` ones take an instance id, which
 * a hit names in place of a unit when its actor has bit 23. */
typedef uint8_t (*LgStandsFn)(uintptr_t system, uint32_t unit);
typedef uint8_t (*LgYieldsFn)(uint64_t unused, uint32_t unit, uint32_t force);
typedef void (*LgSmashFn)(uint64_t unused, uint32_t unit, const float at[3], const float way[3], uint32_t strength, uint8_t force, uint8_t all, uint64_t peer);
typedef uint32_t* (*LgOwnerFn)(uint32_t* entity, uint32_t unit);
#define LG_STANDS 0x13E1850u
#define LG_STANDS_PROP 0x13E1960u
#define LG_YIELDS 0x13E2530u
#define LG_YIELDS_PROP 0x13E2660u
#define LG_SMASH 0x13E2930u
#define LG_SMASH_PROP 0x13E2BA0u
#define LG_OWNER 0xFD9980u         /* a unit's entity */

static const ActPin kLgCrushPins[] = {
    {0, LG_STANDS, "48895c240848896c2410488974241848897c24204c8bc985d27455448b91505f0c00"},
    {0, LG_STANDS_PROP, "48895c240848896c2410488974241848897c24203b150aeede004c8bc97451448b91685f0c00"},
    {0, LG_YIELDS, "40534157488b1dedaf08024533d248896c2418458bf8"},
    {0, LG_YIELDS_PROP, "40534157488b1dbdae08024533d248896c2418458bf8"},
    {0, LG_SMASH, "48894c240853555657415541574881eca8000000488b3dddab0802"},
    {0, LG_SMASH_PROP, "48894c240853555657415541574881ec98000000488b3d6da90802"},
    {0, LG_OWNER, "4883ec084c8bc985d275108b05dbab4a02"}};
static int g_lgCrush; /* 0 not checked, 1 as reviewed, -1 not */

/* What a ray met: a unit, or an instance (prop 1) of one. */
typedef struct LgHit { uint32_t unit; int prop; float at[3]; } LgHit;
typedef struct LgMet { uint32_t n; LgHit hit[8]; } LgMet; /* what one foot broke through in one update */

/* The nearest thing on a ray but those in `past`: 1 with *hit. */
static int LgSee(const uint32_t past[4], const float from[3], const float to[3], LgHit* hit)
{
    const HfSight how = {sizeof how, {past[0], past[1], past[2], past[3]}, 0, 0};
    HfSightHit h;
    memset(&h, 0, sizeof h);
    if (ApiLineOfSight(&g_mvMod, from, to, &how, &h) != HF_SIGHT_BLOCKED || !isfinite(h.position[2])) return 0;
    hit->unit = h.unit; hit->prop = (g_wsHitActor >> 23) & 1;
    memcpy(hit->at, h.position, sizeof hit->at);
    return 1;
}

/* The destruction system, once its functions are the reviewed ones; 0 without. */
static uintptr_t LgCrushSystem(uintptr_t* game)
{
    uintptr_t system = 0;
    *game = ApiModuleBase("game.dll", NULL);
    if (g_lgCrush == 0 && *game)
    {
        g_lgCrush = ActPins(*game, kLgCrushPins, sizeof kLgCrushPins / sizeof kLgCrushPins[0]) ? 1 : -1;
        if (g_lgCrush < 0) Note("legs: the game's destruction calls are not the reviewed ones; feet crush nothing");
    }
    return g_lgCrush > 0 && EvpPtr(*game + LG_CRUSH_SYSTEM, &system) ? system : 0;
}

/* A foot of this force breaks it: the level's own, not an entity (a bunker, a Fabricator, an objective stay). */
static int LgYields(uint32_t force, const LgHit* hit)
{
    uintptr_t game, system = hit->unit ? LgCrushSystem(&game) : 0;
    if (!system) return 0;
    if (hit->prop) return ((LgStandsFn)(game + LG_STANDS_PROP))(system, hit->unit) && ((LgYieldsFn)(game + LG_YIELDS_PROP))(0, hit->unit, force);
    uint32_t entity = 0;
    ((LgOwnerFn)(game + LG_OWNER))(&entity, hit->unit);
    return entity == EvpU32(game + ABL_HANDLE_NONE, ~0u) && ((LgStandsFn)(game + LG_STANDS))(system, hit->unit) &&
        ((LgYieldsFn)(game + LG_YIELDS))(0, hit->unit, force);
}

/* The blow, as the game gives it: it tells the other machines itself. Only for what LgYields just answered 1 for. */
static void LgSmash(uint32_t force, const LgHit* hit, const float way[3])
{
    uintptr_t game;
    if (LgCrushSystem(&game)) ((LgSmashFn)(game + (hit->prop ? LG_SMASH_PROP : LG_SMASH)))(0, hit->unit, hit->at, way, 0, (uint8_t)force, 0, 0);
}

static int (*g_lgSee)(const uint32_t past[4], const float from[3], const float to[3], LgHit* hit) = LgSee; /* the fixtures' own */
static int (*g_lgYields)(uint32_t force, const LgHit* hit) = LgYields;
static void (*g_lgSmash)(uint32_t force, const LgHit* hit, const float way[3]) = LgSmash;

/* MvRay for feet that crush: what yields to them is passed, and listed in met (or NULL). */
static int LgThrough(const MvUnit* m, uint32_t force, const float from[3], const float to[3], float* z, LgMet* met)
{
    float at[3] = {from[0], from[1], from[2]}, dir[3];
    uint32_t past[4] = {m->unit, 0, 0, 0};
    LgSub(to, from, dir);
    const float l = LgLen(dir);
    LgNorm(dir);
    for (uint32_t k = 0; k < LG_CRUSH_THROUGH; k++)
    {
        LgHit hit;
        float left[3];
        if (!g_lgSee(past, at, to, &hit)) return 0;
        const int yields = g_lgYields(force, &hit);
        if (!yields && (hit.unit == 0 || hit.prop || MvSolid(m, hit.unit))) /* MvSolid knows no instance ids */
        {
            *z = hit.at[2]; ((MvUnit*)m)->lastHit = hit.unit; ((MvUnit*)m)->lastHitZ = hit.at[2];
            return 1;
        }
        if (yields && met && met->n < sizeof met->hit / sizeof *met->hit) met->hit[met->n++] = hit;
        past[1 + k % 3] = hit.unit;
        for (int i = 0; i < 3; i++) at[i] = hit.at[i] + dir[i] * 0.02f;
        LgSub(at, from, left);
        if (LgLen(left) >= l) return 0;
    }
    return 0;
}

#define LG_HULL ~0u /* LgBlow.leg: not a foot, the hull (LgCrushHull) */
/* The blows of one walker's update, struck once its lock is free (LgBlows). Game thread. */
typedef struct LgBlow { LgHit hit; float way[3]; uint32_t leg; int told; } LgBlow;
static LgBlow g_lgBlows[16];
static uint32_t g_lgBlowCount;

/* Notes a blow for each thing a foot met, once in LG_CRUSH_AGAIN. */
static void LgStrike(LgUnit* s, uint32_t leg, const LgMet* met, const float way[3])
{
    for (uint32_t i = 0; i < met->n; i++)
    {
        const LgHit* hit = &met->hit[i];
        uint32_t old = 0, slot = 0;
        for (; slot < LG_STRUCK && !(s->struckAge[slot] > 0 && s->struck[slot] == hit->unit); slot++) if (s->struckAge[slot] < s->struckAge[old]) old = slot;
        if (slot < LG_STRUCK || g_lgBlowCount >= sizeof g_lgBlows / sizeof *g_lgBlows) continue;
        s->struck[old] = hit->unit; s->struckAge[old] = LG_CRUSH_AGAIN;
        g_lgBlows[g_lgBlowCount++] = (LgBlow){*hit, {way[0], way[1], way[2]}, leg, s->struckTold < LG_CRUSH_TOLD && s->struckTold++ >= 0};
    }
}

/* LgFeel's, after the lock: a thing two feet met, or that an earlier blow took along, is asked about again first. */
static void LgBlows(const MvUnit* m, HfMod* mod, uint32_t force)
{
    const SeUnitNameFn name = g_lgBlowCount ? (SeUnitNameFn)ApiFunction(&g_mvMod, "UnitResourceName") : NULL;
    for (uint32_t i = 0; i < g_lgBlowCount; i++)
    {
        const LgBlow* b = &g_lgBlows[i];
        if (!g_lgYields(force, &b->hit)) continue;
        const uint64_t what = name && !b->hit.prop && g_mvFromHandle && g_mvFromHandle(b->hit.unit) ? name(b->hit.unit) : 0;
        g_lgSmash(force, &b->hit, b->way);
        char with[24] = "its hull";
        if (b->leg != LG_HULL) snprintf(with, sizeof with, "leg %u", b->leg);
        if (b->told) ApiLog(mod, "legs: unit %u crushes %s %u (%016llX) at %.1f %.1f %.1f with %s", m->entity, b->hit.prop ? "prop" : "unit", b->hit.unit,
            (unsigned long long)what, (double)b->hit.at[0], (double)b->hit.at[1], (double)b->hit.at[2], with);
    }
    g_lgBlowCount = 0;
}

/* What foot i (root frame) is in: a look down through one spot of its sole an update, from the hip's height, and along the way it
 * went since the last. */
static void LgCrushFoot(const LgLook* k, LgUnit* s, uint32_t i, const float foot[3])
{
    static const float kSpot[5][2] = {{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    const HfLegsDef* d = k->d;
    const float reach = d->crush_reach > 0 ? d->crush_reach : LG_FOOT, *spot = kSpot[s->crushTurn % 5];
    float w[3], way[3], z;
    LgMet met = {0};
    LgWorld(d, k->root, foot, w);
    if ((s->toed >> i) & 1) LgSub(w, s->toe[i], way); else way[0] = way[1] = way[2] = 0;
    const float gone = hypotf(way[0], way[1]);
    if (gone > 0.01f && gone < d->stride)
    {
        const float on = 1 + reach / gone, from[3] = {s->toe[i][0], s->toe[i][1], s->toe[i][2] + LG_CRUSH_KNEE};
        const float to[3] = {from[0] + way[0] * on, from[1] + way[1] * on, w[2] + LG_CRUSH_KNEE};
        LgThrough(k->m, d->crush, from, to, &z, &met);
    }
    const float x = w[0] + spot[0] * reach, y = w[1] + spot[1] * reach, up = fmaxf(LgTall(d, i) - foot[2], 1.0f);
    const float top[3] = {x, y, w[2] + up}, low[3] = {x, y, w[2] - LG_CRUSH_SOLE};
    LgThrough(k->m, d->crush, top, low, &z, &met);
    memcpy(s->toe[i], w, sizeof w); s->toed |= 1u << i;
    if (gone > 0.01f) LgNorm(way); else { way[0] = way[1] = 0; way[2] = -1; }
    LgStrike(s, i, &met, way);
}

/* LgFeel's part for a walker this machine moves: its feet break what they stand in. */
static void LgCrushFeet(const LgLook* k, LgUnit* s, float dt)
{
    if (k->d->crush == 0 || k->m->remote) return;
    for (uint32_t i = 0; i < LG_STRUCK; i++) s->struckAge[i] -= dt;
    s->crushTurn++;
    for (uint32_t i = 0; i < k->d->leg_count; i++)
    {
        float foot[3];
        if (((s->disabled >> i) & 1) || s->fold > 0) { s->toed &= ~(1u << i); continue; }
        LgSole(s, k->d, i, foot);
        LgCrushFoot(k, s, i, foot);
    }
}
