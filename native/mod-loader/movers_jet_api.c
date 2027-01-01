/* One mover unit's own shares and a plane's nozzles and nose: mover_thrust (SDK 85), and SDK 86's mover_speed,
 * mover_hover_thrust, mover_nozzles, mover_nose. add_mover's def stays the same for every craft of the kind.
 * Included by movers.c. */

/* The unit when `modes` (a bit per HF_MOVE_ mode) has its mover's mode, else NULL, logged. Under g_mvLock. */
static MvUnit* JtUnit(HfMod* mod, const char* call, uint32_t entity, uint32_t modes)
{
    MvUnit* m = MvUnitOf(entity);
    if (m != NULL && (modes >> g_mvDefs[m->def - 1].def.mode & 1u)) return m;
    ApiLog(mod, "%s(%u): refused: not a unit here of a mover it is for", call, entity);
    return NULL;
}

static int JtShare(HfMod* mod, const char* call, uint32_t entity, float share, uint32_t modes, size_t at)
{
    if (!WcGameThread(mod, call) || g_mvPushThread == GetCurrentThreadId()) return 1;
    if (!(share >= 0 && share <= 1)) { ApiLog(mod, "%s(%u): refused: share 0 .. 1", call, entity); return 1; }
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = JtUnit(mod, call, entity, modes);
    if (m != NULL) *(float*)(void*)((char*)m + at) = 1.0f - share;
    ReleaseSRWLockExclusive(&g_mvLock);
    return m == NULL;
}

#define JT_BIT(mode) (1u << (mode))

static int ApiMoverThrust(HfMod* mod, uint32_t entity, float share)
{
    return JtShare(mod, "mover_thrust", entity, share, JT_BIT(HF_MOVE_HELI) | JT_BIT(HF_MOVE_PLANE) | JT_BIT(HF_MOVE_HOVER) | JT_BIT(HF_MOVE_BOAT), offsetof(MvUnit, flThrustCut));
}

static int ApiMoverSpeed(HfMod* mod, uint32_t entity, float share)
{
    return JtShare(mod, "mover_speed", entity, share, ~JT_BIT(HF_MOVE_GAME), offsetof(MvUnit, jet.speedCut));
}

static int ApiMoverHoverThrust(HfMod* mod, uint32_t entity, float share)
{
    return JtShare(mod, "mover_hover_thrust", entity, share, JT_BIT(HF_MOVE_PLANE), offsetof(MvUnit, jet.hoverCut));
}

/* The nozzle angle asked goes to every machine: whichever moves the jet turns them, the others show them (JtCopy). */
#define JT_CHANNEL "@hellforge.jets"
#define JT_INBOX 16u
typedef struct JtAsk { uint32_t version, network; float degrees; uint32_t launched; } JtAsk; /* launched: its sled is used up */
typedef struct JtInbox { uint64_t from; JtAsk ask; } JtInbox;
static JtInbox g_jtInbox[JT_INBOX];
static uint32_t g_jtInboxCount;
static SRWLOCK g_jtInboxLock = SRWLOCK_INIT;

static void JtSend(uint32_t entity, float degrees, uint32_t launched)
{
    uint32_t unit = 0, network = WC_NO_NETWORK;
    if (!WcEntity(entity, &unit, &network) || network == WC_NO_NETWORK) return;
    const JtAsk ask = {1, network, degrees, launched};
    char hex[sizeof ask * 2 + 1], line[64 + sizeof hex];
    ChannelHex((const uint8_t*)&ask, sizeof ask, hex);
    snprintf(line, sizeof line, "send\t%s\tall\t%s", JT_CHANNEL, hex);
    LiveQueue(line);
}

/* The live pipe's thread: kept for the next update. */
static void JtReceive(uint64_t from, const uint8_t* data, uint32_t bytes)
{
    JtAsk ask;
    if (bytes != sizeof ask) return;
    memcpy(&ask, data, sizeof ask);
    if (ask.version != 1 || !AiIn(ask.degrees, 0, 120)) return;
    AcquireSRWLockExclusive(&g_jtInboxLock);
    if (g_jtInboxCount < JT_INBOX) g_jtInbox[g_jtInboxCount++] = (JtInbox){from, ask};
    ReleaseSRWLockExclusive(&g_jtInboxLock);
}

/* MvTick, g_mvLock held. */
static void JtTake(void)
{
    AcquireSRWLockExclusive(&g_jtInboxLock);
    for (uint32_t i = 0; i < g_jtInboxCount; i++)
    {
        const JtAsk* ask = &g_jtInbox[i].ask;
        MvUnit* m = MvUnitOf(ApiEntityOfNetwork(NULL, ask->network));
        if (m == NULL) continue;
        /* its pilot's machine, or the one that moves it */
        if (!PeerSeated(g_jtInbox[i].from, m->entity) && !PeerOwns(g_jtInbox[i].from, m->entity)) { PeerRefused("jets", g_jtInbox[i].from, m->entity); continue; }
        if (ask->launched) { if (!m->jet.launch) m->jet.launch = HF_LAUNCH_DONE; } /* whoever moves it next doesn't put it back */
        else if (JtVtol(&g_mvDefs[m->def - 1].def)) { m->jet.want = m->jet.told = ask->degrees; m->jet.asked = 1; }
    }
    g_jtInboxCount = 0;
    ReleaseSRWLockExclusive(&g_jtInboxLock);
}

/* Another machine's jet: its nozzles swing here as asked, so mover_state shows them. */
static void JtCopy(MvUnit* m, const MvConf* d, float dt)
{
    /* a pilot who leaves may hand it to this machine: it then coasts on from the path it had, not from none */
    if (d->mode == HF_MOVE_PLANE)
    {
        const float V2 = m->speed * m->speed + m->vz * m->vz;
        m->jet.trim = V2 > 1.0f ? (1.0f - d->hover.carried) * fabsf(m->speed) / sqrtf(V2) / V2 : 0;
        m->jet.steer = 0;
    }
    if (!JtVtol(d)) return;
    if (!m->jet.ready) JtReady(m, d);
    m->jet.nozzle = MvToward(m->jet.nozzle, m->jet.want, d->vtol.nozzle_rate * dt);
}

#define JT_TELL_MS 1000u

static int ApiMoverNozzles(HfMod* mod, uint32_t entity, float degrees)
{
    if (!WcGameThread(mod, "mover_nozzles") || g_mvPushThread == GetCurrentThreadId() || !isfinite(degrees)) return 1;
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = JtUnit(mod, "mover_nozzles", entity, JT_BIT(HF_MOVE_PLANE));
    const MvConf* d = m != NULL ? &g_mvDefs[m->def - 1].def : NULL;
    const int jet = d != NULL && JtVtol(d);
    int send = 0;
    if (jet)
    {
        degrees = MvClamp(degrees, 0, d->vtol.nozzle_max);
        /* Against the angle last asked: HellForge may have turned `want` down since (nobody aboard). The same angle goes out
         * again after a second: the machine that moves it put its nozzles down while nobody sat in it, and would keep them so. */
        const ULONGLONG now = GetTickCount64();
        send = !m->jet.asked || fabsf(degrees - m->jet.told) > 0.05f || now - m->jet.toldAt >= JT_TELL_MS;
        if (send) m->jet.toldAt = now;
        m->jet.want = m->jet.told = degrees; m->jet.asked = 1;
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    if (d != NULL && !jet) ApiLog(mod, "mover_nozzles(%u): refused: its plane.vtol has no thrust", entity);
    if (send) JtSend(entity, degrees, 0);
    return !jet;
}

static int ApiMoverNose(HfMod* mod, uint32_t entity, const HfMoverNose* in)
{
    if (!WcGameThread(mod, "mover_nose") || g_mvPushThread == GetCurrentThreadId()) return 1;
    if (in == NULL || in->size < sizeof *in || !AiIn(in->pitch, -60, 60) || !AiIn(in->yaw, -60, 60) || !AiIn(in->time, 0, 5) || !AiIn(in->brake, 0, 100))
    { ApiLog(mod, "mover_nose(%u): refused: size, pitch and yaw -60 .. 60, time 0 .. 5, brake 0 .. 100", entity); return 1; }
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = JtUnit(mod, "mover_nose", entity, JT_BIT(HF_MOVE_PLANE));
    if (m != NULL && MvElsewhere(m)) m = NULL; /* not logged: every machine may ask */
    if (m != NULL)
    {
        m->jet.noseAsk[0] = in->pitch * MV_DEG; m->jet.noseAsk[1] = in->yaw * MV_DEG;
        m->jet.noseLeft = in->time; m->jet.noseBrake = in->brake;
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    return m == NULL;
}
