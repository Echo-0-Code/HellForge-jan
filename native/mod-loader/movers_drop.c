/* SDK 93, add_orbital_drop: a stratagem whose payload is {vehicle, 0} makes the vehicle its own transport, and the game
 * spawns it 800 m over its spot with nothing to hold it: it fell through the ground (docs/modding/orbital-drop.md).
 * HellForge starts it straight above level ground near the spot, lets it fall at a set speed and brakes it, as retro
 * rockets would. DrPlan and DrStep hold the maths and read no game state. Included by movers.c after movers_fly_in.c. */

#define DR_SIDE 33           /* the search's heights: DR_SIDE x DR_SIDE at most */
#define DR_ROOF 10.0f        /* metres off the spot's height a place may lie: a roof is no ground */
#define DR_TRIES 12          /* places looked at closely before the least rough one is taken */
#define DR_BODY_S 0.5f       /* seconds a new unit gets for its physics body to appear */
#define DR_LONGEST 90.0f     /* seconds, and it is let go wherever it is */
#define DR_REACH 1600.0f
/* m/s one update adds as it starts to fall. A vehicle whose speed changes by 10 to 20 m/s between two updates (its
 * VehicleMotion record, +0x128) takes impact damage from the game (0x7152F0): 90 m/s at once cost it 221 health. */
#define DR_START 4.0f

typedef struct DrRow { HfMod* mod; HfOrbitalDropDef def; } DrRow;
typedef struct DrWait { uint32_t entity; float spot[3]; } DrWait;
typedef struct DrSeen { float w[16], v[3], om[3], rise; } DrSeen; /* its root's pose, its body's speeds, and m/s up */
typedef struct DrNow { float v, gap; } DrNow; /* m/s up, and its feet over what is under them */
static DrRow g_drRows[MV_DEFS];
static DrWait g_drWaiting[FI_WAITING]; /* spawned, not yet a mover's unit: the game thread's */
static uint32_t g_drNext;
static struct { HfMod* mod; uint32_t type; float at[3]; } g_drBlasts[FI_WAITING]; /* landings of one update */
static uint32_t g_drBlastCount;

static LONG DrRowOf(uint64_t resource)
{
    for (LONG i = 0; i < g_drCount; i++) if (g_drRows[i].def.entity == resource && !ModGone(g_drRows[i].mod)) return i;
    return -1;
}

/* ---- where it lands ---- */

/* The spread of the ground's heights in a circle; 1e9 when a ray finds none or one is off the spot's level. */
typedef struct DrSpread { float low, high; } DrSpread;
static float DrRough(const DrSpread* s, float level)
{
    return s->low > level - DR_ROOF && s->high < level + DR_ROOF ? s->high - s->low : 1e9f;
}

/* A place looked at closely, by rays a sixth of its radius apart. `z` gets its middle's height, `odd` what stands out
 * most there, such as a rock. */
static float DrClose(const HfOrbitalDropDef* d, const float at[2], float level, FiGroundFn ground, float* z, float odd[2])
{
    static float seen[13 * 13][3];
    const float step = d->radius / 6;
    int count = 0;
    float sum = 0, most = -1;
    DrSpread s = {1e9f, -1e9f};
    for (int k = 0; k < 13 * 13; k++)
    {
        const float dx = (float)(k % 13 - 6) * step, dy = (float)(k / 13 - 6) * step;
        if (hypotf(dx, dy) > d->radius + 0.01f) continue;
        float* p = seen[count++];
        p[0] = at[0] + dx; p[1] = at[1] + dy; p[2] = ground(p[0], p[1], level + 600);
        s.low = fminf(s.low, p[2]); s.high = fmaxf(s.high, p[2]);
        sum += p[2];
        if (k == 13 * 6 + 6) *z = p[2];
    }
    for (int k = 0; k < count; k++)
    {
        const float off = fabsf(seen[k][2] - sum / (float)count);
        if (off > most) { most = off; memcpy(odd, seen[k], 8); }
    }
    return DrRough(&s, level);
}

/* The search round a spot: heights and how rough each place is, on a square grid. The game thread's. */
static struct { float height[DR_SIDE * DR_SIDE], rough[DR_SIDE * DR_SIDE], step; } g_drGrid;
static void DrAt(int cell, float out[2])
{
    out[0] = (float)(cell % DR_SIDE - DR_SIDE / 2) * g_drGrid.step;
    out[1] = (float)(cell / DR_SIDE - DR_SIDE / 2) * g_drGrid.step;
}

static void DrHeights(const HfOrbitalDropDef* d, const float spot[3], const BrMap* map, FiGroundFn ground)
{
    for (int c = 0; c < DR_SIDE * DR_SIDE; c++)
    {
        float o[2];
        DrAt(c, o);
        const float x = spot[0] + o[0], y = spot[1] + o[1];
        const int off = map != NULL && fmaxf(fabsf(x - map->middle), fabsf(y - map->middle)) > map->half - FI_EDGE;
        g_drGrid.height[c] = off || hypotf(o[0], o[1]) > d->search + d->radius + g_drGrid.step ? -1e9f : ground(x, y, spot[2] + 600);
    }
}

/* How rough the place about a cell is, by the grid's heights. */
static float DrCell(const HfOrbitalDropDef* d, int cell, float level)
{
    float at[2], o[2];
    DrAt(cell, at);
    if (hypotf(at[0], at[1]) > d->search) return 1e9f;
    DrSpread s = {g_drGrid.height[cell], g_drGrid.height[cell]};
    for (int c = 0; c < DR_SIDE * DR_SIDE; c++)
    {
        DrAt(c, o);
        if (hypotf(o[0] - at[0], o[1] - at[1]) > d->radius + 0.01f) continue;
        s.low = fminf(s.low, g_drGrid.height[c]); s.high = fmaxf(s.high, g_drGrid.height[c]);
    }
    return DrRough(&s, level);
}

/* The cell to look at next: the nearest level enough, with none the least rough. -1: none can be landed on. */
static int DrNext(const HfOrbitalDropDef* d)
{
    int next = -1;
    float best = 1e9f;
    for (int c = 0; c < DR_SIDE * DR_SIDE; c++)
    {
        float o[2];
        DrAt(c, o);
        const float rough = g_drGrid.rough[c], worth = rough <= d->uneven ? hypotf(o[0], o[1]) : 1000 + rough;
        if (rough < 1e9f && worth < best) { best = worth; next = c; }
    }
    return next;
}

/* No place with this point inside its circle is better than `rough`. */
static void DrAvoid(const HfOrbitalDropDef* d, const float from[3], const float odd[2], float rough)
{
    for (int c = 0; c < DR_SIDE * DR_SIDE; c++)
    {
        float o[2];
        DrAt(c, o);
        if (hypotf(from[0] + o[0] - odd[0], from[1] + o[1] - odd[1]) <= d->radius) g_drGrid.rough[c] = fmaxf(g_drGrid.rough[c], rough);
    }
}

/* Moves `spot` to the nearest place that is level enough, or the least rough one looked at: the metres it moved. */
static float DrPlan(const HfOrbitalDropDef* d, float spot[3], const BrMap* map, FiGroundFn ground)
{
    const float from[3] = {spot[0], spot[1], spot[2]};
    g_drGrid.step = fmaxf(d->radius * 0.5f, (d->search + d->radius) / (float)(DR_SIDE / 2));
    DrHeights(d, from, map, ground);
    for (int c = 0; c < DR_SIDE * DR_SIDE; c++) g_drGrid.rough[c] = DrCell(d, c, from[2]);
    float best = 1e9f;
    for (int k = 0; k < DR_TRIES && best > d->uneven; k++)
    {
        const int c = DrNext(d);
        if (c < 0) break;
        g_drGrid.rough[c] = 1e9f; /* not again */
        float at[2], odd[2], z = from[2];
        DrAt(c, at);
        at[0] += from[0]; at[1] += from[1];
        const float rough = DrClose(d, at, from[2], ground, &z, odd);
        if (rough > d->uneven) DrAvoid(d, from, odd, rough);
        if (rough < best) { best = rough; spot[0] = at[0]; spot[1] = at[1]; spot[2] = z; }
    }
    return hypotf(spot[0] - from[0], spot[1] - from[1]);
}

/* ---- the fall ---- */

/* It is down to land_speed this high up: a rise inside its circle meets it no faster. */
static float DrPad(const HfOrbitalDropDef* d) { return fminf(d->uneven, 3.0f) + 0.5f; }

/* m/s down it should have with its feet `gap` over the ground. */
static float DrPace(const HfOrbitalDropDef* d, float gap)
{
    return fminf(d->speed, sqrtf(d->land_speed * d->land_speed + 2 * d->brake * fmaxf(gap - DrPad(d), 0)));
}

/* m/s down this update adds to a start that has added `given` so far; 0 or less: it is as fast as it should be. */
static float DrStart(const HfOrbitalDropDef* d, float gap, float given)
{
    return fminf(DR_START, DrPace(d, gap) - given);
}

/* Its rockets' share: none while it falls, all while it brakes, its weight at the end. */
static float DrBurn(const HfOrbitalDropDef* d, float gap)
{
    return gap <= DrPad(d) ? MV_G / (MV_G + d->brake) : DrPace(d, gap) < d->speed ? 1.0f : 0.0f;
}

/* The push up it needs, m/s2 with its weight in it. */
static float DrStep(const HfOrbitalDropDef* d, const DrNow* now, float dt)
{
    const float pace = DrPace(d, now->gap), brake = pace < d->speed && now->gap > DrPad(d) ? d->brake : 0;
    return MvClamp(MV_G + brake + fminf(8.0f, 0.5f / dt) * (-pace - now->v), 0, MV_G + 3 * d->brake);
}

/* 1 once it stands on something: its feet are there, or it no longer sinks. */
static int DrStands(MvDrop* s, const HfOrbitalDropDef* d, const DrNow* now, float dt)
{
    s->still = now->v > -0.4f * d->land_speed ? s->still + dt : 0;
    return now->gap < 0.05f || s->still > (now->gap < DrPad(d) + 1 ? 0.15f : 1.0f);
}

/* Pushes its body to the speed it should have, over its spot, level and without spin. */
static void DrPushBody(MvUnit* m, const MvDef* def, const HfOrbitalDropDef* d, const float w[16], const float v[3], const float om[3], float dt)
{
    MvDrop* s = &m->drop;
    const float mass = def->def.hover.mass;
    if (!s->pushed)
    {
        const float more = DrStart(d, s->height, s->given);
        if (more > 0)
        {
            const float still = s->given > 0 ? 0 : -mass; /* once: a push shows in its speed an update later */
            const float start[3] = {still * v[0], still * v[1], -more * mass};
            s->given += more;
            HvPush(m, start, NULL);
            return;
        }
        s->pushed = 1;
    }
    const float step = fminf(dt, HV_STEP_MOST), k = fminf(4.0f, 0.5f / dt);
    const DrNow now = {v[2], s->height};
    const float up = DrStep(d, &now, dt) - def->def.hover.carried * MV_G;
    const float j[3] = {k * (MvClamp(s->spot[0] - w[12], -5, 5) - v[0]) * mass * step, k * (MvClamp(s->spot[1] - w[13], -5, 5) - v[1]) * mass * step, up * mass * step};
    static const float level[3] = {0, 0, 1};
    MvConf c = def->def;
    c.hover.stiffness = 0.8f; c.hover.damping = 0.8f; c.tilt_limit = 30;
    HvPush(m, j, NULL);
    HvAttitude(m, &c, w, om, level, 0, dt);
}

/* A unit with no physics body: its root is written. */
static void DrMoveRoot(MvUnit* m, const HfOrbitalDropDef* d, float dt)
{
    if (!m->written && !MvParent(m)) return;
    m->pos[2] -= fminf(DrPace(d, m->drop.height) * dt, fmaxf(m->drop.height, 0));
    m->drop.pushed = 1;
    MvSetRoot(m);
}

static void DrLanded(MvUnit* m, const MvDef* def, const HfOrbitalDropDef* d, const float w[16])
{
    m->drop.phase = HF_DROP_DOWN;
    m->drop.burn = m->drop.speed = m->vz = 0;
    if (!m->drop.mine) return;
    m->driver = HF_DRIVER_NONE;
    m->landOk = 0; m->landWait = 0;
    m->placed = 1; /* held from now on (MvPlaced), not from when it lies still: until then a walker slid on its free wheels */
    ApiLog(def->mod, "orbital drop: unit %u is down at %.1f %.1f %.1f after %.1f s, %.1f m over the ground", m->entity, (double)w[12], (double)w[13], (double)w[14],
        (double)m->drop.age, (double)m->drop.height);
    if (!d->explosion || g_drBlastCount >= FI_WAITING) return;
    g_drBlasts[g_drBlastCount].mod = def->mod;
    g_drBlasts[g_drBlastCount].type = d->explosion;
    memcpy(g_drBlasts[g_drBlastCount].at, w + 12, 12);
    g_drBlasts[g_drBlastCount++].at[2] -= m->drop.height + d->stand;
}

/* Landings' explosions, once MvTick has let go of g_mvLock: listeners run inside them. */
static void DrBlasts(void)
{
    for (uint32_t i = 0; i < g_drBlastCount; i++) ApiSpawnExplosion(g_drBlasts[i].mod, g_drBlasts[i].type, g_drBlasts[i].at);
    g_drBlastCount = 0;
}

/* Whether this machine moves it now. One that takes it over goes on from where the unit is. */
static int DrMine(MvUnit* m, const MvDef* def, const float w[16])
{
    MvDrop* s = &m->drop;
    const uint32_t mine = ApiIsAuthority(&g_mvMod, m->entity) == 1;
    if (mine && !s->mine && s->seen)
    {
        s->pushed = 1;
        memcpy(s->spot, w + 12, 12);
        ApiLog(def->mod, "orbital drop: unit %u is this machine's now, %.0f m up: it lands it", m->entity, (double)s->height);
    }
    s->mine = mine;
    return mine != 0;
}

/* Its body, its speed up and its height, read on every machine. 0: nothing to go by yet. */
static int DrLook(MvUnit* m, const MvDef* def, const HfOrbitalDropDef* d, DrSeen* at, float dt)
{
    MvDrop* s = &m->drop;
    if (!ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, at->w) || !isfinite(at->w[12])) return 0;
    if (!m->body || !g_hvResolves(m->body) || g_hvUnit(m->body) != m->unit) m->body = HvReady() ? HvChassis(m) : 0;
    at->rise = s->seen && dt > 1e-4f ? (at->w[14] - s->lastZ) / dt : -d->speed;
    s->lastZ = at->w[14];
    const float ground = HvSurface(m, at->w + 12, DR_REACH), feet = at->w[14] - d->stand;
    s->height = ground > -1e8f ? feet - ground : s->placed ? feet - s->spot[2] : DR_REACH;
    if (DrMine(m, def, at->w) && m->body) { g_hvVelocity(m->body, at->v, at->om); at->rise = at->v[2]; }
    memcpy(m->pos, at->w + 12, 12);
    m->yaw = atan2f(-at->w[4], at->w[5]);
    m->vz = at->rise;
    s->speed = fmaxf(-at->rise, 0);
    s->burn = DrBurn(d, s->height);
    s->phase = s->burn > 0 ? HF_DROP_BRAKING : HF_DROP_FALLING;
    return m->body || s->age > DR_BODY_S;
}

static int DrDown(MvDrop* s, const HfOrbitalDropDef* d, const DrSeen* at, float dt)
{
    const DrNow now = {at->rise, s->height};
    return ((s->pushed || !s->mine) && DrStands(s, d, &now, dt)) || s->age > DR_LONGEST;
}

/* A unit of another machine that was not dropped: a Pelican brings it, or it stood already when it was first seen. */
static int DrOther(const MvUnit* m, const HfOrbitalDropDef* d, int first)
{
    return !m->drop.placed && (MvCarried(m->entity) || (first && m->drop.height < DrPad(d)));
}

/* One update of a unit on its way down, on every machine. 0: it isn't, or no longer. */
static int DrFalls(MvUnit* m, const MvDef* def, float dt)
{
    MvDrop* s = &m->drop;
    if (!s->phase || s->phase == HF_DROP_DOWN) return 0;
    const HfOrbitalDropDef* d = &g_drRows[s->row].def;
    const int first = !s->seen;
    DrSeen at = {0};
    m->status = HF_MOVER_WAITING;
    s->age += dt;
    if (!DrLook(m, def, d, &at, dt)) return 1;
    s->seen = 1;
    if (DrOther(m, d, first)) { s->phase = HF_DROP_NONE; return 0; }
    if (DrDown(s, d, &at, dt)) { DrLanded(m, def, d, at.w); return 0; }
    if (!s->mine) return 1;
    m->driver = HF_DRIVER_ARRIVE;
    if (m->body) DrPushBody(m, def, d, at.w, at.v, at.om, dt);
    else DrMoveRoot(m, d, dt);
    return 1;
}

/* ---- the call-in ---- */

/* The ground there, or nothing where the water over it is deeper than 0.5 m. */
static float DrDryGround(float x, float y, float top)
{
    const float z = FiGround(x, y, top);
    return z > -1e8f && MvWaterAt(x, y, z) > z + 0.5f ? -1e9f : z;
}

/* The vehicle's spawn block, before the game reads it: straight above its place, upright, the way the drop faces. */
static void DrDeliver(const DrRow* row, uint32_t entity, uint8_t* info)
{
    float pose[16], spot[3];
    BrMap map;
    memcpy(pose, info + 8, 64);
    if (!FiSpotUnder(pose, spot)) { ApiLog(row->mod, "orbital drop: entity %u: no landing spot found; it falls as the game has it", entity); return; }
    const float moved = DrPlan(&row->def, spot, FiMap(&map), DrDryGround), facing[2] = {pose[4], pose[5]};
    const float start[3] = {spot[0], spot[1], spot[2] + row->def.stand + row->def.from_height};
    EsFacingPose(pose, start, facing);
    memcpy(info + 8, pose, 64);
    DrWait* wait = &g_drWaiting[g_drNext++ % FI_WAITING];
    wait->entity = entity;
    memcpy(wait->spot, spot, 12);
    ApiLog(row->mod, "orbital drop: entity %u falls to %.1f %.1f %.1f, %.0f m from its beacon's spot", entity, (double)spot[0], (double)spot[1], (double)spot[2], (double)moved);
}

static void DrCalled(uint32_t entity, uint64_t resource, uint8_t* info)
{
    const LONG row = DrRowOf(resource);
    if (row >= 0) DrDeliver(&g_drRows[row], entity, info);
}

/* A new unit of a mover. The caller's machine has its place; the others only follow the fall. */
static void DrSpawned(MvUnit* m, uint64_t resource, int authority)
{
    const LONG row = DrRowOf(resource);
    if (row < 0 || !m->entity) return;
    m->drop.row = (uint32_t)row;
    if (!authority) { m->drop.phase = HF_DROP_FALLING; return; }
    for (int i = 0; i < FI_WAITING; i++)
    {
        if (g_drWaiting[i].entity != m->entity) continue;
        m->drop.phase = HF_DROP_FALLING;
        m->drop.placed = 1;
        memcpy(m->drop.spot, g_drWaiting[i].spot, 12);
        g_drWaiting[i].entity = 0;
        return;
    }
}

/* ---- the API ---- */

/* *d from the mod's values with the defaults; c: the mover it is for, NULL when it isn't this mod's. */
static const char* DrRefusal(const HfOrbitalDropDef* in, const MvConf* c, HfOrbitalDropDef* d)
{
    if (in == NULL || in->size < sizeof *in || in->entity == 0) return "no HfOrbitalDropDef, its size or its entity";
    if (c == NULL) return "add_mover it first, from this mod";
    if (MvFlier(c->mode) || MvModeOf(c->mode)->vessel) return "not for a helicopter, plane or boat";
    if (c->hover.mass <= 0) return "its add_mover needs body.mass, its physics body's kg";
    *d = *in;
    MvOr(&d->from_height, 800); MvOr(&d->speed, 90); MvOr(&d->brake, 18); MvOr(&d->land_speed, 3);
    MvOr(&d->radius, 8); MvOr(&d->uneven, d->radius * 0.25f); MvOr(&d->search, 40);
    if (!AiIn(d->from_height, 100, 1500) || !AiIn(d->speed, 20, 95) || !AiIn(d->brake, 5, 60)) return "from_height 100 .. 1500, speed 20 .. 95, brake 5 .. 60";
    if (!AiIn(d->land_speed, 0.5f, 8) || !AiIn(d->stand, -2, 20)) return "land_speed 0.5 .. 8, stand -2 .. 20";
    if (!AiIn(d->radius, 2, 30) || !AiIn(d->uneven, 0.2f, 10) || !AiIn(d->search, 1, 100)) return "radius 2 .. 30, uneven 0.2 .. 10, search 1 .. 100";
    if (d->speed * d->speed / (2 * d->brake) + DrPad(d) > d->from_height) return "it can't stop from speed with brake inside from_height";
    return NULL;
}

/* 0 done, 1 refused (logged). A second one for the entity replaces the first. */
static int ApiAddOrbitalDrop(HfMod* mod, const HfOrbitalDropDef* in)
{
    if (MvInDrive(mod, "add_orbital_drop")) return 1;
    HfOrbitalDropDef d;
    const LONG slot = in != NULL && in->size >= sizeof *in ? MvSlotOf(in->entity, g_mvDefCount) : -1;
    const MvDef* def = slot >= 0 ? MvDefFor(mod, slot) : NULL;
    const char* why = DrRefusal(in, def != NULL && def->mod == mod ? &def->def : NULL, &d);
    if (why == NULL && !FiListens()) why = "call-ins can't be heard (see above)";
    if (why != NULL) { ApiLog(mod, "add_orbital_drop: refused: %s", why); return 1; }
    AcquireSRWLockExclusive(&g_mvLock);
    LONG at = 0;
    while (at < g_drCount && g_drRows[at].def.entity != d.entity) at++;
    g_drRows[at] = (DrRow){mod, d}; /* a row a mover: there are never more */
    if (at == g_drCount) InterlockedExchange(&g_drCount, at + 1);
    ReleaseSRWLockExclusive(&g_mvLock);
    ApiLog(mod, "add_orbital_drop(%016llx): called in without a transport, it falls %.0f m at %.0f m/s and brakes over the last %.0f m", (unsigned long long)d.entity,
        (double)d.from_height, (double)d.speed, (double)(d.speed * d.speed / (2 * d.brake) + DrPad(&d)));
    return 0;
}

/* 0 with *state filled, 1 when the entity has no add_orbital_drop. */
static int ApiDropState(HfMod* mod, uint32_t entity, HfDropState* state)
{
    if (state == NULL || state->size < sizeof *state || MvInDrive(mod, "drop_state")) return 1;
    HfDropState s = {.size = sizeof s};
    AcquireSRWLockShared(&g_mvLock);
    const MvUnit* m = MvUnitOf(entity);
    const int known = m != NULL && DrRowOf(g_mvDefs[m->def - 1].def.entity) >= 0;
    if (known) { s.phase = m->drop.phase; s.height = m->drop.height; s.speed = m->drop.speed; s.burn = m->drop.burn; s.age = m->drop.age; }
    ReleaseSRWLockShared(&g_mvLock);
    if (!known) return 1;
    *state = s;
    return 0;
}

/* The table's entries of SDK 93 (ApiInit). */
#define DR_API ApiAddOrbitalDrop, ApiDropState, ApiFixedGunSound, ApiEntitySetDown
