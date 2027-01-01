/* SDK 68: legs (hellforge_move.h HfLegsDef, docs/modding/movers.md "Legs"). A walker's leg joints are posed from its own
 * movement: each foot sweeps back in stance and swings forward lifted, a two-bone solve places the knee, and the body
 * bobs on each footfall. Every machine poses its own copy from the root's motion, so nothing is sent.
 * The joints are usually borrowed bones (an FRV's doors) that the unit's clips also set every frame. So the poses are
 * written after update_animations, at the start of update_scene (helldivers2.exe 0x1B0B10), and again before on_pose.
 * The maths are in movers_legs_pose.c. Included by movers.c after movers_view.c. */

#include "movers_legs_pose.c" /* SDK 68/83: LgDef, LgUnit, the gait and the leg solve */

typedef void (*LgSceneFn)(void* world, float dt, float xmm2);

static LgDef g_lgDefs[MV_DEFS];
static volatile LONG g_lgBroken; /* a leg broke off since the start */
static volatile LONG g_lgDefCount, g_lgHooked; /* hooked: 0 not yet, 1 yes, -1 refused */
static LgUnit g_lgUnits[MV_UNITS];
static SRWLOCK g_lgLock = SRWLOCK_INIT;
#define LG_PUSH 3.0f /* m, legs_push at most each way */
static LgSceneFn g_lgScene;

/* A joint by its name, or by "#" and its id in 8 hex digits. */
static uint32_t LgNode(const char* name) { return name && name[0] ? WcIdString32(name) : 0; }
static const LgDef* LgDefOf(uint32_t entity)
{
    for (LONG i = 0; i < g_lgDefCount; i++) if (g_lgDefs[i].def.entity == entity) return &g_lgDefs[i];
    return NULL;
}
/* A mover unit's legs: HfLegsDef.entity names the entity resource add_mover was given (its low 32 bits), while a unit
 * holds its spawned entity id, so look the def up through the unit's mover def. */
static const LgDef* LgDefOfUnit(const MvUnit* m)
{
    const LgDef* g = m->entity && m->def ? LgDefOf((uint32_t)g_mvDefs[m->def - 1].def.entity) : NULL;
    return g != NULL && !g->gone ? g : NULL;
}

/* SDK 114: the mod's correction of a whole leg LgLeg has just kept, its femur and tibia the last two. It comes before the engine
 * is given any pose: the FRV's bones are drawn as the scene update found them on most frames, whatever on_pose sets after it. */
static void LgCorrect(LgUnit* s, const LgDef* g, uint32_t i)
{
    HfJointPose p[2];
    if (g->def.on_leg == NULL || s->cut[i] || s->count < 2 || s->node[s->count - 2] != g->femur[i] || s->node[s->count - 1] != g->tibia[i]) return;
    memcpy(p, &s->pose[s->count - 2], sizeof p);
    g->def.on_leg(g->mod, s->unit, i, &p[0], &p[1], g->def.on_leg_user);
    for (uint32_t k = 0; k < sizeof p / (sizeof(float)); k++) if (!isfinite(((const float*)p)[k])) return;
    memcpy(&s->pose[s->count - 2], p, sizeof p);
}

/* Every leg's joints, as they are to be drawn. */
static void LgLegs(LgUnit* s, const LgDef* g, float off)
{
    for (uint32_t i = 0; i < g->def.leg_count; i++) { LgLeg(s, g, i, off); LgCorrect(s, g, i); }
}

/* One unit's poses for this frame (kept in s): the body bobbing, braced low, lifted by its rise joint or pushed, each leg. */
static void LgPose(LgUnit* s, const LgDef* g, float dt)
{
    const HfLegsDef* d = &g->def;
    const float* root = ((JpPoseFn)((uintptr_t)GetModuleHandleW(NULL) + JP_WORLD_POSE))(s->unit, 0);
    if (root == NULL) return;
    LgGait(s, d, root, dt);
    LgTread(s, d, root, dt);
    s->count = 0;
    const float off = LgBodyOff(s, g);
    float rise = 0, r[16];
    if (g->rise && ApiJointPose(&g_mvMod, s->unit, g->rise, HF_POSE_LOCAL, r) && isfinite(r[11]) && fabsf(r[11] - d->rise_z) < 3.0f) rise = r[11] - d->rise_z;
    if (!s->bodyRead) s->bodyRead = ApiJointPose(&g_mvMod, s->unit, g->body, HF_POSE_LOCAL, s->bodyRest);
    LgTipStep(&s->tip, dt);
    if (s->bodyRead) { HfJointPose b; memcpy(&b, s->bodyRest, sizeof b); b.position[0] += s->push[0]; b.position[1] += s->push[1]; b.position[2] += off + rise; LgTipPose(&s->tip, &b); LgKeep(s, g->body, &b); }
    LgLegs(s, g, off);
}


/* The leg state of a mover's unit slot, started again when the slot holds a new unit: folded, with fold points (it
 * arrives in a pod), else standing. */
static LgUnit* LgUnitAt(int i, const MvUnit* m, const LgDef* g)
{
    LgUnit* s = &g_lgUnits[i];
    if (s->entity != m->entity || s->unit != m->unit)
    {
        memset(s, 0, sizeof *s);
        s->entity = m->entity; s->unit = m->unit;
        s->fold = s->foldWant = (g->def.flags & HF_LEGS_FOLDS) ? 1.0f : 0.0f;
    }
    return s;
}

#include "movers_legs_seen.c" /* what its feet pass (MvSolid) */
#include "movers_legs_way.c" /* footholds: LgFind, LgPick, LgBar */

/* SDK 101, in the movers' update (the game thread, where rays may be cast): the ground under each foot of a unit's walker,
 * and where a swinging one comes down. Every machine asks for its own copy. */
static void LgFeel(MvUnit* m, float dt)
{
    const LgDef* g = m->unit && g_lgDefCount ? LgDefOfUnit(m) : NULL;
    float root[16];
    m->feet = g != NULL && LgGrounded(&g->def);
    if (!m->feet || !ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, root) || !isfinite(root[12])) return;
    AcquireSRWLockExclusive(&g_lgLock);
    LgUnit* s = LgUnitAt((int)(m - g_mvUnits), m, g);
    /* its feet pass Helldivers and enemies; MvSolidCheck lists them only for a walker HellForge moves by its root */
    if ((s->listAge -= dt) <= 0 && (m->physics || m->remote)) { MvListMobile(m); s->listAge = MV_SOLID_S; }
    const uint32_t was = s->inLeg;
    s->inLeg = 0;
    LgFeet(m, s, &g->def, root, dt);
    const uint32_t leg = s->inLeg, in = s->inUnit, force = g->def.crush;
    const int told = leg && !was && s->inTold++ < 8;
    const float over = s->inOver, at[2] = {s->inAt[0], s->inAt[1]};
    const LgLook look = {m, &g->def, root};
    LgCrushFeet(&look, s, dt);
    LgCrushHull(&look, s, dt);
    const int belly = LgBellyTells(s, &g->def);
    const float in_hull = s->bellyNear, by[3] = {s->bellyAt[0], s->bellyAt[1], s->bellyAt[2]};
    ReleaseSRWLockExclusive(&g_lgLock);
    if (told) ApiLog(g->mod, "legs: unit %u, leg %u stands at %.1f %.1f in something %.1f m over its ground (unit %u; 0: the level's own)", m->entity, leg - 1,
        (double)at[0], (double)at[1], (double)over, in);
    if (belly) ApiLog(g->mod, "legs: unit %u at %.1f %.1f %.1f %s at %.1f %.1f %.1f (%.1f m over its keel)", m->entity, (double)root[12], (double)root[13], (double)root[14],
        belly == 2 ? "has its hull on what stands" : "rises for what stands under its hull", (double)by[0], (double)by[1], (double)by[2], (double)in_hull);
    if (g_lgBlowCount) LgBlows(m, g->mod, force);
}

/* HfLegsDef.level: the turn impulse that holds a walker's physics body upright, added to t. w: its root, om: its spin. */
static void LgLevel(const LgDef* g, LgUnit* s, const MvConf* c, const float w[16], const float om[3], float dt, float t[3])
{
    float slope[2], reach = 0;
    const float roll = c->unit_inertia[1] > 0 ? c->unit_inertia[1] : 0.8f, pitch = c->unit_inertia[2] > 0 ? c->unit_inertia[2] : 1.0f;
    for (uint32_t i = 0; i < g->def.leg_count; i++) reach += hypotf(g->def.legs[i].foot[0], g->def.legs[i].foot[1]) / (float)g->def.leg_count;
    if (!LgSlope(s, &g->def, w, slope)) { s->leanSum[0] = s->leanSum[1] = s->lean[0] = s->lean[1] = 0; return; } /* in the air, or on ground it does not know */
    s->leanMost = MV_G * 0.7f * reach / fmaxf(roll, pitch);
    float a[2];
    LgLean(s, &g->def, w, slope, dt);
    LgLevelTurn(s, w + 8, om, dt, a);
    const float right = (a[0] * w[0] + a[1] * w[1]) * pitch, ahead = (a[0] * w[4] + a[1] * w[5]) * roll;
    for (int k = 0; k < 3; k++) t[k] += (w[k] * right + w[4 + k] * ahead) * dt;
}

/* MvBodyTick's turn impulse t given to the body, with what keeps a levelled walker upright. */
static void LgTurnBody(const MvUnit* m, const MvConf* c, const float w[16], const float om[3], float mass, float dt, float t[3])
{
    const LgDef* g = g_lgDefCount ? LgDefOfUnit(m) : NULL;
    if (g != NULL && g->def.level > 0)
    {
        float hold[3] = {0};
        AcquireSRWLockExclusive(&g_lgLock);
        LgLevel(g, LgUnitAt((int)(m - g_mvUnits), m, g), c, w, om, dt, hold);
        ReleaseSRWLockExclusive(&g_lgLock);
        for (int k = 0; k < 3; k++) t[k] += hold[k] * mass;
    }
    g_hvAngular(m->body, t);
}

#include "movers_legs_ride.c" /* SDK 102: the body carried at its feet's mean height (LgPushBody) */

/* HF_LEGS_CARRIES: `w`, the root's pose its fixed guns and zones stand in, lowered as the brace lowers its body. */
static void LgCarry(const MvUnit* m, float w[16])
{
    const LgDef* g = LgDefOfUnit(m);
    const LgUnit* s = &g_lgUnits[m - g_mvUnits];
    if (g == NULL || !(g->def.flags & HF_LEGS_CARRIES) || s->entity != m->entity) return;
    for (int k = 0; k < 3; k++) w[12 + k] -= w[8 + k] * s->brace * g->def.brace_drop;
}

/* A leg's hip, knee and foot in the world, from its joints. 0: they don't read. */
static int LgPathNow(const MvUnit* m, const LgDef* g, uint32_t i, float femur[16], float tibia[16], float path[3][3])
{
    if (!ApiJointPose(&g_mvMod, m->unit, g->femur[i], HF_POSE_WORLD, femur) || !ApiJointPose(&g_mvMod, m->unit, g->tibia[i], HF_POSE_WORLD, tibia)) return 0;
    LgPathOf(g, i, femur, tibia, path);
    return 1;
}

/* What of a unit's leg i broke off: 0, HF_LEG_OFF_KNEE or HF_LEG_OFF_HIP. */
static uint32_t LgCutOf(const MvUnit* m, uint32_t i)
{
    const LgUnit* s = &g_lgUnits[m - g_mvUnits];
    return s->entity == m->entity && s->unit == m->unit ? s->cut[i] : 0;
}

/* Whether p (world) is at most `within` metres from the line hip - knee - foot of a unit's leg `leg` (1 and up), and on which
 * half. The line comes from the joints, so a lifted, folded or braced leg counts where it is. 0 when it has no such leg, or
 * that half broke off. */
static int LgHits(const MvUnit* m, uint32_t leg, const float p[3], float within, uint32_t* half)
{
    const LgDef* g = LgDefOfUnit(m);
    float femur[16], tibia[16], path[3][3];
    if (g == NULL || leg == 0 || leg > g->def.leg_count || !LgPathNow(m, g, leg - 1, femur, tibia, path)) return 0;
    const uint32_t cut = LgCutOf(m, leg - 1);
    if (cut == HF_LEG_OFF_KNEE) memcpy(path[2], path[1], sizeof path[2]);
    uint32_t nearest = 0;
    if (cut == HF_LEG_OFF_HIP || LgFromPath(path, p, &nearest) > within) return 0;
    *half = nearest;
    return 1;
}

#define LG_OFF_NEAR 1.5f /* m round a part that broke off where a hit is taken as one on it */

/* Whether a hit at p (world) lands on a part that broke off: it still belongs to the unit, but does it no harm. */
static int LgOffHit(const MvUnit* m, const float p[3])
{
    const LgDef* g = LgDefOfUnit(m);
    for (uint32_t i = 0; g != NULL && i < g->def.leg_count; i++)
    {
        float femur[16], tibia[16], path[3][3];
        uint32_t half;
        const uint32_t cut = LgCutOf(m, i);
        if (!cut || !LgPathNow(m, g, i, femur, tibia, path)) continue;
        if (cut == HF_LEG_OFF_KNEE) memcpy(path[0], path[1], sizeof path[0]);
        if (LgFromPath(path, p, &half) <= LG_OFF_NEAR) return 1;
    }
    return 0;
}

/* The ground under a part's three points, from a little over each: it falls onto rocks and wrecks too. */
static void LgUnderPiece(const MvUnit* m, LgPiece* p)
{
    for (int i = 0; i < 3; i++)
    {
        const float from[3] = {p->at[i][0], p->at[i][1], p->at[i][2] + 0.5f}, to[3] = {p->at[i][0], p->at[i][1], p->at[i][2] - 30.0f};
        float z;
        if (MvRay(m, from, to, &z)) p->ground[i] = z;
    }
}

/* A leg that is to break off does, as it stands now. 0: its joints don't read yet. */
static int LgStartPiece(const MvUnit* m, const LgDef* g, const LgUnit* s, uint32_t i, const float root[16], LgPiece* p)
{
    LgStands leg;
    const int hip = s->cut[i] == HF_LEG_OFF_HIP;
    if (!LgPathNow(m, g, i, leg.femur, leg.tibia, leg.path)) return 0;
    const float v[3] = {root[4] * s->speed, root[5] * s->speed, root[6] * s->speed};
    LgBreak(p, hip, &leg, root + 12, v, g->def.break_fling, g->def.break_radius > 0 ? g->def.break_radius : LG_THICK);
    ApiLog(g->mod, "legs: unit %u: leg %u breaks off at the %s", m->entity, i, hip ? "hip" : "knee");
    return 1;
}

/* SDK 103, in the movers' update: legs that are to break off do, and what came off falls and lies. */
static void LgFall(const MvUnit* m, float dt)
{
    const LgDef* g = m->unit && g_lgBroken ? LgDefOfUnit(m) : NULL;
    float root[16];
    if (g == NULL || !(dt > 0) || !ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, root) || !isfinite(root[12])) return;
    AcquireSRWLockExclusive(&g_lgLock);
    LgUnit* s = LgUnitAt((int)(m - g_mvUnits), m, g);
    for (uint32_t i = 0; i < g->def.leg_count; i++)
    {
        LgPiece* p = &s->piece[i];
        float away[3];
        if (!s->cut[i] || p->gone || (!p->live && !LgStartPiece(m, g, s, i, root, p))) continue;
        if (p->lay <= 0) LgUnderPiece(m, p);
        LgSub(p->at[1], root + 12, away);
        LgPieceMove(p, dt, g->def.break_lie > 0 ? g->def.break_lie : LG_LIE_S, LgLen(away) > LG_FAR);
    }
    ReleaseSRWLockExclusive(&g_lgLock);
}

/* The joint a leg's femur or tibia hangs from. */
static uint32_t LgParentOf(const LgDef* g, uint32_t i, int tibia)
{
    if (!(g->def.flags & HF_LEGS_CHAINED)) return g->body;
    return tibia ? g->femur[i] : g->coxa[i] ? g->coxa[i] : g->body;
}

/* One joint of a part that came off, set where the part is now. on_pose: as its callbacks pose, else as update_scene's start does. */
static void LgPosePiece(const LgUnit* s, const LgDef* g, uint32_t i, int tibia, const float root[16], int on_pose)
{
    const uint32_t node = tibia ? g->tibia[i] : g->femur[i], up = LgParentOf(g, i, tibia);
    float at[16], parent[16];
    HfJointPose local;
    LgPieceAt(&s->piece[i], tibia, root, at);
    if (up == g->femur[i] && s->cut[i] == HF_LEG_OFF_HIP) LgPieceAt(&s->piece[i], 0, root, parent); /* that came off with it */
    else if (!ApiJointPose(&g_mvMod, s->unit, up, HF_POSE_WORLD, parent)) return;
    LgUnderParent(parent, at, &local);
    const int32_t index = JpNodeOf(s->unit, node);
    if (on_pose) JpApply(s->unit, node, &local);
    else if (index >= 0) g_tcamSetPose(s->unit, index, (const float*)&local);
}

/* A unit's parts that came off, under the poses their parents have now (locks held). */
static void LgPosePieces(const LgUnit* s, const LgDef* g, int on_pose)
{
    float root[16];
    if (!g_lgBroken || !ApiJointPose(&g_mvMod, s->unit, 0, HF_POSE_WORLD, root)) return;
    for (uint32_t i = 0; i < g->def.leg_count; i++)
    {
        if (!s->cut[i] || !s->piece[i].live) continue;
        if (s->cut[i] == HF_LEG_OFF_HIP) LgPosePiece(s, g, i, 0, root, on_pose);
        LgPosePiece(s, g, i, 1, root, on_pose);
    }
}

/* One legged unit's gait moved on and its poses set, in update_scene (locks held). */
static void LgSceneUnit(int i, float dt)
{
    const MvUnit* m = &g_mvUnits[i];
    const LgDef* g = m->unit ? LgDefOfUnit(m) : NULL;
    if (g == NULL) g_lgUnits[i].count = 0; /* nothing for LgFrame to pose again */
    if (g == NULL || JpNodeOf(m->unit, 0) < 0) return;
    LgUnit* s = LgUnitAt(i, m, g);
    LgPose(s, g, dt);
    for (int k = 0; k < s->count; k++)
    {
        const int32_t index = JpNodeOf(s->unit, s->node[k]);
        if (index >= 0) g_tcamSetPose(s->unit, index, (const float*)&s->pose[k]);
    }
    LgPosePieces(s, g, 0);
}

/* In update_scene, main world, after the clips: every legged unit's gait moves on and its poses are set. Try: a movers
 * update holding the lock on this thread must not wait on itself; LgFrame poses that frame. */
static void LgSceneDetour(void* world, float dt, float xmm2)
{
    const int shown = g_tcamWorld && world == (void*)g_tcamWorld();
    if (shown && g_lgDefCount && dt > 0 && TryAcquireSRWLockShared(&g_mvLock))
    {
        AcquireSRWLockExclusive(&g_lgLock);
        for (int i = 0; i < MV_UNITS; i++) LgSceneUnit(i, fminf(dt, 0.1f));
        ReleaseSRWLockExclusive(&g_lgLock);
        ReleaseSRWLockShared(&g_mvLock);
    }
    if (shown) JpScene(); /* after the legs */
    g_lgScene(world, dt, xmm2);
}

/* Before on_pose's stages (joint_poses.c JpPose): the same poses again, in case a clip set its own after update_scene's start.
 * Never in the render step after those: a mod's correction in on_pose would be undone. */
static void LgFrame(void)
{
    AcquireSRWLockExclusive(&g_lgLock);
    for (int i = 0; i < MV_UNITS; i++)
        for (int k = 0; g_lgUnits[i].unit && k < g_lgUnits[i].count; k++) JpApply(g_lgUnits[i].unit, g_lgUnits[i].node[k], &g_lgUnits[i].pose[k]);
    ReleaseSRWLockExclusive(&g_lgLock);
}

/* Render step: update_scene hooked, once, for add_legs and on_pose's scene stage. */
static void LgSceneHook(void)
{
    if (InterlockedCompareExchange(&g_lgHooked, -1, 0) != 0) return;
    const uintptr_t scene = FnMapped(SDK_FN_WorldUpdateScene);
    const int ok = scene != 0 && !LoaderHook("legs", scene, (void*)LgSceneDetour, (void**)&g_lgScene);
    InterlockedExchange(&g_lgHooked, ok ? 1 : -1);
    Note(ok ? "movers: legs posed after the animation update and again before the frame's poses go to the renderer; on_pose's scene stage too"
            : "movers: update_scene is not the reviewed code; legs stay still, on_pose's scene stage runs with the others");
}

static int LgSceneHooked(void) { return g_lgHooked == 1; }

static void LgRender(HfMod* mod, void* user)
{
    (void)mod; (void)user;
    LgSceneHook();
}

/* on_pose, once the frame's root poses are final: what came off stands still on the ground however its walker moves. */
static void LgPosePiecesAll(HfMod* mod, void* user)
{
    (void)mod; (void)user;
    if (!g_lgBroken || !TryAcquireSRWLockShared(&g_mvLock)) return;
    AcquireSRWLockExclusive(&g_lgLock);
    for (int i = 0; i < MV_UNITS; i++)
    {
        const MvUnit* m = &g_mvUnits[i];
        const LgDef* g = m->entity && m->unit ? LgDefOfUnit(m) : NULL;
        if (g != NULL && g_lgUnits[i].entity == m->entity && g_lgUnits[i].unit == m->unit) LgPosePieces(&g_lgUnits[i], g, 1);
    }
    ReleaseSRWLockExclusive(&g_lgLock);
    ReleaseSRWLockShared(&g_mvLock);
}

/* A definition from add_legs's. Strings are hashed here. */
static void LgMake(HfMod* mod, const HfLegsDef* in, LgDef* g)
{
    memset(g, 0, sizeof *g);
    memcpy(&g->def, in, in->size >= sizeof *in ? sizeof *in : in->size >= LG_SDK112_END ? LG_SDK112_END : in->size >= LG_SDK106_END ? LG_SDK106_END : in->size >= LG_SDK103_END ? LG_SDK103_END : in->size >= LG_SDK102_END ? LG_SDK102_END : in->size >= LG_SDK101_END ? LG_SDK101_END : in->size >= LG_SDK99_END ? LG_SDK99_END : in->size < LG_SDK83_END ? in->size : LG_SDK83_END);
    g->mod = mod;
    g->body = LgNode(in->body);
    g->rise = in->size >= LG_SDK83_END ? LgNode(in->rise) : 0;
    for (uint32_t i = 0; i < in->leg_count; i++)
    {
        g->femur[i] = LgNode(in->legs[i].femur); g->tibia[i] = LgNode(in->legs[i].tibia);
        g->coxa[i] = (g->def.flags & HF_LEGS_COXAE) ? LgNode(in->coxa[i].name) : 0;
        g->def.legs[i].femur = g->def.legs[i].tibia = g->def.coxa[i].name = NULL;
    }
    g->def.body = g->def.rise = NULL;
    if (!(g->def.turn_reach > 0)) g->def.turn_reach = 8.0f;
    LgRest(g);
    g->beats[0] = LgBeats(&g->def, 0); g->beats[1] = LgBeats(&g->def, 1);
}

/* A slot's definition replaced (g_lgLock held): a new body joint's rest is read again. */
static void LgReplace(LgDef* g, const LgDef* fresh)
{
    const int body = g->body != fresh->body;
    *g = *fresh;
    for (int i = 0; i < MV_UNITS && body; i++) g_lgUnits[i].bodyRead = 0;
}

/* The legs of a mod taken out, or of the version before the one being set up, taken by `mod`. NULL, or why not. */
static const char* LgTake(const HfMod* mod, LgDef* g, const LgDef* fresh)
{
    const char* why = NULL;
    AcquireSRWLockExclusive(&g_lgLock);
    if (g->gone || ModGone(g->mod)) LgReplace(g, fresh);
    else if (!SlotWaits(g->mod, mod)) why = "that entity has legs";
    else
    {
        LgDef* next = (LgDef*)SlotKeep(g->next, fresh, sizeof *fresh);
        if (next != NULL) g->next = next;
        else why = "out of memory";
    }
    ReleaseSRWLockExclusive(&g_lgLock);
    return why;
}

/* MvForget's part for the legs: a waiting definition moves in, else the legs stay as the clips pose them. */
static void LgForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_lgLock);
    for (LONG i = 0; i < g_lgDefCount; i++)
    {
        LgDef* g = &g_lgDefs[i];
        LgDef* next = g->next;
        if (next != NULL && next->mod == mod) { free(next); g->next = next = NULL; }
        if (g->mod != mod || g->gone) continue;
        g->gone = 1;
        if (next != NULL) { LgReplace(g, next); free(next); }
    }
    ReleaseSRWLockExclusive(&g_lgLock);
}

/* SDK 68, add_legs (SDK 83 fields when the def is that size): 0 added, 1 refused (logged). */
static int ApiAddLegs(HfMod* mod, const HfLegsDef* in)
{
    LgDef fresh;
    const char* why = LgRefusal(in, LgNode);
    if (!why)
    {
        LgMake(mod, in, &fresh);
        LgDef* has = (LgDef*)LgDefOf(in->entity);
        if (has != NULL) why = LgTake(mod, has, &fresh);
        else if (g_lgDefCount >= MV_DEFS) why = "as many entities have legs as there is room for";
        else
        {
            g_lgDefs[g_lgDefCount] = fresh;
            InterlockedIncrement(&g_lgDefCount); /* readers walk up to the count without a lock, so the slot is whole first */
        }
    }
    if (why) { ApiLog(mod, "add_legs: refused: %s", why); return 1; }
    InterlockedExchange(&g_jpWanted, 1);
    static int posed; /* one callback serves every entity's legs */
    if (!posed && !(posed = ApiOnRender(&g_mvMod, LgRender, NULL))) { ApiLog(mod, "add_legs: joint poses are off (modloader.log says why): legs stay still"); return 1; }
    static int pieces;
    if (!pieces && !(pieces = ApiOnPose(&g_mvMod, HF_POSE_STAGE_VEHICLES, LgPosePiecesAll, NULL))) ApiLog(mod, "add_legs: parts that break off may tremble as the walker moves (on_pose is off)");
    ApiLog(mod, "add_legs: entity %u, %u legs, %u beats a cycle, flags %X%s", in->entity, in->leg_count, fresh.beats[0], fresh.def.flags, fresh.def.gait2.duty > 0 ? ", two gaits" : "");
    return 0;
}

/* legs_disable on one unit. A leg that broke off stays as it broke until it is given back. */
static void LgLose(LgUnit* s, uint32_t leg, uint32_t how)
{
    s->disabled = how ? s->disabled | (1u << leg) : s->disabled & ~(1u << leg);
    if (how >= HF_LEG_OFF_KNEE && !s->cut[leg]) { s->cut[leg] = (uint8_t)how; g_lgBroken = 1; }
    if (how) return;
    s->cut[leg] = 0;
    memset(&s->piece[leg], 0, sizeof s->piece[leg]);
}

#define LG_WALKS 0.1f /* of its gait: under it, its feet all stand */
/* What a legs_ call asks of a walker. */
typedef struct LgAsk { const char* call; uint32_t entity; float right, ahead; uint32_t leg, value; float blend; } LgAsk;
typedef int (*LgAskFn)(LgUnit* s, const LgDef* g, const LgAsk* a);

/* fn for the entity's walker here, or with entity 0 for every one of the mod's. 0 when one took it, 1 when none did. */
static int LgEach(HfMod* mod, const LgAsk* a, LgAskFn fn)
{
    int done = 1;
    if (MvInDrive(mod, a->call)) return 1;
    AcquireSRWLockShared(&g_mvLock);
    AcquireSRWLockExclusive(&g_lgLock);
    for (int i = 0; i < MV_UNITS; i++)
    {
        const MvUnit* m = &g_mvUnits[i];
        const LgDef* g = m->entity && m->unit && (!a->entity || m->entity == a->entity) ? LgDefOfUnit(m) : NULL;
        if (g && (a->entity || g->mod == mod) && fn(LgUnitAt(i, m, g), g, a)) done = 0;
    }
    ReleaseSRWLockExclusive(&g_lgLock);
    ReleaseSRWLockShared(&g_mvLock);
    return done;
}

static int LgPushed(LgUnit* s, const LgDef* g, const LgAsk* a) { (void)g; s->push[0] = a->right; s->push[1] = a->ahead; return 1; }

/* SDK 105, legs_push: where the body is drawn over its feet, right and ahead, from the next frame on. */
static int ApiLegsPush(HfMod* mod, uint32_t entity, float right, float ahead)
{
    if (!(fabsf(right) <= LG_PUSH && fabsf(ahead) <= LG_PUSH)) { ApiLog(mod, "legs_push: refused: right and ahead -3 .. 3 m"); return 1; }
    return LgEach(mod, &(LgAsk){.call = "legs_push", .entity = entity, .right = right, .ahead = ahead}, LgPushed);
}

/* One already falling or down is left as it is. */
static int LgToppled(LgUnit* s, const LgDef* g, const LgAsk* a)
{
    if (s->tip.stop > 0 && (a->right != 0 || a->ahead != 0)) return 1;
    LgTipStart(&s->tip, &g->def, s->disabled, a->right, a->ahead, s->brace * g->def.brace_drop);
    if (s->tip.stop > 0) ApiLog(g->mod, "legs: unit %u falls over, %.0f degrees", s->entity, (double)(s->tip.stop / MV_DEG));
    return 1;
}

/* SDK 116, legs_topple: a walker falls over toward right, ahead (its own axes) and stays down; 0, 0 stands it up. */
static int ApiLegsTopple(HfMod* mod, uint32_t entity, float right, float ahead)
{
    if (!isfinite(right) || !isfinite(ahead)) { ApiLog(mod, "legs_topple: refused: right and ahead"); return 1; }
    return LgEach(mod, &(LgAsk){.call = "legs_topple", .entity = entity, .right = right, .ahead = ahead}, LgToppled);
}

static int LgPosed(LgUnit* s, const LgDef* g, const LgAsk* a)
{
    if (a->value == HF_LEGS_FOLD && !(g->def.flags & HF_LEGS_FOLDS)) return 0;
    s->braceWant = a->value == HF_LEGS_BRACE; s->foldWant = a->value == HF_LEGS_FOLD; s->braceRate = a->blend;
    return 1;
}

/* SDK 68, legs_pose: HF_LEGS_WALK, HF_LEGS_BRACE or (SDK 83) HF_LEGS_FOLD, blended over blend_s. Each machine calls it. */
static int ApiLegsPose(HfMod* mod, uint32_t entity, uint32_t pose, float blend_s)
{
    if (pose > HF_LEGS_FOLD || !(blend_s >= 0 && blend_s <= 30)) { ApiLog(mod, "legs_pose: refused: pose 0, 1 or 2, blend 0 .. 30 s"); return 1; }
    const int none = LgEach(mod, &(LgAsk){.call = "legs_pose", .entity = entity, .value = pose, .blend = blend_s}, LgPosed);
    if (none) ApiLog(mod, "legs_pose: entity %u has no legged unit here (or, to fold, no HF_LEGS_FOLDS)", entity);
    return none;
}

static int LgLost(LgUnit* s, const LgDef* g, const LgAsk* a)
{
    if (a->leg >= g->def.leg_count) return 0;
    LgLose(s, a->leg, a->value);
    return 1;
}

/* SDK 68, legs_disable: a lost leg (index from 0) is held up off the ground (SDK 99: lost_lift, lost_out) or, SDK 103, breaks
 * off (HF_LEG_OFF_KNEE, HF_LEG_OFF_HIP); 0 gives it back. */
static int ApiLegsDisable(HfMod* mod, uint32_t entity, uint32_t leg, uint32_t disabled)
{
    if (leg >= HF_LEGS_MAX) { ApiLog(mod, "legs_disable: refused: leg 0 .. 7"); return 1; }
    if (disabled > HF_LEG_OFF_HIP) { ApiLog(mod, "legs_disable: refused: disabled 0 .. 3 (HF_LEG_...)"); return 1; }
    const int none = LgEach(mod, &(LgAsk){.call = "legs_disable", .entity = entity, .leg = leg, .value = disabled}, LgLost);
    if (none) ApiLog(mod, "legs_disable: entity %u has no legged unit here with a leg %u", entity, leg);
    return none;
}

/* SDK 124, legs_state: where one leg's foot is and what it does. Reads the joints, so any machine's copy answers. */
static int ApiLegsState(HfMod* mod, uint32_t entity, uint32_t leg, HfLegState* state)
{
    if (state == NULL || state->size < sizeof *state || MvInDrive(mod, "legs_state")) return 0;
    HfLegState now = {.size = sizeof now};
    float femur[16], tibia[16], path[3][3], u;
    int done = 0;
    AcquireSRWLockShared(&g_mvLock);
    AcquireSRWLockExclusive(&g_lgLock);
    const MvUnit* m = MvUnitOf(entity);
    const LgDef* g = m != NULL && m->unit ? LgDefOfUnit(m) : NULL;
    if (g != NULL && leg < g->def.leg_count && LgPathNow(m, g, leg, femur, tibia, path))
    {
        const LgUnit* s = LgUnitAt((int)(m - g_mvUnits), m, g);
        memcpy(now.foot, path[2], sizeof now.foot);
        now.cut = s->cut[leg];
        now.disabled = s->disabled >> leg & 1;
        now.planted = !now.cut && !now.disabled && s->tip.stop <= 0 && !(s->gait > LG_WALKS && LgSwings(s, &g->def, leg, &u));
        now.ground_unit = now.planted ? s->on[leg] : 0;
        now.barred = s->bar && s->barLeg == leg;
        done = 1;
    }
    ReleaseSRWLockExclusive(&g_lgLock);
    ReleaseSRWLockShared(&g_mvLock);
    if (done) *state = now;
    return done;
}

#define MV_LEGS_API ApiAddLegs, ApiLegsPose, ApiLegsDisable /* SDK 68, at the end of the table */
