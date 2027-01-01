/* Units of an ai_obey rule this machine does not simulate (included by ai_orders.c). When the host leaves, the game
 * hands its units to another machine with no new spawn, so that machine's HellForge adopts them here: each second it
 * asks who simulates each unit it watches, and takes the ones that became its own, with the last wheel order it heard
 * for them. A unit it walks that another machine takes over is let go and watched again. */

#define AI_WATCH 64
#define AI_ADOPT_S 1.0

typedef struct AiWatch { uint32_t entity, order, speaker; uint64_t resource, peer, caller; float point[3]; } AiWatch; /* caller: HF_OWNER_CALLER's */
static AiWatch g_aiWatch[AI_WATCH];
static SRWLOCK g_aiWatchLock = SRWLOCK_INIT; /* after g_aiLock when both are held */
static double g_aiAdoptStep;

/* A unit to watch: another machine simulates it. order, speaker, peer: its last order, if known. */
static void AiWatchAdd(uint32_t entity, uint64_t resource, uint32_t order, uint32_t speaker, uint64_t peer)
{
    AcquireSRWLockExclusive(&g_aiWatchLock);
    AiWatch* free = NULL;
    for (int i = 0; i < AI_WATCH && free == NULL; i++)
        if (g_aiWatch[i].entity == entity || !g_aiWatch[i].entity) free = &g_aiWatch[i];
    if (free != NULL) *free = (AiWatch){entity, order, speaker, resource, peer, 0, {0}};
    ReleaseSRWLockExclusive(&g_aiWatchLock);
}

/* The unit of a rule this machine lets go: watched with what its next machine cannot know. */
static void AiWatchKeep(const AiUnit* u)
{
    AiWatchAdd(u->entity, g_aiRules[u->rule - 1].def.entity, u->order, u->target, u->peer);
    AcquireSRWLockExclusive(&g_aiWatchLock);
    for (int i = 0; i < AI_WATCH; i++)
        if (g_aiWatch[i].entity == u->entity) { g_aiWatch[i].caller = AcCaller(u->entity); memcpy(g_aiWatch[i].point, u->point, 12); break; }
    ReleaseSRWLockExclusive(&g_aiWatchLock);
}

/* An order heard on this machine (under g_aiLock): kept for each watched unit of a rule whose range it reaches. */
static void AiWatchHeard(uint32_t order, uint32_t speaker, uint64_t peer, const float from[3])
{
    float pos[3];
    AcquireSRWLockExclusive(&g_aiWatchLock);
    for (int i = 0; i < AI_WATCH; i++)
    {
        AiWatch* w = &g_aiWatch[i];
        LONG r = 0;
        while (r < g_aiRuleCount && g_aiRules[r].def.entity != w->resource) r++;
        if (!w->entity || r == g_aiRuleCount || !AiWhere(w->entity, pos) || AiDist(pos, from) > g_aiRules[r].def.range) continue;
        if (!AcHears(w->resource, w->caller, peer)) continue; /* as AiDeaf: an order its own machine refused */
        w->order = order; w->speaker = speaker; w->peer = peer;
        memcpy(w->point, pos, 12);
    }
    ReleaseSRWLockExclusive(&g_aiWatchLock);
}

/* Its caller, as AcStep takes it on the unit's own machine: the nearest Helldiver a second after it came. */
static uint64_t AiWatchCaller(const AiWatch* w)
{
    float pos[3];
    uint64_t peer = w->caller;
    if (!peer && AiWhere(w->entity, pos)) AiPlayerAvatar(0, &peer, AiNearestPlayer(pos));
    return peer;
}

/* A watched unit that became this machine's: taken as a new spawn's (AiSettled, its start order), then given the last
 * order heard for it. 1 when it is done with (taken, refused or gone), 0 to ask again next time. */
static int AiAdopt(const AiWatch* w)
{
    uint32_t unit = 0;
    if (!EvpAlive(w->entity) || EvpEntityResource(g_aiGame, w->entity, &unit) != w->resource) return 1; /* gone, or its id reused */
    if (ApiIsAuthority(&g_aiMod, w->entity) != 1 || MvPending(w->entity)) return 0;
    AiSettled(w->entity, w->resource);
    AiUnit* u = AiUnitOf(w->entity, 0);
    if (u == NULL) return 1; /* AiSettled logged why */
    AiLog(u, "taken over from the machine that simulated it");
    AcSetCaller(w->entity, w->caller);
    if (w->order == HF_ORDER_FOLLOW && w->speaker) AiSetOrder(u, HF_ORDER_FOLLOW, w->speaker, NULL, "its last order before the hand-over");
    else if (w->order == HF_ORDER_HOLD || w->order == HF_ORDER_GOTO) AiSetOrder(u, w->order, 0, w->point, "its last order before the hand-over");
    if (u->order == HF_ORDER_FOLLOW && w->peer) u->peer = w->peer; /* its player, though that Helldiver is down */
    return 1;
}

/* A unit this machine walks that another machine simulates now: let go (under g_aiLock), its order kept for later. */
static void AiLetGo(AiUnit* u)
{
    AiLog(u, "another machine simulates it now: let go");
    if (u->rule) AiWatchKeep(u);
    AiForget(u);
}

/* Each AI_ADOPT_S, under g_aiLock: the watched units this machine took over, and the walked units it lost. */
static void AiAdoptStep(double dt)
{
    if ((g_aiAdoptStep += dt) < AI_ADOPT_S) return;
    g_aiAdoptStep = 0;
    for (int i = 0; i < AI_UNITS; i++)
        if (g_aiUnits[i].entity && ApiIsAuthority(&g_aiMod, g_aiUnits[i].entity) == 0) AiLetGo(&g_aiUnits[i]);
    AiWatch watched[AI_WATCH];
    AcquireSRWLockShared(&g_aiWatchLock);
    memcpy(watched, g_aiWatch, sizeof watched);
    ReleaseSRWLockShared(&g_aiWatchLock);
    for (int i = 0; i < AI_WATCH; i++)
    {
        if (!watched[i].entity) continue;
        watched[i].caller = AiWatchCaller(&watched[i]);
        const int done = AiAdopt(&watched[i]);
        AcquireSRWLockExclusive(&g_aiWatchLock);
        if (g_aiWatch[i].entity == watched[i].entity) { g_aiWatch[i].caller = watched[i].caller; if (done) g_aiWatch[i].entity = 0; }
        ReleaseSRWLockExclusive(&g_aiWatchLock);
    }
}
