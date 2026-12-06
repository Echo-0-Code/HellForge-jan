/* SDK 68: legs (hellforge_move.h HfLegsDef, docs/modding/movers.md "Legs"). A walker's leg joints are posed from its own
 * movement: each foot sweeps back in stance and swings forward lifted, a two-bone solve places the knee, and the body
 * bobs on each footfall. Every machine poses its own copy from the root's motion, so nothing is sent.
 * The joints are usually borrowed bones (an FRV's doors) that the unit's clips also set every frame. So the poses are
 * written after update_animations, at the start of update_scene (helldivers2.exe 0x1B0B10), and again at render.
 * Included by movers.c after movers_view.c. */

#define LG_SCENE 0x1B0B10u
static const uint8_t kLgScene[] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20, 0x55, 0x41,
                                   0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xA8, 0x48, 0x81, 0xEC, 0x30, 0x01, 0x00, 0x00};
#define LG_POSES (1 + 2 * HF_LEGS_MAX)

typedef struct LgDef { HfLegsDef def; uint32_t body, femur[HF_LEGS_MAX], tibia[HF_LEGS_MAX], beats; float bend[HF_LEGS_MAX][3]; } LgDef;
typedef struct LgUnit
{
    uint32_t entity, unit, disabled;
    float phase, gait, speed, brace, braceWant, braceRate, last[3], lastFwd[2], bodyRest[16];
    int haveLast, bodyRead, count;
    uint32_t node[LG_POSES];
    HfJointPose pose[LG_POSES];
} LgUnit;
typedef void (*LgSceneFn)(void* world, float dt, float xmm2);

static LgDef g_lgDefs[MV_DEFS];
static volatile LONG g_lgDefCount, g_lgHooked; /* hooked: 0 not yet, 1 scene and render, -1 render only */
static LgUnit g_lgUnits[MV_UNITS];
static SRWLOCK g_lgLock = SRWLOCK_INIT;
static LgSceneFn g_lgScene;

static uint32_t LgNode(const char* name) { return name && name[0] ? (uint32_t)(Murmur64A(name, strlen(name)) >> 32) : 0; }
static const LgDef* LgDefOf(uint32_t entity)
{
    for (LONG i = 0; i < g_lgDefCount; i++) if (g_lgDefs[i].def.entity == entity) return &g_lgDefs[i];
    return NULL;
}
/* A mover unit's legs: HfLegsDef.entity names the entity resource add_mover was given (its low 32 bits), while a unit
 * holds its spawned entity id, so look the def up through the unit's mover def. */
static const LgDef* LgDefOfUnit(const MvUnit* m)
{
    return m->entity && m->def ? LgDefOf((uint32_t)g_mvDefs[m->def - 1].def.entity) : NULL;
}
static float LgLen(const float a[3]) { return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
static void LgSub(const float a[3], const float b[3], float o[3]) { o[0] = a[0] - b[0]; o[1] = a[1] - b[1]; o[2] = a[2] - b[2]; }
static void LgCross(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static void LgNorm(float a[3]) { const float l = LgLen(a); if (l > 1e-6f) { a[0] /= l; a[1] /= l; a[2] /= l; } }

/* The joint's pose: its rest axes turned by the turn that takes the rest segment onto the posed one, at `at`. */
static void LgTurned(HfJointPose* p, const float rest[9], const float r0[3], const float r1[3], const float n0[3], const float n1[3], const float at[3])
{
    /* The shortest turn from the rest segment to the posed one. Frames built against "up" flipped their side axis
     * when a segment passed vertical, a half-turn twist of the joint once a stride. */
    float a[3], b[3], v[3], R[3][3];
    LgSub(r1, r0, a); LgNorm(a); LgSub(n1, n0, b); LgNorm(b);
    LgCross(a, b, v);
    const float c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2], k = c > -0.999f ? 1.0f / (1.0f + c) : 0.0f;
    const float V[3][3] = {{0, -v[2], v[1]}, {v[2], 0, -v[0]}, {-v[1], v[0], 0}};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            R[i][j] = (i == j) + V[i][j] + k * (V[i][0] * V[0][j] + V[i][1] * V[1][j] + V[i][2] * V[2][j]);
    memset(p, 0, sizeof *p);
    for (int row = 0; row < 3; row++)
        for (int i = 0; i < 3; i++) p->axes[3 * row + i] = R[i][0] * rest[3 * row] + R[i][1] * rest[3 * row + 1] + R[i][2] * rest[3 * row + 2];
    memcpy(p->position, at, 12);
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
    const float along = bend[0] * u[0] + bend[1] * u[1] + bend[2] * u[2];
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
    const float along = k[0] * u[0] + k[1] * u[1] + k[2] * u[2];
    for (int c = 0; c < 3; c++) bend[c] = k[c] - along * u[c];
    if (LgLen(bend) < 1e-3f) { bend[0] = bend[1] = 0; bend[2] = 1; }
    LgNorm(bend);
}

/* Forward speed and turn rate from the root's motion since the last scene update; the gait follows them. */
static void LgGait(LgUnit* s, const HfLegsDef* d, const float* root, float dt)
{
    float fwd = 0, turn = 0;
    if (s->haveLast)
    {
        const float m[3] = {root[12] - s->last[0], root[13] - s->last[1], root[14] - s->last[2]};
        float da = atan2f(root[5], root[4]) - atan2f(s->lastFwd[1], s->lastFwd[0]);
        da -= 6.2831853f * floorf((da + 3.14159265f) / 6.2831853f);
        fwd = (m[0] * root[4] + m[1] * root[5] + m[2] * root[6]) / dt;
        turn = da / dt;
        if (fabsf(fwd) > 30.0f) fwd = 0; /* a teleport or a drop, not a step */
    }
    memcpy(s->last, root + 12, 12); s->lastFwd[0] = root[4]; s->lastFwd[1] = root[5]; s->haveLast = 1;
    const float k = 1.0f - expf(-dt * 4.0f);
    s->speed += (fwd - s->speed) * k;
    const float step = fmaxf(fabsf(s->speed), fabsf(turn) * d->turn_reach);
    s->gait += ((step > 0.15f ? fminf(step / d->speed, 1.0f) : 0.0f) - s->gait) * k;
    /* the foot covers a stride while planted (duty of the cycle); backward walking runs the cycle backward */
    const float dir = s->speed < -0.05f ? -1.0f : 1.0f;
    s->phase += dir * (step > 0.15f ? fmaxf(step, 0.6f) : 0.0f) * d->duty * dt / d->stride;
    s->phase -= floorf(s->phase);
    const float to = s->braceWant, by = s->braceRate > 0 ? dt / s->braceRate : 1.0f;
    s->brace = s->brace < to ? fminf(s->brace + by, to) : fmaxf(s->brace - by, to);
}

/* Where one foot stands now, in the model frame. */
static void LgFoot(const LgUnit* s, const HfLegsDef* d, uint32_t i, float foot[3])
{
    const HfLeg* L = &d->legs[i];
    float lp = s->phase + L->phase, dy, dz = 0;
    lp -= floorf(lp);
    if (lp < d->duty) dy = d->stride * (0.5f - lp / d->duty);
    else
    {
        const float u = (lp - d->duty) / (1.0f - d->duty);
        dy = -0.5f * d->stride * cosf(3.14159265f * u);
        dz = d->lift * powf(fmaxf(0.0f, sinf(3.14159265f * u)), 1.2f);
    }
    const float out[2] = {L->foot[0] - d->body_at[0], L->foot[1] - d->body_at[1]}, ol = sqrtf(out[0] * out[0] + out[1] * out[1]);
    const float widen = ol > 1e-3f ? s->brace * d->brace_widen / ol : 0;
    const int off = (s->disabled >> i) & 1;
    foot[0] = L->foot[0] + out[0] * widen;
    foot[1] = L->foot[1] + out[1] * widen + (off ? 0 : dy * s->gait);
    foot[2] = L->foot[2] + (off ? d->lift : dz * s->gait);
}

static void LgKeep(LgUnit* s, uint32_t node, const HfJointPose* p)
{
    if (s->count < LG_POSES && node) { s->node[s->count] = node; s->pose[s->count] = *p; s->count++; }
}

/* One unit's poses for this frame (kept in s): the body bobbing or braced low, each leg's femur and tibia. */
static void LgPose(LgUnit* s, const LgDef* g, float dt)
{
    const HfLegsDef* d = &g->def;
    const float* root = ((JpPoseFn)((uintptr_t)GetModuleHandleW(NULL) + JP_WORLD_POSE))(s->unit, 0);
    if (root == NULL) return;
    LgGait(s, d, root, dt);
    s->count = 0;
    const float p2 = s->phase * (float)g->beats - floorf(s->phase * (float)g->beats);
    const float off = s->gait * (d->bob * powf(fmaxf(0.0f, sinf(3.14159265f * p2)), 0.7f) - d->bob * 0.5f) - s->brace * d->brace_drop;
    if (!s->bodyRead) s->bodyRead = ApiJointPose(&g_mvMod, s->unit, g->body, HF_POSE_LOCAL, s->bodyRest);
    if (s->bodyRead) { HfJointPose b; memcpy(&b, s->bodyRest, sizeof b); b.position[2] += off; LgKeep(s, g->body, &b); }
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        const HfLeg* L = &d->legs[i];
        float foot[3], knee[3], t[3], femurAt[3], tibiaAt[3];
        const float hip[3] = {L->hip[0], L->hip[1], L->hip[2] + off};
        LgFoot(s, d, i, foot);
        LgSub(L->knee, L->hip, t); const float la = LgLen(t);
        LgSub(L->foot, L->knee, t); const float lb = LgLen(t);
        LgKnee(hip, foot, la, lb, g->bend[i], knee);
        HfJointPose p;
        LgSub(L->hip, d->body_at, femurAt);
        LgTurned(&p, L->femur_axes, L->hip, L->knee, hip, knee, femurAt);
        LgKeep(s, g->femur[i], &p);
        LgSub(knee, d->body_at, tibiaAt); tibiaAt[2] -= off;
        LgTurned(&p, L->tibia_axes, L->knee, L->foot, knee, foot, tibiaAt);
        LgKeep(s, g->tibia[i], &p);
    }
}

/* The leg state of a mover's unit slot, started again when the slot holds a new unit. */
static LgUnit* LgUnitAt(int i, const MvUnit* m)
{
    LgUnit* s = &g_lgUnits[i];
    if (s->entity != m->entity || s->unit != m->unit) { memset(s, 0, sizeof *s); s->entity = m->entity; s->unit = m->unit; }
    return s;
}

/* One legged unit's gait moved on and its poses set, in update_scene (locks held). */
static void LgSceneUnit(int i, float dt)
{
    const MvUnit* m = &g_mvUnits[i];
    const LgDef* g = m->unit ? LgDefOfUnit(m) : NULL;
    if (g == NULL || JpNodeOf(m->unit, 0) < 0) return;
    LgUnit* s = LgUnitAt(i, m);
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
        const uintptr_t exe = (uintptr_t)GetModuleHandleW(NULL);
        const int ok = PinMatches(exe + LG_SCENE, kLgScene, sizeof kLgScene) && !LoaderHook("legs", exe + LG_SCENE, (void*)LgSceneDetour, (void**)&g_lgScene);
        InterlockedExchange(&g_lgHooked, ok ? 1 : -1);
        Note(ok ? "movers: legs posed after the animation update and again at render" : "movers: legs: update_scene is not the reviewed code; legs posed at render only");
    }
    AcquireSRWLockExclusive(&g_lgLock);
    for (int i = 0; i < MV_UNITS; i++)
        for (int k = 0; g_lgUnits[i].unit && k < g_lgUnits[i].count; k++) JpApply(g_lgUnits[i].unit, g_lgUnits[i].node[k], &g_lgUnits[i].pose[k]);
    ReleaseSRWLockExclusive(&g_lgLock);
}

static const char* LgRefusal(const HfLegsDef* d)
{
    if (d == NULL || d->size < sizeof *d || d->entity == 0) return "no HfLegsDef, its size or its entity";
    if (d->leg_count == 0 || d->leg_count > HF_LEGS_MAX) return "leg_count 1 .. 8";
    if (!(d->stride > 0 && d->speed > 0 && d->duty > 0.05f && d->duty < 0.95f)) return "stride, speed > 0 and duty 0.05 .. 0.95";
    for (uint32_t i = 0; i < d->leg_count; i++)
        if (!LgNode(d->legs[i].femur) || !LgNode(d->legs[i].tibia) || !(d->legs[i].phase >= 0 && d->legs[i].phase < 1)) return "a leg's femur, tibia or phase (0 .. 1)";
    return NULL;
}

/* How many times a cycle a foot lands: the legs' distinct phases (two for tripods, four for a four-beat crawl). */
static uint32_t LgBeats(const HfLegsDef* d)
{
    uint32_t beats = 0;
    for (uint32_t i = 0; i < d->leg_count; i++)
    {
        int seen = 0;
        for (uint32_t j = 0; j < i; j++) seen |= fabsf(d->legs[j].phase - d->legs[i].phase) < 0.01f;
        beats += !seen;
    }
    return beats ? beats : 1;
}

/* SDK 68, add_legs: 0 added, 1 refused (logged). Strings are hashed here, so the def may be freed after. */
static int ApiAddLegs(HfMod* mod, const HfLegsDef* in)
{
    const char* why = LgRefusal(in);
    if (why) { ApiLog(mod, "add_legs: refused: %s", why); return 1; }
    if (LgDefOf(in->entity) || g_lgDefCount >= MV_DEFS) { ApiLog(mod, "add_legs: refused: entity %u has legs, or %d entities do", in->entity, MV_DEFS); return 1; }
    LgDef* g = &g_lgDefs[g_lgDefCount];
    memset(g, 0, sizeof *g);
    g->def = *in;
    g->body = LgNode(in->body);
    for (uint32_t i = 0; i < in->leg_count; i++) { g->femur[i] = LgNode(in->legs[i].femur); g->tibia[i] = LgNode(in->legs[i].tibia); g->def.legs[i].femur = g->def.legs[i].tibia = NULL; LgBend(&in->legs[i], g->bend[i]); }
    g->def.body = NULL;
    if (!(g->def.turn_reach > 0)) g->def.turn_reach = 8.0f;
    g->beats = LgBeats(in);
    InterlockedIncrement(&g_lgDefCount); /* readers walk up to the count without a lock, so the slot is whole first */
    InterlockedExchange(&g_jpWanted, 1);
    if (!ApiOnRender(&g_mvMod, LgRender, NULL)) { ApiLog(mod, "add_legs: joint poses are off (modloader.log says why): legs stay still"); return 1; }
    ApiLog(mod, "add_legs: entity %u, %u legs, %u beats a cycle", in->entity, in->leg_count, g->beats);
    return 0;
}

/* The leg state of each of entity's units on this machine, under the lock: set brace or disabled legs. */
static int LgSet(HfMod* mod, const char* what, uint32_t entity, int leg, uint32_t value, float blend)
{
    int done = 1;
    AcquireSRWLockShared(&g_mvLock);
    AcquireSRWLockExclusive(&g_lgLock);
    for (int i = 0; i < MV_UNITS; i++)
    {
        const MvUnit* m = &g_mvUnits[i];
        if (m->entity != entity || !m->unit || !LgDefOfUnit(m)) continue;
        LgUnit* s = LgUnitAt(i, m);
        if (leg < 0) { s->braceWant = value ? 1.0f : 0.0f; s->braceRate = blend; }
        else s->disabled = value ? s->disabled | (1u << leg) : s->disabled & ~(1u << leg);
        done = 0;
    }
    ReleaseSRWLockExclusive(&g_lgLock);
    ReleaseSRWLockShared(&g_mvLock);
    if (done) ApiLog(mod, "%s: entity %u has no legged unit here", what, entity);
    return done;
}

/* SDK 68, legs_pose: HF_LEGS_WALK or HF_LEGS_BRACE, blended over blend_s. Each machine calls it for its own copy. */
static int ApiLegsPose(HfMod* mod, uint32_t entity, uint32_t pose, float blend_s)
{
    if (pose > HF_LEGS_BRACE || !(blend_s >= 0 && blend_s <= 30)) { ApiLog(mod, "legs_pose: refused: pose 0 or 1, blend 0 .. 30 s"); return 1; }
    return LgSet(mod, "legs_pose", entity, -1, pose, blend_s);
}

/* SDK 68, legs_disable: a lost leg (index from 0) is held up off the ground; 0 gives it back. */
static int ApiLegsDisable(HfMod* mod, uint32_t entity, uint32_t leg, uint32_t disabled)
{
    if (leg >= HF_LEGS_MAX) { ApiLog(mod, "legs_disable: refused: leg 0 .. 7"); return 1; }
    return LgSet(mod, "legs_disable", entity, (int)leg, disabled, 0);
}

#define MV_LEGS_API ApiAddLegs, ApiLegsPose, ApiLegsDisable /* SDK 68, at the end of the table */
