/* SDK 79: walkers on AI bodies, and a walker's turn held to its stance. Included by movers.c after movers_sync.c.
 * MoveObject (0x59FED0) moves every simulated AI body from its source row (MotionManager +0x48D8, networked) by what
 * its brain and root motion ask, writes it back through 0x5A2530 and sets the velocity (+0x48D0 row +0x0C) that the
 * locomotion job reads for the walk animation. A mover that only wrote the root would be put back each frame, with
 * still legs, so on the machine that moves it MoveObject is skipped and the mover's position and velocity go in its
 * place through the game's own write: the others get it as any AI body's. Trace: game-code/MOVER-MOTION-TRACE.md. */

#define MM_MOTION SDK_GLOBAL_MotionManager

typedef struct MmSlot { volatile LONG seq; uint32_t entity; float pos[3], vel[3]; } MmSlot;
typedef struct MmState { uint32_t entity; int state; float last[3]; } MmState; /* state 0 unread, 1 owned, -1 not */

static void (*g_mmSet)(void* motion, uint32_t index, const float* position);
static MmSlot g_mmSlots[MV_UNITS];
static MmState g_mmState[MV_UNITS];
static volatile LONG g_mmOwned;

/* A walker's legs, for movers.c. */
static void LgFeel(MvUnit* m, float dt); /* movers_legs.c (SDK 101) */
static int LgBar(MvUnit* m, const MvDef* def, const float w[16], float dt); /* movers_legs_way.c */
static void LgFall(const MvUnit* m, float dt); /* and SDK 103 */
static void LgUnride(MvUnit* m, float dt); /* movers_legs_ride.c */
static void LgPushBody(MvUnit* m, const MvDef* def, const float w[16], const float v[3], float mass, float dt, float j[3]);
typedef struct StBody { const float *w, *v, *om; float mass, dt; } StBody; /* a body this update: its root's pose, its speeds */
static void StCarry(MvUnit* m, const MvDef* def, const StBody* b, int carry); /* movers_struts.c */
static void LgTurnBody(const MvUnit* m, const MvConf* c, const float w[16], const float om[3], float mass, float dt, float t[3]);

static uint8_t* MmRow(void* motion, uint32_t at, uint32_t stride, uint32_t index)
{
    return *(uint8_t**)((uint8_t*)motion + at) + (uintptr_t)index * stride;
}

/* On the motion jobs, from MoveObject's detour: 1 when the object is a mover's and its frame was written here. */
static int MmOwns(void* motion, uint32_t index, float dt)
{
    (void)dt;
    if (g_mmOwned == 0) return 0;
    const uint8_t* object = (*(const uint8_t***)((uint8_t*)motion + 0x48B8))[index];
    const uint32_t entity = object != NULL ? *(const uint32_t*)(object + 8) : 0;
    for (int i = 0; entity && i < MV_UNITS; i++)
    {
        MmSlot* s = &g_mmSlots[i];
        if (s->entity != entity) continue;
        float pos[3], vel[3];
        LONG before, after;
        do { before = s->seq; memcpy(pos, s->pos, 12); memcpy(vel, s->vel, 12); MemoryBarrier(); after = s->seq; } while (before != after || (before & 1));
        if (s->entity != entity) return 0;
        g_mmSet(motion, index, pos);                                   /* source row and its network mark */
        uint8_t* row = MmRow(motion, 0x48D0, 0xA4, index);
        memcpy(row, pos, 12);
        memcpy(row + 0x0C, vel, 12);                                   /* what the locomotion job reads */
        memcpy(MmRow(motion, 0x48C8, 0x84, index), vel, 12);           /* its physics velocity, when the game takes over */
        memset(MmRow(motion, 0x48C0, 0x1C, index) + 0x10, 0, 12);     /* pushes MoveObject would have used up */
        return 1;
    }
    return 0;
}

/* Whether this unit has a motion row the mover can own here; why not, logged once. */
static int MmFind(const MvUnit* m, const MvDef* def)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t motion, descriptors, descriptor, records;
    uint32_t index;
    if (!game || !EvpPtr(game + MM_MOTION, &motion) || !EvpHash(motion + 0x48A0, m->entity, 8, 4, &index)) return 0;
    if (index >= EvpU32(motion + 0x4880, 0) || !EvpPtr(motion + 0x48B8, &descriptors) ||
        !EvpPtr(descriptors + (uintptr_t)index * 8, &descriptor) || EvpU32(descriptor + 8, 0) != m->entity || !EvpPtr(motion + 0x48C8, &records))
        return 0;
    const char* why = EvpU32(records + (uintptr_t)index * 0x84 + 0x3C, 0) != 0xFFFFFFFFu ? "it rides a parent"
        : g_sbWallState != 1 ? "the game's motion code is not the reviewed one"
        : (g_mmSet = (void (*)(void*, uint32_t, const float*))FnMappedFor(def->mod, SDK_FN_MotionSetPosition, "mover")) == NULL ? "its position write is not the reviewed one" : NULL;
    if (why == NULL) g_sbMoveOwner = MmOwns;
    if (why == NULL)
        ApiLog(def->mod, "mover: unit %u is an AI body: HellForge moves it in the game's place (its brain moves it no more; its velocity drives its walk)", m->entity);
    else ApiLog(def->mod, "mover: unit %u has the game's motion, and %s: the game may still move it", m->entity, why);
    return why == NULL;
}

static void MmWrite(MmSlot* s, uint32_t entity, const float pos[3], const float vel[3])
{
    InterlockedIncrement(&s->seq);
    s->entity = entity;
    if (pos) { memcpy(s->pos, pos, 12); memcpy(s->vel, vel, 12); }
    InterlockedIncrement(&s->seq);
}

/* Whether the mover owns this unit's motion here: once it moves it, asked the first time. */
static int MmOwned(const MvUnit* m, MmState* st)
{
    const MvDef* def = m->entity && m->def ? MvDefOf(m) : NULL;
    if (st->entity != m->entity) { st->entity = m->entity; st->state = 0; }
    if (def == NULL || !m->started || !m->written || m->remote || MvPhysical(def->def.mode)) { st->state = 0; return 0; } /* asked again, from where it then is */
    if (st->state == 0) { st->state = MmFind(m, def) ? 1 : -1; memcpy(st->last, m->put, 12); }
    return st->state == 1;
}

/* After each unit's update (under g_mvLock): its position and velocity for the motion jobs, or its slot freed. */
static void MmPublish(MvUnit* m, int i, float dt)
{
    MmState* st = &g_mmState[i];
    MmSlot* s = &g_mmSlots[i];
    if (!MmOwned(m, st))
    {
        if (s->entity) { MmWrite(s, 0, NULL, NULL); InterlockedDecrement(&g_mmOwned); }
        return;
    }
    float vel[3];
    for (int k = 0; k < 3; k++) vel[k] = dt > 1e-4f ? (m->put[k] - st->last[k]) / dt : 0.0f;
    memcpy(st->last, m->put, 12);
    if (!s->entity) InterlockedIncrement(&g_mmOwned);
    MmWrite(s, m->entity, m->put, vel);
}

/* HfMoverDef.walk.lateral: speed x turn rate held to it. Too fast for the turn asked, it slows at its brake; meanwhile
 * it turns only as tight as its speed allows. */
static void MvLateral(MvUnit* m, const MvConf* d, float dt)
{
    const float a = d->walk_lateral;
    if (a <= 0) return;
    const float w = fabsf(m->turning), v = fabsf(m->speed);
    if (w > 1e-3f && v > a / w)
    {
        const float slower = fmaxf(a / w, v - (d->brake > 0 ? d->brake : d->acceleration) * dt);
        m->speed = m->speed < 0 ? -slower : slower;
    }
    const float cap = fabsf(m->speed) > 1e-3f ? a / fabsf(m->speed) : w;
    m->turning = MvClamp(m->turning, -cap, cap);
}
