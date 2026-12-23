/* SDK 77 entity_spawn (docs/modding/world.md "Spawning entities"): one entity of a resource at a point, through the
 * game's own spawn request, RequestEntitySpawn 0xFD9710 (out id, u64 resource, SpawnInfo*), with the SpawnInfo the
 * game's host spawns build (0x6A3281: +0 authority byte 1, +4 network id 0x7FFF none, +8 the 4x4 pose, +0x48 the
 * spawn context and +0x50 a side list both NULL: SpawnEntity 0xFDC140 puts the world's zeroed context in +0x48 and
 * 0xFD9710 its own empty list in +0x50). The request asks the id (0xFDC0C0) and SpawnEntity adds the components
 * (0x581320); that one reads the resource's entity map row with no check (a NULL row faults), so the row is asked
 * first, and the unit its UnitComponentData names must be loaded (Application can_get). Build 25480438. Included
 * after supply_rack.c. */

#define ES_PER_SECOND 32

static ULONGLONG g_esSecond;
static int g_esCount;

/* Why the game cannot spawn this resource now, or NULL. *networked: it has a network type (the others see it). */
static const char* EsRefusal(uint64_t resource, int* networked)
{
    uint8_t* map = StatePointer(EntityState(), REG_MAP);
    const uint8_t* row = map != NULL ? FindRow(map, REG_MAP_SLOTS, 32, resource) : NULL;
    if (row == NULL || RefusedEntity(resource)) return "the game has no such entity";
    uint32_t shortId, stride = 0;
    memcpy(&shortId, row + 24, 4);
    *networked = shortId != REG_NO_SHORT_ID;
    uint64_t unit = 0;
    const uintptr_t record = ComponentRecordOf("UnitComponentData", resource, &stride, 1);
    if (record == 0 || SafeRead(record, &unit, 8) || unit == 0) return "it has no unit";
    char why[160];
    if (!HotProve(why, sizeof why)) return "the engine's resource functions are not the reviewed ones";
    static uint64_t unitType;
    if (unitType == 0) unitType = Murmur64A("unit", 4);
    if (!(g_hotCanGet(unitType, unit) & 1)) return "its unit is not loaded in this mission";
    return NULL;
}

/* The pose facing (x, y) on the ground (north for none): rows right, forward (Y), up, then the position. */
static void EsFacingPose(float pose[16], const float position[3], const float facing[2])
{
    float fx = facing != NULL && isfinite(facing[0]) ? facing[0] : 0, fy = facing != NULL && isfinite(facing[1]) ? facing[1] : 0;
    const float length = sqrtf(fx * fx + fy * fy);
    if (length < 1e-4f) { fx = 0; fy = 1; } else { fx /= length; fy /= length; }
    const float p[16] = {fy, -fx, 0, 0, fx, fy, 0, 0, 0, 0, 1, 0, position[0], position[1], position[2], 1};
    memcpy(pose, p, sizeof p);
}

/* The SpawnInfo: authority, no network id, the pose. */
static void EsInfo(uint8_t* d, const float pose[16])
{
    memset(d, 0, 0x58);
    d[0] = 1;
    const uint32_t none = 0x7FFF;
    memcpy(d + 4, &none, 4);
    memcpy(d + 8, pose, 64);
}

typedef uint32_t* (*EsRequestFn)(uint32_t*, uint64_t, void*);

/* The game's spawn, with what movers.c reads in the spawn event. A mod's spawn callback can spawn too: the outer one's marks come back. */
static uint32_t EsRequest(EsRequestFn fn, uint64_t resource, void* info, const MvSet* set)
{
    const uint32_t placing = g_mvPlacing;
    const MvSet* const setting = g_mvSetting;
    uint32_t out = 0;
    g_mvPlacing = 1; /* movers_land.c MvPlaced */
    g_mvSetting = set;
    fn(&out, resource, info);
    g_mvPlacing = placing;
    g_mvSetting = setting;
    return out;
}

/* One entity of a resource at a pose (its position at [12..14]), for entity_spawn, entity_set_down (`set`) and launch_seeking (`what`). */
static uint32_t EsSpawn(HfMod* mod, const char* what, uint64_t resource, const float pose[16], const MvSet* set)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    int host = 0, networked = 0;
    const unsigned long long r = (unsigned long long)resource;
    if (!WcGameThread(mod, what)) return 0;
    if (!ActIsPosition(pose + 12)) { ApiLog(mod, "%s(%016llx): refused: not a position", what, r); return 0; }
    if (!game || !ActMission(game, &host, NULL) || !host) { ApiLog(mod, "%s(%016llx): refused: only the host, in a mission", what, r); return 0; }
    const char* why = EsRefusal(resource, &networked);
    if (why != NULL) { ApiLog(mod, "%s(%016llx): refused: %s", what, r, why); return 0; }
    const ULONGLONG now = GetTickCount64();
    if (now - g_esSecond >= 1000) { g_esSecond = now; g_esCount = 0; }
    if (++g_esCount > ES_PER_SECOND) { ApiLog(mod, "%s(%016llx): refused: %d a second at most", what, r, ES_PER_SECOND); return 0; }
    const uintptr_t fn = FnMappedFor(mod, SDK_FN_RequestEntitySpawn, what);
    if (!fn) return 0;
    _Alignas(16) uint8_t d[0x58];
    EsInfo(d, pose);
    const uint32_t out = EsRequest((EsRequestFn)fn, resource, d, set);
    if (!out || !EvpAlive(out)) { ApiLog(mod, "%s(%016llx): the game made no entity", what, r); return 0; }
    ApiLog(mod, "%s(%016llx): entity %u at (%.1f, %.1f, %.1f)%s", what, r, out, pose[12], pose[13], pose[14],
        networked ? "" : ", this machine only (no network type)");
    return out;
}

static uint32_t ApiEntitySpawn(HfMod* mod, uint64_t resource, const float position[3], const float facing[2])
{
    if (position == NULL) { ApiLog(mod, "entity_spawn(%016llx): refused: not a position", (unsigned long long)resource); return 0; }
    float pose[16];
    EsFacingPose(pose, position, facing);
    return EsSpawn(mod, "entity_spawn", resource, pose, NULL);
}

/* SDK 96: the pose of a set-down, ahead and up made square to each other. 0: not a pose. */
static int EsSetPose(float pose[16], const HfSetDown* how)
{
    const float* a = how->ahead;
    const float* u = how->up;
    float r[3] = {a[1] * u[2] - a[2] * u[1], a[2] * u[0] - a[0] * u[2], a[0] * u[1] - a[1] * u[0]};
    const float lr = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]), la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    if (!isfinite(lr) || !isfinite(la) || la < 1e-4f || lr < 1e-4f) return 0;
    for (int k = 0; k < 3; k++) { pose[k] = r[k] / lr; pose[4 + k] = a[k] / la; pose[12 + k] = how->position[k]; }
    pose[8] = pose[1] * pose[6] - pose[2] * pose[5]; pose[9] = pose[2] * pose[4] - pose[0] * pose[6]; pose[10] = pose[0] * pose[5] - pose[1] * pose[4];
    pose[3] = pose[7] = pose[11] = 0; pose[15] = 1;
    return 1;
}

static uint32_t ApiEntitySetDown(HfMod* mod, uint64_t resource, const HfSetDown* how)
{
    float pose[16];
    MvSet set = {1, {0}, {0}, {0}};
    const char* why = how == NULL || how->size < sizeof *how ? "no HfSetDown, or its size is not set" : EsSetPose(pose, how) ? NULL : "ahead and up are not two directions";
    for (int k = 0; why == NULL && k < 3; k++)
        if (!(fabsf(how->balance[k]) <= 100) || !(how->unit_inertia[k] >= 0 && how->unit_inertia[k] <= 1e4f)) why = "balance is -100 .. 100 m, unit_inertia 0 .. 10,000 m2 per kg";
    if (why != NULL) { ApiLog(mod, "entity_set_down(%016llx): refused: %s", (unsigned long long)resource, why); return 0; }
    memcpy(set.pose, pose, sizeof set.pose); memcpy(set.balance, how->balance, sizeof set.balance); memcpy(set.inertia, how->unit_inertia, sizeof set.inertia);
    return EsSpawn(mod, "entity_set_down", resource, pose, &set);
}
