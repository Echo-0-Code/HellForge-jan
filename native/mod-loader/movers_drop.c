/* SDK 93, add_orbital_drop: a stratagem whose payload is {vehicle, 0} makes the vehicle its own transport, and the game
 * spawns it 800 m over its spot with nothing to hold it: it fell through the ground (docs/modding/orbital-drop.md).
 * HellForge starts it straight above level ground near the spot, lets it fall at a set speed and brakes it, as retro
 * rockets would. DrPlan and DrStep hold the maths and read no game state. Included by movers.c after movers_fly_in.c. */

#define DR_SIDE 33           /* the search's heights: DR_SIDE x DR_SIDE at most */
#define DR_ROOF 10.0f        /* metres off the spot's height a place may lie: a roof is no ground */
#define DR_RAYS 1800         /* the search's rays before it takes the best place it has: about 1000 for the grid, 113 a close look */
#define DR_BODY_S 0.5f       /* seconds a new unit gets for its physics body to appear */
#define DR_LONGEST 90.0f     /* seconds, and it is let go wherever it is */
#define DR_REACH 1600.0f
/* m/s one update adds as it starts to fall. A vehicle whose speed changes by 10 to 20 m/s between two updates (its
 * VehicleMotion record, +0x128) takes impact damage from the game (0x7152F0): 90 m/s at once cost it 221 health. */
#define DR_START 4.0f
#define DR_VEHICLES 64       /* vehicles it keeps clear of */
#define DR_CIRCLE 0.75f      /* a dropped vehicle's hull fills this share of its landing circle: only its feet reach farther */
#define DR_HULL 5.0f         /* metres round any other vehicle's middle, when its mover says no more */

typedef struct DrRow { HfMod* mod; HfOrbitalDropDef def; } DrRow;
typedef struct DrWait { uint32_t entity; float spot[3], fills; } DrWait;
typedef struct DrSeen { float w[16], v[3], om[3], rise; } DrSeen; /* its root's pose, its body's speeds, and m/s up */
typedef struct DrNow { float v, gap; } DrNow; /* m/s up, and its feet over what is under them */
static DrRow g_drRows[MV_DEFS];
static void* g_drRowsNext[MV_DEFS]; /* live_slots.c */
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

/* The search round a spot: each place on a square grid with the lowest and highest ground read inside its circle so far.
 * A place is at least that rough, so one is dropped only for ground that really lies under it. The game thread's. */
static struct { DrSpread under[DR_SIDE * DR_SIDE]; uint8_t looked[DR_SIDE * DR_SIDE]; float step, rough, crowd; int rays; } g_drGrid; /* rough, crowd: of the place taken */

/* The vehicles near the spot, x, y and the metres round it each fills. Rays can't say: they pass whatever has a side, and the
 * second Anansi stood on the first one's deck (run 367, 23 Dec). The game thread's. */
static struct { float x, y, r; } g_drVehicles[DR_VEHICLES];
static uint32_t g_drVehicleCount;

static void DrVehicle(float x, float y, float r)
{
    if (g_drVehicleCount == DR_VEHICLES) return;
    g_drVehicles[g_drVehicleCount].x = x; g_drVehicles[g_drVehicleCount].y = y; g_drVehicles[g_drVehicleCount++].r = r;
}

/* How many metres one landing at x, y would come too close to the vehicle it comes closest to; 0: to none. */
static float DrCrowd(const HfOrbitalDropDef* d, float x, float y)
{
    float most = 0;
    for (uint32_t i = 0; i < g_drVehicleCount; i++)
        most = fmaxf(most, d->radius + g_drVehicles[i].r - hypotf(x - g_drVehicles[i].x, y - g_drVehicles[i].y));
    return most;
}

/* Ground read at x, y off the spot: every place with it inside its circle counts it. */
static void DrTake(const HfOrbitalDropDef* d, float x, float y, float z)
{
    const float r = d->radius + 0.01f, step = g_drGrid.step;
    const int half = DR_SIDE / 2, x0 = (int)fmaxf(ceilf((x - r) / step), (float)-half), x1 = (int)fminf(floorf((x + r) / step), (float)half);
    const int y0 = (int)fmaxf(ceilf((y - r) / step), (float)-half), y1 = (int)fminf(floorf((y + r) / step), (float)half);
    for (int j = y0; j <= y1; j++)
        for (int i = x0; i <= x1; i++)
        {
            const float dx = (float)i * step - x, dy = (float)j * step - y;
            if (dx * dx + dy * dy > r * r) continue;
            DrSpread* s = &g_drGrid.under[(j + half) * DR_SIDE + i + half];
            s->low = fminf(s->low, z); s->high = fmaxf(s->high, z);
        }
}

static void DrAt(int cell, float out[2])
{
    out[0] = (float)(cell % DR_SIDE - DR_SIDE / 2) * g_drGrid.step;
    out[1] = (float)(cell / DR_SIDE - DR_SIDE / 2) * g_drGrid.step;
}

static void DrHeights(const HfOrbitalDropDef* d, const float spot[3], const BrMap* map, FiGroundFn ground)
{
    g_drGrid.step = (d->search + d->radius) / (float)(DR_SIDE / 2);
    g_drGrid.rays = 0;
    memset(g_drGrid.looked, 0, sizeof g_drGrid.looked);
    for (int c = 0; c < DR_SIDE * DR_SIDE; c++) g_drGrid.under[c] = (DrSpread){1e9f, -1e9f};
    for (int c = 0; c < DR_SIDE * DR_SIDE; c++)
    {
        float o[2];
        DrAt(c, o);
        if (hypotf(o[0], o[1]) > d->search + d->radius + g_drGrid.step) continue;
        const float x = spot[0] + o[0], y = spot[1] + o[1];
        const int off = map != NULL && fmaxf(fabsf(x - map->middle), fabsf(y - map->middle)) > map->half - FI_EDGE;
        DrTake(d, o[0], o[1], off ? -1e9f : ground(x, y, spot[2] + 600));
        g_drGrid.rays += !off;
    }
}

/* The place to look at next: the nearest that may be level enough, with none the least rough, and one too close to a vehicle
 * only when all are and none is taken yet: the least close. -1: none can be landed on. */
static int DrNext(const HfOrbitalDropDef* d, const float from[3], float* rough)
{
    int next = -1;
    float best = 1e9f;
    for (int c = 0; c < DR_SIDE * DR_SIDE; c++)
    {
        float o[2];
        DrAt(c, o);
        const float away = hypotf(o[0], o[1]), least = DrRough(&g_drGrid.under[c], from[2]);
        if (g_drGrid.looked[c] || away > d->search || least >= 1e9f) continue;
        const float close = DrCrowd(d, from[0] + o[0], from[1] + o[1]);
        if (close > 0 && g_drGrid.rough < 1e9f) continue;
        const float worth = (least <= d->uneven ? away : 1000 + least) + (close > 0 ? 1e4f + 1e4f * close : 0);
        if (worth < best) { best = worth; next = c; *rough = least; }
    }
    return next;
}

/* A place looked at closely, by rays a sixth of its radius apart, until it proves rougher than `most`: how rough it is.
 * `z` gets its middle's height. */
static float DrClose(const HfOrbitalDropDef* d, const float from[3], const float at[2], float most, FiGroundFn ground, float* z)
{
    const float step = d->radius / 6;
    DrSpread s = {1e9f, -1e9f};
    for (int k = 0; k < 13 * 13; k++)
    {
        const int n = (k + 13 * 6 + 6) % (13 * 13); /* its middle first */
        const float dx = (float)(n % 13 - 6) * step, dy = (float)(n / 13 - 6) * step;
        if (hypotf(dx, dy) > d->radius + 0.01f) continue;
        const float h = ground(from[0] + at[0] + dx, from[1] + at[1] + dy, from[2] + 600);
        g_drGrid.rays++;
        DrTake(d, at[0] + dx, at[1] + dy, h);
        if (k == 0) *z = h;
        s.low = fminf(s.low, h); s.high = fmaxf(s.high, h);
        if (DrRough(&s, from[2]) > most) break;
    }
    return DrRough(&s, from[2]);
}

/* Moves `spot` to the place `at` off `from` when that is less rough, no closer to a vehicle and inside the map. */
static void DrTry(const HfOrbitalDropDef* d, const float from[3], const float at[2], float spot[3], const BrMap* map, FiGroundFn ground)
{
    const float x = from[0] + at[0], y = from[1] + at[1];
    float z = from[2];
    if (hypotf(at[0], at[1]) > d->search || DrCrowd(d, x, y) > DrCrowd(d, spot[0], spot[1])) return;
    if (map != NULL && fmaxf(fabsf(x - map->middle), fabsf(y - map->middle)) + d->radius > map->half - FI_EDGE) return;
    const float rough = DrClose(d, from, at, g_drGrid.rough, ground, &z);
    if (rough >= g_drGrid.rough) return;
    g_drGrid.rough = rough;
    spot[0] = x; spot[1] = y; spot[2] = z;
}

/* No level place on the grid: looks between its places too, round the one taken, in steps that halve. */
static void DrRefine(const HfOrbitalDropDef* d, const float from[3], float spot[3], const BrMap* map, FiGroundFn ground)
{
    for (float step = g_drGrid.step / 2; step > 0.7f && g_drGrid.rough < 1e9f && g_drGrid.rough > d->uneven; step /= 2)
    {
        const float round[2] = {spot[0] - from[0], spot[1] - from[1]};
        for (int k = 0; k < 9; k++)
        {
            const float at[2] = {round[0] + (float)(k % 3 - 1) * step, round[1] + (float)(k / 3 - 1) * step};
            if (k != 4) DrTry(d, from, at, spot, map, ground);
        }
    }
}

/* Moves `spot` to the nearest place that is level enough, or the least rough one looked at: the metres it moved. */
static float DrPlan(const HfOrbitalDropDef* d, float spot[3], const BrMap* map, FiGroundFn ground)
{
    const float from[3] = {spot[0], spot[1], spot[2]};
    float best = g_drGrid.rough = 1e9f;
    DrHeights(d, from, map, ground);
    while (best > d->uneven)
    {
        float least = 0, at[2], z = from[2];
        const int c = DrNext(d, from, &least), last = g_drGrid.rays > DR_RAYS;
        if (c < 0 || least >= best || (last && best < 1e9f)) break;
        DrAt(c, at);
        const int hopeful = least <= d->uneven && !last;
        const float rough = DrClose(d, from, at, hopeful ? d->uneven : 1e9f, ground, &z);
        if (hopeful && rough > d->uneven) continue; /* DrTake has marked it: from now on it is one of the rough ones */
        g_drGrid.looked[c] = 1;
        if (rough < best) { best = g_drGrid.rough = rough; spot[0] = from[0] + at[0]; spot[1] = from[1] + at[1]; spot[2] = z; }
        if (last) break;
    }
    DrRefine(d, from, spot, map, ground);
    g_drGrid.crowd = DrCrowd(d, spot[0], spot[1]);
    return hypotf(spot[0] - from[0], spot[1] - from[1]);
}

/* ---- the fall ---- */

/* It is down to land_speed this high up: a rise inside its circle meets it no faster. */
static float DrPad(const HfOrbitalDropDef* d) { return fminf(d->uneven, 3.0f) + 0.5f; }

/* The slow last stretch's even braking, m/s2, from approach_speed at approach_height to land_speed at the pad. */
static float DrEase(const HfOrbitalDropDef* d)
{
    return d->approach_height > 0 ? (d->approach_speed * d->approach_speed - d->land_speed * d->land_speed) / (2 * (d->approach_height - DrPad(d))) : 0.0f;
}

static int DrEasing(const HfOrbitalDropDef* d, float gap) { return d->approach_height > 0 && gap <= d->approach_height; }

/* m/s down it should have with its feet `gap` over the ground. */
static float DrPace(const HfOrbitalDropDef* d, float gap)
{
    if (DrEasing(d, gap)) return sqrtf(d->land_speed * d->land_speed + 2 * DrEase(d) * fmaxf(gap - DrPad(d), 0));
    const float end = d->approach_height > 0 ? d->approach_speed : d->land_speed;      /* what the hard braking brings it to, */
    const float at = d->approach_height > 0 ? d->approach_height : DrPad(d);           /* and where */
    return fminf(d->speed, sqrtf(end * end + 2 * d->brake * fmaxf(gap - at, 0)));
}

/* m/s down this update adds to a start that has added `given` so far; 0 or less: it is as fast as it should be. */
static float DrStart(const HfOrbitalDropDef* d, float gap, float given)
{
    return fminf(DR_START, DrPace(d, gap) - given);
}

/* Its rockets' share: none while it falls, all while it brakes, its weight and the gentle braking in a slow last stretch,
 * its weight at the end. */
static float DrBurn(const HfOrbitalDropDef* d, float gap)
{
    if (gap <= DrPad(d)) return MV_G / (MV_G + d->brake);
    if (DrEasing(d, gap)) return fminf((MV_G + DrEase(d)) / (MV_G + d->brake), 1.0f);
    return DrPace(d, gap) < d->speed ? 1.0f : 0.0f;
}

/* The push up it needs, m/s2 with its weight in it. */
static float DrStep(const HfOrbitalDropDef* d, const DrNow* now, float dt)
{
    const float pace = DrPace(d, now->gap);
    const float brake = pace < d->speed && now->gap > DrPad(d) ? DrEasing(d, now->gap) ? DrEase(d) : d->brake : 0;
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

/* The metres round its middle a vehicle fills. */
static float DrFills(uint32_t entity, uint64_t resource)
{
    const LONG row = DrRowOf(resource);
    const MvUnit* m = MvUnitOf(entity);
    return row >= 0 ? DR_CIRCLE * g_drRows[row].def.radius : m && m->def ? fmaxf(DR_HULL, g_mvDefs[m->def - 1].def.reach) : DR_HULL;
}

static int (*g_drPosition)(uint32_t unit, float position[3]) = EvpUnitPosition; /* the fixture's own positions, else the unit registry's */
static void DrListed(uintptr_t game, uint32_t entity)
{
    uint32_t unit = 0;
    float at[3];
    const uint64_t resource = EvpAlive(entity) ? EvpEntityResource(game, entity, &unit) : 0;
    if (resource && g_drPosition(unit, at)) DrVehicle(at[0], at[1], DrFills(entity, resource));
}

/* Lists every vehicle and mech in the mission but `entity`, whole or wrecked: the entities of the game's vehicle manager. One
 * still falling is over its own spot; one that has no unit yet is in g_drWaiting. */
static void DrListVehicles(uintptr_t game, uint32_t entity)
{
    uintptr_t vehicles;
    GameMap map;
    g_drVehicleCount = 0;
    for (int i = 0; i < FI_WAITING; i++)
    {
        const DrWait* w = &g_drWaiting[i];
        if (w->entity && w->entity != entity && EvpAlive(w->entity)) DrVehicle(w->spot[0], w->spot[1], w->fills);
    }
    if (!game || !EvpPtr(game + SK_VEHICLES, &vehicles) || !GameMapHeader(vehicles + 0x38, &map)) return;
    for (uint32_t i = 0; i < map.capacity && i < 4096; i++)
    {
        uint32_t at[2]; /* entity, index */
        if (SafeRead((uintptr_t)map.buckets + (uintptr_t)i * 8, at, 8)) return;
        if (at[0] != map.empty && at[0] != entity) DrListed(game, at[0]);
    }
}

/* A roughness for the log: "none" where the place can't be landed on. */
static const char* DrMetres(char text[16], float rough)
{
    if (rough < 1e9f) snprintf(text, 16, "%.1f m", (double)rough); else strcpy(text, "none");
    return text;
}

/* The vehicle's spawn block, before the game reads it: straight above its place, upright, the way the drop faces. */
static void DrDeliver(const DrRow* row, uint32_t entity, uint8_t* info)
{
    float pose[16], spot[3];
    BrMap map;
    memcpy(pose, info + 8, 64);
    if (!FiSpotUnder(pose, spot)) { ApiLog(row->mod, "orbital drop: entity %u: no landing spot found; it falls as the game has it", entity); return; }
    DrListVehicles(ApiModuleBase("game.dll", NULL), entity);
    const float beacon = spot[2], moved = DrPlan(&row->def, spot, FiMap(&map), DrDryGround), facing[2] = {pose[4], pose[5]};
    const float start[3] = {spot[0], spot[1], spot[2] + row->def.stand + row->def.from_height};
    EsFacingPose(pose, start, facing);
    memcpy(info + 8, pose, 64);
    DrWait* wait = &g_drWaiting[g_drNext++ % FI_WAITING];
    wait->entity = entity;
    memcpy(wait->spot, spot, 12);
    wait->fills = DR_CIRCLE * row->def.radius;
    char there[16], first[16];
    ApiLog(row->mod, "orbital drop: entity %u falls to %.1f %.1f %.1f, %.0f m from its beacon's spot; ground there within %s, at the spot %s, allowed %.1f, %u vehicles out (%d rays)", entity,
        (double)spot[0], (double)spot[1], (double)spot[2], (double)moved, DrMetres(there, g_drGrid.rough),
        DrMetres(first, DrRough(&g_drGrid.under[DR_SIDE * DR_SIDE / 2], beacon)), (double)row->def.uneven, g_drVehicleCount, g_drGrid.rays);
    if (g_drGrid.crowd > 0)
        ApiLog(row->mod, "orbital drop: entity %u: no place is clear of all %u vehicles; it lands %.1f m closer to one than it should", entity, g_drVehicleCount, (double)g_drGrid.crowd);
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

/* The slow last stretch, and whether the braking before it fits inside the fall. */
static const char* DrBrakingRefusal(HfOrbitalDropDef* d)
{
    float end = DrPad(d); /* how high up the hard braking is over */
    if (d->approach_height != 0)
    {
        MvOr(&d->approach_speed, 5);
        if (!AiIn(d->approach_height, 5, 100) || !AiIn(d->approach_speed, d->land_speed, d->speed)) return "approach_height 0 or 5 .. 100, approach_speed land_speed .. speed";
        end = d->approach_height;
    }
    return d->speed * d->speed / (2 * d->brake) + end > d->from_height ? "it can't stop from speed with brake inside from_height" : NULL;
}

/* *d from the mod's values with the defaults; c: the mover it is for, NULL when it isn't this mod's. */
static const char* DrRefusal(const HfOrbitalDropDef* in, const MvConf* c, HfOrbitalDropDef* d)
{
    if (in == NULL || in->size < offsetof(HfOrbitalDropDef, approach_height) || in->entity == 0) return "no HfOrbitalDropDef, its size or its entity";
    if (c == NULL) return "add_mover it first, from this mod";
    if (MvFlier(c->mode) || MvModeOf(c->mode)->vessel) return "not for a helicopter, plane or boat";
    if (c->hover.mass <= 0) return "its add_mover needs body.mass, its physics body's kg";
    memset(d, 0, sizeof *d);
    memcpy(d, in, in->size < sizeof *d ? in->size : sizeof *d); /* an older one has no last stretch */
    MvOr(&d->from_height, 800); MvOr(&d->speed, 90); MvOr(&d->brake, 18); MvOr(&d->land_speed, 3);
    MvOr(&d->radius, 8); MvOr(&d->uneven, d->radius * 0.25f); MvOr(&d->search, 40);
    if (!AiIn(d->from_height, 100, 1500) || !AiIn(d->speed, 20, 95) || !AiIn(d->brake, 5, 60)) return "from_height 100 .. 1500, speed 20 .. 95, brake 5 .. 60";
    if (!AiIn(d->land_speed, 0.5f, 8) || !AiIn(d->stand, -2, 20)) return "land_speed 0.5 .. 8, stand -2 .. 20";
    if (!AiIn(d->radius, 2, 30) || !AiIn(d->uneven, 0.2f, 10) || !AiIn(d->search, 1, 100)) return "radius 2 .. 30, uneven 0.2 .. 10, search 1 .. 100";
    return DrBrakingRefusal(d);
}

/* 0 done, 1 refused (logged). A second one for the entity replaces the first. */
static int ApiAddOrbitalDrop(HfMod* mod, const HfOrbitalDropDef* in)
{
    if (MvInDrive(mod, "add_orbital_drop")) return 1;
    HfOrbitalDropDef d;
    const LONG slot = in != NULL && in->size >= offsetof(HfOrbitalDropDef, approach_height) ? MvSlotOf(in->entity, g_mvDefCount) : -1;
    const MvDef* def = slot >= 0 ? MvDefFor(mod, slot) : NULL;
    const char* why = DrRefusal(in, def != NULL && def->mod == mod ? &def->def : NULL, &d);
    if (why == NULL && !FiListens()) why = "call-ins can't be heard (see above)";
    if (why != NULL) { ApiLog(mod, "add_orbital_drop: refused: %s", why); return 1; }
    AcquireSRWLockExclusive(&g_mvLock);
    LONG at = 0;
    while (at < g_drCount && g_drRows[at].def.entity != d.entity) at++;
    const DrRow row = {mod, d}; /* a row a mover: there are never more */
    const int done = SlotRowPut(mod, &g_drRows[at], &row, sizeof row, &g_drRowsNext[at]);
    if (at == g_drCount) InterlockedExchange(&g_drCount, at + 1);
    ReleaseSRWLockExclusive(&g_mvLock);
    if (!done) { ApiLog(mod, "add_orbital_drop: refused: out of memory"); return 1; }
    ApiLog(mod, "add_orbital_drop(%016llx): called in without a transport, it falls %.0f m at %.0f m/s and brakes over the last %.0f m", (unsigned long long)d.entity,
        (double)d.from_height, (double)d.speed, (double)(d.speed * d.speed / (2 * d.brake) + DrPad(&d)));
    if (d.approach_height > 0) ApiLog(mod, "add_orbital_drop(%016llx): the last %.0f m at %.0f m/s at most, easing to %.1f", (unsigned long long)d.entity, (double)d.approach_height, (double)d.approach_speed, (double)d.land_speed);
    return 0;
}

/* MvForget's part for the drops (live_slots.c). */
static void DrForget(const HfMod* mod)
{
    for (LONG i = 0; i < g_drCount; i++) SlotRowForget(mod, &g_drRows[i], sizeof g_drRows[i], &g_drRowsNext[i]);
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
