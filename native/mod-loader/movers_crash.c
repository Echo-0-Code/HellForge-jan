/* SDK 87: crash damage (add_mover_crash; docs/modding/movers.md "Crash damage") and the fire of a broken HF_ZONE_FIRE.
 * An impact is the speed a body loses within CR_WINDOW_S that HellForge's own pushes (HvPush) don't explain. The unit's
 * own machine finds it and takes the damage, as only that one may change its health. Included by movers.c. */

#define CR_WINDOW_S 0.1f /* a contact lasts several physics steps: what it takes within this is one impact */
#define CR_SAMPLE_S 0.004f /* CR_SAMPLES of these cover the window */
#define CR_QUIET_S 0.5f  /* after an impact, or a body just taken over, before the next one counts */
#define CR_BURN_S 0.5f
#define CR_HITS 32
_Static_assert(CR_SAMPLES * CR_SAMPLE_S > CR_WINDOW_S, "the kept updates cover the window");
#define CR_KIND 7u       /* the damage kind and arguments the game's own kill at 0x883913 passes to ApplyDamage */
#define CR_NOBODY 0x7FFFu
#define CR_DEAD (-1)     /* an amount that kills whatever the health */

typedef struct CrRow { HfMod* mod; HfMoverCrashDef def; } CrRow;
typedef struct CrHit { HfMod* mod; uint32_t entity, explosion; float speed, share, amount, at[3]; } CrHit; /* share < 0: fire, amount */
static CrRow g_crRows[MV_DEFS]; /* under g_mvLock */
static void* g_crRowsNext[MV_DEFS]; /* live_slots.c */
static uint32_t g_crCount;
static CrHit g_crHits[CR_HITS]; /* found under g_mvLock, done after it: damage listeners may call mover_state */
static uint32_t g_crHitCount;

static const CrRow* CrRowOf(uint64_t entity)
{
    for (uint32_t i = 0; i < g_crCount; i++) if (g_crRows[i].def.entity == entity) return ModGone(g_crRows[i].mod) ? NULL : &g_crRows[i];
    return NULL;
}

/* The share of its health an impact at `speed` takes: none up to safe_speed, all of it from wreck_speed on. */
static float CrShare(const HfMoverCrashDef* d, float speed)
{
    const float safe = d->safe_speed * d->safe_speed;
    return MvClamp((speed * speed - safe) / (d->wreck_speed * d->wreck_speed - safe), 0, 1);
}

static void CrQueue(const CrHit* hit) { if (g_crHitCount < CR_HITS) g_crHits[g_crHitCount++] = *hit; }

static void CrBurn(MvUnit* m, float dt)
{
    if (m->znBurn <= 0 || m->remote || ApiIsAuthority(&g_mvMod, m->entity) == 0) { m->znBurnAge = 0; return; }
    if ((m->znBurnAge += dt) < CR_BURN_S) return;
    const CrHit hit = {g_mvDefs[m->def - 1].mod, m->entity, 0, 0, -1, m->znBurn * m->znBurnAge, {m->pos[0], m->pos[1], m->pos[2]}};
    m->znBurnAge = 0;
    CrQueue(&hit);
}

/* Its impact so far (m->crash.hit) is over, or past wreck_speed already. */
static void CrImpact(MvUnit* m, const CrRow* row, const float w[16])
{
    MvCrash* c = &m->crash;
    const float speed = sqrtf(c->hit[0] * c->hit[0] + c->hit[1] * c->hit[1] + c->hit[2] * c->hit[2]);
    if (speed < row->def.wreck_speed && c->window > 0) return;
    const CrHit hit = {row->mod, m->entity, row->def.explosion, speed, CrShare(&row->def, speed), 0, {w[12], w[13], w[14]}};
    if (hit.share > 0) CrQueue(&hit);
    memset(c->hit, 0, sizeof c->hit);
    c->window = 0;
    c->quiet = CR_QUIET_S;
}

/* Adds what an update left unexplained, updates shorter than CR_SAMPLE_S together. */
static void CrKeep(MvCrash* c, const float left[3], float dt)
{
    if (c->kept[c->at].dt >= CR_SAMPLE_S) { c->at = (c->at + 1) % CR_SAMPLES; memset(&c->kept[c->at], 0, sizeof c->kept[0]); }
    c->kept[c->at].dt += dt;
    for (int k = 0; k < 3; k++) c->kept[c->at].v[k] += left[k];
}

/* The unexplained change over the last CR_WINDOW_S, the oldest update by its part: the same at every frame rate. */
static void CrLost(const MvCrash* c, float sum[3])
{
    float room = CR_WINDOW_S;
    memset(sum, 0, 3 * sizeof *sum);
    for (uint32_t i = 0; i < CR_SAMPLES && room > 0; i++)
    {
        const MvCrashKept* at = &c->kept[(c->at + CR_SAMPLES - i) % CR_SAMPLES];
        if (at->dt <= 0) return;
        const float part = MvClamp(room / at->dt, 0, 1);
        for (int k = 0; k < 3; k++) sum[k] += part * at->v[k];
        room -= at->dt;
    }
}

static float CrDot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/* Keeps this update's change of velocity that no push explains, and finds an impact: its hit is the most speed lost
 * within one CR_WINDOW_S. The engine applies an impulse one update later, so the sum is off by one push at most.
 * 1 while an impact is being summed. */
static int CrSum(MvCrash* c, float mass, float safe, const float v[3], float dt)
{
    float left[3], sum[3], before[3];
    for (int k = 0; k < 3; k++)
    {
        left[k] = v[k] - c->v[k] - (mass > 0 ? c->push[k] / mass : 0);
        c->v[k] = v[k];
    }
    CrKeep(c, left, dt);
    CrLost(c, sum);
    if (c->quiet > 0) { c->quiet -= dt; return 0; }
    const float all = CrDot(sum, sum);
    if (c->window > 0)
    {
        if (all > CrDot(c->hit, c->hit)) memcpy(c->hit, sum, sizeof sum);
        c->window -= dt;
        return 1;
    }
    for (int k = 0; k < 3; k++) before[k] = v[k] - sum[k];
    if (CrDot(sum, before) >= 0 || all <= safe * safe) return 0; /* shoved along, or a soft one */
    memcpy(c->hit, sum, sizeof sum);
    c->window = CR_WINDOW_S;
    return 1;
}

static void CrFeel(MvUnit* m, const CrRow* row, float dt)
{
    float v[3], om[3], w[16];
    g_hvVelocity(m->body, v, om);
    if (CrSum(&m->crash, g_mvDefs[m->def - 1].def.hover.mass, row->def.safe_speed, v, dt) && ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w)) CrImpact(m, row, w);
}

/* Its physics body: wheels never needed one before; a walker or driver whose root HellForge writes has none. */
static int CrBody(MvUnit* m, const CrRow* row)
{
    const int wheels = MvModeOf(g_mvDefs[m->def - 1].def.mode)->body == MV_BODY_WHEELS;
    if (wheels && HvReady() && (!m->body || !g_hvResolves(m->body) || g_hvUnit(m->body) != m->unit)) m->body = HvChassis(m);
    if (!m->body && !m->crash.told++) ApiLog(row->mod, "add_mover_crash: unit %u has no physics body to read its impacts from: none count", m->entity);
    return m->body != 0;
}

/* After its own update, g_mvLock held. */
static void CrTick(MvUnit* m, float dt)
{
    CrBurn(m, dt);
    const CrRow* row = g_crCount ? CrRowOf(g_mvDefs[m->def - 1].def.entity) : NULL;
    if (m->driver != HF_DRIVER_NONE && m->driver != HF_DRIVER_ARRIVE) m->crash.armed = 1; /* its delivery may be rough: nothing counts before that */
    if (row != NULL && !MvElsewhere(m) && m->crash.armed && m->status != HF_MOVER_WAITING && CrBody(m, row)) CrFeel(m, row, dt);
    else { m->crash.quiet = CR_QUIET_S; m->crash.window = 0; }
    memset(m->crash.push, 0, sizeof m->crash.push);
}

typedef void (*CrDamageFn)(void* health, uint32_t target, uint32_t kind, uint32_t element, uint32_t dealer, uint32_t owner, uint64_t creditor,
    int32_t amount, uint32_t s9, float s10, const float* position, const float* s12, uint32_t s13, uint8_t s14, uint8_t s15, uint32_t s16,
    uint32_t s17, uint32_t s18, uint8_t s19);

/* Takes `amount` (CR_DEAD: all) off the unit's health, as damage from nobody. 0 when it is not this machine's or dead. */
static int CrDamage(HfMod* mod, uint32_t entity, int32_t amount, const float at[3], ActHealth* was)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL), apply = FnMappedFor(mod, SDK_FN_ApplyDamage, "add_mover_crash");
    static const float none[3];
    if (!game || !apply || !ActHealthOf(game, entity, was) || !was->owned || was->life != 0 || was->max <= 0) return 0;
    ((CrDamageFn)apply)((void*)was->manager, entity, CR_KIND, 0, CR_NOBODY, CR_NOBODY, 0, amount, 0, 0.0f, at, none, 0, 0, 1, 9, 0, 0, 1);
    return 1;
}

/* One impact or half a second's fire, done and (an impact) logged. */
static void CrHitDone(const CrHit* h)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    const int wreck = h->share >= 1, fire = h->share < 0;
    ActHealth was, now;
    if (!ActHealthOf(game, h->entity, &was) || was.max <= 0) return;
    const float amount = fire ? h->amount : h->share * (float)was.max;
    if (wreck && h->explosion) ApiSpawnExplosion(h->mod, h->explosion, h->at);
    const int done = CrDamage(h->mod, h->entity, wreck ? CR_DEAD : (int32_t)fmaxf(amount, 1), h->at, &was);
    if (fire) return;
    const int32_t left = ActHealthOf(game, h->entity, &now) ? now.health : 0;
    ApiLog(h->mod, "crash: unit %u lost %.1f m/s at once: %s, health %d of %d -> %d%s", h->entity, (double)h->speed, wreck ? "wrecked" : "damaged",
        was.health, was.max, left, done ? "" : " (not done: another machine's, or dead)");
}

static void CrHits(void)
{
    for (uint32_t i = 0; i < g_crHitCount; i++)
    {
        const CrHit hit = g_crHits[i];
        CrHitDone(&hit);
    }
    g_crHitCount = 0;
}

static const char* CrRefusal(const HfMoverCrashDef* d)
{
    if (d == NULL || d->size < sizeof *d || d->entity == 0) return "no HfMoverCrashDef, its size or its entity";
    if (!AiIn(d->safe_speed, 1, 100) || !AiIn(d->wreck_speed, 1, 200) || d->wreck_speed <= d->safe_speed) return "safe_speed 1 .. 100, wreck_speed above it and up to 200";
    const LONG slot = MvSlotOf(d->entity, g_mvDefCount);
    if (slot < 0) return "add_mover it first";
    return g_mvDefs[slot].def.mode != HF_MOVE_GAME ? NULL : "the game moves it (HF_MOVE_GAME) and damages it itself";
}

/* MvForget's part for the crash limits (live_slots.c). */
static void CrForget(const HfMod* mod)
{
    for (uint32_t i = 0; i < g_crCount; i++) SlotRowForget(mod, &g_crRows[i], sizeof g_crRows[i], &g_crRowsNext[i]);
}

/* SDK 87, add_mover_crash: 0 done, 1 refused (logged). A second one for the entity replaces the first. */
static int ApiAddMoverCrash(HfMod* mod, const HfMoverCrashDef* in)
{
    if (MvInDrive(mod, "add_mover_crash")) return 1;
    const char* why = CrRefusal(in);
    if (why) { ApiLog(mod, "add_mover_crash: refused: %s", why); return 1; }
    AcquireSRWLockExclusive(&g_mvLock);
    uint32_t at = 0;
    while (at < g_crCount && g_crRows[at].def.entity != in->entity) at++;
    if (at < g_crCount && g_crRows[at].mod != mod && !ModGone(g_crRows[at].mod) && !SlotWaits(g_crRows[at].mod, mod)) why = "another mod's";
    else if (at >= MV_DEFS) why = "no room";
    else
    {
        const CrRow row = {mod, *in};
        if (!SlotRowPut(mod, &g_crRows[at], &row, sizeof row, &g_crRowsNext[at])) why = "out of memory";
        else if (at == g_crCount) g_crCount++;
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    if (why) ApiLog(mod, "add_mover_crash(%016llx): refused: %s", (unsigned long long)in->entity, why);
    else ApiLog(mod, "add_mover_crash(%016llx): impacts over %.1f m/s damage it, from %.1f m/s it is wrecked", (unsigned long long)in->entity,
        (double)in->safe_speed, (double)in->wreck_speed);
    return why != NULL;
}
