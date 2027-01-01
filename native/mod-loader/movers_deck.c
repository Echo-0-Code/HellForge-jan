/* SDK 107, deck_set: a flat top of a moving vehicle that planes, helicopters and hovers stand on (docs/modding/decks.md).
 * Their ground rays and wheels may pass a vehicle's body, and their brakes hold them still in the world. So a deck is a
 * surface their height is read from (HvSurface), the speeds their controls see are the ones against it (DkEnter), and
 * HellForge carries them on it (DkBear) and holds them to their spot (DkStay). Included by movers_hover.c. */

#define DK_CARRIERS 8
#define DK_UNDER 1.0f     /* metres a root may be under a deck and still stand on it: a hard landing, a long update */
#define DK_NEAR 0.5f      /* metres over its gear or hover height that count as standing on it */
#define DK_FROM 2.0f      /* metres over that, a hovering craft starts to go with the air instead of the deck, */
#define DK_FADE 6.0f      /* over this many more; a plane that flies on its wings over DK_FADE_WING */
#define DK_FADE_WING 1.0f
#define DK_HZ 3.0f        /* the gear's spring on a deck */
#define DK_COPY_S 0.3f    /* a copy's speed is eased over this */
#define DK_PULL 25.0f     /* m/s2 back to its spot per metre off it, as FL_SPOT_PULL */
#define DK_STILL 0.5f     /* m/s against the deck under which it keeps a spot */
#define DK_LASH 40.0f     /* m/s2: an empty one is lashed down. The Ark turning in jolts its bow by 3 m/s in 0.1 s, past any brake */
#define DK_TURN 0.3f      /* rad/s, at most, back to the heading it was left at */
#define DK_FIT_S 1.0f     /* seconds over which a carrier's speed is fitted to how it is seen to move; */
#define DK_ARM_MOST 100.0f
#define DK_FIT_COPY_S 0.25f /* where it has no body speed to go by */
#define DK_ARM_S 2.0f     /* over which its centre of mass is found, */
#define DK_ARM_TURN 0.01f /* rad/s: from turns well above this */
#define DK_JUMP 5.0f      /* metres in one update: it was put elsewhere, that is no speed */
#define DK_RISE_S 0.03f   /* a platform's own speed is eased over this */

/* One deck: w its joint's pose with unit rows and at[] the middle of its top in the world; was: that in the carrier's
 * axes, whose change is the platform's own speed (rise, world). */
typedef struct DkDeck { HfMod* mod; HfDeck def; int read; float w[16], at[3], was[3], rise[3]; int wasOk; } DkDeck;
/* arm: its body's speed is its centre of mass's, so this is where that lies from the root, learnt from how the root moves as
 * it turns. fit, fitTurn: what the root does beyond that (a copy's body speeds may read 0). All in its own axes. */
typedef struct DkCarrier
{
    uint32_t entity, unit, body, seen;
    float root[16], v[3], om[3], arm[3], fit[3], fitTurn[3], last; /* last: the update before this one took so long */
    DkDeck deck[HF_DECKS];
} DkCarrier;
typedef struct DkHit { const DkCarrier* c; const DkDeck* k; float z; } DkHit;

static DkCarrier g_dk[DK_CARRIERS]; /* under g_mvLock */

static float DkDot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void DkCross(const float a[3], const float b[3], float out[3])
{
    for (int i = 0; i < 3; i++) out[i] = a[(i + 1) % 3] * b[(i + 2) % 3] - a[(i + 2) % 3] * b[(i + 1) % 3];
}

/* A joint's world pose with rows of length 1 (a scaled joint's are longer). 0 when it doesn't read. */
static int DkPose(uint32_t unit, uint32_t joint, float w[16])
{
    if (!ApiJointPose(&g_mvMod, unit, joint, HF_POSE_WORLD, w) || !isfinite(w[12] + w[13] + w[14])) return 0;
    for (int i = 0; i < 3; i++)
    {
        const float l = sqrtf(DkDot(w + 4 * i, w + 4 * i));
        if (!(l > 1e-4f)) return 0;
        for (int j = 0; j < 3; j++) w[4 * i + j] /= l;
    }
    return 1;
}

/* The root's speed for the body's v and turn om: v + arm x om, the arm turned into the world. */
static void DkRootSpeed(const DkCarrier* c, const float w[16], const float v[3], const float om[3], float out[3])
{
    float arm[3] = {0};
    for (int a = 0; a < 3; a++) for (int i = 0; i < 3; i++) arm[i] += w[4 * a + i] * c->arm[a];
    DkCross(arm, om, out);
    for (int i = 0; i < 3; i++) out[i] += v[i];
}

/* What its root did since the last update, in `step` seconds, beyond what its body's speeds v and om say. */
static void DkLearn(DkCarrier* c, const float w[16], const float v[3], const float om[3], float step)
{
    float at[3], turn[3] = {0}, x[3], off[3], offTurn[3];
    DkRootSpeed(c, w, v, om, at);
    for (int a = 0; a < 3; a++) { DkCross(c->root + 4 * a, w + 4 * a, x); for (int i = 0; i < 3; i++) turn[i] += 0.5f * x[i]; }
    for (int i = 0; i < 3; i++) { off[i] = (w[12 + i] - c->root[12 + i]) / step - at[i]; offTurn[i] = turn[i] / step - om[i]; }
    DkCross(om, off, x);
    const float k = fminf(1.0f, fmaxf(step / (c->body ? DK_FIT_S : DK_FIT_COPY_S), 1.0f / (float)c->seen));
    const float learn = step / DK_ARM_S / (DkDot(om, om) + DK_ARM_TURN * DK_ARM_TURN);
    for (int a = 0; a < 3; a++)
    {
        const float* e = w + 4 * a;
        c->fit[a] += (DkDot(e, off) - c->fit[a]) * k;
        c->fitTurn[a] += (DkDot(e, offTurn) - c->fitTurn[a]) * k;
        c->arm[a] = MvClamp(c->arm[a] + learn * DkDot(e, x), -DK_ARM_MOST, DK_ARM_MOST);
    }
}

/* The carrier's speeds now, from its body's (v, om: 0 without one) and its root's pose w. The game steps its physics after
 * this update, by the same dt: what moved the root since the last one took that one's dt. */
static void DkMotion(DkCarrier* c, const float w[16], const float v[3], const float om[3], float dt)
{
    const float step = fminf(c->last, HV_STEP_MOST), d[3] = {w[12] - c->root[12], w[13] - c->root[13], w[14] - c->root[14]};
    if (c->seen && step > 0 && DkDot(d, d) < DK_JUMP * DK_JUMP) DkLearn(c, w, v, om, step);
    if (c->seen < 1000) c->seen++;
    c->last = dt;
    memcpy(c->root, w, sizeof c->root);
    DkRootSpeed(c, w, v, om, c->v);
    memcpy(c->om, om, sizeof c->om);
    for (int a = 0; a < 3; a++)
        for (int i = 0; i < 3; i++) { c->v[i] += w[4 * a + i] * c->fit[a]; c->om[i] += w[4 * a + i] * c->fitTurn[a]; }
}

/* Where a deck is, from its joint's pose, and how it moves on its carrier (a lift). */
static void DkPlace(const DkCarrier* c, DkDeck* k, float dt)
{
    float d[3], own[3];
    for (int i = 0; i < 3; i++)
    {
        k->at[i] = k->w[12 + i];
        for (int a = 0; a < 3; a++) k->at[i] += k->def.centre[a] * k->w[4 * a + i];
        d[i] = k->at[i] - c->root[12 + i];
    }
    for (int a = 0; a < 3; a++) own[a] = DkDot(c->root + 4 * a, d);
    const float move[3] = {own[0] - k->was[0], own[1] - k->was[1], own[2] - k->was[2]};
    const int ok = k->wasOk && dt > 0 && DkDot(move, move) < 1.0f;
    for (int i = 0; i < 3; i++)
    {
        float rise = 0;
        for (int a = 0; ok && a < 3; a++) rise += c->root[4 * a + i] * move[a] / dt;
        k->rise[i] += (rise - k->rise[i]) * (ok ? fminf(1.0f, dt / DK_RISE_S) : 1.0f);
    }
    memcpy(k->was, own, sizeof own);
    k->wasOk = k->read = 1;
}

/* The carrier's own body and its speeds; none before the physics calls are known. */
static void DkBodySpeed(DkCarrier* c, float v[3], float om[3])
{
    if (!HvReady()) return;
    if (!c->body || !g_hvResolves(c->body) || g_hvUnit(c->body) != c->unit) c->body = HvBodyOf(c->unit);
    if (c->body) g_hvVelocity(c->body, v, om);
}

static void DkCarrierTick(DkCarrier* c, float dt)
{
    uint32_t unit = 0, network;
    float w[16], v[3] = {0}, om[3] = {0};
    for (uint32_t i = 0; i < HF_DECKS; i++) c->deck[i].read = 0;
    if (!EvpAlive(c->entity)) { memset(c, 0, sizeof *c); return; }
    if (!WcEntity(c->entity, &unit, &network) || !DkPose(unit, 0, w)) { c->seen = 0; return; }
    if (unit != c->unit) { c->unit = unit; c->body = c->seen = 0; }
    DkBodySpeed(c, v, om);
    DkMotion(c, w, v, om, dt);
    for (uint32_t i = 0; i < HF_DECKS; i++)
    {
        DkDeck* k = &c->deck[i];
        if (k->def.on && DkPose(unit, k->def.joint, k->w)) DkPlace(c, k, dt);
        else k->wasOk = 0;
    }
}

/* Before the craft move: they and their carriers are read at the same point of a frame. */
static void DkTick(float dt) { for (int i = 0; i < DK_CARRIERS; i++) if (g_dk[i].entity) DkCarrierTick(&g_dk[i], dt); }

/* The deck's height at (x, y); 0 beside it. */
static int DkOver(const DkDeck* k, float x, float y, float* z)
{
    const float* up = k->w + 8;
    if (!k->read || up[2] < 0.5f) return 0;
    const float dx = x - k->at[0], dy = y - k->at[1], d[3] = {dx, dy, -(dx * up[0] + dy * up[1]) / up[2]};
    *z = k->at[2] + d[2];
    return fabsf(DkDot(d, k->w)) <= k->def.half[0] && fabsf(DkDot(d, k->w + 4)) <= k->def.half[1];
}

/* The highest deck at (x, y) no higher than `top`. The one m stands on already wins a tie: a lift level with the deck
 * round it would otherwise change with every millimetre. */
static DkHit DkUnder(const MvUnit* m, float x, float y, float top)
{
    DkHit best = {NULL, NULL, -1e9f};
    float z, most = -1e9f;
    for (int i = 0; i < DK_CARRIERS; i++)
        for (uint32_t j = 0; g_dk[i].entity && g_dk[i].entity != m->entity && j < HF_DECKS; j++)
        {
            if (!DkOver(&g_dk[i].deck[j], x, y, &z) || z > top) continue;
            const float rank = z + (m->deck.carrier == g_dk[i].entity && m->deck.index == j ? 0.05f : 0);
            if (rank > most) { most = rank; best = (DkHit){&g_dk[i], &g_dk[i].deck[j], z}; }
        }
    return best;
}

static float DkSurface(const MvUnit* m, float x, float y, float top) { return DkUnder(m, x, y, top).z; }

/* The height its root keeps over a deck: on its gear, or hovering. */
static float DkStands(const MvUnit* m, const MvConf* d) { return MvFlier(d->mode) ? d->hover.height_min : m->targetHeight; }

/* How far it goes with the deck under it, 1 on it .. 0 up in the air. */
static float DkShare(const MvUnit* m, const MvConf* d, float gap)
{
    const int wing = d->mode == HF_MOVE_PLANE && d->vtol.thrust <= 0;
    const float over = gap - DkStands(m, d) - DK_NEAR - (wing ? 0 : DK_FROM);
    return MvClamp(1.0f - over / (wing ? DK_FADE_WING : DK_FADE), 0, 1);
}

/* p in the deck's joint's axes, level part, and back to the world at the deck's height there. */
static void DkLocal(const DkDeck* k, const float p[3], float out[2])
{
    const float d[3] = {p[0] - k->w[12], p[1] - k->w[13], p[2] - k->w[14]};
    out[0] = DkDot(d, k->w); out[1] = DkDot(d, k->w + 4);
}

static float DkYaw(const DkDeck* k) { return atan2f(-k->w[4], k->w[5]); }

/* Which deck it is over, and where on it. The spot it kept on another one is no use here. */
static DkHit DkFind(MvUnit* m, const MvConf* d, const float p[3])
{
    MvDeck* s = &m->deck;
    const DkHit hit = DkUnder(m, p[0], p[1], p[2] + DK_UNDER);
    const uint32_t carrier = hit.c != NULL ? hit.c->entity : 0, index = hit.c != NULL ? hit.k->def.index : 0;
    if (carrier != s->carrier || index != s->index) { s->carrier = carrier; s->index = index; s->keeps = 0; }
    s->gap = p[2] - hit.z;
    s->share = hit.c != NULL ? DkShare(m, d, s->gap) : 0;
    if (s->share <= 0) { s->held = s->keeps = 0; return hit; }
    DkLocal(hit.k, p, s->at);
    s->yaw = MvWrap(m->yaw - DkYaw(hit.k));
    memcpy(s->up, hit.k->w + 8, sizeof s->up);
    return hit;
}

/* deck_place's craft: it has the carrier's speed from the start, and its spot is the one asked for until it is flown. */
static void DkTake(MvUnit* m, const MvConf* d, const float vd[3], float v[3])
{
    MvDeck* s = &m->deck;
    if (m->driver != HF_DRIVER_NONE) s->placed = 0;
    if (!s->placed || s->carrier != s->toCarrier || s->index != s->toIndex) return;
    if (s->placed == 1)
    {
        const float mass = d->hover.mass, j[3] = {(vd[0] - v[0]) * mass, (vd[1] - v[1]) * mass, (vd[2] - v[2]) * mass};
        HvPush(m, j, NULL);
        memcpy(v, vd, 3 * sizeof *v);
        s->placed = 2;
    }
    memcpy(s->spot, s->to, sizeof s->spot);
    s->spotYaw = s->toYaw;
    s->keeps = 1;
}

/* At the start of a craft's update: over a deck its speeds v and om become those against it, so its brakes, drag and
 * attitude hold it to the deck. Its own in the world stay in m->deck.air for its wings. */
static void DkEnter(MvUnit* m, const MvDef* def, const float w[16], float v[3], float om[3], float dt)
{
    MvDeck* s = &m->deck;
    const DkHit hit = DkFind(m, &def->def, w + 12);
    memcpy(s->air, v, sizeof s->air); memcpy(s->airTurn, om, sizeof s->airTurn);
    if (s->share <= 0) return;
    const float r[3] = {w[12] - hit.c->root[12], w[13] - hit.c->root[13], w[14] - hit.c->root[14]};
    float vd[3];
    DkCross(hit.c->om, r, vd);
    for (int i = 0; i < 3; i++) vd[i] += hit.c->v[i] + hit.k->rise[i];
    DkTake(m, &def->def, vd, v);
    memcpy(s->air, v, sizeof s->air);
    for (int i = 0; i < 3; i++) { v[i] -= s->share * vd[i]; om[i] -= s->share * hit.c->om[i]; }
    /* what it remembers of the world goes along: the height its collective asks for, and the rises on a hover's way */
    m->flWant += s->share * vd[2] * dt;
    for (int i = 0; i < 24; i++) for (int j = 0; j < 3 && m->planSeen[i][3] != 0; j++) m->planSeen[i][j] += s->share * vd[j] * dt;
}

/* 1 while it stands on a deck (hovers: at its height). */
static int DkOn(const MvUnit* m, const MvConf* d) { return m->deck.share > 0 && m->deck.gap < DkStands(m, d) + DK_NEAR; }

/* What a flier's gear gives on a deck: a spring that only pushes, with its weight on it at height_min. Not one of HvPush's:
 * a hard landing must still count as one (movers_crash.c). */
static void DkBear(MvUnit* m, const MvConf* d, float vz, float dt)
{
    if (!DkOn(m, d)) return;
    const float wn = MV_TAU * DK_HZ, weight = (1.0f - d->hover.carried) * MV_G;
    const float full = 2 * wn * dt + wn * wn * dt * dt, soft = full > 1 ? 1 / full : 1.0f, k = soft * wn * wn;
    const float push = k * (d->hover.height_min - m->deck.gap) + weight - soft * 2 * wn * vz;
    if (m->deck.gap > d->hover.height_min + weight / k || push <= 0) return;
    const float j[3] = {0, 0, push * d->hover.mass * dt};
    g_hvImpulse(m->body, j, NULL);
}

/* Another machine's craft: where it is on a deck, and how fast it goes there as its copy is seen to. */
static void DkCopy(MvUnit* m, const MvConf* d, float dt)
{
    MvDeck* s = &m->deck;
    const uint32_t carrier = s->carrier, index = s->index;
    const float x = s->at[0], y = s->at[1];
    DkFind(m, d, m->pos);
    s->placed = s->held = 0;
    if (s->share > 0 && carrier == s->carrier && index == s->index && dt > 0) s->speed += (hypotf(s->at[0] - x, s->at[1] - y) / dt - s->speed) * fminf(1, dt / DK_COPY_S);
    else s->speed = 0;
}

/* Braked to a stop on a deck (m->holding), it is drawn back to its spot there, no harder than its brake; with nobody
 * flying it it is lashed down, and keeps its heading too. v: against the deck; a, yawRate: its push and turn so far. */
static void DkStay(MvUnit* m, const MvConf* d, const float p[3], const float v[3], float dt, float a[2], float* yawRate)
{
    MvDeck* s = &m->deck;
    s->held = 0;
    const int empty = m->driver == HF_DRIVER_NONE && s->keeps; /* a jolt of the carrier doesn't lose an empty one's spot */
    if (!DkOn(m, d) || (!empty && (!m->holding || hypotf(v[0], v[1]) > DK_STILL))) { s->keeps = 0; return; }
    const DkHit hit = DkUnder(m, p[0], p[1], p[2] + DK_UNDER);
    if (hit.c == NULL) return;
    if (!s->keeps) { memcpy(s->spot, s->at, sizeof s->spot); s->spotYaw = s->yaw; s->keeps = 1; }
    const float most = empty ? DK_LASH : d->brake;
    if (empty) { a[0] = -v[0] / dt; a[1] = -v[1] / dt; }
    const float x = s->spot[0] - s->at[0], y = s->spot[1] - s->at[1];
    for (int i = 0; i < 2; i++) a[i] += DK_PULL * (x * hit.k->w[i] + y * hit.k->w[4 + i]);
    const float all = hypotf(a[0], a[1]);
    if (all > most) { a[0] *= most / all; a[1] *= most / all; }
    if (m->driver == HF_DRIVER_NONE) *yawRate = MvClamp(2.0f * MvWrap(s->spotYaw - s->yaw), -DK_TURN, DK_TURN);
    else s->spotYaw = s->yaw;
    s->held = 1;
}

/* A flier's: aloft it lets go. */
static void DkStayDown(MvUnit* m, const MvConf* d, const float p[3], const float v[3], float dt, float a[2], float* yawRate)
{
    if (m->height < d->hover.height_min + DK_NEAR) DkStay(m, d, p, v, dt, a, yawRate);
    else m->deck.held = m->deck.keeps = 0;
}

/* A plane's wheel brakes on a deck, its throttle closed: its parking brake holds only along its heading. */
static void DkPlaneBrake(MvUnit* m, const MvConf* d, const float v[3], float dt, float a[2])
{
    const float vh = hypotf(v[0], v[1]);
    m->holding = DkOn(m, d) && d->drive == NULL && fabsf(m->throttle) < 0.05f && (vh < 1.5f || m->driver == HF_DRIVER_NONE);
    if (!m->holding) return;
    const float b = vh > 1e-3f ? fminf(d->wheel_brake, vh / dt) / vh : 0;
    a[0] = -b * v[0]; a[1] = -b * v[1];
}

/* ---- the calls ---- */

static const char* DkRefusal(const HfDeck* in)
{
    if (in == NULL || in->size < sizeof *in) return "no HfDeck or its size";
    if (in->index >= HF_DECKS) return "index 0 .. 15";
    if (!in->on) return NULL;
    for (int i = 0; i < 3; i++) if (!AiIn(in->centre[i], -500, 500)) return "centre within 500 m of the joint";
    return AiIn(in->half[0], 0.5f, 500) && AiIn(in->half[1], 0.5f, 500) ? NULL : "half 0.5 .. 500 m";
}

/* The carrier's row, or a free one for it. */
static DkCarrier* DkRow(uint32_t entity)
{
    DkCarrier* room = NULL;
    for (int i = 0; i < DK_CARRIERS; i++)
    {
        if (g_dk[i].entity == entity) return &g_dk[i];
        if (!g_dk[i].entity && room == NULL) room = &g_dk[i];
    }
    if (room != NULL) { memset(room, 0, sizeof *room); room->entity = entity; }
    return room;
}

/* A row with no deck on is free again. */
static void DkTidy(DkCarrier* c)
{
    for (int i = 0; i < HF_DECKS; i++) if (c->deck[i].def.on) return;
    memset(c, 0, sizeof *c);
}

/* movers_apart.c */
static int MvDecked(uint32_t entity)
{
    for (int i = 0; i < DK_CARRIERS; i++) if (entity && g_dk[i].entity == entity) return 1;
    return 0;
}

/* 1 for a deck that was not on, 0 for one changed, -1 without room. */
static int DkPut(HfMod* mod, uint32_t carrier, const HfDeck* deck)
{
    DkCarrier* c = DkRow(carrier);
    if (c == NULL) return -1;
    DkDeck* k = &c->deck[deck->index];
    const int fresh = !k->def.on;
    if (k->def.joint != deck->joint) k->wasOk = k->read = 0;
    k->def = *deck;
    k->mod = mod;
    return fresh;
}

static void DkOff(uint32_t carrier, uint32_t index)
{
    if (!MvDecked(carrier)) return;
    DkCarrier* c = DkRow(carrier);
    memset(&c->deck[index], 0, sizeof c->deck[index]);
    DkTidy(c);
}

/* SDK 107, deck_set. 0 done, 1 refused. */
static int ApiDeckSet(HfMod* mod, uint32_t carrier, const HfDeck* deck)
{
    if (!WcGameThread(mod, "deck_set") || MvInDrive(mod, "deck_set")) return 1;
    const char* why = carrier ? DkRefusal(deck) : "no carrier";
    int fresh = 0;
    if (!why)
    {
        AcquireSRWLockExclusive(&g_mvLock);
        if (!deck->on) DkOff(carrier, deck->index);
        else if ((fresh = DkPut(mod, carrier, deck)) < 0) why = "8 carriers have decks already";
        ReleaseSRWLockExclusive(&g_mvLock);
    }
    if (why) ApiLog(mod, "deck_set(%u): refused: %s", carrier, why);
    else if (fresh > 0)
        ApiLog(mod, "deck_set(%u): deck %u, %.1f x %.1f m: planes, helicopters and hovers can stand on it", carrier, deck->index,
            (double)(2 * deck->half[0]), (double)(2 * deck->half[1]));
    return why != NULL;
}

/* SDK 107, deck_place. 0 done, 1 refused. */
static int ApiDeckPlace(HfMod* mod, uint32_t entity, uint32_t carrier, uint32_t index, float x, float y, float yaw)
{
    if (!WcGameThread(mod, "deck_place") || MvInDrive(mod, "deck_place")) return 1;
    const char* why = index < HF_DECKS && isfinite(x + y + yaw) ? NULL : "index 0 .. 15, x, y and yaw numbers";
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = why ? NULL : MvUnitOf(entity);
    const uint32_t mode = m != NULL ? g_mvDefs[m->def - 1].def.mode : 0;
    if (!why && (m == NULL || (!MvFlier(mode) && mode != HF_MOVE_HOVER))) why = "not a plane, helicopter or hover of add_mover";
    else if (!why && MvElsewhere(m)) why = "another machine moves it: place it there";
    if (!why)
    {
        MvDeck* s = &m->deck;
        s->placed = 1; s->toCarrier = carrier; s->toIndex = index;
        s->to[0] = x; s->to[1] = y; s->toYaw = MvWrap(yaw);
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    if (why) ApiLog(mod, "deck_place(%u): refused: %s", entity, why);
    return why != NULL;
}

/* SDK 107, deck_state. 1 on a deck with *state filled, 0 not. */
static int ApiDeckState(HfMod* mod, uint32_t entity, HfDeckState* state)
{
    (void)mod;
    if (g_mvPushThread == GetCurrentThreadId() || state == NULL || state->size < sizeof *state) return 0;
    AcquireSRWLockShared(&g_mvLock);
    const MvUnit* m = MvUnitOf(entity);
    const int on = m != NULL && m->unit && DkOn(m, &g_mvDefs[m->def - 1].def);
    if (on)
    {
        const MvDeck* s = &m->deck;
        *state = (HfDeckState){sizeof *state, s->carrier, s->index, s->held, s->at[0], s->at[1], s->yaw, s->gap, s->speed};
    }
    ReleaseSRWLockShared(&g_mvLock);
    return on;
}

/* A mod taken out live. Under g_mvLock. */
static void DkForget(const HfMod* mod)
{
    for (int i = 0; i < DK_CARRIERS; i++)
    {
        if (!g_dk[i].entity) continue;
        for (int k = 0; k < HF_DECKS; k++) if (g_dk[i].deck[k].mod == mod) memset(&g_dk[i].deck[k], 0, sizeof g_dk[i].deck[k]);
        DkTidy(&g_dk[i]);
    }
}

#define DK_API ApiDeckSet, ApiDeckPlace, ApiDeckState
