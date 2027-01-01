/* SDK 91: add_sling, sling_attach, sling_release and sling_state; which cargo is about; and co-op. The machine that flies
 * the craft tells the others what it took, let go and where that came to lie; each swings the load itself in between
 * (movers_sling.c). Included by movers.c. */

#define SL_SEEN 128
#define SL_CHANNEL "@hellforge.sling"
#define SL_INBOX 16u
enum { SL_TOOK = 1, SL_LET_GO, SL_LIES };

typedef struct SlRow { HfMod* mod; HfSlingDef def; HfSlingCargo cargo[HF_SLING_CARGO]; } SlRow;
typedef struct SlSeen { uint32_t entity; uint64_t resource; } SlSeen;
typedef struct SlWord { uint32_t version, what, craft, cargo; float p[3], v[3]; } SlWord; /* craft, cargo: network ids */

static SlRow g_slRows[MV_DEFS]; /* these two under g_mvLock */
static uint32_t g_slRowCount;
static void* g_slRowsNext[MV_DEFS]; /* live_slots.c */
static SlSeen g_slSeen[SL_SEEN]; /* spawned entities of kinds a sling takes */
static uint32_t g_slSeenNext;
typedef struct SlInbox { uint64_t from; SlWord word; } SlInbox;
static SlInbox g_slInbox[SL_INBOX];
static uint32_t g_slInboxCount;
static SRWLOCK g_slInboxLock = SRWLOCK_INIT;

static SlRow* SlRowOf(uint64_t craft)
{
    for (uint32_t i = 0; i < g_slRowCount; i++) if (g_slRows[i].mod != NULL && g_slRows[i].def.entity == craft) return &g_slRows[i];
    return NULL;
}

static const HfSlingDef* SlDefOf(const MvUnit* m)
{
    const SlRow* row = g_slRowCount ? SlRowOf(g_mvDefs[m->def - 1].def.entity) : NULL;
    return row != NULL ? &row->def : NULL;
}

static const HfSlingCargo* SlKind(const SlRow* row, uint64_t resource)
{
    for (uint32_t i = 0; i < row->def.cargo_count; i++) if (row->cargo[i].entity == resource) return &row->cargo[i];
    return NULL;
}

/* A new entity: kept when some sling takes its kind, over a gone one or else the oldest. */
static void SlSpawned(const HfSpawnEvent* e)
{
    AcquireSRWLockExclusive(&g_mvLock);
    int wanted = 0;
    for (uint32_t i = 0; i < g_slRowCount && !wanted; i++) wanted = g_slRows[i].mod != NULL && SlKind(&g_slRows[i], e->resource) != NULL;
    if (wanted)
    {
        uint32_t at = g_slSeenNext;
        for (uint32_t i = 0; i < SL_SEEN; i++)
        {
            const uint32_t k = (g_slSeenNext + i) % SL_SEEN;
            if (!g_slSeen[k].entity || g_slSeen[k].entity == e->entity || !EvpAlive(g_slSeen[k].entity)) { at = k; break; }
        }
        g_slSeen[at] = (SlSeen){e->entity, e->resource};
        g_slSeenNext = (at + 1) % SL_SEEN;
    }
    ReleaseSRWLockExclusive(&g_mvLock);
}

static uint64_t SlSeenAs(uint32_t entity)
{
    for (int i = 0; i < SL_SEEN; i++) if (entity && g_slSeen[i].entity == entity) return g_slSeen[i].resource;
    return 0;
}

static SlLoad* SlLoadFor(uint32_t cargo)
{
    for (int i = 0; i < SL_LOADS; i++) if (cargo && g_slLoads[i].cargo == cargo) return &g_slLoads[i];
    return NULL;
}

/* Metres from the hook to where the line would hold this entity; negative when it can't be read or is gone. */
static float SlAway(uint32_t entity, const HfSlingCargo* kind, const float hook[3], float at[3])
{
    uint32_t unit = 0, network;
    float w[16], d = 0;
    if (!EvpAlive(entity) || !WcEntity(entity, &unit, &network) || !ApiJointPose(&g_mvMod, unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12])) return -1;
    for (int k = 0; k < 3; k++) { at[k] = w[12 + k] + (k == 2 ? kind->top : 0); d += (at[k] - hook[k]) * (at[k] - hook[k]); }
    return sqrtf(d);
}

/* The nearest cargo in reach that hangs on no line. */
static uint32_t SlNearest(const SlRow* row, uint32_t craft, const float hook[3])
{
    float best = row->def.reach, at[3];
    uint32_t found = 0;
    for (int i = 0; i < SL_SEEN; i++)
    {
        const uint32_t e = g_slSeen[i].entity;
        const HfSlingCargo* kind = e && e != craft ? SlKind(row, g_slSeen[i].resource) : NULL;
        const SlLoad* on = kind != NULL ? SlLoadFor(e) : NULL;
        if (kind == NULL || kind->mass > row->def.max_mass || (on != NULL && on->craft)) continue;
        const float d = SlAway(e, kind, hook, at);
        if (d >= 0 && d <= best) { best = d; found = e; }
    }
    return found;
}

/* The load starts on the craft's line, on this machine. NULL done, else why not. */
static const char* SlTakeOn(const SlRow* row, const MvUnit* m, uint32_t cargo, const HfSlingCargo* kind, const float hook[3])
{
    uint32_t unit = 0, network;
    float w[16], at[3];
    const float away = SlAway(cargo, kind, hook, at);
    if (away < 0 || !WcEntity(cargo, &unit, &network)) return "that cargo isn't here";
    if (!HvReady()) return "physics calls are off (see above)";
    SlLoad* l = SlLoadFor(cargo); /* one still falling is caught */
    for (int i = 0; i < SL_LOADS && l == NULL; i++) if (!g_slLoads[i].cargo) l = &g_slLoads[i];
    if (l == NULL) return "too many loads are on lines";
    const uint32_t body = HvBodyOf(unit);
    if (body && !(kind->body_mass > 0)) return "its body moves freely: give its body_mass";
    SlLoad n = {.cargo = cargo, .craft = m->entity, .unit = unit, .body = body, .kind = *kind, .line = fmaxf(row->def.line, away), .want = row->def.line,
        .p = {at[0], at[1], at[2]}};
    if (!body && !MvFrameOf(unit, w, n.par)) return "its root can't be read";
    if (l->cargo == cargo) memcpy(n.v, l->v, sizeof n.v);
    *l = n;
    return NULL;
}

/* ---- co-op ---- */

static void SlSend(uint32_t what, uint32_t craft, const SlLoad* l)
{
    uint32_t unit = 0, cn = WC_NO_NETWORK, ln = WC_NO_NETWORK;
    if (craft && !WcEntity(craft, &unit, &cn)) return;
    if (!WcEntity(l->cargo, &unit, &ln) || ln == WC_NO_NETWORK || (craft && cn == WC_NO_NETWORK)) return;
    const SlWord word = {1, what, cn, ln, {l->p[0], l->p[1], l->p[2]}, {l->v[0], l->v[1], l->v[2]}};
    char hex[sizeof word * 2 + 1], line[64 + sizeof hex];
    ChannelHex((const uint8_t*)&word, sizeof word, hex);
    snprintf(line, sizeof line, "send\t%s\tall\t%s", SL_CHANNEL, hex);
    LiveQueue(line);
}

/* The live pipe's thread: kept for the next update. */
static void SlReceive(uint64_t from, const uint8_t* data, uint32_t bytes)
{
    SlWord word;
    if (bytes != sizeof word) return;
    memcpy(&word, data, sizeof word);
    if (word.version != 1 || word.what < SL_TOOK || word.what > SL_LIES) return;
    for (int k = 0; k < 3; k++) if (!AiIn(word.p[k], -20000, 20000) || !AiIn(word.v[k], -500, 500)) return;
    AcquireSRWLockExclusive(&g_slInboxLock);
    if (g_slInboxCount < SL_INBOX) g_slInbox[g_slInboxCount++] = (SlInbox){from, word};
    ReleaseSRWLockExclusive(&g_slInboxLock);
}

/* Another machine's craft took it: it hangs there here too. A craft this machine flies is its own to tell. */
#define SL_TAKE_SLACK 50.0f /* m: how far a craft or its cargo may lag here behind its own machine */
#define SL_FALL_MOST 1000.0f /* m: and a load it let go, from where it shows here */
static void SlHearTook(uint64_t from, const SlWord* word, uint32_t cargo)
{
    const MvUnit* m = MvUnitOf(ApiEntityOfNetwork(NULL, word->craft));
    const SlRow* row = m != NULL ? SlRowOf(g_mvDefs[m->def - 1].def.entity) : NULL;
    const HfSlingCargo* kind = row != NULL ? SlKind(row, SlSeenAs(cargo)) : NULL;
    float w[16], hook[3], at[3];
    if (kind == NULL || ApiIsAuthority(NULL, m->entity) == 1 || !ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w)) return;
    if (!PeerOwns(from, m->entity) && !PeerSeated(from, m->entity)) { PeerRefused("sling", from, m->entity); return; }
    SlHook(row->def.hook, w, hook);
    if (SlAway(cargo, kind, hook, at) > row->def.reach + row->def.line + SL_TAKE_SLACK) { PeerRefused("sling reach", from, cargo); return; }
    SlLoad* old = SlLoadOf(m->entity);
    if (old != NULL && old->cargo != cargo) old->craft = 0;
    const char* why = SlTakeOn(row, m, cargo, kind, hook);
    if (why != NULL) ApiLog(row->mod, "sling: craft %u took entity %u elsewhere, not shown here: %s", m->entity, cargo, why);
    SlLoad* l = SlLoadFor(cargo);
    if (why == NULL && l != NULL) l->from = from;
}

static void SlHear(uint64_t from, const SlWord* word)
{
    const uint32_t cargo = ApiEntityOfNetwork(NULL, word->cargo);
    if (word->what == SL_TOOK) { SlHearTook(from, word, cargo); return; }
    SlLoad* l = SlLoadFor(cargo);
    if (l == NULL || l->mine) return;
    /* who took it, or whose craft carries it now (its pilot may have changed) */
    if (from != l->from && !(l->craft && (PeerOwns(from, l->craft) || PeerSeated(from, l->craft)))) { PeerRefused("sling", from, cargo); return; }
    const float x = word->p[0] - l->p[0], y = word->p[1] - l->p[1], z = word->p[2] - l->p[2];
    if (x * x + y * y + z * z > SL_FALL_MOST * SL_FALL_MOST) { PeerRefused("sling reach", from, cargo); return; }
    l->from = from;
    memcpy(l->p, word->p, sizeof l->p);
    memcpy(l->v, word->v, sizeof l->v);
    l->craft = 0;
    if (word->what != SL_LIES) return;
    if (!l->body && EvpAlive(cargo)) SlPlace(l);
    l->cargo = 0;
}

/* MvTick, g_mvLock held. */
static void SlTake(void)
{
    AcquireSRWLockExclusive(&g_slInboxLock);
    for (uint32_t i = 0; i < g_slInboxCount; i++) SlHear(g_slInbox[i].from, &g_slInbox[i].word);
    g_slInboxCount = 0;
    ReleaseSRWLockExclusive(&g_slInboxLock);
}

/* One that hangs on no craft falls. 1 when HellForge is done with it: let go elsewhere, it waits at rest for the word on
 * where it lies. */
static int SlLoose(SlLoad* l, float dt)
{
    if (!SlFall(l, dt)) return 0;
    if (l->mine && !l->body) SlSend(SL_LIES, 0, l);
    return l->mine || l->body || l->falling > SL_LOST_S;
}

/* Before anything moves a load: one that was destroyed (its craft may land on it) goes. The game's teleport reads
 * through a null unit for a handle that is gone. */
static void SlSweep(void)
{
    for (int i = 0; i < SL_LOADS; i++)
    {
        SlLoad* l = &g_slLoads[i];
        if (!l->cargo || (EvpAlive(l->cargo) && (g_mvAlive == NULL || (g_mvAlive(l->unit) & 1)))) continue;
        if (l->craft) ApiLog(&g_mvMod, "sling: craft %u lost its load, entity %u is gone", l->craft, l->cargo);
        l->cargo = 0;
    }
}

/* After the craft: what hangs on none falls. */
static void SlTick(float dt)
{
    for (int i = 0; i < SL_LOADS; i++)
    {
        SlLoad* l = &g_slLoads[i];
        if (!l->cargo) continue;
        if (l->craft && MvUnitOf(l->craft) == NULL) l->craft = 0;
        if (!l->craft && dt > 0 && SlLoose(l, fminf(dt, HV_STEP_MOST))) l->cargo = 0;
    }
}

/* A mod taken out live: its slings go, and what hangs on them falls; a new version's takes over what hangs there. */
static void SlForget(const HfMod* mod)
{
    for (uint32_t i = 0; i < g_slRowCount; i++)
    {
        if (SlotRowForget(mod, &g_slRows[i], sizeof g_slRows[i], &g_slRowsNext[i]) || g_slRows[i].mod != mod) continue;
        g_slRows[i].mod = NULL;
        for (int k = 0; k < SL_LOADS; k++)
        {
            const MvUnit* m = g_slLoads[k].cargo ? MvUnitOf(g_slLoads[k].craft) : NULL;
            if (m != NULL && g_mvDefs[m->def - 1].def.entity == g_slRows[i].def.entity) g_slLoads[k].craft = 0;
        }
    }
}

/* ---- the calls ---- */

static const char* SlKindsRefusal(const HfSlingDef* in, HfSlingCargo* out)
{
    if (in->cargo == NULL || in->cargo_count < 1 || in->cargo_count > HF_SLING_CARGO) return "1 .. HF_SLING_CARGO kinds of cargo";
    for (uint32_t i = 0; i < in->cargo_count; i++)
    {
        const HfSlingCargo* c = &in->cargo[i];
        if (c->entity == 0 || !AiIn(c->mass, 1, 100000) || !AiIn(c->body_mass, 0, 100000) || !AiIn(c->top, 0, 20) || !AiIn(c->drag_area, 0, 100))
            return "a cargo's entity, mass 1 .. 100000, body_mass 0 .. 100000, top 0 .. 20, drag_area 0 .. 100";
        out[i] = *c;
    }
    return NULL;
}

#define SL_TOW_MOST 2.0f /* x its own mass: the most a hover or boat may tow or hang */
/* The most a craft can carry: a rotor its spare lift, a hover or boat a share of its mass. */
static float SlMost(const MvConf* d) { return (d->mode == HF_MOVE_HELI ? d->thrust_max - 1 : SL_TOW_MOST) * d->hover.mass; }

/* *row from the mod's values with the defaults; heli: the mover it is for, NULL when it isn't one of this mod. */
static const char* SlRefusal(const HfSlingDef* in, const MvConf* heli, SlRow* row)
{
    if (in == NULL || in->size < sizeof *in || in->entity == 0) return "no HfSlingDef, its size or its entity";
    if (heli == NULL || (heli->mode != HF_MOVE_HELI && heli->mode != HF_MOVE_HOVER && !MvVessel(heli->mode)))
        return "add_mover it first, from this mod, as HF_MOVE_HELI, HF_MOVE_HOVER or HF_MOVE_BOAT";
    const float climb = heli->mode == HF_MOVE_HELI ? heli->hover.climb_rate : 100; /* only a rotor climbs slower with a load */
    HfSlingDef* d = &row->def;
    *d = *in;
    MvOr(&d->line, 8); MvOr(&d->reach, d->line + 2); MvOr(&d->climb_rate, fminf(1.3f, climb));
    for (int k = 0; k < 3; k++) if (!AiIn(d->hook[k], -20, 20)) return "hook within 20 m of its root";
    if (!AiIn(d->line, 2, 40) || !AiIn(d->reach, 2, 60)) return "line 2 .. 40, reach 2 .. 60";
    if (!AiIn(d->climb_rate, 0.1f, climb)) return "climb_rate 0.1 .. its heli.climb_rate";
    if (!AiIn(d->max_mass, 1, SlMost(heli))) return "max_mass 1 .. the rotor's spare lift, (heli.thrust_max - 1) x body.mass, or 2 x a hover's or boat's body.mass";
    d->cargo = NULL; /* the mod's own array: row->cargo from here on */
    return SlKindsRefusal(in, row->cargo);
}

/* 0 done, 1 refused (logged). A second one for the entity replaces the first. */
static int ApiAddSling(HfMod* mod, const HfSlingDef* in)
{
    if (MvInDrive(mod, "add_sling")) return 1;
    SlRow row = {.mod = mod};
    const LONG slot = in != NULL && in->size >= sizeof *in ? MvSlotOf(in->entity, g_mvDefCount) : -1;
    const MvDef* def = slot >= 0 ? MvDefFor(mod, slot) : NULL;
    const char* why = SlRefusal(in, def != NULL && def->mod == mod ? &def->def : NULL, &row);
    if (why != NULL) { ApiLog(mod, "add_sling: refused: %s", why); return 1; }
    AcquireSRWLockExclusive(&g_mvLock);
    uint32_t at = 0;
    while (at < g_slRowCount && g_slRows[at].def.entity != row.def.entity) at++;
    const int done = SlotRowPut(mod, &g_slRows[at], &row, sizeof row, &g_slRowsNext[at]); /* a row a mover: there are never more */
    if (at == g_slRowCount) g_slRowCount++;
    ReleaseSRWLockExclusive(&g_mvLock);
    if (!done) { ApiLog(mod, "add_sling: refused: out of memory"); return 1; }
    ApiLog(mod, "add_sling(%016llx): lifts %u kinds of cargo up to %.0f kg on %.1f m of line", (unsigned long long)row.def.entity, row.def.cargo_count,
        (double)row.def.max_mass, (double)row.def.line);
    return 0;
}

/* The craft's row, unit and hook place, for a call on it. Under g_mvLock. */
static const SlRow* SlCraft(uint32_t craft, MvUnit** m, float hook[3])
{
    float w[16];
    *m = MvUnitOf(craft);
    const SlRow* row = *m != NULL && (*m)->unit ? SlRowOf(g_mvDefs[(*m)->def - 1].def.entity) : NULL;
    if (row == NULL || !ApiJointPose(&g_mvMod, (*m)->unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12])) return NULL;
    SlHook(row->def.hook, w, hook);
    return row;
}

/* Under g_mvLock. NULL with it on the line, else why not. */
static const char* SlAttach(uint32_t craft, uint32_t cargo)
{
    MvUnit* m;
    float hook[3], at[3];
    const SlRow* row = SlCraft(craft, &m, hook);
    if (row == NULL) return "not a craft here with an add_sling";
    if (ApiIsAuthority(NULL, craft) != 1) return "another machine flies it";
    if (m->arrive.phase) return "it is still flying in";
    if (SlLoadOf(craft) != NULL) return "its hook is taken";
    if (!cargo && !(cargo = SlNearest(row, craft, hook))) return "no cargo in reach";
    const HfSlingCargo* kind = cargo != craft ? SlKind(row, SlSeenAs(cargo)) : NULL;
    if (kind == NULL) return "that is no cargo of its add_sling";
    if (kind->mass > row->def.max_mass) return "that is over its max_mass";
    const SlLoad* on = SlLoadFor(cargo);
    if (on != NULL && on->craft) return "that hangs on another line";
    const float away = SlAway(cargo, kind, hook, at);
    if (away < 0 || away > row->def.reach) return "that is out of reach";
    const char* why = SlTakeOn(row, m, cargo, kind, hook);
    if (why != NULL) return why;
    const SlLoad* l = SlLoadOf(craft);
    SlSend(SL_TOOK, craft, l);
    ApiLog(row->mod, "sling: craft %u lifts entity %u (%.0f kg, %s)", craft, cargo, (double)kind->mass, l->body ? "its own body" : "placed by HellForge");
    return NULL;
}

static int ApiSlingAttach(HfMod* mod, uint32_t craft, uint32_t cargo)
{
    if (!WcGameThread(mod, "sling_attach") || MvInDrive(mod, "sling_attach")) return 1;
    AcquireSRWLockExclusive(&g_mvLock);
    const char* why = SlAttach(craft, cargo);
    ReleaseSRWLockExclusive(&g_mvLock);
    if (why != NULL) ApiLog(mod, "sling_attach(%u, %u): refused: %s", craft, cargo, why);
    return why != NULL;
}

static int ApiSlingRelease(HfMod* mod, uint32_t craft)
{
    if (!WcGameThread(mod, "sling_release") || MvInDrive(mod, "sling_release") || ApiIsAuthority(NULL, craft) != 1) return 1;
    AcquireSRWLockExclusive(&g_mvLock);
    SlLoad* l = SlLoadOf(craft);
    if (l != NULL) { SlSend(SL_LET_GO, craft, l); l->mine = 1; l->craft = 0; l->still = 0; }
    ReleaseSRWLockExclusive(&g_mvLock);
    return l == NULL;
}

static int ApiSlingState(HfMod* mod, uint32_t craft, HfSlingState* out)
{
    if (out == NULL || out->size < sizeof *out || !WcGameThread(mod, "sling_state") || MvInDrive(mod, "sling_state")) return 1;
    HfSlingState s = {.size = out->size};
    MvUnit* m;
    AcquireSRWLockExclusive(&g_mvLock);
    const SlRow* row = SlCraft(craft, &m, s.hook);
    if (row != NULL)
    {
        const SlLoad* l = SlLoadOf(craft);
        memcpy(s.load, l != NULL ? l->p : s.hook, sizeof s.load);
        s.line = l != NULL ? l->line : row->def.line;
        s.pull = m->slung.line;
        if (l != NULL) { s.cargo = l->cargo; s.mass = l->kind.mass; }
        else if ((s.near_cargo = SlNearest(row, craft, s.hook)) != 0) s.mass = SlKind(row, SlSeenAs(s.near_cargo))->mass;
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    if (row == NULL) return 1;
    *out = s;
    return 0;
}

/* The table's entries of SDK 91 (ApiInit). */
#define SL_API ApiAddSling, ApiSlingAttach, ApiSlingRelease, ApiSlingState
