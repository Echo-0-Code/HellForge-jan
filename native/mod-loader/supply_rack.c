/* SDK 72, supply_rack (docs/modding/world.md "Supply racks"): a mod's supply rack gives its own share of a box. The
 * interaction's completion (0x97C2D0) refills weapons through SupplyWeapons (0x9AD3B0) with r8 = the used zone's entity;
 * for a rack of a registered resource HellForge passes that rack's shares as the function's scales. Included at the end
 * of world_calls.c (the entity descriptor lookup). Build 25480438. */

#define SR_RACKS 16
typedef struct SrRack { HfMod* mod; uint64_t resource; float shares[3]; } SrRack;
typedef void (*SrWeaponsFn)(void* inventory, uint32_t diver, uint64_t source, float scale, const float* scales);

static SrRack g_srRacks[SR_RACKS];
static volatile LONG g_srCount;
static SrWeaponsFn g_srNext;
static int g_srHooked; /* 0 not yet, 1 hooked, -1 refused */

/* The rack whose entity is `source`, or NULL. */
static const SrRack* SrRackOf(uint64_t source)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    const uint32_t entity = (uint32_t)source;
    const uint8_t* d = game && entity ? ((const uint8_t* (*)(uint32_t))(game + kBhvFunctions[F_DESCRIPTOR].rva))(entity) : NULL;
    uint64_t resource = 0;
    if (d == NULL || SafeRead((uintptr_t)d, &resource, 8)) return NULL;
    const LONG n = g_srCount;
    for (LONG i = 0; i < n; i++) if (g_srRacks[i].resource == resource) return &g_srRacks[i];
    return NULL;
}

static void SrDetour(void* inventory, uint32_t diver, uint64_t source, float scale, const float* scales)
{
    const SrRack* r = g_srCount > 0 ? SrRackOf(source) : NULL;
    if (r != NULL) { g_srNext(inventory, diver, source, r->shares[0], r->shares); return; }
    g_srNext(inventory, diver, source, scale, scales);
}

/* The rack's place again (a live update's), else that of a mod that was taken out, else a new one. */
static LONG SrPlace(uint64_t resource)
{
    LONG at = g_srCount;
    for (LONG i = 0; i < g_srCount; i++)
    {
        if (g_srRacks[i].resource == resource) return i;
        if (!g_srRacks[i].resource) at = i;
    }
    return at;
}

static const char* SrRefusal(uint64_t resource, const HfSupplyRack* box)
{
    if (box == NULL || box->size < sizeof(HfSupplyRack) || resource == 0) return "an entity resource and an HfSupplyRack with its size";
    return AiIn(box->primary, 0, 4) && AiIn(box->secondary, 0, 4) && AiIn(box->support, 0, 4) ? NULL : "shares 0 .. 4";
}

static int ApiSupplyRack(HfMod* mod, uint64_t resource, const HfSupplyRack* box)
{
    const char* why = SrRefusal(resource, box);
    if (why) { ApiLog(mod, "supply_rack: refused: %s", why); return 1; }
    const LONG at = SrPlace(resource);
    if (at < g_srCount && g_srRacks[at].resource && strcmp(g_srRacks[at].mod->id, mod->id)) { ApiLog(mod, "supply_rack: refused: another mod's rack"); return 1; }
    if (at == g_srCount && (g_fired[HF_EVENT_GAME_LOADED] || g_srCount >= SR_RACKS)) { ApiLog(mod, "supply_rack: refused: call it from hellforge_mod_init (%d racks at most)", SR_RACKS); return 1; }
    /* world_calls.c's mod; before the mods' hooks: SrDetour replaces the scales, which would undo a change of theirs */
    if (g_srHooked == 0) g_srHooked = ApiHookFunction(&g_wcMod, "SupplyWeapons", (void*)SrDetour, (void**)&g_srNext, HOOK_BEFORE_MODS) ? -1 : 1;
    if (g_srHooked < 0) { ApiLog(mod, "supply_rack: refused: SupplyWeapons could not be hooked (see modloader.log)"); return 1; }
    g_srRacks[at] = (SrRack){mod, resource, {box->primary, box->secondary, box->support}};
    if (at == g_srCount) InterlockedIncrement(&g_srCount);
    ApiLog(mod, "supply_rack(%016llx): a box gives %.2f primary, %.2f secondary, %.2f support of a pod box", (unsigned long long)resource,
        (double)box->primary, (double)box->secondary, (double)box->support);
    return 0;
}

/* SDK 75, entity_remove: ends a spawned entity now, as a transport's HF_DEPART_REMOVE does. The game removes it later in
 * the frame (RemoveEntity queues it) and tells the other machines, so only the host may ask. */
static int ApiEntityRemove(HfMod* mod, uint32_t entity)
{
    uint32_t role;
    AcquireSRWLockShared(&g_sessionLock);
    role = g_session.role;
    ReleaseSRWLockShared(&g_sessionLock);
    if (!WcGameThread(mod, "entity_remove")) return 1;
    if (role == HF_SESSION_JOINER) { ApiLog(mod, "entity_remove(%u): refused: only the host removes entities", entity); return 1; }
    if (!g_bhvGame) g_bhvGame = ApiModuleBase("game.dll", NULL);
    void* entities = g_bhvGame ? *(void**)(g_bhvGame + BHV_ENTITIES) : NULL;
    if (entities == NULL || !EvpAlive(entity)) { ApiLog(mod, "entity_remove(%u): refused: no such entity now", entity); return 1; }
    ((BhvRemoveFn)BhvFn(F_REMOVE))(entities, entity);
    return 0;
}

/* A mod taken out live, on the game thread: its racks give what the game's do. */
static void SrForget(const HfMod* mod) { for (LONG i = 0; i < g_srCount; i++) if (g_srRacks[i].mod == mod) g_srRacks[i].resource = 0; }
