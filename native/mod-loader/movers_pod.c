/* The support hellpod a mover came in stays in the ground with its top open once the mover has gone: a hole a Helldiver
 * cannot walk over. The unit is still linked under the pod, so once it is MV_POD_LEFT_M from where it started the game's
 * own detach unlinks it (game.dll+0x813250, as a Pelican lets go of a vehicle) and, MV_POD_WAIT_S later, the host removes
 * the pod. The engine only queues that unlink: until it is applied the root is still written in the pod's frame. A place
 * written as a world one too early lands hundreds of metres away. Included by movers.c after movers_land.c. */

#define MV_POD_HELLPOD 0x73F8498BFFDCF415ull /* the support hellpod */
#define MV_POD_DETACH_RVA 0x813250u
#define MV_POD_DETACH_CODE "40 53 41 56 48 81 EC F8 00 00 00"
#define MV_POD_LEFT_M 1.5f   /* this far from where it started, it has stepped off */
#define MV_POD_WAIT_S 3.0f   /* the host then waits: the other machines unlink their copies first */
#define MV_POD_UNLINK_S 5.0f /* an unlink of ours not applied by then is given up, and the pod stays */

enum { MV_POD_ON, MV_POD_WATCH, MV_POD_UNLINKING, MV_POD_TO_GO, MV_POD_DONE };

static int ApiEntityRemove(HfMod* mod, uint32_t entity); /* supply_rack.c */

/* The parent unit the game has the entity linked under (AttachableManager: map +0x18, records of 0xAC bytes at +0x38), or 0. */
static uint32_t MvPodLinked(uintptr_t manager, uint32_t entity)
{
    uint32_t index = 0, parent = 0;
    uintptr_t records = 0;
    if (!GameMapFind(manager + 0x18, entity, 8, 4, &index) || SafeRead(manager + 0x38, &records, 8) || !records ||
        SafeRead(records + (uintptr_t)index * 0xAC, &parent, 4)) return 0;
    return parent;
}

/* The support hellpod that has the entity as its cargo (the records MvCargoOf reads), or 0. */
static uint32_t MvPodOf(uint32_t entity)
{
    const uintptr_t global = ApiGlobal(&g_mvMod, "TransportManager");
    uintptr_t manager = 0, records = 0, owners = 0, owner = 0;
    uint32_t count = 0, cargo = 0, pod = 0;
    uint64_t resource = 0;
    if (!global || SafeRead(global, &manager, 8) || !manager || SafeRead(manager + 8, &count, 4) || SafeRead(manager + 0x40, &records, 8) ||
        !records || SafeRead(manager + 0x38, &owners, 8) || !owners) return 0;
    for (uint32_t i = 0; i < count && i < 1024; i++)
    {
        if (SafeRead(records + (uintptr_t)i * 0x40 + 8, &cargo, 4)) return 0;
        if (cargo != entity || SafeRead(owners + (uintptr_t)i * 8, &owner, 8) || !owner || SafeRead(owner, &resource, 8) ||
            resource != MV_POD_HELLPOD || SafeRead(owner + 8, &pod, 4)) continue;
        return pod;
    }
    return 0;
}

/* The queued unlink is applied once the root's place in its parent is its place in the world. */
static int MvPodUnlinked(uint32_t unit)
{
    float w[16], l[16];
    if (!ApiJointPose(&g_mvMod, unit, 0, HF_POSE_WORLD, w) || !ApiJointPose(&g_mvMod, unit, 0, HF_POSE_LOCAL, l)) return 0;
    const HfJointPose* L = (const HfJointPose*)(const void*)l;
    for (int i = 0; i < 3; i++) if (fabsf(L->position[i] - w[12 + i]) > 0.05f) return 0;
    return 1;
}

/* The mover has stepped off: unlinks it where a support hellpod holds it. */
static void MvPodStepOff(MvUnit* m, const MvDef* def)
{
    typedef void (*Detach)(uintptr_t attachables, uint32_t entity, char keep, void* at);
    const uintptr_t global = ApiGlobal(&g_mvMod, "AttachableManager"), game = ApiModuleBase("game.dll", NULL);
    uintptr_t attachables = 0;
    m->podState = MV_POD_DONE;
    if (!global || !game || SafeRead(global, &attachables, 8) || !attachables || !MvPodLinked(attachables, m->entity)) return;
    m->pod = MvPodOf(m->entity);
    m->podWait = 0;
    if (!m->pod) { m->podState = MV_POD_WATCH; return; } /* something else holds it, or another machine's pod: only watched */
    if (!ApiCodeMatches(game + MV_POD_DETACH_RVA, MV_POD_DETACH_CODE))
    {
        ApiLog(def->mod, "mover: unit %u: the game's detach differs: its hellpod stays", m->entity);
        return;
    }
    ((Detach)(game + MV_POD_DETACH_RVA))(attachables, m->entity, 0, NULL);
    if (MvPodLinked(attachables, m->entity)) { ApiLog(def->mod, "mover: unit %u did not unlink: its hellpod stays", m->entity); return; }
    m->podState = MV_POD_UNLINKING;
}

/* Waiting for the unit to be free of its pod. */
static void MvPodAwaitUnlink(MvUnit* m, const MvDef* def, float dt)
{
    if (MvPodUnlinked(m->unit))
    {
        /* its parent is the world from now on */
        memset(m->par, 0, sizeof m->par);
        m->par[0][0] = m->par[1][1] = m->par[2][2] = 1.0f;
        m->parYaw = 0;
        m->podState = m->pod ? MV_POD_TO_GO : MV_POD_DONE;
        m->podWait = 0;
    }
    else if (m->podState == MV_POD_UNLINKING && (m->podWait += dt) >= MV_POD_UNLINK_S)
    {
        ApiLog(def->mod, "mover: unit %u is still linked: its hellpod stays", m->entity);
        m->podState = MV_POD_DONE;
    }
}

/* The other machines have had their time: the host takes the pod away. */
static void MvPodRemove(MvUnit* m, const MvDef* def, float dt)
{
    if ((m->podWait += dt) < MV_POD_WAIT_S) return;
    AcquireSRWLockShared(&g_sessionLock);
    const uint32_t role = g_session.role;
    ReleaseSRWLockShared(&g_sessionLock);
    m->podState = MV_POD_DONE;
    if (role != HF_SESSION_JOINER && EvpAlive(m->pod) && ApiEntityRemove(def->mod, m->pod) == 0)
        ApiLog(def->mod, "mover: unit %u has left its hellpod %u: removed", m->entity, m->pod);
}

/* Every update of a started mover, before its root is written. */
static void MvPodLeave(MvUnit* m, const MvDef* def, float dt)
{
    if (!m->started) return;
    if (m->podState == MV_POD_WATCH || m->podState == MV_POD_UNLINKING) MvPodAwaitUnlink(m, def, dt);
    else if (m->podState == MV_POD_TO_GO) MvPodRemove(m, def, dt);
    else if (m->podState == MV_POD_ON)
    {
        const float d[3] = {m->pos[0] - m->start[0], m->pos[1] - m->start[1], m->pos[2] - m->start[2]};
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] >= MV_POD_LEFT_M * MV_POD_LEFT_M) MvPodStepOff(m, def);
    }
}
