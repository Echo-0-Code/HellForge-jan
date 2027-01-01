/* SDK 69. Records such as VehicleComponentData's engine start/stop (+0x830, +0x834) name a sound KEY, which the game maps
 * to a Wwise event (0x12556E0); a key the map lacks posts nothing, so sound_keys lets mods' own events pass. A mover not
 * driven through the game's wheels leaves vehicle_rpm at idle, so HellForge also sets hf_engine_power (0 .. 1, eased as
 * an engine spools) and hf_engine_speed (m/s) on its engine source (0x6FEA30), where the game sets vehicle_rpm. */

#define SK_MAP_LOOKUP 0x12556E0u   /* (key) -> Wwise event, 0 none */
#define SK_ENGINE_SOURCE 0x6FEA30u /* (vehicle manager, entity) -> the engine source, the API's invalid one when none */
#define SK_VEHICLES 0x3326668u     /* the vehicle manager */
#define SK_ENGINE_SET 0x6FE480u    /* (vehicle manager, entity, on): the game's engine on or off: start or stop key, exhaust */
#define SK_RUNTIME_SIZE 0xD28u     /* the manager's runtime records (+0x68), found through its map at +0x38 */
#define SK_RUNTIME_ON 0xD18u       /* u8: the engine runs */
#define SK_RUNTIME_STARTING 0xC14u /* f32: seconds left of its start; vehicle_update sets +0xD18 when it runs out */
#define SK_API_SET_PARAMETER 0x378u /* the Wwise plugin's API: (world, source, name, value), a game parameter on a source */
#define SK_MAX 512u

typedef uint32_t (*SkLookupFn)(int32_t key);
typedef uint64_t (*SkEngineSourceFn)(uintptr_t vehicles, uint32_t entity);
typedef void (*SkEngineSetFn)(uintptr_t vehicles, uint32_t entity, uint8_t on);
typedef void (*SkSetParameterFn)(void* world, uint64_t source, const char* name, float value);

static SkLookupFn g_skLookup;
static uint32_t g_skKeys[SK_MAX];
static volatile LONG g_skCount, g_skHooked;
static SRWLOCK g_skLock = SRWLOCK_INIT;

/* Under g_skLock. */
static int SkHas(uint32_t key)
{
    for (LONG i = 0; i < g_skCount; i++) if (g_skKeys[i] == key) return 1;
    return 0;
}

static int SkKnown(uint32_t key)
{
    AcquireSRWLockShared(&g_skLock);
    const int found = SkHas(key);
    ReleaseSRWLockShared(&g_skLock);
    return found;
}

/* The game's map first; a key it lacks that a mod named is its own event. */
static uint32_t SkLookupDetour(int32_t key)
{
    const uint32_t event = g_skLookup((int32_t)key);
    return event == 0 && key != 0 && SkKnown((uint32_t)key) ? (uint32_t)key : event;
}

/* The lookup as reviewed (build 25480438): its saves and the map size's load (RIP displacements left out). */
static int SkCodeOk(uintptr_t game)
{
    static const uint8_t kHead[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x44, 0x8B, 0x05};
    uint8_t code[sizeof kHead];
    return !HookedCode(game + SK_MAP_LOOKUP, code, sizeof code) && memcmp(code, kHead, sizeof kHead) == 0;
}

/* Adds the events the list lacks; how many it took. */
static uint32_t SkAdd(const uint32_t* events, uint32_t count)
{
    uint32_t added = 0;
    AcquireSRWLockExclusive(&g_skLock);
    for (uint32_t i = 0; i < count && g_skCount < (LONG)SK_MAX; i++)
    {
        if (events[i] == 0 || SkHas(events[i])) continue;
        g_skKeys[g_skCount++] = events[i];
        added++;
    }
    ReleaseSRWLockExclusive(&g_skLock);
    return added;
}

/* HfApi.sound_keys (SDK 69). */
static int ApiSoundKeys(HfMod* mod, const uint32_t* events, uint32_t count)
{
    if (mod == NULL || (events == NULL && count != 0) || count > SK_MAX) return 1;
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    if (game == 0 || !SkCodeOk(game)) { ApiLog(mod, "sound_keys refused: the game's sound key lookup is not the reviewed code"); return 1; }
    const uint32_t added = SkAdd(events, count);
    if (added < count) ApiLog(mod, "sound_keys: %u of %u events taken (%d of %u in all)", added, count, (int)g_skCount, SK_MAX);
    if (InterlockedCompareExchange(&g_skHooked, 1, 0) == 0 &&
        LoaderHook("sound keys: mods' own events", game + SK_MAP_LOOKUP, (void*)SkLookupDetour, (void**)&g_skLookup))
    {
        InterlockedExchange(&g_skHooked, 0);
        ApiLog(mod, "sound_keys: the game's sound key lookup could not be hooked");
        return 1;
    }
    ApiLog(mod, "sound_keys: %u events pass the game's sound key map", added);
    return 0;
}

/* The engine source's code as reviewed (build 25480438); noted once when not. */
static int SkSourceCodeOk(uintptr_t game)
{
    static const uint8_t kHead[] = {0x48, 0x89, 0x5C, 0x24};
    static const uint8_t kMid[] = {0x41, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x3B, 0x15};
    static int s_ok = -1;
    uint8_t code[28];
    if (s_ok >= 0) return s_ok;
    s_ok = !HookedCode(game + SK_ENGINE_SOURCE, code, sizeof code) && memcmp(code, kHead, sizeof kHead) == 0 &&
        memcmp(code + 20, kMid, sizeof kMid) == 0;
    if (!s_ok) Note("sound keys: the engine source code (0x6FEA30) is not the reviewed code; no engine parameters");
    return s_ok;
}

/* A Wwise game parameter on the vehicle's engine source: 1 set, 0 not (not a vehicle, engine node missing, the game not
 * loaded, or its code not the reviewed code). Game thread. */
static int SkParameter(uint32_t entity, const char* name, float value)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t api = 0, context = 0, world = 0, setFn = 0, vehicles = 0;
    uint64_t invalid = 0;
    if (game == 0 || !SkSourceCodeOk(game) || SafeRead(game + 0x3326318u, &api, 8) || api == 0 || SafeRead(api, &invalid, 8) ||
        SafeRead(game + 0x3326340u, &context, 8) || context == 0 || SafeRead(context + 0x10F8u, &world, 8) || world == 0 ||
        SafeRead(api + SK_API_SET_PARAMETER, &setFn, 8) || setFn == 0 || SafeRead(game + SK_VEHICLES, &vehicles, 8) || vehicles == 0)
        return 0;
    const uint64_t source = ((SkEngineSourceFn)(game + SK_ENGINE_SOURCE))(vehicles, entity);
    if (source == invalid) return 0;
    ((SkSetParameterFn)setFn)((void*)world, source, name, value);
    return 1;
}

/* A mover's own two, on every machine. */
static void SkEngineParameters(uint32_t entity, float power, float speed)
{
    if (SkParameter(entity, "hf_engine_power", power)) SkParameter(entity, "hf_engine_speed", speed);
}

/* SDK 124, set_engine_parameter. 0 done, 1 refused. Not logged when the entity has no engine source: a mod calls it each
 * update, and a craft being removed has none. */
static int ApiSetEngineParameter(HfMod* mod, uint32_t entity, const char* name, float value)
{
    if (!WcGameThread(mod, "set_engine_parameter")) return 1;
    if (name == NULL || name[0] == 0 || !(value > -3.0e38f && value < 3.0e38f)) { ApiLog(mod, "set_engine_parameter: refused: it needs a name and a number"); return 1; }
    return !SkParameter(entity, name, value);
}

/* The vehicle's runtime record, found as 0x6FE480 finds it (open addressing: key, index); 0 when it has none. */
static uintptr_t SkRuntime(uintptr_t vehicles, uint32_t entity)
{
    uint32_t cap = 0, empty = 0, mul = 0;
    uintptr_t table = 0, base = 0;
    if (SafeRead(vehicles + 0x40, &cap, 4) || SafeRead(vehicles + 0x44, &empty, 4) || SafeRead(vehicles + 0x48, &mul, 4) ||
        SafeRead(vehicles + 0x38, &table, 8) || SafeRead(vehicles + 0x68, &base, 8) || cap == 0 || (cap & (cap - 1)) || table == 0 || base == 0)
        return 0;
    for (uint32_t i = 0; i < cap; i++)
    {
        uint32_t slot[2];
        if (SafeRead(table + 8ull * ((mul * entity + i) & (cap - 1)), slot, 8) || slot[0] == empty) return 0;
        if (slot[0] == entity) return base + (uintptr_t)SK_RUNTIME_SIZE * slot[1];
    }
    return 0;
}

/* The engine as reviewed (build 25480438): its saves, and its compare of the on byte. */
static int SkEngineCodeOk(uintptr_t game)
{
    static const uint8_t kHead[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x20, 0x44, 0x88, 0x44, 0x24, 0x18};
    static const uint8_t kOn[] = {0x45, 0x38, 0x85, 0x18, 0x0D, 0x00, 0x00};
    uint8_t head[sizeof kHead], on[sizeof kOn];
    return !HookedCode(game + SK_ENGINE_SET, head, sizeof head) && memcmp(head, kHead, sizeof kHead) == 0 &&
        !SafeRead(game + 0x6FE548u, on, sizeof on) && memcmp(on, kOn, sizeof kOn) == 0;
}

/* Its engine runs or is starting: 0x6FE480 on posts the start key and sets only +0xC14 (the settings' start delay +0x880);
 * vehicle_update (0x6FEF80) counts it down and sets +0xD18 when it runs out. Starting counts as on: read as off, a caller
 * would turn it on again every frame, posting the start key (its looping layers) each time and restarting the delay, so
 * +0xD18 never came (Eagle, 6 Dec: rotor audio glitching, lag, then no sound at all in the game). */
static int SkEngineOn(uintptr_t rec)
{
    uint8_t on = 0;
    float starting = 0;
    if (SafeRead(rec + SK_RUNTIME_ON, &on, 1) || SafeRead(rec + SK_RUNTIME_STARTING, &starting, 4)) return -1;
    return on != 0 || starting > 0.0f;
}

/* The game's engine of a vehicle: want 0 or 1 turns it so (the game posts its start or stop key on its engine source),
 * -1 only reads it. Its state after (starting is on), or -1 when it isn't a vehicle or the code isn't the reviewed code.
 * Game thread. */
static int SkEngine(uint32_t entity, int want)
{
    static int s_ok = -1;
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t vehicles = 0, rec;
    int on;
    if (game == 0) return -1;
    if (s_ok < 0 && !(s_ok = SkEngineCodeOk(game))) Note("sound keys: the engine code (0x6FE480) is not the reviewed code; HellForge doesn't start engines");
    if (!s_ok || SafeRead(game + SK_VEHICLES, &vehicles, 8) || vehicles == 0 || (rec = SkRuntime(vehicles, entity)) == 0 ||
        (on = SkEngineOn(rec)) < 0)
        return -1;
    if (want < 0 || (want != 0) == on) return on;
    ((SkEngineSetFn)(game + SK_ENGINE_SET))(vehicles, entity, (uint8_t)(want != 0));
    return SkEngineOn(rec);
}
