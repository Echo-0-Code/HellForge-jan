/* SDK 28 and 100 (hellforge_world.h): on_pose, on_render, pose_joint, joint_pose and update_unit_pose, for helldivers2.exe
 * build 25480438. Poses are set with the engine's set_local_pose, and each unit touched is updated once, after a stage's
 * callbacks, with the units hanging on it (JpUpdateTree). Included by world_calls.c. */

/* on_pose runs near the end of the main world's scene update, before the engine hands the frame's poses to the renderer.
 * In the script render step (on_render) a unit that moved has its poses handed over already, and the renderer takes both
 * in no order (0x1E9540): either can be drawn. The terminal camera hooks that step too, and this file shares its pins. */

#define JP_HAS_NODE 0x1FE590u
#define JP_NODE 0x1FE5E0u
#define JP_ALIVE 0x1FEEB0u
#define JP_WORLD_POSE 0x1FD220u
#define JP_LOCAL_POSE 0x1FC520u
#define JP_CALLBACKS 256
#define JP_RENDER 0u /* a callback's stage: on_render's, or on_pose's HF_POSE_STAGE_... */
#define JP_QUEUE 1024
#define JP_TOUCHED 512
#define JP_TREE 96 /* units updated for one touched unit: a full transport's Helldivers and their armour */
#define JP_UNIT_HANDLE 0x08u
#define JP_UNIT_PARENT 0x1D0u /* World.link_unit (0x1AF240) hangs a unit on another: its parent, first child, next sibling */
#define JP_UNIT_CHILD 0x1D8u
#define JP_UNIT_NEXT 0x1E0u
#define JP_AWAKE 0x230490u     /* of the world: how many units are awake, their pointers at +8 */
#define JP_UNIT_GRAPH (0xE8u / 8) /* a unit's virtual function: its scene graph, with the node count at +0x10 */
#define JP_GRAPH_NODES 0x10u
#define JP_ALLOCATE (0x30u / 8) /* an allocator's virtual function */

static const ActPin kJpPins[] = {
    {1, JP_HAS_NODE, "40534883ec208bdae823f3e9ff488bc84c8b0041ff90e800000033c9448b4010"},
    {1, JP_NODE, "40534883ec208bdae8d3f2e9ff488bc84c8b0041ff90e8000000488bd033c044"},
    {1, JP_ALIVE, "4883ec28e807eae9ff4885c00f95c04883c428c3"},
    {1, JP_WORLD_POSE, "40534883ec204863dae89206eaff488bc84c8b0041ff90e8000000488bcb48c1"},
    {1, JP_LOCAL_POSE, "40534883ec204863dae89213eaff488bc84c8b0041ff90e8000000488bcb48c1"},
};
typedef uint8_t (*JpHasNodeFn)(uint32_t unit, uint32_t name);
typedef uint32_t (*JpNodeFn)(uint32_t unit, uint32_t name);
typedef uint8_t (*JpAliveFn)(uint32_t unit);
typedef const float* (*JpPoseFn)(uint32_t unit, int32_t node);

typedef struct JpCallback { HfMod* mod; HfRenderCallback callback; void* user; uint32_t stage; } JpCallback;
typedef void (*JpHandOverFn)(void* world, void* context);
typedef struct JpTableEntry { uint32_t* bits; uint32_t count; void* allocator; } JpTableEntry;
typedef struct JpTable { uint32_t count, capacity; JpTableEntry* entries; void* allocator; } JpTable; /* the hand-over's context starts with it */
typedef void (*JpTableSizeFn)(JpTable* table, uint32_t count);
typedef uintptr_t (*JpGraphFn)(uintptr_t unit);
typedef void* (*JpAllocateFn)(void* allocator, uint32_t* out[2], uint64_t size, uint64_t align);
typedef struct JpQueued { uint32_t unit, node; HfJointPose pose; } JpQueued;
static JpCallback g_jpCallbacks[JP_CALLBACKS];
static volatile LONG g_jpCallbackCount, g_jpWanted, g_jpDropped;
static JpQueued g_jpQueue[JP_QUEUE], g_jpTaken[JP_QUEUE];
static uint32_t g_jpQueued;
static uint32_t g_jpTouched[JP_TOUCHED], g_jpTouchedCount;
static SRWLOCK g_jpLock = SRWLOCK_INIT;
static SRWLOCK g_jpRunLock = SRWLOCK_INIT; /* held while a frame's callbacks run (JpForget waits for them) */
static TcamStepFn g_jpStep;
static int g_jpState;           /* 0 not installed, 1 hooked, -1 off (logged) */
static int g_jpCodeState;       /* the unit calls: 0 not checked, 1 as reviewed, -1 not */
static int g_jpLinks;           /* the engine's links between units: 0 not checked, 1 as reviewed, -1 not */
static uintptr_t g_jpExe;       /* the native fixture's helldivers2.exe image (else the process's) */
static DWORD g_jpRenderThread;  /* set while the callbacks run, so pose_joint applies at once there */
static uint32_t g_jpStage;      /* the stage they are of */
static JpHandOverFn g_jpHandOver;
static JpTableSizeFn g_jpTableSize; /* set when the table's code is the reviewed one */
static volatile LONG g_jpHandOverWanted;
static volatile LONG g_jpSceneWanted; /* a mod added HF_POSE_STAGE_SCENE: update_scene gets hooked */
static int g_jpHandOverState;   /* 0 not hooked, 1 hooked, -1 the engine's code is not the reviewed one (logged) */
static int g_jpPosed;           /* this frame's on_pose stages have run */

static uintptr_t JpExe(void) { return g_jpExe ? g_jpExe : (uintptr_t)GetModuleHandleW(NULL); }

/* Checked once the game has loaded: before that the exe's code may still be packed. */
static int JpCode(void)
{
    if (g_jpCodeState == 0 && g_fired[HF_EVENT_GAME_LOADED]) g_jpCodeState = ActPins(0, kJpPins, sizeof kJpPins / sizeof kJpPins[0]) ? 1 : -1;
    return g_jpCodeState > 0;
}

/* The node's index on a live unit, or -1. */
static int32_t JpNodeOf(uint32_t unit, uint32_t node)
{
    const uintptr_t exe = JpExe();
    if (!unit || unit == 0xFFFFFFFFu || !JpCode() || !(((JpAliveFn)(exe + JP_ALIVE))(unit) & 1)) return -1;
    if (node == 0) return 0;
    if (!(((JpHasNodeFn)(exe + JP_HAS_NODE))(unit, node) & 1)) return -1;
    return (int32_t)((JpNodeFn)(exe + JP_NODE))(unit, node);
}

static void JpTouch(uint32_t unit)
{
    for (uint32_t i = 0; i < g_jpTouchedCount; i++) if (g_jpTouched[i] == unit) return;
    if (g_jpTouchedCount < JP_TOUCHED) g_jpTouched[g_jpTouchedCount++] = unit;
}

/* On the render thread: one pose set, its unit marked for the update after the callbacks. */
static int JpApply(uint32_t unit, uint32_t node, const HfJointPose* pose)
{
    int32_t index = JpNodeOf(unit, node);
    if (index < 0) return 0;
    g_tcamSetPose(unit, index, (const float*)pose);
    JpTouch(unit);
    return 1;
}

static int JpLinks(void)
{
    if (g_jpLinks == 0)
    {
        g_jpLinks = PinMapped(SDK_PIN_UnitLinkStores) ? 1 : -1;
        if (g_jpLinks < 0) Note("joint poses: units hanging on a posed one are not updated with it: the engine's link code is not the reviewed one");
    }
    return g_jpLinks > 0;
}

/* A unit another names at `at` (its parent, first child or next sibling), or 0: it must still answer to its handle. */
static uintptr_t JpLinked(uintptr_t unit, uint32_t at)
{
    uintptr_t other;
    return EvpPtr(unit + at, &other) && g_tcamUnit(EvpU32(other + JP_UNIT_HANDLE, 0)) == other ? other : 0;
}

/* Whether the unit hangs, at any depth, on the other. */
static int JpHangsOn(uint32_t unit, uint32_t other)
{
    uintptr_t u = g_tcamUnit && JpLinks() ? g_tcamUnit(unit) : 0;
    for (int depth = 0; depth < 16 && u && (u = JpLinked(u, JP_UNIT_PARENT)) != 0; depth++) if (EvpU32(u + JP_UNIT_HANDLE, 0) == other) return 1;
    return 0;
}

/* Whether the unit hangs, at any depth, on another touched one: that one's update reaches it, in the right order. */
static int JpUnderTouched(uint32_t unit)
{
    uintptr_t u = JpLinks() ? g_tcamUnit(unit) : 0;
    for (int depth = 0; depth < 16 && u && (u = JpLinked(u, JP_UNIT_PARENT)) != 0; depth++)
    {
        const uint32_t handle = EvpU32(u + JP_UNIT_HANDLE, 0);
        for (uint32_t i = 0; i < g_jpTouchedCount; i++) if (g_jpTouched[i] == handle) return 1;
    }
    return 0;
}

/* A unit's world poses worked out again, then those of the units hanging on it, parents first. The engine's update does
 * one unit only, and what is drawn of a Helldiver is the armour, helmet and cape units that hang on it. A unit of a
 * world that is not drawn now is left alone: its poses stay set, and the engine hands them over once it is. Returns how
 * many were updated. */
static uint32_t JpUpdateTree(uintptr_t world, uint32_t unit)
{
    uintptr_t tree[JP_TREE];
    uint32_t count = 0;
    const uintptr_t root = g_tcamUnit(unit);
    if (TcamInWorld(world, root)) tree[count++] = root;
    for (uint32_t i = 0; i < count; i++)
    {
        g_tcamUpdate(world, tree[i]);
        uintptr_t child = JpLinks() ? JpLinked(tree[i], JP_UNIT_CHILD) : 0;
        for (; child && count < JP_TREE && JpLinked(child, JP_UNIT_PARENT) == tree[i]; child = JpLinked(child, JP_UNIT_NEXT))
            if (TcamInWorld(world, child)) tree[count++] = child;
    }
    return count;
}

static void WnFrame(void); /* worn_parts.c */
static void LgFrame(void); /* movers_legs.c */
static void LgSceneHook(void);
static int LgSceneHooked(void);

/* The callbacks of one stage, with pose_joint applying at once. */
static void JpRun(uint32_t stage)
{
    static JpCallback callbacks[JP_CALLBACKS];
    AcquireSRWLockExclusive(&g_jpRunLock);
    AcquireSRWLockShared(&g_jpLock);
    const LONG count = g_jpCallbackCount;
    memcpy(callbacks, g_jpCallbacks, sizeof callbacks[0] * (size_t)count);
    ReleaseSRWLockShared(&g_jpLock);
    g_jpStage = stage;
    g_jpRenderThread = GetCurrentThreadId();
    for (LONG i = 0; i < count; i++)
        if (callbacks[i].stage == stage && !ModGone(callbacks[i].mod)) callbacks[i].callback(callbacks[i].mod, callbacks[i].user);
    g_jpRenderThread = 0;
    ReleaseSRWLockExclusive(&g_jpRunLock);
}

/* One update of each unit touched since the last call. Returns how many were. */
static uint32_t JpSettle(void)
{
    const uint32_t count = g_jpTouchedCount;
    const uintptr_t world = count ? g_tcamWorld() : 0;
    for (uint32_t i = 0; i < count && world; i++)
        if (!JpUnderTouched(g_jpTouched[i])) JpUpdateTree(world, g_jpTouched[i]);
    g_jpTouchedCount = 0;
    return count;
}

/* add_legs' joints, then on_pose's stages that pose, each on the poses the one before left; the parts of worn items follow the last. */
static void JpPose(void)
{
    LgFrame();
    if (!LgSceneHooked()) { JpRun(HF_POSE_STAGE_SCENE); JpSettle(); } /* no hook at the scene update's start: as late as the rest */
    for (uint32_t stage = HF_POSE_STAGE_VEHICLES; stage <= HF_POSE_STAGE_WORN; stage++) { JpRun(stage); JpSettle(); }
    WnFrame();
}

/* The main world's scene update is about to work the frame's world poses out (movers_legs.c hooks it). What the scene stage
 * sets goes into the locals it reads, so one pose of each joint reaches the renderer; the update itself updates the units. */
static void JpScene(void)
{
    if (g_jpState <= 0 || !g_jpSceneWanted) return;
    JpRun(HF_POSE_STAGE_SCENE);
    g_jpTouchedCount = 0;
}

/* The scene update lists each awake unit's changed nodes in a table early on, and the hand-over reads the entry at a unit's place
 * in the world's list of awake units. A unit that on_pose wakes (one posed for the first time) is behind the table's end by then:
 * the engine would read whatever lies there. So the table gets an entry for it here, with every node marked changed. */
static void JpCoverWoken(uintptr_t world, JpTable* table)
{
    if (!g_jpTableSize || !table) return;
    const uint32_t count = *(const uint32_t*)(world + JP_AWAKE);
    uint32_t i = table->count;
    if (i >= count) return;
    g_jpTableSize(table, count);
    for (; i < count; i++)
    {
        const uintptr_t unit = (*(const uintptr_t**)(world + JP_AWAKE + 8))[i];
        const uintptr_t graph = (*(const JpGraphFn**)unit)[JP_UNIT_GRAPH](unit);
        const uint32_t words = (*(const uint32_t*)(graph + JP_GRAPH_NODES) + 32) / 32; /* node n is bit n + 1 */
        JpTableEntry* entry = &table->entries[i];
        uint32_t* bits[2];
        (*(const JpAllocateFn**)entry->allocator)[JP_ALLOCATE](entry->allocator, bits, words * sizeof *bits[0], 8);
        memset(bits[0], 0xFF, words * sizeof *bits[0]);
        entry->bits = bits[0];
        entry->count = words * 32;
    }
}

/* In the scene update, before the engine hands the frame's poses over. Mods' own hooks of the same function run first. */
static void JpHandOverDetour(void* world, void* context)
{
    if (g_jpState > 0 && (uintptr_t)world == g_tcamWorld())
    {
        JpPose();
        JpRun(HF_POSE_STAGE_DONE);
        g_jpPosed = 1;
    }
    JpCoverWoken((uintptr_t)world, context);
    g_jpHandOver(world, context);
}

/* The render step: on_pose's stages if the hand-over did not run them, then the queued poses and on_render's. Worn parts
 * go again when a mod posed something here, as it may be a bone. */
static void JpFrame(void)
{
    if (g_jpSceneWanted) LgSceneHook();
    if (!g_jpPosed) JpPose();
    g_jpPosed = 0;
    AcquireSRWLockExclusive(&g_jpLock);
    const uint32_t n = g_jpQueued;
    memcpy(g_jpTaken, g_jpQueue, sizeof g_jpQueue[0] * n);
    g_jpQueued = 0;
    ReleaseSRWLockExclusive(&g_jpLock);
    for (uint32_t i = 0; i < n; i++) JpApply(g_jpTaken[i].unit, g_jpTaken[i].node, &g_jpTaken[i].pose);
    JpRun(JP_RENDER);
    if (JpSettle()) WnFrame();
    LONG dropped = InterlockedExchange(&g_jpDropped, 0);
    if (dropped) Note("joint poses: %ld pose(s) queued past %d in a frame were dropped", dropped, JP_QUEUE);
}

static void JpStepDetour(void* app)
{
    JpFrame();
    g_jpStep(app);
}

/* The render step hooked once a mod needs it and the game has loaded (its code is only unpacked then). */
static void JointPosesInstall(void)
{
    if (g_jpState != 0 || !g_jpWanted || !g_fired[HF_EVENT_GAME_LOADED]) return;
    g_jpState = -1;
    uintptr_t exe = (uintptr_t)GetModuleHandleW(NULL);
    if (strcmp(g_build, "25480438") || !exe || !JpCode() || !PinMatches(exe + TCAM_RENDER_STEP, kTcamStep, sizeof kTcamStep) ||
        !PinMatches(exe + TCAM_SET_LOCAL_POSE, kTcamSetPose, sizeof kTcamSetPose) ||
        !PinMatches(exe + TCAM_UPDATE_UNIT, kTcamUpdate, sizeof kTcamUpdate) || !PinMatches(exe + TCAM_UNIT, kTcamUnit, sizeof kTcamUnit) ||
        !PinMatches(exe + TCAM_MAIN_WORLD, kTcamWorld, sizeof kTcamWorld))
    { Note("joint poses: off; the engine's unit calls are not the reviewed ones"); return; }
    g_tcamSetPose = (TcamSetPoseFn)(exe + TCAM_SET_LOCAL_POSE);
    g_tcamUpdate = (TcamUpdateFn)(exe + TCAM_UPDATE_UNIT);
    g_tcamUnit = (TcamUnitFn)(exe + TCAM_UNIT);
    g_tcamWorld = (TcamWorldFn)(exe + TCAM_MAIN_WORLD);
    if (LoaderHook("joint poses", exe + TCAM_RENDER_STEP, (void*)JpStepDetour, (void**)&g_jpStep)) { Note("joint poses: off; could not hook the render step"); return; }
    g_jpState = 1;
    Note("joint poses: on; mods' poses are set just before each frame renders");
}

/* The hand-over hooked once a mod has an on_pose callback or a worn item, and joint poses are on. */
static void JpHandOverInstall(void)
{
    if (g_jpHandOverState != 0 || !g_jpHandOverWanted || g_jpState <= 0) return;
    const int pin = SDK_PIN_SceneHandOver;
    const uintptr_t at = PinMapped(pin) ? ApiModuleBase(kSdkPins[pin].module, NULL) + kSdkPins[pin].rva : 0;
    if (PinMapped(SDK_PIN_SceneHandOverUnits) && PinMapped(SDK_PIN_SceneTableSize) && PinMapped(SDK_PIN_SceneTableEntry))
        g_jpTableSize = (JpTableSizeFn)(ApiModuleBase(kSdkPins[SDK_PIN_SceneTableSize].module, NULL) + kSdkPins[SDK_PIN_SceneTableSize].rva);
    else Note("joint poses: a unit first posed in on_pose is not covered: the engine's table of changed nodes is not the reviewed one");
    g_jpHandOverState = at && !LoaderHook("pose hand-over", at, (void*)JpHandOverDetour, (void**)&g_jpHandOver) ? 1 : -1;
    Note(g_jpHandOverState > 0 ? "joint poses: on_pose and worn parts run before the frame's poses go to the renderer"
        : "joint poses: the engine's hand-over is not the reviewed code; on_pose and worn parts run in the render step, up to a frame late in the picture");
}

/* SDK 48, view_pose: where this machine's camera is and looks (terminal_camera.c reads the world's render pose and
 * its camera's fov). */
static int ApiViewPose(HfMod* mod, HfView* out)
{
    float p[16];
    if (mod == NULL || out == NULL || out->size < sizeof *out || !TcamViewAnyThread(p)) return 0;
    memcpy(out->right, p, 12); memcpy(out->forward, p + 4, 12); memcpy(out->up, p + 8, 12); memcpy(out->position, p + 12, 12);
    out->fov = g_tcamFov;
    return 1;
}

static int JpAdd(HfMod* mod, const char* call, JpCallback entry)
{
    if (entry.callback == NULL || ModGone(mod)) { ApiLog(mod, "%s: refused: no callback", call); return 0; }
    if (g_jpState < 0) { ApiLog(mod, "%s: refused: joint poses are off (modloader.log says why)", call); return 0; }
    AcquireSRWLockExclusive(&g_jpLock);
    LONG at = g_jpCallbackCount;
    if (at < JP_CALLBACKS) { g_jpCallbacks[at] = entry; InterlockedIncrement(&g_jpCallbackCount); }
    ReleaseSRWLockExclusive(&g_jpLock);
    if (at >= JP_CALLBACKS) { ApiLog(mod, "%s: refused: %d callbacks are taken", call, JP_CALLBACKS); return 0; }
    InterlockedExchange(&g_jpWanted, 1);
    return 1;
}

/* SDK 28, on_render: 1 added, 0 refused (logged). */
static int ApiOnRender(HfMod* mod, HfRenderCallback callback, void* user)
{
    return JpAdd(mod, "on_render", (JpCallback){mod, callback, user, JP_RENDER});
}

/* SDK 100, on_pose: 1 added, 0 refused (logged). */
static int ApiOnPose(HfMod* mod, uint32_t stage, HfRenderCallback callback, void* user)
{
    if (stage < HF_POSE_STAGE_VEHICLES || stage > HF_POSE_STAGE_SCENE) { ApiLog(mod, "on_pose: refused: no stage %u", stage); return 0; }
    if (!JpAdd(mod, "on_pose", (JpCallback){mod, callback, user, stage})) return 0;
    InterlockedExchange(&g_jpHandOverWanted, 1);
    if (stage == HF_POSE_STAGE_SCENE) InterlockedExchange(&g_jpSceneWanted, 1);
    return 1;
}

/* Whether this thread is in a callback that may pose: an on_pose stage before the last, or (render) on_render. */
static int JpPosing(int render)
{
    return g_jpRenderThread && GetCurrentThreadId() == g_jpRenderThread && g_jpStage != HF_POSE_STAGE_DONE && (render || g_jpStage != JP_RENDER);
}

/* SDK 100, update_unit_pose: 1 updated, 0 not (outside on_pose, no such unit, or one of a world that is not drawn). */
static int ApiUpdateUnitPose(HfMod* mod, uint32_t unit)
{
    (void)mod;
    const uintptr_t world = JpPosing(0) && JpNodeOf(unit, 0) == 0 ? g_tcamWorld() : 0;
    if (!world) return 0;
    for (uint32_t i = 0; i < g_jpTouchedCount; i++) if (g_jpTouched[i] == unit) { g_jpTouched[i] = g_jpTouched[--g_jpTouchedCount]; break; }
    return JpUpdateTree(world, unit) != 0;
}

/* A mod taken out live: its callbacks go, and any that is running has returned. */
static void JpForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_jpLock);
    LONG kept = 0;
    for (LONG i = 0; i < g_jpCallbackCount; i++) if (g_jpCallbacks[i].mod != mod) g_jpCallbacks[kept++] = g_jpCallbacks[i];
    InterlockedExchange(&g_jpCallbackCount, kept);
    ReleaseSRWLockExclusive(&g_jpLock);
    AcquireSRWLockExclusive(&g_jpRunLock);
    ReleaseSRWLockExclusive(&g_jpRunLock);
}

/* Why a pose can't be set, or NULL. */
static const char* JpWhyNot(uint32_t unit, uint32_t node, const HfJointPose* pose)
{
    if (pose == NULL) return "no pose";
    if (g_jpRenderThread && GetCurrentThreadId() == g_jpRenderThread && g_jpStage == HF_POSE_STAGE_DONE) return "the last stage of on_pose only reads";
    if (g_jpState < 0) return "joint poses are off (modloader.log says why)";
    if (JpNodeOf(unit, node) < 0) return "no such unit, or it has no such node";
    for (int k = 0; k < 16; k++) if (!isfinite(((const float*)pose)[k])) return "a pose value is not finite";
    return NULL;
}

/* SDK 28, pose_joint: 1 set (in an on_pose or on_render callback) or queued for the next frame, 0 refused (logged at most 8 times). */
static int ApiPoseJoint(HfMod* mod, uint32_t unit, uint32_t node, const HfJointPose* pose)
{
    static volatile LONG logged;
    const char* why = JpWhyNot(unit, node, pose);
    if (why) { if (InterlockedIncrement(&logged) <= 8) ApiLog(mod, "pose_joint: refused: %s", why); return 0; }
    InterlockedExchange(&g_jpWanted, 1);
    if (JpPosing(1)) return JpApply(unit, node, pose);
    AcquireSRWLockExclusive(&g_jpLock);
    int queued = g_jpQueued < JP_QUEUE;
    if (queued) g_jpQueue[g_jpQueued++] = (JpQueued){unit, node, *pose};
    ReleaseSRWLockExclusive(&g_jpLock);
    if (!queued) InterlockedIncrement(&g_jpDropped);
    return queued;
}

/* SDK 28, joint_pose: 1 with out filled, 0 when the unit or node does not read. */
static int ApiJointPose(HfMod* mod, uint32_t unit, uint32_t node, uint32_t space, float out[16])
{
    (void)mod;
    const uintptr_t exe = JpExe();
    int32_t index = out && space <= HF_POSE_LOCAL ? JpNodeOf(unit, node) : -1;
    if (index < 0) return 0;
    const float* m = ((JpPoseFn)(exe + (space == HF_POSE_WORLD ? JP_WORLD_POSE : JP_LOCAL_POSE)))(unit, index);
    return m != NULL && !SafeRead((uintptr_t)m, out, 16 * sizeof out[0]);
}

/* The table's entries of SDK 100 (ApiInit). */
#define JP_API ApiOnPose, ApiUpdateUnitPose
