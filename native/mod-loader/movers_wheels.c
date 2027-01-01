/* SDK 60: wheeled movers (HF_MOVE_WHEELS, docs/modding/movers.md "Wheeled vehicles"). The game's own vehicle physics
 * moves them: Havok's vehicle kit casts a ray per wheel, springs the suspension, solves tyre friction per axle and runs
 * the engine and gearbox from the vehicle's physics data (game-code/VEHICLE-PHYSICS.md). HellForge adds no pushes. It
 * gives the inputs the game reads (VehicleMotionManager +0x60: steer +right, throttle, brake), a mod's mover_input over
 * the seat's keys, with the driver aids of MvConf.wheels: a steering cut that keeps a full steer under corner_g,
 * and speed governors. It reads the vehicle's state from its pose, and sets live tyre values when asked (the game's
 * vehicle API, game.dll+0x3326320: +0x40 gets a wheel's block, +0x48 sets it; the Whip read them live, 22 Nov).
 * The pure parts (WhSteerCap, WhInputs, WhRead) build in flight-sim too. Included by movers.c after movers_hover.c. */

#define WH_SMOOTH_S 0.15f   /* seconds: speed and turning read from the pose are smoothed this much */
#define WH_TYRES_S 1.0      /* the live tyre values are checked this often (the game may write its own back) */
#define WH_LOCK_DEG 40.0f   /* the FRV's VRS steering lock */
#define WH_HELD 0.3f        /* m/s: a held vehicle slower than this stands */
#define WH_MARGIN_DEG 4.0f  /* the cut lock's margin while the tyres' own slip angle is unknown */
#define WH_UNIT_API SDK_GLOBAL_EngineUnitApi /* slot 0 (unit, mask 0x10, out[16]) -> out[4] the vehicle handle */
#define WH_VEHICLE_API 0x3326320u /* game.dll vehicle API: +0x40 get wheel (vehicle, wheel, float[16]), +0x48 set wheel */

/* The share of a full steer the driver may ask for at `speed`: 1, or what keeps v^2 tan(lock) / wheelbase at corner_g.
 * The cut lock keeps the front tyres' slip angle on top (`slip` degrees, the game's data), since a tyre reaches its
 * grip only at that slip: a smaller margin leaves the front short of its grip, and it barely turns at speed. */
static float WhSteerCap(const MvConf* d, float speed, float slip)
{
    const HfMoverWheels* w = &d->wheels;
    if (!(w->corner_g > 0) || !(w->wheelbase > 0) || !(speed * speed > 0.01f)) return 1.0f;
    const float lock = w->steer_lock > 0 ? w->steer_lock : WH_LOCK_DEG;
    const float margin = w->slip_margin > 0 ? w->slip_margin : w->slip_angle > 0 ? w->slip_angle : slip > 0 ? slip : WH_MARGIN_DEG;
    const float deg = atan2f(w->corner_g * MV_G * w->wheelbase, speed * speed) * MV_RAD + margin;
    return deg >= lock ? 1.0f : deg / lock;
}

/* The inputs the game reads now, from the seat's in[3] (steer +right -1..1, throttle 0..1, brake 0..1) and `speed`
 * (m/s forward, negative backward). A mod's input replaces the seat's: W for throttle, S for a negative one, as a
 * player reverses (the game's automatic lever shifts to reverse when S is held at a stop). */
static void WhInputs(const MvUnit* m, const MvDef* def, float in[3], float speed)
{
    const MvConf* d = &def->def;
    if (m->driver == HF_DRIVER_MOD)
    {
        in[0] = MvClamp(-m->steer, -1, 1);
        in[1] = MvClamp(m->throttle, 0, 1);
        in[2] = MvClamp(-m->throttle, 0, 1);
    }
    if (m->hold)
    {   /* braked against its roll only: S held at a stop would shift the game's automatic lever to reverse */
        in[0] = 0;
        in[1] = speed < -WH_HELD ? MvClamp(-speed, 0, 1) : 0;
        in[2] = speed > WH_HELD ? MvClamp(speed, 0, 1) : 0;
    }
    const float fade = d->wheels.governor_fade; /* SDK 62: was a fixed 1 m/s */
    const float share = MvShare(m), top = d->speed * share, back = d->reverse_speed * share;
    if (d->speed > 0 && speed > top - fade) in[1] *= MvClamp((top - speed) / fade, 0, 1);
    else if (d->speed <= 0) in[1] *= share; /* no governor to lower: less throttle */
    if (d->reverse_speed > 0 && -speed > back - fade && speed < 0) in[2] *= MvClamp((back + speed) / fade, 0, 1); /* in reverse S drives */
    in[0] *= WhSteerCap(d, fabsf(speed), m->whSlip);
}

/* Its state from its root pose w this update (row vectors: x right, y forward, z up): position, heading, pitch and roll,
 * and speed, turning and climb from the change since the last pose, smoothed. */
static void WhRead(MvUnit* m, const float w[16], float dt)
{
    const float yaw = atan2f(-w[4], w[5]);
    if (m->whSeen && dt > 0)
    {
        const float dx = w[12] - m->pos[0], dy = w[13] - m->pos[1], dz = w[14] - m->pos[2], fl = sqrtf(w[4] * w[4] + w[5] * w[5]);
        const float vf = fl > 1e-3f ? (dx * w[4] + dy * w[5]) / (fl * dt) : 0, k = dt / (WH_SMOOTH_S + dt);
        const float run = sqrtf(dx * dx + dy * dy);
        if (fabsf(vf) < 80.0f)
        {
            m->speed += (vf - m->speed) * k;
            m->turning += (MvWrap(yaw - m->yaw) / dt - m->turning) * k;
            m->vz += (dz / dt - m->vz) * k;
            if (run > 0.02f) m->grade += (dz / run * (vf < 0 ? -1.0f : 1.0f) - m->grade) * k;
        }
    }
    memcpy(m->pos, w + 12, 12);
    m->yaw = yaw; m->whSeen = 1;
    m->pitch = asinf(MvClamp(w[6], -1, 1));
    m->roll = asinf(MvClamp(-w[2], -1, 1));
    m->status = HF_MOVER_MOVING;
}

#ifndef HF_FLIGHT_SIM
typedef uint64_t (*WhUnitObjectsFn)(uint32_t unit, uint32_t mask, uint64_t* out);
typedef void (*WhWheelFn)(uint32_t vehicle, uint32_t wheel, float* block);

/* The unit's objects, get wheel and set wheel, from game.dll's pointers to the two APIs. The engine fills those with its own
 * functions, so they lie in helldivers2.exe (0x7E1C20, 0x7E3CF0, 0x7E3E10), which Windows maps below game.dll. 1 when they do. */
static int WhCalls(uintptr_t unitApi, uintptr_t vehicleApi, uintptr_t exe, size_t size, uintptr_t call[3])
{
    uintptr_t units, vehicles;
    if (!EvpPtr(unitApi, &units) || !EvpPtr(units, &call[0]) || !EvpPtr(vehicleApi, &vehicles) ||
        !EvpPtr(vehicles + 0x40, &call[1]) || !EvpPtr(vehicles + 0x48, &call[2])) return 0;
    for (int i = 0; i < 3; i++)
        if (call[i] < exe || call[i] - exe >= size) return 0;
    return 1;
}

/* The game's vehicle handle of the unit and its wheel calls. 1 found. */
static int WhVehicle(const MvUnit* m, uint32_t* vehicle, WhWheelFn* get, WhWheelFn* set)
{
    size_t size;
    const uintptr_t game = ApiModuleBase("game.dll", NULL), exe = ApiModuleBase("helldivers2.exe", &size);
    uintptr_t call[3];
    if (!game || !exe || !WhCalls(game + WH_UNIT_API, game + WH_VEHICLE_API, exe, size, call)) return 0;
    uint64_t out[16] = {0};
    uint32_t h = 0xFFFFFFFFu;
    ((WhUnitObjectsFn)call[0])(m->unit, 0x10, out);
    if (!out[4] || SafeRead((uintptr_t)out[4], &h, 4) || h == 0xFFFFFFFFu) return 0;
    *vehicle = h; *get = (WhWheelFn)call[1]; *set = (WhWheelFn)call[2];
    return 1;
}

#define WH_EXE_VEHICLES 0x27C5B60u   /* helldivers2.exe: the vehicle pools, by a handle's top two bits */
#define WH_EXE_SUSPENSION 0x14A8238u /* the vtable of hknpVehicleDefaultSuspension */
#define WH_SPRING_LEFT 0.5f          /* m of spring that always stay: the net under a body its feet don't carry */

/* The Havok vehicle of a handle, found in the pools as the game's own vehicle calls find it (0x7E4140). 0 when it is gone. */
static uintptr_t WhInstance(uintptr_t pools, uint32_t vehicle)
{
    uintptr_t pool, base, inst;
    uint32_t mask, count, valid, layout, id;
    if (!EvpPtr(pools + 8u * (vehicle >> 30), &pool) || !EvpPtr(pool, &base) ||
        SafeRead(pool + 0x28, &mask, 4) || SafeRead(pool + 0x24, &count, 4) || SafeRead(pool + 0x34, &valid, 4) || SafeRead(pool + 0x1C, &layout, 4) ||
        (vehicle & mask) >= count || !(vehicle & valid)) return 0;
    const uintptr_t item = base + (uintptr_t)(layout & 0xFFFF) * (vehicle & mask);
    if (SafeRead(item + ((layout >> 16) & 0xFF), &id, 4) || id != vehicle || !EvpPtr(item + (layout >> 24) + 0x18, &inst)) return 0;
    return inst;
}

/* Where a vehicle's wheels hold their springs: the lengths (0x30 a wheel, at +0x20) and the strengths (12 a wheel). */
typedef struct WhSpringsAt { uintptr_t wheels, pushes; uint32_t count; float length[WH_WHEELS_MAX], strength[WH_WHEELS_MAX]; } WhSpringsAt;

/* They read as reviewed: NULL, else what didn't. */
static const char* WhSpringsRead(uintptr_t inst, uintptr_t reviewed, WhSpringsAt* a)
{
    uintptr_t spring, vtable;
    if (!inst) return "its handle is not in the vehicle pools";
    if (!EvpPtr(inst + 0x68, &spring) || !EvpPtr(spring, &vtable) || vtable != reviewed) return "not the reviewed suspension";
    if (!EvpPtr(spring + 0x18, &a->wheels) || !EvpPtr(spring + 0x28, &a->pushes) || SafeRead(spring + 0x20, &a->count, 4) ||
        a->count == 0 || a->count > WH_WHEELS_MAX) return "its wheels";
    for (uint32_t i = 0; i < a->count; i++)
        if (SafeRead(a->wheels + 0x30u * i + 0x20, &a->length[i], 4) || !(a->length[i] > 0.01f && a->length[i] < 50.0f) ||
            SafeRead(a->pushes + 12u * i, &a->strength[i], 4) || !(a->strength[i] >= 0 && a->strength[i] < 10000.0f)) return "a length or a strength";
    return NULL;
}

/* A vehicle's wheel springs `cut` metres shorter than its file has them, WH_SPRING_LEFT at least, and `slack` (0 .. 1) weaker.
 * Havok reads the lengths and strengths afresh each step, for the cast (0xDA0560) and the push (0xD9EEB0: strength x how far it
 * is pressed in, its damping no more than that), and every vehicle has its own. 0 when they don't read as reviewed, and
 * springs.fault says what didn't. */
static int WhCut(MvUnit* m, uint32_t vehicle, uintptr_t inst, uintptr_t reviewed, float cut, float slack)
{
    WhSpringsAt a = {0};
    m->springs.fault = WhSpringsRead(inst, reviewed, &a);
    if (m->springs.fault != NULL) return 0;
    if (m->springs.of != vehicle)
    {
        m->springs.of = vehicle;
        memcpy(m->springs.length, a.length, sizeof a.length); memcpy(m->springs.strength, a.strength, sizeof a.strength);
    }
    for (uint32_t i = 0; i < a.count; i++)
    {
        const float want = fmaxf(m->springs.length[i] - cut, fminf(m->springs.length[i], WH_SPRING_LEFT)), strong = m->springs.strength[i] * (1 - slack);
        if (a.length[i] != want) *(float*)(a.wheels + 0x30u * i + 0x20) = want;
        if (a.strength[i] != strong) *(float*)(a.pushes + 12u * i) = strong;
    }
    return 1;
}

static int WhSprings(MvUnit* m, float cut, float slack)
{
    const uintptr_t exe = ApiModuleBase("helldivers2.exe", NULL);
    uint32_t vehicle;
    WhWheelFn get, set;
    m->springs.fault = "no vehicle handle";
    return WhVehicle(m, &vehicle, &get, &set) && WhCut(m, vehicle, WhInstance(exe + WH_EXE_VEHICLES, vehicle), exe + WH_EXE_SUSPENSION, cut, slack);
}

/* One wheel's live block toward the wheels. tyre values ([3], [5], [6]: VRW words 13, 14, 16; byte 0x24 its Havok
 * axle, VRW word 1: 0 front, 1 rear, game-code/VEHICLE-PHYSICS.md, loader 8a4490). 1 when it changed. */
static int WhTyre(const HfMoverWheels* t, float b[32])
{
    const int front = ((const uint8_t*)b)[0x24] == 0;
    const float fr = front && t->front_friction > 0 ? t->front_friction : t->friction;
    const float mx = front && t->front_max_friction > 0 ? t->front_max_friction : t->max_friction;
    const float want[3] = {fr > 0 ? fr : b[3], mx > 0 ? mx : b[5], t->slip_angle > 0 ? t->slip_angle * MV_DEG : b[6]};
    if (fabsf(b[3] - want[0]) < 1e-4f && fabsf(b[5] - want[1]) < 1e-4f && fabsf(b[6] - want[2]) < 1e-4f) return 0;
    b[3] = want[0]; b[5] = want[1]; b[6] = want[2];
    return 1;
}

/* The front tyres' slip angle in degrees from the live wheels (axle 0; else the first wheel), for WhSteerCap. */
static void WhFrontSlip(MvUnit* m, const MvDef* def)
{
    uint32_t vehicle, k;
    WhWheelFn get, set;
    if (!WhVehicle(m, &vehicle, &get, &set)) return;
    for (k = 0; k < WH_WHEELS_MAX; k++)
    {
        float b[32] = {0};
        get(vehicle, k, b);
        if (!(b[0] > 0.01f && b[0] < 10.0f)) break;
        if (b[6] > 0 && b[6] < 1.5f && (((const uint8_t*)b)[0x24] == 0 || !(m->whSlip > 0))) m->whSlip = b[6] * MV_RAD;
    }
    if (m->whSlip > 0) ApiLog(def->mod, "mover: unit %u: steering cut keeps the front tyres' slip angle, %.1f deg", m->entity, (double)m->whSlip);
}

/* The tyre values onto every wheel where they differ; a wheel past the vehicle's count reads radius 0 and ends the walk. */
static void WhTyres(MvUnit* m, const MvDef* def)
{
    const HfMoverWheels* t = &def->def.wheels;
    if (!(t->friction > 0 || t->max_friction > 0 || t->slip_angle > 0 || t->front_friction > 0 || t->front_max_friction > 0)) return;
    uint32_t vehicle, changed = 0, k;
    WhWheelFn get, set;
    if (!WhVehicle(m, &vehicle, &get, &set)) { if (!m->whTold++) ApiLog(def->mod, "mover: unit %u: no vehicle handle: its tyres keep the physics file's values", m->entity); return; }
    for (k = 0; k < WH_WHEELS_MAX; k++)
    {
        float b[32] = {0};
        get(vehicle, k, b);
        if (!(b[0] > 0.01f && b[0] < 10.0f)) break; /* radius: no such wheel */
        if (WhTyre(t, b)) { set(vehicle, k, b); changed++; }
    }
    if (!changed || m->whTyreLogs >= 4) return;
    m->whTyreLogs++;
    ApiLog(def->mod, "mover: unit %u: tyres set on %u of %u wheels (friction %.2f, front %.2f, max %.2f, front %.2f, slip angle %.1f deg)",
        m->entity, changed, k, (double)t->friction, (double)t->front_friction, (double)t->max_friction, (double)t->front_max_friction,
        (double)t->slip_angle);
}

/* A wheeled mover's update: who drives it, its state from its pose, tyres, sounds. The inputs go in at the game's motion
 * update (WhSeat). Every machine reads its state; the vehicle's authority sets the tyres. */
static void WhUnitTick(MvUnit* m, const MvDef* def, float dt)
{
    float w[16];
    if (!ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12])) { m->status = HF_MOVER_WAITING; return; }
    if (!m->started) { m->started = 1; memcpy(m->start, w + 12, 12); ApiLog(def->mod, "mover: unit %u drives on the game's wheels", m->entity); }
    WhRead(m, w, dt);
    if (!(m->whSlip > 0) && m->whSlipTries < 10 && (m->whSlipAge += dt) >= WH_TYRES_S) { m->whSlipAge = 0; m->whSlipTries++; WhFrontSlip(m, def); }
    MvDriver(m, def, dt);
    m->driven = fabsf(m->throttle) > 0.02f ? HF_AXLE_FRONT | HF_AXLE_REAR : 0;
    if (ApiIsAuthority(NULL, m->entity) != 1) m->status = HF_MOVER_REMOTE;
    else if ((m->whTyreAge += dt) >= WH_TYRES_S) { m->whTyreAge = 0; WhTyres(m, def); }
    MvSounds(m, &def->def.sounds);
}

/* At the game's motion update (HvSeat, under g_mvLock): the inputs it is about to read, with the mod's and the aids.
 * The game may keep an input between frames, so a steer still at the value written here is the driver's last one. */
static void WhSeat(MvUnit* m, uintptr_t input, const float raw[3])
{
    const MvDef* def = &g_mvDefs[m->def - 1];
    float in[3] = {raw[0], raw[1], raw[2]};
    if (m->whOutOk && in[0] == m->whOut) in[0] = m->whRaw;
    m->whRaw = in[0];
    m->seatThrottle = MvClamp(in[1] - in[2], -1, 1);
    m->seatSteer = MvClamp(-in[0], -1, 1);
    if (fabsf(in[1]) > 0.02f || fabsf(in[2]) > 0.02f || fabsf(in[0]) > 0.02f) m->seatAge = 0;
    WhInputs(m, def, in, m->speed);
    m->whOut = in[0]; m->whOutOk = !m->hold; /* held: the 0 written says nothing about the driver's steer */
    if (in[0] != raw[0] || in[1] != raw[1] || in[2] != raw[2]) memcpy((void*)input, in, 12);
}
#endif
