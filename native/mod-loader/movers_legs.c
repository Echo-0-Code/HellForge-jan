/* SDK 68: legs (hellforge_move.h HfLegsDef, docs/modding/movers.md "Legs"). A walker's leg joints are posed from its own
 * movement: each foot sweeps back in stance and swings forward lifted, a two-bone solve places the knee, and the body
 * bobs on each footfall. Every machine poses its own copy from the root's motion, so nothing is sent.
 * The joints are usually borrowed bones (an FRV's doors) that the unit's clips also set every frame. So the poses are
 * written after update_animations, at the start of update_scene (helldivers2.exe 0x1B0B10), and again at render.
 * The maths are in movers_legs_pose.c. Included by movers.c after movers_view.c. */

#include "movers_legs_pose.c" /* SDK 68/83: LgDef, LgUnit, the gait and the leg solve */

typedef void (*LgSceneFn)(void* world, float dt, float xmm2);

static LgDef g_lgDefs[MV_DEFS];
static volatile LONG g_lgDefCount, g_lgHooked; /* hooked: 0 not yet, 1 scene and render, -1 render only */
static LgUnit g_lgUnits[MV_UNITS];
static SRWLOCK g_lgLock = SRWLOCK_INIT;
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

/* One unit's poses for this frame (kept in s): the body bobbing, braced low or lifted by its rise joint, each leg. */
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
    if (s->bodyRead) { HfJointPose b; memcpy(&b, s->bodyRest, sizeof b); b.position[2] += off + rise; LgKeep(s, g->body, &b); }
    for (uint32_t i = 0; i < d->leg_count; i++) LgLeg(s, g, i, off);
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

/* A ray straight down past a foot's place p (root frame), from its hip's height to its reach: the ground's world height. */
static int LgFind(const MvUnit* m, const HfLegsDef* d, uint32_t i, const float* root, const float p[3], float* z)
{
    const float base = ((d->flags & HF_LEGS_STANCES) ? d->stance[i] : d->legs[i].foot)[2];
    const float level[3] = {p[0], p[1], base};
    float at[3];
    LgWorld(d, root, level, at);
    const float up = fmaxf(d->legs[i].hip[2] - base, d->ground_up + 0.5f);
    const float from[3] = {at[0], at[1], at[2] + up}, to[3] = {at[0], at[1], at[2] - d->ground_down - 1.0f};
    return MvRay(m, from, to, z);
}

/* SDK 101, in the movers' update (the game thread, where rays may be cast): the ground under each foot of a unit's walker,
 * and where a swinging one comes down. Every machine asks for its own copy. */
static void LgFeel(MvUnit* m, float dt)
{
    const LgDef* g = m->unit && g_lgDefCount ? LgDefOfUnit(m) : NULL;
    float root[16];
    if (g == NULL || !LgGrounded(&g->def) || !ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, root) || !isfinite(root[12])) return;
    AcquireSRWLockExclusive(&g_lgLock);
    LgUnit* s = LgUnitAt((int)(m - g_mvUnits), m, g);
    /* its feet pass Helldivers and enemies; MvSolidCheck lists them only for a walker HellForge moves by its root */
    if ((s->listAge -= dt) <= 0 && (m->physics || m->remote)) { MvListMobile(m); s->listAge = MV_SOLID_S; }
    for (uint32_t i = 0; i < g->def.leg_count; i++)
    {
        float foot[3], there[3], under, land, u;
        LgFoot(s, &g->def, i, foot);
        if (!LgFind(m, &g->def, i, root, foot, &under)) continue;
        land = under;
        LgLanding(s, &g->def, i, foot, there);
        if (LgSwings(s, &g->def, i, &u) && !LgFind(m, &g->def, i, root, there, &land)) land = under;
        s->under[i] = under; s->land[i] = land; s->miss[i] = 0;
    }
    s->rayed = 1;
    ReleaseSRWLockExclusive(&g_lgLock);
}

/* HfLegsDef.level: the turn impulse that holds a walker's physics body upright, added to t. w: its root, om: its spin. */
static void LgLevel(const LgDef* g, LgUnit* s, const MvConf* c, const float w[16], const float om[3], float dt, float t[3])
{
    float slope[2], reach = 0;
    const float roll = c->unit_inertia[1] > 0 ? c->unit_inertia[1] : 0.8f, pitch = c->unit_inertia[2] > 0 ? c->unit_inertia[2] : 1.0f;
    for (uint32_t i = 0; i < g->def.leg_count; i++) reach += hypotf(g->def.legs[i].foot[0], g->def.legs[i].foot[1]) / (float)g->def.leg_count;
    if (!LgSlope(s, &g->def, w, slope)) { s->leanSum[0] = s->leanSum[1] = 0; return; } /* in the air, or on ground it does not know */
    s->leanMost = MV_G * 0.7f * reach / fmaxf(roll, pitch);
    float a[2];
    LgLevelTurn(s, &g->def, w + 8, om, slope, dt, a);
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

/* Whether p (world) is at most `within` metres from the line hip - knee - foot of a unit's leg `leg` (1 and up). The line
 * comes from the joints, so a lifted, folded or braced leg counts where it is. 0 when it has no such leg. */
static int LgHits(const MvUnit* m, uint32_t leg, const float p[3], float within)
{
    const LgDef* g = LgDefOfUnit(m);
    float femur[16], tibia[16], path[3][3];
    if (g == NULL || leg == 0 || leg > g->def.leg_count) return 0;
    if (!ApiJointPose(&g_mvMod, m->unit, g->femur[leg - 1], HF_POSE_WORLD, femur) || !ApiJointPose(&g_mvMod, m->unit, g->tibia[leg - 1], HF_POSE_WORLD, tibia)) return 0;
    LgPathOf(g, leg - 1, femur, tibia, path);
    return LgFromPath(path, p) <= within;
}

/* One legged unit's gait moved on and its poses set, in update_scene (locks held). */
static void LgSceneUnit(int i, float dt)
{
    const MvUnit* m = &g_mvUnits[i];
    const LgDef* g = m->unit ? LgDefOfUnit(m) : NULL;
    if (g == NULL) g_lgUnits[i].count = 0; /* nothing for LgRender to pose again */
    if (g == NULL || JpNodeOf(m->unit, 0) < 0) return;
    LgUnit* s = LgUnitAt(i, m, g);
    LgPose(s, g, dt);
    for (int k = 0; k < s->count; k++)
    {
        const int32_t index = JpNodeOf(s->unit, s->node[k]);
        if (index >= 0) g_tcamSetPose(s->unit, index, (const float*)&s->pose[k]);
    }
}

/* In update_scene, main world, after the clips: every legged unit's gait moves on and its poses are set. Try: a movers
 * update holding the lock on this thread must not wait on itself; the render step poses that frame. */
static void LgSceneDetour(void* world, float dt, float xmm2)
{
    if (g_lgDefCount && g_tcamWorld && world == (void*)g_tcamWorld() && dt > 0 && TryAcquireSRWLockShared(&g_mvLock))
    {
        AcquireSRWLockExclusive(&g_lgLock);
        for (int i = 0; i < MV_UNITS; i++) LgSceneUnit(i, fminf(dt, 0.1f));
        ReleaseSRWLockExclusive(&g_lgLock);
        ReleaseSRWLockShared(&g_mvLock);
    }
    g_lgScene(world, dt, xmm2);
}

/* Render step: the same poses again, in case a clip set its own after update_scene. */
static void LgRender(HfMod* mod, void* user)
{
    (void)mod; (void)user;
    if (InterlockedCompareExchange(&g_lgHooked, -1, 0) == 0)
    {
        const uintptr_t scene = FnMapped(SDK_FN_WorldUpdateScene);
        const int ok = scene != 0 && !LoaderHook("legs", scene, (void*)LgSceneDetour, (void**)&g_lgScene);
        InterlockedExchange(&g_lgHooked, ok ? 1 : -1);
        Note(ok ? "movers: legs posed after the animation update and again at render" : "movers: legs: update_scene is not the reviewed code; legs posed at render only");
    }
    AcquireSRWLockExclusive(&g_lgLock);
    for (int i = 0; i < MV_UNITS; i++)
        for (int k = 0; g_lgUnits[i].unit && k < g_lgUnits[i].count; k++) JpApply(g_lgUnits[i].unit, g_lgUnits[i].node[k], &g_lgUnits[i].pose[k]);
    ReleaseSRWLockExclusive(&g_lgLock);
}

/* A definition from add_legs's. Strings are hashed here. */
static void LgMake(HfMod* mod, const HfLegsDef* in, LgDef* g)
{
    memset(g, 0, sizeof *g);
    memcpy(&g->def, in, in->size >= sizeof *in ? sizeof *in : in->size >= LG_SDK101_END ? LG_SDK101_END : in->size >= LG_SDK99_END ? LG_SDK99_END : in->size < LG_SDK83_END ? in->size : LG_SDK83_END);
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
        else if (g_lgDefCount >= MV_DEFS) why = "32 entities have legs already";
        else
        {
            g_lgDefs[g_lgDefCount] = fresh;
            InterlockedIncrement(&g_lgDefCount); /* readers walk up to the count without a lock, so the slot is whole first */
        }
    }
    if (why) { ApiLog(mod, "add_legs: refused: %s", why); return 1; }
    InterlockedExchange(&g_jpWanted, 1);
    static int posed; /* one render step serves every entity's legs */
    if (!posed && !(posed = ApiOnRender(&g_mvMod, LgRender, NULL))) { ApiLog(mod, "add_legs: joint poses are off (modloader.log says why): legs stay still"); return 1; }
    ApiLog(mod, "add_legs: entity %u, %u legs, %u beats a cycle, flags %X%s", in->entity, in->leg_count, fresh.beats[0], fresh.def.flags, fresh.def.gait2.duty > 0 ? ", two gaits" : "");
    return 0;
}

/* The leg state of each of entity's units on this machine, under the lock: set the pose (leg < 0) or a disabled leg. */
static int LgSet(HfMod* mod, const char* what, uint32_t entity, int leg, uint32_t value, float blend)
{
    int done = 1;
    AcquireSRWLockShared(&g_mvLock);
    AcquireSRWLockExclusive(&g_lgLock);
    for (int i = 0; i < MV_UNITS; i++)
    {
        const MvUnit* m = &g_mvUnits[i];
        const LgDef* g = m->entity == entity && m->unit ? LgDefOfUnit(m) : NULL;
        if (!g || (leg < 0 && value == HF_LEGS_FOLD && !(g->def.flags & HF_LEGS_FOLDS))) continue;
        LgUnit* s = LgUnitAt(i, m, g);
        if (leg < 0) { s->braceWant = value == HF_LEGS_BRACE; s->foldWant = value == HF_LEGS_FOLD; s->braceRate = blend; }
        else s->disabled = value ? s->disabled | (1u << leg) : s->disabled & ~(1u << leg);
        done = 0;
    }
    ReleaseSRWLockExclusive(&g_lgLock);
    ReleaseSRWLockShared(&g_mvLock);
    if (done) ApiLog(mod, "%s: entity %u has no legged unit here (or, to fold, no HF_LEGS_FOLDS)", what, entity);
    return done;
}

/* SDK 68, legs_pose: HF_LEGS_WALK, HF_LEGS_BRACE or (SDK 83) HF_LEGS_FOLD, blended over blend_s. Each machine calls it. */
static int ApiLegsPose(HfMod* mod, uint32_t entity, uint32_t pose, float blend_s)
{
    if (pose > HF_LEGS_FOLD || !(blend_s >= 0 && blend_s <= 30)) { ApiLog(mod, "legs_pose: refused: pose 0, 1 or 2, blend 0 .. 30 s"); return 1; }
    return MvInDrive(mod, "legs_pose") || LgSet(mod, "legs_pose", entity, -1, pose, blend_s);
}



/* SDK 68, legs_disable: a lost leg (index from 0) is held up off the ground (SDK 99: lost_lift, lost_out); 0 gives it back. */
static int ApiLegsDisable(HfMod* mod, uint32_t entity, uint32_t leg, uint32_t disabled)
{
    if (leg >= HF_LEGS_MAX) { ApiLog(mod, "legs_disable: refused: leg 0 .. 7"); return 1; }
    return MvInDrive(mod, "legs_disable") || LgSet(mod, "legs_disable", entity, (int)leg, disabled, 0);
}

#define MV_LEGS_API ApiAddLegs, ApiLegsPose, ApiLegsDisable /* SDK 68, at the end of the table */
