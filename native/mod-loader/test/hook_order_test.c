/* The loader's own mods' hooks against a mod's on the same function (hooks.c HOOK_AFTER_MODS, HOOK_BEFORE_MODS): what
 * each is put in with, and what the mod's hook sees and passes on. Included by stats_test.c. */

/* The priority the hook `detour` waits with, asked for by name before the game is loaded. */
static int32_t HoPriority(void* detour)
{
    for (int i = 0; i < g_fnHookCount; i++) if (g_fnHooks[i].detour == detour) return g_fnHooks[i].priority;
    assert(!"the hook was not asked for");
    return 0;
}

static void HoAskedFixture(void)
{
    char build[sizeof g_build];
    memcpy(build, g_build, sizeof build);
    memcpy(g_fnsSaved, g_fns, sizeof g_fns);
    const int count = g_fnCount, mapped = g_fnMappedHere, hooks = g_fnHookCount, listeners = g_rpcListenerCount;
    const LONG loaded = InterlockedExchange(&g_fired[HF_EVENT_GAME_LOADED], 0), rules = g_aiRuleCount, racks = g_srCount, rpcs = g_rpcListening;
    const int heard = g_aiSpawnsHeard, listening = g_aiListening, hooked = g_aiHooked, dap = g_dapHooked, sr = g_srHooked;
    const LONG hover = g_hvHooked, arcs = g_saHooked;
    strcpy(g_build, SDK_FUNCTIONS_BUILD);
    g_fnCount = 0;
    FnStart();

    g_dapHooked = g_srHooked = g_aiListening = 0;
    g_hvHooked = 0; g_srCount = 0; g_saHooked = 0;
    g_aiRuleCount = 1; g_aiSpawnsHeard = 1;
    DapStart();
    HvStart();
    AiListen();
    assert(SaHook(&g_mods[0])); /* as a mod starts, before the game's code reads */
    const HfSupplyRack half = {sizeof half, .primary = 0.5f, .secondary = 0.5f, .support = 0.5f};
    assert(ApiSupplyRack(&g_mods[0], 0x1234, &half) == 0);
    assert(HoPriority((void*)DapProduceDetour) == HOOK_AFTER_MODS && HoPriority((void*)HvMotionDetour) == HOOK_AFTER_MODS);
    assert(HoPriority((void*)SaMayFireDetour) == HOOK_AFTER_MODS && HoPriority((void*)SaUpdateDetour) == HOOK_AFTER_MODS);
    assert(HoPriority((void*)AiWheelDetour) == HOOK_AFTER_MODS && HoPriority((void*)SrDetour) == HOOK_BEFORE_MODS);

    FnHooksForget(&g_aiMod); FnHooksForget(&g_mvMod); FnHooksForget(&g_wcMod);
    assert(g_fnHookCount == hooks);
    RpcForget(&g_aiMod);
    assert(g_rpcListenerCount == listeners);
    g_rpcListening = rpcs;
    g_dapHooked = dap; g_srHooked = sr; g_srCount = racks; g_hvHooked = hover; g_saHooked = arcs;
    g_aiListening = listening; g_aiHooked = hooked; g_aiSpawnsHeard = heard; g_aiRuleCount = rules;
    memcpy(g_build, build, sizeof build);
    memcpy(g_fns, g_fnsSaved, sizeof g_fns);
    g_fnCount = count; g_fnMappedHere = mapped;
    InterlockedExchange(&g_fired[HF_EVENT_GAME_LOADED], loaded);
}

/* A mod that sends a hit to another target: damage_penetration knows the hit by the target the game got. */
static DapProduceFn g_hoProduce;
static volatile uint32_t g_hoHitKey;
static __attribute__((noinline)) void HoProduceTarget(uint64_t unused, float* values, uint8_t* hit, uint32_t key)
{
    if (hit != NULL && values == NULL) g_hoHitKey = key + (uint32_t)unused;
}
static void HoRetarget(uint64_t unused, float* values, uint8_t* hit, uint32_t key)
{
    const uint32_t other = 9;
    const float penetration = 5;
    memcpy(hit + 0x20, &other, 4);
    memcpy(hit + 0x9C, &penetration, 4);
    g_hoProduce(unused, values, hit, key);
}

static void HoDamageFixture(void)
{
    uint8_t hit[0x120] = {0}, event[0x60] = {0};
    const uint32_t first = 7, other = 9, key = 41;
    const float penetration = 3, speed = 0.5f, damage = 101;
    memcpy(hit + 0x20, &first, 4);
    memcpy(hit + 0x94, &speed, 4);
    memcpy(hit + 0x98, &damage, 4);
    memcpy(hit + 0x9C, &penetration, 4);
    assert(ApiHook(&g_mods[0], (uintptr_t)HoProduceTarget, (void*)HoRetarget, (void**)&g_hoProduce) == 0);
    assert(ApiHookEx(&g_wcMod, (uintptr_t)HoProduceTarget, (void*)DapProduceDetour, (void**)&g_dapProduce, HOOK_AFTER_MODS) == 0);
    void (*volatile produce)(uint64_t, float*, uint8_t*, uint32_t) = HoProduceTarget;
    produce(0, NULL, hit, key);
    assert(g_hoHitKey == key);
    memcpy(event, &other, 4);
    memcpy(event + 0x20, &key, 4);
    const DWORD thread = g_gameThread;
    g_gameThread = GetCurrentThreadId();
    g_dapEvent = event;
    assert(ApiDamagePenetration(&g_mods[0]) == 5);
    /* a round the vehicle's armour stopped (0) against a zone's own armour: all of 50.5 above it, 0.65 at it, else none */
    assert(DapAgainst(event, 2) == 50 && DapAgainst(event, 5) == 32 && DapAgainst(event, 6) == 0);
    const int32_t through = 40;
    memcpy(event + 0x2C, &through, 4);
    memcpy(event + 0x20, &first, 4); /* a hit not remembered: as it came */
    assert(DapAgainst(event, 2) == 40);
    g_dapEvent = NULL;
    g_gameThread = thread;
}

/* A mod that reads the driver's throttle and holds it at half: it reads the driver's own, the mover follows the half, and
 * the game's engine gets none. */
static HvMotionFn g_hoMotion;
static volatile float g_hoDriver, g_hoEngine;
static __attribute__((noinline)) void HoMotionTarget(void* manager, float dt)
{
    const float* input;
    memcpy(&input, (uint8_t*)manager + 0x60, 8);
    g_hoEngine = input[1] + dt * 0;
}
static void HoHalfThrottle(void* manager, float dt)
{
    float* input;
    memcpy(&input, (uint8_t*)manager + 0x60, 8);
    g_hoDriver = input[1];
    input[1] = 0.5f;
    g_hoMotion(manager, dt);
}

static void HoMotionFixture(void)
{
    static uint8_t drive[0x670];
    uint8_t manager[0x80] = {0}, record[0x10] = {0};
    float input[4] = {0, 1.0f, 0, 0};
    const uint8_t* records[1] = {record};
    const void* at[3] = {records, input, drive};
    const uint32_t one = 1, entity = 0x7A11;
    memcpy(record + 8, &entity, 4);
    memcpy(manager + 0x34, &one, 4);
    memcpy(manager + 0x58, &at[0], 8); memcpy(manager + 0x60, &at[1], 8); memcpy(manager + 0x70, &at[2], 8);
    MvUnit* m = &g_mvUnits[MV_UNITS - 1];
    const MvUnit unit = *m;
    const MvDef def = g_mvDefs[MV_DEFS - 1];
    memset(m, 0, sizeof *m);
    memset(&g_mvDefs[MV_DEFS - 1], 0, sizeof g_mvDefs[0]);
    g_mvDefs[MV_DEFS - 1].def.mode = HF_MOVE_HOVER;
    m->entity = entity; m->def = MV_DEFS;
    assert(ApiHook(&g_mods[0], (uintptr_t)HoMotionTarget, (void*)HoHalfThrottle, (void**)&g_hoMotion) == 0);
    assert(ApiHookEx(&g_mvMod, (uintptr_t)HoMotionTarget, (void*)HvMotionDetour, (void**)&g_hvMotionNext, HOOK_AFTER_MODS) == 0);
    void (*volatile motion)(void*, float) = HoMotionTarget;
    motion(manager, 1.0f / 60);
    assert(g_hoDriver == 1.0f && m->seatThrottle == 0.5f && g_hoEngine == 0.0f);
    *m = unit;
    g_mvDefs[MV_DEFS - 1] = def;
}

/* A mod's hook on the driver's HUD still runs while HellForge hides the gear row, which ends the call. */
static VwHudFn g_hoHud;
static volatile int g_hoHudSeen, g_hoHudShown;
static __attribute__((noinline)) void HoHudTarget(void* hud, float dt) { if (hud != NULL && dt > 0) g_hoHudShown++; }
static void HoHudMod(void* hud, float dt) { g_hoHudSeen++; g_hoHud(hud, dt); }
static float HoFade(void* element, float from, float to, uint8_t towards_to, float seconds, float delay, const float* curve)
{
    (void)element; (void)from; (void)to; (void)towards_to; (void)seconds; (void)delay; (void)curve;
    return 0;
}

static void HoHudFixture(void)
{
    static uint8_t hud[0x48A8];
    const VwFadeFn fade = g_vwFade;
    const ULONGLONG seen = g_vwGearSeen;
    assert(ApiHook(&g_mods[0], (uintptr_t)HoHudTarget, (void*)HoHudMod, (void**)&g_hoHud) == 0);
    assert(ApiHookEx(&g_mvMod, (uintptr_t)HoHudTarget, (void*)ViewHudDetour, (void**)&g_vwHudNext, HOOK_AFTER_MODS) == 0);
    void (*volatile update)(void*, float) = HoHudTarget;
    g_vwFade = HoFade;
    g_vwGearSeen = GetTickCount64();
    update(hud, 0.01f);
    assert(g_hoHudSeen == 1 && g_hoHudShown == 0 && hud[0x48A4] == 1);
    g_vwFade = fade;
    g_vwGearSeen = seen;
}

static DWORD WINAPI HoFlushThread(void* unused) { (void)unused; HooksFlush("test"); return 0; }

/* A flush that finds another thread applying the queue returns only once that apply is done. */
static void HoFlushWaitsFixture(void)
{
    AcquireSRWLockExclusive(&g_hookApplyLock); /* the other thread, mid-apply */
    HANDLE flush = CreateThread(NULL, 0, HoFlushThread, NULL, 0, NULL);
    assert(flush != NULL && WaitForSingleObject(flush, 100) == WAIT_TIMEOUT);
    ReleaseSRWLockExclusive(&g_hookApplyLock);
    assert(WaitForSingleObject(flush, 5000) == WAIT_OBJECT_0);
    CloseHandle(flush);
}

static void HookOrderFixture(void)
{
    HoFlushWaitsFixture();
    HoAskedFixture();
    HoDamageFixture();
    HoMotionFixture();
    HoHudFixture();
    printf("PASS hook order: the loader's own mods' hooks see what mods pass on, and a supply rack's shares come first\n");
}
