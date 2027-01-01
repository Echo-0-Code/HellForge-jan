/* find_players, add_worn and the update of units that hang on a posed one (worn_parts.c, joint_poses.c), on stand-in units:
 * the engine's unit calls are stubs in a made-up helldivers2.exe image, and the resources are laid out as the game's files.
 * The bodies and models here are made up too. Included by stats_test.c. */

#define WT_NODES 8
#define WT_UNITS 6
#define WT_IMAGE 0x210000u
enum { WT_BODY, WT_PACK, WT_ARMOUR, WT_CAPE, WT_BADGE, WT_STALE };

typedef struct WtUnit
{
    _Alignas(16) uint8_t object[0x200];
    uint8_t resource[0x40 + 16 + WT_NODES * (64 + 64 + 4 + 4)];
    float now[WT_NODES][16];  /* the live world matrices */
    float set[WT_NODES][16];  /* the local pose last set, as HfJointPose */
    uint32_t names[WT_NODES], count, updated, alive;
} WtUnit;
static WtUnit g_wt[WT_UNITS];
static uint32_t g_wtUpdates;
static int g_wtCatchUp; /* the pack's next update brings it to its moved bone */

static uint32_t WtHandle(int unit) { return 0x400001u + (uint32_t)unit; }
static WtUnit* WtOf(uint32_t handle)
{
    const uint32_t i = handle - 0x400001u;
    return i < WT_UNITS && g_wt[i].alive ? &g_wt[i] : NULL;
}
static uint8_t WtAlive(uint32_t unit) { return WtOf(unit) != NULL; }
static uint32_t WtNode(uint32_t unit, uint32_t name)
{
    const WtUnit* u = WtOf(unit);
    for (uint32_t i = 0; u && i < u->count; i++) if (u->names[i] == name) return i;
    return 0xFFFFFFFFu;
}
static uint8_t WtHas(uint32_t unit, uint32_t name) { return WtNode(unit, name) != 0xFFFFFFFFu; }
static const float* WtWorld(uint32_t unit, int32_t node) { return WtOf(unit)->now[node]; }
static void WtSet(uint32_t unit, int32_t node, const float* pose) { memcpy(WtOf(unit)->set[node], pose, 64); }
static uintptr_t WtObject(uint32_t unit) { WtUnit* u = WtOf(unit); return u ? (uintptr_t)u->object : 0; }
static uintptr_t WtMain(void) { return 1; }
static void WtUpdate(uintptr_t world, uintptr_t object)
{
    (void)world;
    if (g_wtCatchUp && (uintptr_t)g_wt[WT_PACK].object == object)
    {
        g_wtCatchUp = 0;
        for (uint32_t i = 0; i < g_wt[WT_PACK].count; i++) g_wt[WT_PACK].now[i][12] += 0.25f;
        return;
    }
    for (int i = 0; i < WT_UNITS; i++) if ((uintptr_t)g_wt[i].object == object) { assert(g_wt[i].updated == 0); g_wt[i].updated = ++g_wtUpdates; }
}

/* A jump to a stub at the call's place in the image. */
static void WtStub(uint8_t* image, uint32_t rva, void* to)
{
    const uint8_t code[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
    memcpy(image + rva, code, sizeof code);
    memcpy(image + rva + 2, &to, 8);
}

/* A 4x4 pose: turned by yaw, pitch and roll, at a place. */
static void WtPose(float m[16], float yaw, float pitch, float roll, float x, float y, float z)
{
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    const float r[16] = {cy * cp, sy * cp, -sp, 0, cy * sp * sr - sy * cr, sy * sp * sr + cy * cr, cp * sr, 0,
        cy * sp * cr + sy * sr, sy * sp * cr - cy * sr, cp * cr, 0, x, y, z, 1};
    memcpy(m, r, sizeof r);
}
static void WtMul(const float a[16], const float b[16], float out[16])
{
    float r[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) { r[4 * i + j] = 0; for (int k = 0; k < 4; k++) r[4 * i + j] += a[4 * i + k] * b[4 * k + j]; }
    memcpy(out, r, sizeof r);
}
static void WtInverse(const float m[16], float out[16])
{
    float r[16] = {m[0], m[4], m[8], 0, m[1], m[5], m[9], 0, m[2], m[6], m[10], 0, 0, 0, 0, 1};
    for (int k = 0; k < 3; k++) r[12 + k] = -(m[12] * r[k] + m[13] * r[4 + k] + m[14] * r[8 + k]);
    memcpy(out, r, sizeof r);
}

/* A unit of `count` nodes with the rest poses given in its own space; every node but the root hangs on parents[i]. */
static void WtMake(int unit, uint32_t count, const uint32_t* names, const uint32_t* parents, float rest[][16])
{
    WtUnit* u = &g_wt[unit];
    memset(u, 0, sizeof *u);
    u->count = count; u->alive = 1;
    const uint32_t handle = WtHandle(unit), graph = 0x40;
    const uintptr_t resource = (uintptr_t)u->resource;
    memcpy(u->object + 8, &handle, 4); memcpy(u->object + TCAM_UNIT_WORLD, &(uintptr_t){1}, 8); memcpy(u->object + 0x30, &resource, 8);
    u->resource[0x28] = 2;
    memcpy(u->resource + 0x34, &graph, 4); memcpy(u->resource + graph, &count, 4);
    uint8_t* local = u->resource + graph + 16;
    for (uint32_t i = 0; i < count; i++)
    {
        float back[16], m[16];
        WtInverse(rest[parents[i]], back);
        WtMul(rest[i], back, m);
        const HfJointPose pose = {{m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10]}, {m[12], m[13], m[14]}, {1, 1, 1}, 0};
        const uint32_t parent = parents[i] << 16;
        memcpy(local + 64 * i, &pose, 64);
        memcpy(local + 64 * count + 64 * i, rest[i], 64);
        memcpy(local + 128 * count + 4 * i, &parent, 4);
        memcpy(local + 132 * count + 4 * i, &names[i], 4);
        u->names[i] = names[i];
        memcpy(u->now[i], rest[i], 64);
    }
}
static void WtHang(int child, int on)
{
    const uintptr_t parent = (uintptr_t)g_wt[on].object, c = (uintptr_t)g_wt[child].object;
    memcpy(g_wt[child].object + 0x1D0, &parent, 8);
    memcpy(g_wt[child].object + 0x1E0, g_wt[on].object + 0x1D8, 8);
    memcpy(g_wt[on].object + 0x1D8, &c, 8);
}
static void WtFrame(void)
{
    g_wtUpdates = 0;
    for (int i = 0; i < WT_UNITS; i++) g_wt[i].updated = 0;
    WnFrame();
}

/* Where a joint stands from the pose set on it, under its parent as it is now. */
static void WtStands(int unit, uint32_t node, uint32_t parent, float out[16])
{
    const HfJointPose* p = (const HfJointPose*)g_wt[unit].set[node];
    const float m[16] = {p->axes[0], p->axes[1], p->axes[2], 0, p->axes[3], p->axes[4], p->axes[5], 0, p->axes[6], p->axes[7], p->axes[8], 0,
        p->position[0], p->position[1], p->position[2], 1};
    WtMul(m, g_wt[unit].now[parent], out);
}
static int WtNear(const float* a, const float* b, int n) { for (int i = 0; i < n; i++) if (fabsf(a[i] - b[i]) > 1e-4f) return 0; return 1; }

enum { WT_ROOT, WT_CHEST, WT_BACK, WT_ELBOW, WT_KNEE, WT_BONES };
enum { WT_PACK_ROOT, WT_BOSS, WT_PLATE, WT_GUARD, WT_SHIN, WT_LAMP, WT_JOINTS };
static float g_wtBody[WT_BONES][16], g_wtPack[WT_JOINTS][16];
static const uint32_t kWtBones[WT_BONES] = {1, HF_BONE_CHEST, HF_BONE_BACKPACK, HF_BONE_L_ELBOW, HF_BONE_R_KNEE};

static void WtUnits(void)
{
    static const uint32_t bodyParents[WT_BONES] = {0, 0, 1, 1, 0}, packParents[WT_JOINTS] = {0, 0, 1, 1, 1, 2};
    uint32_t joints[WT_JOINTS] = {1};
    static const char* const names[WT_JOINTS] = {"", "boss", "plate", "guard", "shin", "lamp"};
    for (int i = 1; i < WT_JOINTS; i++) joints[i] = WcIdString32(names[i]);
    WtPose(g_wtBody[WT_ROOT], 0, 0, 0, 0, 0, 0);
    WtPose(g_wtBody[WT_CHEST], 1.5f, -1.4f, 0.1f, 0, -0.03f, 1.34f);
    WtPose(g_wtBody[WT_BACK], 3.14159265f, 0, 0, 0, -0.18f, 1.33f);
    WtPose(g_wtBody[WT_ELBOW], 2.2f, 0.4f, -0.7f, -0.47f, -0.05f, 1.32f);
    WtPose(g_wtBody[WT_KNEE], -0.9f, 1.3f, 0.2f, 0.14f, -0.03f, 0.52f);
    WtPose(g_wtPack[WT_PACK_ROOT], 0, 0, 0, 0, 0, 0);
    WtPose(g_wtPack[WT_BOSS], 0.2f, 0, 0, 0, 0.03f, 0.1f);
    WtPose(g_wtPack[WT_PLATE], 0, 0, 0, 0, -0.18f, 0);
    WtPose(g_wtPack[WT_GUARD], 0.3f, 0.1f, 0, 0.47f, -0.12f, -0.02f); /* off its bone, and turned in the model */
    WtPose(g_wtPack[WT_SHIN], 0, 0, 0, -0.14f, -0.15f, -0.81f);
    WtPose(g_wtPack[WT_LAMP], 0, 0, 0, 0, -0.2f, 0.1f);
    WtMake(WT_BODY, WT_BONES, kWtBones, bodyParents, g_wtBody);
    WtMake(WT_PACK, WT_JOINTS, joints, packParents, g_wtPack);
    for (int i = WT_ARMOUR; i < WT_UNITS; i++) WtMake(i, 1, joints, bodyParents, g_wtPack);
    for (int i = 0; i < WT_JOINTS; i++) WtMul(g_wtPack[i], g_wtBody[WT_BACK], g_wt[WT_PACK].now[i]); /* worn, at rest */
}

static const HfWornPart kWtParts[] = {{.joint = "plate", .bone = HF_BONE_CHEST}, {.joint = "guard", .bone = HF_BONE_L_ELBOW}, {.joint = "shin", .bone = HF_BONE_R_KNEE}};
static const uint32_t kWtPartBone[] = {WT_CHEST, WT_ELBOW, WT_KNEE}, kWtPartJoint[] = {WT_PLATE, WT_GUARD, WT_SHIN};

static void WtWear(uint32_t def)
{
    g_wnWearers[0] = (WnWearer){.avatar = 7, .body = WtHandle(WT_BODY), .item = WtHandle(WT_PACK), .def = def, .serial = g_wnDefs[def].serial};
    g_wnWearerCount = 1;
}

/* Each part keeps its place on its bone: what the bone did since the rest pose, the part does too. */
static void WornFollowCheck(void)
{
    WtFrame();
    assert(g_wnFits[0].fits && g_wnFits[0].count == 3 && g_wt[WT_PACK].updated);
    for (int i = 0; i < 3; i++) /* at rest: the model's own pose */
        assert(WtNear(g_wt[WT_PACK].set[kWtPartJoint[i]], (const float*)&g_wnFits[0].part[i].rest, 15));
    for (int pose = 1; pose <= 8; pose++)
    {
        const float a = (float)pose;
        for (int b = 1; b < WT_BONES; b++) WtPose(g_wt[WT_BODY].now[b], a * 0.7f + (float)b, a * 0.3f - (float)b, a * 1.1f, 20 * a, -3 * (float)b, a);
        WtPose(g_wt[WT_PACK].now[WT_BOSS], a, 0.5f * a, -a, 20 * a, 1, a); /* wherever the pack is */
        WtFrame();
        for (int i = 0; i < 3; i++)
        {
            float moved[16], want[16], got[16];
            WtInverse(g_wtBody[kWtPartBone[i]], moved);
            WtMul(moved, g_wt[WT_BODY].now[kWtPartBone[i]], moved);
            WtMul(g_wtPack[kWtPartJoint[i]], g_wtBody[WT_BACK], want);
            WtMul(want, moved, want);
            WtStands(WT_PACK, kWtPartJoint[i], WT_BOSS, got);
            assert(WtNear(got, want, 12) && WtNear(got + 12, want + 12, 3));
        }
    }
}

/* A spinning part turns about its own z axis on its bone; a helmet folds for its own wearer while the view is at the bone. */
static void WornModesCheck(HfMod* mod)
{
    static const HfWornPart parts[] = {{.joint = "plate", .bone = HF_BONE_CHEST, .spin = 90}, {.joint = "guard", .bone = HF_BONE_L_ELBOW, .mode = HF_PART_HELMET}};
    const HfWornDef def = {.size = sizeof def, .part_size = sizeof(HfWornPart), .item = 4, .parts = parts, .part_count = 2};
    const float* guard = g_wt[WT_PACK].set[WT_GUARD];
    uint32_t id;
    float still[16], got[16];
    assert(!WnKeep(mod, &def, &id));
    WtWear(id - 1); WtFrame();
    WnFit* fit = &g_wnFits[0];
    assert(fit->fits && fit->count == 2);
    WnNow now = {{0, 0, 0, 1}, 4}; /* a whole turn */
    memcpy(now.view, g_wt[WT_BODY].now[WT_ELBOW] + 12, 12);
    now.view[1] += 0.3f;
    WnPlace(fit, &now, 1);
    WtStands(WT_PACK, WT_PLATE, WT_BOSS, still);
    assert(guard[12] == WN_FOLDED && g_wt[WT_PACK].set[WT_PLATE][12] == 1);
    WnPlace(fit, &now, 0); assert(guard[12] == 1); /* another player's */
    now.view[1] += 0.1f; WnPlace(fit, &now, 1); assert(guard[12] == 1);
    now.view[1] -= 0.1f; now.view[3] = 0; WnPlace(fit, &now, 1); assert(guard[12] == 1);
    now.seconds = 5; WnPlace(fit, &now, 1);
    WtStands(WT_PACK, WT_PLATE, WT_BOSS, got);
    for (int k = 0; k < 3; k++) /* x to where y was, y to x's far side, z and its place as they were */
        assert(fabsf(got[k] - still[4 + k]) < 1e-4f && fabsf(got[4 + k] + still[k]) < 1e-4f && fabsf(got[8 + k] - still[8 + k]) < 1e-4f &&
            fabsf(got[12 + k] - still[12 + k]) < 1e-4f);
    g_wnWearerCount = 0; WtFrame();
}

/* Taken off: as the model has it, or folded; a part with no bone, or on another part, folds the item's parts. */
static void WornOffCheck(uint32_t bad, uint32_t nested, uint32_t folds)
{
    const float* plate = g_wt[WT_PACK].set[WT_PLATE];
    float rest[16];
    memcpy(rest, &g_wnFits[0].part[0].rest, 64);
    g_wnWearerCount = 0;
    WtFrame();
    assert(WtNear(plate, rest, 15) && plate[12] == 1 && g_wnFits[0].worn.item == 0 && g_wt[WT_PACK].updated);
    WtWear(folds); WtFrame(); assert(plate[12] == 1);
    g_wnWearerCount = 0; WtFrame(); assert(plate[12] == 0.001f && g_wt[WT_PACK].set[WT_SHIN][12] == 0.001f);
    const uint32_t broken[] = {bad, nested};
    for (int i = 0; i < 2; i++)
    {
        memset(g_wt[WT_PACK].set, 0, sizeof g_wt[WT_PACK].set);
        WtWear(broken[i]); WtFrame();
        assert(!g_wnFits[0].fits && plate[12] == 0.001f && g_wt[WT_PACK].set[WT_BOSS][12] == 0);
        memset(g_wt[WT_PACK].set, 0, sizeof g_wt[WT_PACK].set);
        WtFrame(); assert(plate[12] == 0); /* once */
        g_wnWearerCount = 0; WtFrame();
    }
    WtWear(folds); g_wt[WT_PACK].alive = 0; WtFrame(); assert(g_wnFits[0].worn.item == 0); /* a unit that is gone is left alone */
    g_wt[WT_PACK].alive = 1;
}

/* The armour, the badge on it and the cape are updated after the Helldiver, each once; a dead link ends the walk. */
static void HangingUnitsCheck(void)
{
    WtHang(WT_STALE, WT_BODY); WtHang(WT_CAPE, WT_BODY); WtHang(WT_ARMOUR, WT_BODY); WtHang(WT_BADGE, WT_ARMOUR);
    g_wt[WT_STALE].alive = 0;
    g_wtUpdates = 0;
    for (int i = 0; i < WT_UNITS; i++) g_wt[i].updated = 0;
    assert(JpUpdateTree(1, WtHandle(WT_BODY)) == 4);
    assert(g_wt[WT_BODY].updated == 1 && g_wt[WT_ARMOUR].updated && g_wt[WT_CAPE].updated && g_wt[WT_BADGE].updated > g_wt[WT_ARMOUR].updated);
    assert(g_wtUpdates == 4 && !g_wt[WT_STALE].updated && !g_wt[WT_PACK].updated);
    /* the main world changed while the units live: none is updated in the new one's name, and none of another world */
    g_wtUpdates = 0;
    for (int i = 0; i < WT_UNITS; i++) g_wt[i].updated = 0;
    assert(JpUpdateTree(2, WtHandle(WT_BODY)) == 0 && g_wtUpdates == 0);
    memcpy(g_wt[WT_CAPE].object + TCAM_UNIT_WORLD, &(uintptr_t){2}, 8);
    assert(JpUpdateTree(1, WtHandle(WT_BODY)) == 3 && !g_wt[WT_CAPE].updated && g_wt[WT_BADGE].updated);
    memcpy(g_wt[WT_CAPE].object + TCAM_UNIT_WORLD, &(uintptr_t){1}, 8);
    /* a mod's own call in the wrong world's name goes nowhere; the right one goes through */
    g_tcamUpdateNext = WtUpdate; g_wtUpdates = 0; g_wt[WT_BODY].updated = 0;
    TcamUpdateDetour(2, (uintptr_t)g_wt[WT_BODY].object); TcamUpdateDetour(1, 0); assert(g_wtUpdates == 0);
    TcamUpdateDetour(1, (uintptr_t)g_wt[WT_BODY].object); assert(g_wtUpdates == 1);
    g_tcamUpdateNext = NULL;
    g_jpTouchedCount = 0;
    JpTouch(WtHandle(WT_BADGE)); assert(!JpUnderTouched(WtHandle(WT_BADGE)));
    JpTouch(WtHandle(WT_BODY)); assert(JpUnderTouched(WtHandle(WT_BADGE)) && !JpUnderTouched(WtHandle(WT_BODY)));
    g_jpTouchedCount = 0;
    assert(JpHangsOn(WtHandle(WT_BADGE), WtHandle(WT_BODY)) && !JpHangsOn(WtHandle(WT_BODY), WtHandle(WT_BADGE)) && !JpHangsOn(WtHandle(WT_BODY), WtHandle(WT_BODY)));
    /* a mover's camera looks past what hangs on the craft and a body it is inside, not past a wall or the ground */
    g_vwCamUnit = WtHandle(WT_BODY);
    assert(ViewCameraPasses(WtHandle(WT_BADGE), 2) && ViewCameraPasses(WtHandle(WT_PACK), 0) && !ViewCameraPasses(WtHandle(WT_PACK), 2) && !ViewCameraPasses(0, 0));
    g_vwCamUnit = 0;
}

/* Definitions: what is refused, one item once, and a mod taken out takes its own along. */
static void WornDefsCheck(HfMod* mod)
{
    HfWornDef def = {.size = sizeof def, .part_size = sizeof(HfWornPart), .item = 0xAB, .parts = kWtParts, .part_count = 3};
    HfWornPart part = {.joint = "plate"};
    uint32_t id = 0;
    assert(WnWhyNot(NULL) && !WnWhyNot(&def));
    def.part_size = 0; assert(WnWhyNot(&def)); def.part_size = sizeof(HfWornPart);
    def.part_size = offsetof(HfWornPart, offset); def.part_count = 1; assert(!WnWhyNot(&def)); /* built before offset */
    def.part_size = sizeof(HfWornPart); def.parts = &part; part.bone = HF_BONE_CHEST;
    part.offset[1] = 0.1f; assert(!WnWhyNot(&def));
    part.offset[1] = WN_OFFSET_MAX * 2; assert(WnWhyNot(&def));
    part.offset[1] = NAN; assert(WnWhyNot(&def));
    part = (HfWornPart){.joint = "plate"}; def.parts = kWtParts; def.part_count = 3;
    def.item = 0; assert(WnWhyNot(&def)); def.item = 0xAB;
    def.part_count = 65; assert(WnWhyNot(&def)); def.part_count = 3;
    def.hide = 2; assert(WnWhyNot(&def)); def.hide = 0;
    def.off = 2; assert(WnWhyNot(&def)); def.off = 0;
    def.parts = &part; def.part_count = 1;
    assert(WnWhyNot(&def)); part.bone = HF_BONE_HEAD; assert(!WnWhyNot(&def));
    part.mode = HF_PART_HELMET; assert(!WnWhyNot(&def));
    part.mode = HF_PART_HELMET + 1; assert(WnWhyNot(&def)); part.mode = 0;
    part.spin = -WN_SPIN_MAX; assert(!WnWhyNot(&def));
    part.spin = WN_SPIN_MAX * 2; assert(WnWhyNot(&def));
    part.spin = NAN; assert(WnWhyNot(&def)); part.spin = 0;
    part.joint = "a name that is far too long for any joint of a model"; assert(WnWhyNot(&def)); part.joint = "plate";
    const uint32_t count = g_wnDefCount;
    assert(WnKeep(mod, &def, &id)); /* another mod's item */
    def.item = 0xAC;
    assert(!WnKeep(mod, &def, &id) && id == count + 1 && WnKeep(mod, &def, &id));
    WtWear(count);
    WnForget(mod);
    assert(g_wnWearerCount == 0 && g_wnDefs[count].mod == NULL && g_wnDefs[0].mod != NULL);
    assert(!WnKeep(mod, &def, &id) && id == count + 1); /* its place again, as a new definition */
    WnForget(mod);
}

/* Placed before the engine's hand-over, for the main world only; the render step does it when that did not, and again after
 * a mod's pose. A pack whose root catches up with its bone in the update has its parts placed on the bone all the same. */
static uint32_t g_wtHanded;
static void WtHandOver(void* world, void* context) { (void)world; (void)context; g_wtHanded = g_wt[WT_PACK].updated; }
static void WtStep(void* app) { (void)app; }
static void WtNewFrame(void) { g_wtUpdates = 0; g_wtHanded = 0; for (int i = 0; i < WT_UNITS; i++) g_wt[i].updated = 0; }

static void HandOverCheck(void)
{
    float at[16], want[16], rest[16];
    WtUnits(); WtWear(0);
    memset(g_wnFits, 0, sizeof g_wnFits);
    g_jpHandOver = WtHandOver; g_jpStep = WtStep; g_jpTouchedCount = 0; g_jpPosed = 0;
    WtNewFrame(); JpHandOverDetour((void*)2, NULL); assert(!g_wtHanded && !g_jpPosed);
    JpStepDetour(NULL); assert(g_wt[WT_PACK].updated && !g_jpPosed);
    WtNewFrame(); JpHandOverDetour((void*)1, NULL); assert(g_wtHanded && g_jpPosed);
    WtNewFrame(); JpStepDetour(NULL); assert(!g_wt[WT_PACK].updated && !g_jpPosed);
    JpHandOverDetour((void*)1, NULL); JpTouch(WtHandle(WT_BODY));
    WtNewFrame(); JpStepDetour(NULL); assert(g_wt[WT_PACK].updated && g_jpTouchedCount == 0);
    WtNewFrame(); g_wtCatchUp = 1; WnFrame(); assert(!g_wtCatchUp);
    WtStands(WT_PACK, WT_PLATE, WT_BOSS, at);
    WtMul(g_wtPack[WT_PLATE], g_wtBody[WT_BACK], rest); memcpy(want, rest, sizeof want);
    assert(WtNear(at, want, 16));
}

/* Units that on_pose woke stand behind the end of the frame's table of changed nodes: the hand-over finds an entry for each, with
 * every node marked, and those the engine made as they were. The crash of 26 Dec 2026 read past the table (exe+0x1A4F08). */
typedef struct WtAwake { const void* const* functions; uint32_t graph[5]; } WtAwake;
static WtAwake g_wtAwake[4];
static uint32_t g_wtSized, g_wtBits[16], g_wtBitsUsed;
static uintptr_t WtGraph(uintptr_t unit) { return (uintptr_t)((WtAwake*)unit)->graph; }
static void* WtAllocate(void* allocator, uint32_t* out[2], uint64_t size, uint64_t align)
{
    (void)allocator;
    assert(align == 8 && g_wtBitsUsed + size / 4 <= 16);
    out[0] = g_wtBits + g_wtBitsUsed; g_wtBitsUsed += (uint32_t)(size / 4);
    return out;
}
static void WtTableSize(JpTable* table, uint32_t count) /* as 0x1B6200 when it grows */
{
    g_wtSized++;
    assert(count <= table->capacity);
    for (; table->count < count; table->count++) table->entries[table->count] = (JpTableEntry){NULL, 0, table->allocator};
}
static void WtReadTable(void* world, void* context)
{
    const JpTable* table = context;
    const uint32_t awake = *(uint32_t*)((uint8_t*)world + JP_AWAKE);
    for (uint32_t i = 0; i < awake; i++)
    {
        const uint32_t nodes = g_wtAwake[i].graph[JP_GRAPH_NODES / 4];
        assert(i < table->count && table->entries[i].count > nodes && table->entries[i].count % 32 == 0);
        for (uint32_t n = 1; n <= nodes; n++) assert((table->entries[i].bits[n / 32] >> (n % 32) & 1) == (i >= 2));
    }
    g_wtHanded = awake;
}

static void WokenCheck(void)
{
    static const void* unitFunctions[JP_UNIT_GRAPH + 1]; static const void* allocatorFunctions[JP_ALLOCATE + 1];
    static uint32_t none[2];
    const uint32_t nodes[4] = {3, 40, 31, 32};
    unitFunctions[JP_UNIT_GRAPH] = (const void*)WtGraph; allocatorFunctions[JP_ALLOCATE] = (const void*)WtAllocate;
    const void* const* allocator = allocatorFunctions;
    uint8_t* world = calloc(1, JP_AWAKE + 16);
    uintptr_t units[4];
    for (int i = 0; i < 4; i++) { g_wtAwake[i].functions = unitFunctions; g_wtAwake[i].graph[JP_GRAPH_NODES / 4] = nodes[i]; units[i] = (uintptr_t)&g_wtAwake[i]; }
    const uintptr_t list = (uintptr_t)units;
    memcpy(world + JP_AWAKE + 8, &list, 8);
    JpTableEntry entries[4] = {{none, 32, &allocator}, {none, 64, &allocator}, {(uint32_t*)8, 0x7F000000, NULL}, {(uint32_t*)8, 0x7F000000, NULL}};
    JpTable table = {2, 4, entries, &allocator};
    const JpHandOverFn handOver = g_jpHandOver;
    g_jpHandOver = WtReadTable; g_jpTableSize = WtTableSize; g_wtSized = g_wtBitsUsed = 0;
    world[JP_AWAKE] = 2; g_wtHanded = 0; JpHandOverDetour(world, &table); assert(g_wtHanded == 2 && !g_wtSized && table.count == 2);
    world[JP_AWAKE] = 4; g_wtHanded = 0; JpHandOverDetour(world, &table); assert(g_wtHanded == 4 && g_wtSized == 1 && g_wtBitsUsed == 3);
    assert(entries[0].bits == none && entries[1].count == 64);
    world[JP_AWAKE] = 1; JpHandOverDetour(world, &table); assert(g_wtHanded == 1 && g_wtSized == 1 && table.count == 4); /* one went to sleep */
    g_jpHandOver = handOver; g_jpTableSize = NULL;
    free(world);
}

/* on_pose: what each callback found, in the order they ran. */
static struct { uint32_t stage, body, pack, posed, updated; } g_wtSeen[8];
static uint32_t g_wtSeenCount;

static void WtOnStage(HfMod* mod, void* user)
{
    static const HfJointPose pose = {.axes = {1, 0, 0, 0, 1, 0, 0, 0, 1}, .scale = {1, 1, 1}};
    const uint32_t stage = (uint32_t)(uintptr_t)user, i = g_wtSeenCount++;
    assert(i < 8);
    g_wtSeen[i].stage = stage; g_wtSeen[i].body = g_wt[WT_BODY].updated; g_wtSeen[i].pack = g_wt[WT_PACK].updated;
    if (stage == HF_POSE_STAGE_RIDERS || stage == HF_POSE_STAGE_DONE) g_wtSeen[i].posed = (uint32_t)ApiPoseJoint(mod, WtHandle(WT_BODY), HF_BONE_CHEST, &pose);
    if (stage == JP_RENDER || stage == HF_POSE_STAGE_DONE) g_wtSeen[i].updated = (uint32_t)ApiUpdateUnitPose(mod, WtHandle(WT_BODY));
}

/* A rider's solve: its update is seen at once, and the stage's own update follows only for what is posed after it. */
static void WtOnSolve(HfMod* mod, void* user)
{
    const HfJointPose pose = {.axes = {1, 0, 0, 0, 1, 0, 0, 0, 1}, .scale = {1, 1, 1}};
    (void)user;
    assert(ApiPoseJoint(mod, WtHandle(WT_BODY), HF_BONE_CHEST, &pose) && !g_wt[WT_BODY].updated);
    assert(ApiUpdateUnitPose(mod, WtHandle(WT_BODY)) == 1 && g_wt[WT_BODY].updated && g_wt[WT_ARMOUR].updated && g_jpTouchedCount == 0);
    assert(!ApiUpdateUnitPose(mod, WtHandle(WT_UNITS)));
}

static void StagesCheck(HfMod* mod)
{
    const LONG had = g_jpCallbackCount;
    const LONG wanted = g_jpHandOverWanted;
    WtUnits(); g_wnWearerCount = 0;
    WtHang(WT_CAPE, WT_BODY); WtHang(WT_ARMOUR, WT_BODY);
    assert(!ApiOnPose(mod, 0, WtOnStage, NULL) && !ApiOnPose(mod, HF_POSE_STAGE_SCENE + 1, WtOnStage, NULL) && !ApiOnPose(mod, 1, NULL, NULL));
    for (uintptr_t stage = HF_POSE_STAGE_DONE; stage > 0; stage--) assert(ApiOnPose(mod, (uint32_t)stage, WtOnStage, (void*)stage)); /* the order they run in is not this one */
    assert(ApiOnRender(mod, WtOnStage, (void*)(uintptr_t)JP_RENDER) && g_jpHandOverWanted);
    assert(!ApiUpdateUnitPose(mod, WtHandle(WT_BODY))); /* not in a callback */

    WtNewFrame(); g_wtSeenCount = 0;
    JpHandOverDetour((void*)1, NULL);
    assert(g_wtSeenCount == 4);
    for (uint32_t i = 0; i < 4; i++) assert(g_wtSeen[i].stage == i + 1);
    assert(!g_wtSeen[1].body && g_wtSeen[1].posed == 1 && g_wtSeen[2].body); /* a suit reads the rider as posed */
    assert(!g_wtSeen[3].posed && !g_wtSeen[3].updated);                      /* the last stage only reads */
    JpStepDetour(NULL);
    assert(g_wtSeenCount == 5 && g_wtSeen[4].stage == JP_RENDER && !g_wtSeen[4].updated);

    WtNewFrame(); g_wtSeenCount = 0; /* no hand-over this frame: the stages that pose, once, in the render step */
    JpStepDetour(NULL);
    assert(g_wtSeenCount == 4 && g_wtSeen[0].stage == 1 && g_wtSeen[2].stage == 3 && g_wtSeen[2].body && g_wtSeen[3].stage == JP_RENDER);

    JpForget(mod);
    assert(g_jpCallbackCount == had);
    assert(ApiOnPose(mod, HF_POSE_STAGE_RIDERS, WtOnSolve, NULL));
    WtNewFrame(); JpHandOverDetour((void*)1, NULL); JpStepDetour(NULL);
    JpForget(mod);
    g_jpHandOver = NULL; g_jpStep = NULL; g_jpHandOverWanted = wanted;
}

/* SDK 123: the scene stage runs once, when the scene update starts, and not again at the hand-over or in the render step. With no
 * hook there it runs at the hand-over, before the other stages. */
static void SceneStageCheck(HfMod* mod)
{
    const LONG had = g_jpCallbackCount;
    const LONG wanted = g_jpHandOverWanted, scene = g_jpSceneWanted, hooked = g_lgHooked;
    WtUnits(); g_wnWearerCount = 0;
    g_jpHandOver = WtHandOver; g_jpStep = WtStep; g_jpPosed = 0;
    assert(ApiOnPose(mod, HF_POSE_STAGE_VEHICLES, WtOnStage, (void*)(uintptr_t)HF_POSE_STAGE_VEHICLES));
    assert(ApiOnPose(mod, HF_POSE_STAGE_SCENE, WtOnStage, (void*)(uintptr_t)HF_POSE_STAGE_SCENE) && g_jpSceneWanted);

    g_lgHooked = 1; g_wtSeenCount = 0;
    WtNewFrame(); JpScene();
    assert(g_wtSeenCount == 1 && g_wtSeen[0].stage == HF_POSE_STAGE_SCENE && g_jpTouchedCount == 0);
    JpHandOverDetour((void*)1, NULL); JpStepDetour(NULL);
    assert(g_wtSeenCount == 2 && g_wtSeen[1].stage == HF_POSE_STAGE_VEHICLES);

    g_lgHooked = -1; g_wtSeenCount = 0;
    WtNewFrame(); JpHandOverDetour((void*)1, NULL); JpStepDetour(NULL);
    assert(g_wtSeenCount == 2 && g_wtSeen[0].stage == HF_POSE_STAGE_SCENE && g_wtSeen[1].stage == HF_POSE_STAGE_VEHICLES);

    JpForget(mod);
    assert(g_jpCallbackCount == had);
    g_lgHooked = hooked; g_jpSceneWanted = scene;
    g_jpHandOver = NULL; g_jpStep = NULL; g_jpHandOverWanted = wanted;
}

/* add_legs and a mod's on_pose on one leg: the callback finds HellForge's pose of this frame, whoever was added first, and its own
 * stands to the frame's end. A pose put back in the render step reaches the renderer beside it, and the leg flickers. */
static float g_wtFound;
static void WtOnLeg(HfMod* mod, void* user)
{
    const HfJointPose* now = (const HfJointPose*)g_wt[WT_BODY].set[WT_CHEST];
    HfJointPose pose = *now;
    (void)user;
    g_wtFound = pose.position[2];
    pose.position[2] = 5;
    assert(ApiPoseJoint(mod, WtHandle(WT_BODY), HF_BONE_CHEST, &pose));
}

static void LegsPosedOnceCheck(HfMod* mod)
{
    const HfJointPose legs = {.axes = {1, 0, 0, 0, 1, 0, 0, 0, 1}, .position = {0, 0, 3}, .scale = {1, 1, 1}};
    const HfJointPose* now = (const HfJointPose*)g_wt[WT_BODY].set[WT_CHEST];
    const LONG wanted = g_jpHandOverWanted, hooked = g_lgHooked;
    const LgUnit was = g_lgUnits[0];
    WtUnits(); g_wnWearerCount = 0;
    g_jpHandOver = WtHandOver; g_jpStep = WtStep; g_jpPosed = 0; g_lgHooked = 1;
    g_lgUnits[0].unit = WtHandle(WT_BODY); g_lgUnits[0].count = 0;
    LgKeep(&g_lgUnits[0], HF_BONE_CHEST, &legs);
    assert(ApiOnPose(mod, HF_POSE_STAGE_VEHICLES, WtOnLeg, NULL) && ApiOnRender(mod, LgRender, NULL));

    WtSet(WtHandle(WT_BODY), WT_CHEST, (const float*)&legs); /* update_scene's start, in the first frame; a clip's pose or a pause after that */
    for (int frame = 0; frame < 2; frame++)
    {
        WtNewFrame(); g_wtFound = 0;
        JpHandOverDetour((void*)1, NULL);
        assert(g_wtFound == 3 && now->position[2] == 5 && g_wt[WT_BODY].updated);
        WtNewFrame();
        JpStepDetour(NULL);
        assert(now->position[2] == 5 && !g_wt[WT_BODY].updated);
    }
    WtNewFrame(); g_wtFound = 0; /* no hand-over this frame: both in the render step, in the same order */
    JpStepDetour(NULL);
    assert(g_wtFound == 3 && now->position[2] == 5 && g_wt[WT_BODY].updated);

    JpForget(mod);
    g_lgUnits[0] = was; g_lgHooked = hooked;
    g_jpHandOver = NULL; g_jpStep = NULL; g_jpHandOverWanted = wanted;
}

/* SDK 114: a mod's on_leg corrects a leg before the engine is given any pose of it, so from update_scene's start to the frame's end
 * both joints only ever hold its poses. A pose that is no number, and a broken leg, leave HellForge's. */
static uint32_t g_wtLegCalls;
static float g_wtLegKnee, g_wtLegTo;
static void WtLeg(HfMod* mod, uint32_t unit, uint32_t leg, HfJointPose* femur, HfJointPose* tibia, void* user)
{
    assert(mod && unit == WtHandle(WT_BODY) && leg == 0 && user == &g_wtLegCalls);
    g_wtLegCalls++;
    g_wtLegKnee = tibia->position[2];
    femur->position[0] = tibia->position[0] = g_wtLegTo;
}

static void WtSetOnly(uint32_t unit, int32_t node, const float* pose)
{
    if (WtOf(unit) == &g_wt[WT_BODY] && (node == WT_ELBOW || node == WT_KNEE)) assert(((const HfJointPose*)pose)->position[0] == g_wtLegTo);
    WtSet(unit, node, pose);
}

static void LegCorrectedCheck(HfMod* mod)
{
    static LgDef g;
    static LgUnit s;
    const HfLegsDef def = {.size = sizeof def, .leg_count = 1, .stride = 5, .speed = 2, .duty = 0.75f, .turn_reach = 8, .on_leg = WtLeg, .on_leg_user = &g_wtLegCalls,
        .legs = {{.femur = "a", .tibia = "b", .hip = {1, 0, 4}, .knee = {4, 0, 6}, .foot = {6, 0, 0}, .femur_axes = {1, 0, 0, 0, 1, 0, 0, 0, 1}, .tibia_axes = {1, 0, 0, 0, 1, 0, 0, 0, 1}}}};
    const LgUnit was = g_lgUnits[0];
    const LONG wanted = g_jpHandOverWanted;
    LgMake(mod, &def, &g);
    g.femur[0] = HF_BONE_L_ELBOW; g.tibia[0] = HF_BONE_R_KNEE;
    memset(&s, 0, sizeof s); s.unit = WtHandle(WT_BODY);
    g_wtLegCalls = 0; g_wtLegTo = 7;
    LgLegs(&s, &g, 0);
    assert(g_wtLegCalls == 1 && s.count == 2 && s.pose[0].position[0] == 7 && s.pose[1].position[0] == 7 && s.pose[1].position[2] == g_wtLegKnee);

    WtUnits(); g_wnWearerCount = 0;
    g_tcamSetPose = WtSetOnly; g_jpHandOver = WtHandOver; g_jpStep = WtStep; g_jpPosed = 0;
    g_lgUnits[0] = s;
    for (int frame = 0; frame < 2; frame++)
    {
        WtNewFrame();
        for (int k = 0; k < s.count; k++) g_tcamSetPose(s.unit, JpNodeOf(s.unit, s.node[k]), (const float*)&s.pose[k]);
        JpHandOverDetour((void*)1, NULL);
        JpStepDetour(NULL);
        assert(((const HfJointPose*)g_wt[WT_BODY].set[WT_KNEE])->position[0] == 7);
    }
    g_lgUnits[0] = was; g_tcamSetPose = WtSet;
    g_jpHandOver = NULL; g_jpStep = NULL; g_jpHandOverWanted = wanted;

    g_wtLegTo = NAN; s.count = 0;
    LgLegs(&s, &g, 0);
    assert(g_wtLegCalls == 2 && isfinite(s.pose[0].position[0]) && isfinite(s.pose[1].position[0]));
    s.cut[0] = HF_LEG_OFF_KNEE; s.count = 0;
    LgLegs(&s, &g, 0);
    assert(g_wtLegCalls == 2 && s.count == 1);
    HfLegsDef old = def;
    old.size = LG_SDK112_END;
    LgMake(mod, &old, &g);
    assert(g.def.on_leg == NULL);
}

/* A stand-in game: Helldiver 7 on this machine, in first person and down, wears pack 9; body 5, off the player list, wears one too. */
static void WornScanCheck(uint8_t* game, uint8_t* exe)
{
    enum { ME = 7, PACK = 9, CORPSE = 5, INDEX = 3 };
    static uint8_t gens[16], manager[0x90], em[EVP_NETWORK_MAP + 0x100], inventory[0x60], avatars[0x548000], health[0x1100], healthRows[2][0x1B8];
    static uint32_t entityMap[8][2], packMap[8][2], avatarMap[8][2], healthMap[8][2], packs[4][12];
    const int32_t records = kMfFields[MF_ENTITY_RECORDS].vanilla;
    static const struct { uint32_t entity, index, unit; uint64_t resource; } rows[] = {{ME, 1, 0x71, 1}, {PACK, 2, 0x72, 0xAB}, {CORPSE, 4, 0x73, 1}};
    const uint32_t size = sizeof gens, two = 2, down = 1;
    uintptr_t p = (uintptr_t)gens;
    MfStage(game, NULL);
    memcpy(manager + 0x80, &size, 4); memcpy(manager + 0x88, &p, 8);
    p = (uintptr_t)manager; memcpy(exe + EVP_EXE_ENTITIES, &p, 8);
    MfMap(em + EVP_ENTITY_MAP, entityMap, ME, 1);
    for (int i = 0; i < 3; i++)
    {
        entityMap[rows[i].entity % 8][0] = rows[i].entity; entityMap[rows[i].entity % 8][1] = rows[i].index;
        uint8_t* row = em + records + rows[i].index * 24;
        memcpy(row, &rows[i].resource, 8); memcpy(row + 8, &rows[i].entity, 4); memcpy(row + 12, &rows[i].unit, 4);
    }
    p = (uintptr_t)em; memcpy(game + EVP_ENTITIES, &p, 8);
    MfMap(inventory + 0x28, packMap, ME, 0);
    packMap[CORPSE][0] = CORPSE; packMap[CORPSE][1] = 2;
    packs[0][3] = packs[2][3] = PACK;
    p = (uintptr_t)packs; memcpy(inventory + 0x50, &p, 8);
    p = (uintptr_t)inventory; memcpy(game + EVP_INVENTORY, &p, 8);
    WnWearer found[WN_WEARERS];
    assert(WnScan((uintptr_t)game, found) == 2);
    for (int i = 0; i < 2; i++) assert(found[i].item == 0x72 && found[i].body == (found[i].avatar == ME ? 0x71u : 0x73u) && found[i].def == 0);

    MfMap(avatars + WN_AVATARS, avatarMap, ME, INDEX);
    avatars[0x546AE0 + 0x1B8 * INDEX] = 1;
    p = (uintptr_t)avatars; memcpy(game + SDK_GLOBAL_AvatarManager, &p, 8);
    MfMap(health + 0x1030, healthMap, ME, 1);
    memcpy(health + 0x1020, &two, 4); memcpy(healthRows[1] + 0x19C, &down, 4);
    p = (uintptr_t)healthRows; memcpy(health + 0x1058, &p, 8);
    p = (uintptr_t)health; memcpy(game + EVP_HEALTH, &p, 8);
    HfPlayer me = {.peer = 0x1234};
    g_wnFirstPersonReviewed = 1;
    WnTell((uintptr_t)game, ME, &me);
    assert(me.entity == ME && me.unit == 0x71 && me.backpack == PACK && me.backpack_unit == 0x72 && me.backpack_resource == 0xAB && me.vehicle == 0);
    assert(me.flags == (HF_PLAYER_DOWNED | HF_PLAYER_FIRST_PERSON));
    gens[PACK] = 1; /* the pack's place holds another entity now */
    assert(WnScan((uintptr_t)game, found) == 0);
    memset(game + EVP_ENTITIES, 0, 8); memset(game + EVP_INVENTORY, 0, 8); memset(game + SDK_GLOBAL_AvatarManager, 0, 8); memset(game + EVP_HEALTH, 0, 8);
    g_wnFirstPersonReviewed = 0;
}

static void WornPartsFixture(void)
{
    uint8_t* image = (uint8_t*)VirtualAlloc(NULL, WT_IMAGE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    uint8_t* game = (uint8_t*)VirtualAlloc(NULL, 0x3500000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    uint8_t* exe = (uint8_t*)VirtualAlloc(NULL, EVP_EXE_ENTITIES + 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(image && game && exe);
    WtStub(image, JP_HAS_NODE, (void*)WtHas); WtStub(image, JP_NODE, (void*)WtNode); WtStub(image, JP_ALIVE, (void*)WtAlive);
    WtStub(image, JP_WORLD_POSE, (void*)WtWorld);
    const TcamSetPoseFn setPose = g_tcamSetPose; const TcamUpdateFn update = g_tcamUpdate; const TcamUnitFn unit = g_tcamUnit; const TcamWorldFn world = g_tcamWorld;
    const int code = g_jpCodeState, state = g_jpState, links = g_jpLinks;
    const uintptr_t evpExe = g_evpExe;
    g_tcamSetPose = WtSet; g_tcamUpdate = WtUpdate; g_tcamUnit = WtObject; g_tcamWorld = WtMain;
    g_jpExe = (uintptr_t)image; g_jpCodeState = 1; g_jpState = 1; g_jpLinks = 1; g_wnReviewed = 1; g_evpExe = (uintptr_t)exe;

    HfMod* mod = &g_mods[0];
    HfWornDef def = {.size = sizeof def, .part_size = sizeof(HfWornPart), .item = 0xAB, .parts = kWtParts, .part_count = 3};
    static const HfWornPart noBone[] = {{.joint = "plate", .bone = HF_BONE_CHEST}, {.joint = "guard", .bone = HF_BONE_HEAD}};
    static const HfWornPart nested[] = {{.joint = "plate", .bone = HF_BONE_CHEST}, {.joint = "lamp", .bone = HF_BONE_CHEST}};
    uint32_t id;
    WtUnits();
    assert(!WnKeep(mod, &def, &id) && id == 1);
    def.item = 1; def.off = HF_WORN_OFF_FOLD; assert(!WnKeep(mod, &def, &id));
    def.item = 2; def.parts = noBone; def.part_count = 2; assert(!WnKeep(mod, &def, &id));
    def.item = 3; def.parts = nested; assert(!WnKeep(mod, &def, &id));
    WornModesCheck(mod);
    WtWear(0);
    WornFollowCheck();
    WornOffCheck(2, 3, 1);
    HangingUnitsCheck();
    HandOverCheck();
    WokenCheck();
    StagesCheck(mod);
    SceneStageCheck(mod);
    LegsPosedOnceCheck(mod);
    LegCorrectedCheck(mod);
    WornScanCheck(game, exe);
    WornDefsCheck(&g_mods[1]);
    WnForget(mod);

    g_tcamSetPose = setPose; g_tcamUpdate = update; g_tcamUnit = unit; g_tcamWorld = world;
    g_jpExe = 0; g_jpCodeState = code; g_jpState = state; g_jpLinks = links; g_wnReviewed = 0; g_evpExe = evpExe; g_wnDefCount = 0;
    memset(g_wnFits, 0, sizeof g_wnFits);
    VirtualFree(image, 0, MEM_RELEASE); VirtualFree(game, 0, MEM_RELEASE); VirtualFree(exe, 0, MEM_RELEASE);
    puts("PASS worn parts: each part keeps its place on its bone in every pose and is the model's own at rest; off the wearer they go to "
        "the model's pose or are folded; a missing bone and a part on a part fold them once; units hanging on a posed one are updated "
        "after it, once each; the parts are placed before the frame's poses are handed over; a unit woken in on_pose has its place in the engine's table; on_pose's stages run in order, each on the poses the one before left, and its last only reads; the wearers, a dead one included, and a player's state read from the game's records; refusals");
}
