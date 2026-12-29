/* SDK 81 seeking targets (docs/modding/world.md "Seeking missiles"; offsets and calls: docs/internals-world.md
 * "Seeking missiles"), game.dll build 25480438. Included by world_calls.c after entity_spawn.c (EsSpawn).
 * A fired shot takes its target only from its spawn context, and nothing reads the shooter's lock later, so writing the
 * instance's target and node and sending them as the game does (0xFD97E0, by pointer) is enough to steer it. The
 * game's own node read (0x916FA0) reads row -1 for an entity with no FactionComponent row and a node other than 0x10:
 * seeking_target refuses that. */

#define SK_FACTIONS SDK_GLOBAL_FactionManager
#define SK_ENGINE_API SDK_GLOBAL_EngineApi
#define SK_MISSILES SDK_GLOBAL_SeekingMissileManager
#define SK_EXPLOSIVES SDK_GLOBAL_ExplosiveManager
#define SK_TARGET_FIELD 0xAC08FE53u
#define SK_NODE_FIELD 0x69A47345u
#define SK_NO_HANDLE 0x7FFFu
#define SK_MAX_POINTS 16u
/* SeekingMissile record: whether the missile carries a hit round, and that round when the record names it itself. */
#define SK_CARRIES_ROUND 0xAD
#define SK_OWN_ROUND 0xB0


typedef const float* (*SkNodeFn)(uint32_t unit, uint32_t node);

/* An entity's FactionComponent row and unit; 0 when it has none. */
static int SkFactionRow(uintptr_t game, uint32_t entity, uintptr_t* row, uint32_t* unit)
{
    uintptr_t m, rows, descriptors, d;
    uint32_t i;
    if (!EvpPtr(game + SK_FACTIONS, &m) || !EvpHash(m + 0x12050, entity, 8, 4, &i) || !EvpPtr(m + 0x12070, &rows) ||
        !EvpPtr(m + 0x12068, &descriptors) || !EvpPtr(descriptors + (uintptr_t)i * 8, &d) || EvpU32(d + 8, 0) != entity) return 0;
    *row = rows + (uintptr_t)i * 0x60;
    *unit = EvpU32(d + 0xC, 0);
    return *unit != 0;
}

/* A unit's node in the world, as the scene graph has it now (game thread). */
static int SkNode(uintptr_t game, uint32_t unit, uint32_t node, float out[3])
{
    uintptr_t api, graph, fn;
    if (!EvpPtr(game + SK_ENGINE_API, &api) || !EvpPtr(api + 0x18, &graph) || !EvpPtr(graph + 0x88, &fn)) return 0;
    const float* at = ((SkNodeFn)fn)(unit, node);
    if (at == NULL) return 0;
    memcpy(out, at, 12);
    return ActIsPosition(out);
}

/* An entity's guidance points: its row's guidance nodes, or its aim node alone, as the game's lock reads them. */
static uint32_t SkPoints(uintptr_t game, uint32_t entity, HfGuidancePoint* out, uint32_t capacity)
{
    uintptr_t row;
    uint32_t unit, n = 0;
    if (capacity == 0 || !SkFactionRow(game, entity, &row, &unit)) return 0;
    uint32_t count = EvpU32(row + 0x50, 0);
    if (count > SK_MAX_POINTS) count = SK_MAX_POINTS;
    if (count == 0)
    {
        out[0].node = HF_GUIDANCE_AIM;
        return SkNode(game, unit, EvpU32(row, 0), out[0].position) ? 1u : 0u;
    }
    for (uint32_t i = 0; i < count && n < capacity; i++)
    {
        out[n].node = i;
        if (SkNode(game, unit, EvpU32(row + 0x10 + (uintptr_t)i * 4, 0), out[n].position)) n++;
    }
    return n;
}

/* homing (actions.c): the target's guidance point `pick` - 1 (0, or one it lacks: the nearest to `from`). */
static int SkAim(uintptr_t game, uint32_t target, uint32_t pick, const float from[3], float aim[3])
{
    HfGuidancePoint p[SK_MAX_POINTS];
    uint32_t n = SkPoints(game, target, p, SK_MAX_POINTS), best = n;
    float nearest = 0;
    for (uint32_t i = 0; i < n; i++)
    {
        const float dx = p[i].position[0] - from[0], dy = p[i].position[1] - from[1], dz = p[i].position[2] - from[2];
        const float d = dx * dx + dy * dy + dz * dz;
        if (pick != 0 && p[i].node == pick - 1) { best = i; break; }
        if (best == n || d < nearest) { best = i; nearest = d; }
    }
    if (best == n) return 0;
    memcpy(aim, p[best].position, 12);
    return 1;
}

static uint32_t ApiGuidancePoints(HfMod* mod, uint32_t entity, HfGuidancePoint* out, uint32_t capacity)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    if (out == NULL || capacity == 0 || !WcGameThread(mod, "guidance_points")) return 0;
    if (!game || !ActMission(game, NULL, NULL)) { ApiLog(mod, "guidance_points: refused: only in a mission"); return 0; }
    return SkPoints(game, entity, out, capacity);
}

/* A missile's place in the SeekingMissile manager: its instance, timers, descriptor and flight row. */
typedef struct SkMissile { uintptr_t manager, instance, timers, descriptor, flight; } SkMissile;
static const char* SkFind(uintptr_t game, uint32_t missile, SkMissile* m)
{
    uintptr_t descriptors, instances, timers, flights;
    uint32_t i;
    if (!EvpPtr(game + SK_MISSILES, &m->manager) || !EvpHash(m->manager + 0x20, missile, 8, 4, &i)) return "it is no seeking missile";
    if (!EvpPtr(m->manager + 0x38, &descriptors) || !EvpPtr(descriptors + (uintptr_t)i * 8, &m->descriptor) ||
        EvpU32(m->descriptor + 8, 0) != missile || !EvpPtr(m->manager + 0x50, &instances) || !EvpPtr(m->manager + 0x40, &timers) ||
        !EvpPtr(m->manager + 0x48, &flights))
        return "its SeekingMissile state does not read";
    m->instance = instances + (uintptr_t)i * 0x38;
    m->timers = timers + (uintptr_t)i * 12;
    m->flight = flights + (uintptr_t)i * 0xC0;
    return NULL;
}

/* Why the node cannot be a target's (0x916FA0 reads row -1 for an entity with no row and a node other than 0x10). */
static const char* SkNodeRefusal(uintptr_t game, uint32_t target, uint32_t node)
{
    uintptr_t row;
    uint32_t unit;
    if (node == HF_GUIDANCE_AIM) return NULL;
    if (!SkFactionRow(game, target, &row, &unit)) return "the target has no guidance points: use HF_GUIDANCE_AIM";
    return node < EvpU32(row + 0x50, 0) && node < SK_MAX_POINTS ? NULL : "the target has no such guidance point";
}

/* The mode-2 data and delay of a missile's SeekingMissile record (*delay its guidance_delay). */
static const char* SkData(uintptr_t game, uint32_t missile, float* delay)
{
    uint32_t stride = 0, mode = 0;
    const uintptr_t record = ComponentRecordOf("SeekingMissileComponentData", EvpEntityResource(game, missile, NULL), &stride, 1);
    if (record == 0 || SafeRead(record, &mode, 4) || SafeRead(record + 12, delay, 4)) return "its SeekingMissile data does not read";
    return mode == 2 ? NULL : "its SeekingMissile data is not mode 2 (a target entity)";
}

/* Why the missile cannot take this target, or NULL with its place and guidance delay. */
static const char* SkCheck(uintptr_t game, uint32_t missile, uint32_t target, uint32_t node, SkMissile* m, float* delay)
{
    const char* why = SkFind(game, missile, m);
    if (why == NULL) why = SkData(game, missile, delay);
    if (why != NULL) return why;
    if (!(EvpU32(m->descriptor + 0x14, 0) & 1)) return "another machine simulates it";
    if (target == 0) return NULL;
    return EvpAlive(target) ? SkNodeRefusal(game, target, node) : "the target is not alive";
}

/* Writes the target's handle and node into the instance, sends them as the game does, and sets guiding once the
 * missile's guidance delay is over (and its guidance not ended). */
static const char* SkSet(HfMod* mod, uintptr_t game, uint32_t missile, uint32_t target, uint32_t node)
{
    SkMissile m;
    float delay = 0;
    const char* why = SkCheck(game, missile, target, node, &m, &delay);
    if (why != NULL) return why;
    const uintptr_t guide = FnMappedFor(mod, SDK_FN_SetMissileGuiding, "seeking_target"), send = FnMappedFor(mod, SDK_FN_QueueFieldWrite, "seeking_target"),
        handleOf = FnMappedFor(mod, SDK_FN_EntityToNetwork, "seeking_target");
    if (!guide || !send || !handleOf) return "the game's functions are not the reviewed ones";
    const uint32_t handle = target != 0 ? ((uint32_t (*)(uint32_t))handleOf)(target) : SK_NO_HANDLE;
    if (handle >= SK_NO_HANDLE && target != 0) return "the target has no network handle (the missile finds it by one)";
    uint8_t timers[2] = {0, 0}, guiding = 0;
    if (SafeRead(m.timers, timers, 2) || SafeRead(m.instance + 0x34, &guiding, 1)) return "its state does not read";
    *(volatile uint32_t*)m.instance = handle;
    *(volatile uint32_t*)(m.instance + 4) = target != 0 ? node : HF_GUIDANCE_AIM;
    const uint32_t net = EvpU32(m.descriptor + 0x10, SK_NO_HANDLE);
    ((void (*)(uint32_t, uint32_t, void*))send)(net, SK_TARGET_FIELD, (void*)m.instance);
    ((void (*)(uint32_t, uint32_t, void*))send)(net, SK_NODE_FIELD, (void*)(m.instance + 4));
    const uint8_t on = target != 0 && (timers[0] || !(delay > 0)) && !timers[1];
    if (on != guiding) ((void (*)(uintptr_t, uint32_t, uint8_t))guide)(m.manager, missile, on);
    return NULL;
}

static int ApiSeekingTarget(HfMod* mod, uint32_t missile, uint32_t target, uint32_t node)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    if (!WcGameThread(mod, "seeking_target")) return 0;
    if (!game || !ActMission(game, NULL, NULL)) { ApiLog(mod, "seeking_target: refused: only in a mission"); return 0; }
    const char* why = SkSet(mod, game, missile, target, node);
    if (why != NULL) { ApiLog(mod, "seeking_target(missile %u, target %u, node %u): not done: %s", missile, target, node, why); return 0; }
    return 1;
}

static int SkRuleOf(HfMod* mod, uint32_t rule)
{
    int mine = 0;
    AcquireSRWLockShared(&g_actRulesLock);
    for (int k = 0; k < g_actRuleCount; k++) if (g_actRules[k].id == rule && g_actRules[k].mod == mod) mine = 1;
    ReleaseSRWLockShared(&g_actRulesLock);
    return mine;
}

/* A homing rule's shot in a pool slot follows this target (and point) and keeps it while it lives. */
static int ApiHomingTarget(HfMod* mod, uint32_t slot, uint32_t target, uint32_t node)
{
    if (!WcGameThread(mod, "homing_target")) return 0;
    if (target != 0 && !EvpAlive(target)) { ApiLog(mod, "homing_target(slot %u): the target %u is not alive", slot, target); return 0; }
    ActTracked* t = NULL;
    for (int i = 0; i < g_actTrackedCount; i++) if (g_actTracked[i].slot == (int)slot) t = &g_actTracked[i];
    if (t == NULL || !SkRuleOf(mod, t->rule)) { ApiLog(mod, "homing_target(slot %u): no shot of this mod's homing rules flies there", slot); return 0; }
    t->target = target;
    t->pick = target != 0 && node != HF_GUIDANCE_NEAREST ? node + 1 : 0;
    t->held = target != 0;
    return 1;
}

/* SDK 87: the mod's guiding rule for this projectile, made at its first guided round. 0 when there is no room. */
static uint32_t SkGuideRule(HfMod* mod, uint32_t type, float turn, float arm)
{
    const ActRule rule = {0, type, ACT_GUIDED, HF_SHOT_MULTIPLAYER, mod, {0}, 0, 1, 1, 1, 1, 1, turn * MV_DEG, 0, 0, arm, 1.0f};
    uint32_t id = 0;
    AcquireSRWLockShared(&g_actRulesLock);
    for (int k = 0; k < g_actRuleCount; k++)
    {
        const ActRule* r = &g_actRules[k];
        if (r->homing == ACT_GUIDED && r->mod == mod && r->projectile == type && r->turn == rule.turn && r->arm == arm) id = r->id;
    }
    ReleaseSRWLockShared(&g_actRulesLock);
    return id ? id : ActAddRule(mod, &rule, NULL, "lock-on");
}

/* The round OwnShotFire just fired steers to `target` until one of them is gone; then it flies on straight. */
static void SkGuide(HfMod* mod, uint32_t type, float turn, float arm, uint32_t target)
{
    const uint32_t slot = g_ownShotSlot;
    uintptr_t system;
    uint64_t creditor = 0;
    if (slot > 0x7FF || !EvpPtr(ApiModuleBase("game.dll", NULL) + 0x347CEA8u, &system)) return;
    if (EvpU32(system + 0xE5040 + (uintptr_t)slot * 4, 0) != type || SafeRead(system + 0x4D040 + (uintptr_t)slot * 0xC8, &creditor, 8)) return;
    const uint32_t rule = SkGuideRule(mod, type, turn, arm);
    if (!rule) return;
    if (g_actTrackedCount < ACT_TRACKED)
        g_actTracked[g_actTrackedCount++] = (ActTracked){(int)slot, type, target, rule, creditor, 0, GetTickCount64(), 0, 0, 1};
}

/* A pose whose forward (Y) is `direction`, its up as near world up as it allows; 0 for no direction. */
static int SkPose(float pose[16], const float position[3], const float direction[3])
{
    float f[3] = {direction[0], direction[1], direction[2]};
    float length = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (!(length > 1e-4f) || !isfinite(length)) return 0;
    for (int k = 0; k < 3; k++) f[k] /= length;
    float r[3] = {f[1], -f[0], 0}; /* forward x world up */
    length = sqrtf(r[0] * r[0] + r[1] * r[1]);
    if (length < 1e-4f) { r[0] = 1; r[1] = 0; } else { r[0] /= length; r[1] /= length; }
    const float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    const float p[16] = {r[0], r[1], r[2], 0, f[0], f[1], f[2], 0, u[0], u[1], u[2], 0, position[0], position[1], position[2], 1};
    memcpy(pose, p, sizeof p);
    return 1;
}

/* What the silo link does at a launch (abilities.c): the engine on, the launch, the explosive's owner. */
static void SkStart(HfMod* mod, uintptr_t game, uint32_t missile, uint32_t owner, const SkMissile* m)
{
    const uintptr_t engine = FnMappedFor(mod, SDK_FN_SetMissileEngine, "launch_seeking"), launch = FnMappedFor(mod, SDK_FN_LaunchMissile, "launch_seeking"),
        named = FnMappedFor(mod, SDK_FN_SetExplosiveOwner, "launch_seeking");
    uint8_t flies[2] = {1, 1};
    if (!engine || !launch || SafeRead(m->instance + 0x35, flies, 2)) return;
    if (!flies[0]) ((void (*)(uintptr_t, uint32_t, uint8_t))engine)(m->manager, missile, 1);
    if (!flies[1]) ((void (*)(uintptr_t, uint32_t))launch)(m->manager, missile);
    uintptr_t explosives;
    uint32_t e;
    if (owner != 0 && named && EvpPtr(game + SK_EXPLOSIVES, &explosives) && EvpHash(explosives + 0x38, missile, 8, 4, &e))
        ((void (*)(uintptr_t, uint32_t, uint32_t))named)(explosives, missile, owner);
}

/* The vanilla missiles whose hit round is the firing weapon's: its ProjectileWeapon record names the missile at `shot`
 * and the round at `round`. */
static const struct { uint64_t missile, weapon; uint32_t shot, round; } kSkRounds[] = {
    {0x14CC0DB942F6D7F2ull, 0xCC786F6491FE7E65ull, 0x28, 0x00},   /* StA-X3 W.A.S.P. */
    {0x1597AF7289E1BE93ull, 0xCC786F6491FE7E65ull, 0x248, 0x240}, /* StA-X3 W.A.S.P., its other function */
    {0x8053DA4358971392ull, 0xCF8934FF6567A42Dull, 0x28, 0x00},   /* P-92 Warrant */
};

/* The projectile a missile of this resource carries: 1 with it in *round, 0 it carries none, -1 none is known. */
static int SkRound(uint64_t resource, uint32_t* round)
{
    uint32_t stride = 0;
    uint8_t carries = 0;
    const uintptr_t record = ComponentRecordOf("SeekingMissileComponentData", resource, &stride, 1);
    if (record == 0 || SafeRead(record + SK_CARRIES_ROUND, &carries, 1) || !carries) return 0;
    if (!SafeRead(record + SK_OWN_ROUND, round, 4) && *round != 0) return 1;
    for (size_t k = 0; k < sizeof kSkRounds / sizeof kSkRounds[0]; k++)
    {
        if (kSkRounds[k].missile != resource) continue;
        const uintptr_t weapon = ComponentRecordOf("ProjectileWeaponComponentData", kSkRounds[k].weapon, &stride, 1);
        uint64_t shot = 0;
        if (weapon != 0 && !SafeRead(weapon + kSkRounds[k].shot, &shot, 8) && shot == resource &&
            !SafeRead(weapon + kSkRounds[k].round, round, 4) && *round != 0) return 1;
    }
    return -1;
}

typedef void (*SkArmFn)(uintptr_t missiles, uint32_t missile, const float* position, const float* direction, const uint32_t* round,
    uint32_t shooter, uint32_t owner, uint64_t creditor);

/* Gives a launched missile its hit round, as the gun that fires it does: without one it flies through everything and does
 * no damage. The round follows the missile; the other machines are told by the same call. */
static void SkArm(HfMod* mod, uint64_t resource, uint32_t missile, uint32_t owner, const SkMissile* m, const float position[3],
    const float direction[3])
{
    uint32_t round = 0;
    uint8_t launched = 0;
    const int has = SkRound(resource, &round);
    if (has == 0) return;
    if (has < 0)
    {
        ApiLog(mod, "launch_seeking: entity %u does no damage: no hit round is known for %016llx (set it at SeekingMissile +0xB0)",
            missile, (unsigned long long)resource);
        return;
    }
    const uintptr_t arm = FnMappedFor(mod, SDK_FN_ArmSeekingMissile, "launch_seeking"),
        creditorOf = FnMappedFor(mod, SDK_FN_CreditorOf, "launch_seeking");
    if (!arm || !creditorOf || SafeRead(m->instance + 0x36, &launched, 1) || !launched) return;
    const uint64_t creditor = owner != 0 ? ((uint64_t (*)(void*, uint32_t))creditorOf)(NULL, owner) : 0;
    *(volatile uint32_t*)(m->flight + 0x34) = round;
    *(volatile uint32_t*)(m->flight + 0x84) = owner;
    ((SkArmFn)arm)(m->manager, missile, position, direction, &round, owner, owner, creditor);
}

static uint32_t ApiLaunchSeeking(HfMod* mod, uint64_t resource, const float position[3], const float direction[3], uint32_t owner,
    uint32_t target, uint32_t node)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uint32_t stride = 0;
    float pose[16];
    if (position == NULL || direction == NULL || !SkPose(pose, position, direction))
    { ApiLog(mod, "launch_seeking(%016llx): refused: no position or direction", (unsigned long long)resource); return 0; }
    if (ComponentRecordOf("SeekingMissileComponentData", resource, &stride, 1) == 0)
    { ApiLog(mod, "launch_seeking(%016llx): refused: it has no SeekingMissile", (unsigned long long)resource); return 0; }
    const uint32_t missile = EsSpawn(mod, "launch_seeking", resource, pose, NULL);
    if (missile == 0) return 0;
    SkMissile m;
    const char* why = SkFind(game, missile, &m);
    if (why != NULL) { ApiLog(mod, "launch_seeking: entity %u: not launched: %s", missile, why); return missile; }
    SkStart(mod, game, missile, owner, &m);
    SkArm(mod, resource, missile, owner, &m, position, &pose[4]);
    if (target != 0 && (why = SkSet(mod, game, missile, target, node)) != NULL)
        ApiLog(mod, "launch_seeking: entity %u flies with no target: %s", missile, why);
    return missile;
}

#define SK_API ApiGuidancePoints, ApiSeekingTarget, ApiHomingTarget, ApiLaunchSeeking
