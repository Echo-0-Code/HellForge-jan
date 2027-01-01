/* SDK 88, mover_eject: this machine's Helldiver leaves a craft in the air. The game's own panic exit frees the seat on
 * every machine; the velocity it leaves with, and the drag of body and parachute after, are written here each update.
 * The game keeps its gravity, steering in the air, collisions and landing. Included by movers.c. */

#define EJ_DOWN_MOST 11.0f   /* m/s: the game knocks a Helldiver down who falls faster than 12 after a second in the air */
#define EJ_DOWN_FROM 0.8f    /* s after which EJ_DOWN_MOST holds */
#define EJ_BODY_SPEED 55.0f  /* m/s: a falling body's own terminal speed */
#define EJ_FILL 0.6f         /* s a parachute takes to fill */
#define EJ_LOAD (8 * 9.81f)  /* m/s2: the most a parachute brakes with */
#define EJ_CLEAR 2.5f        /* m from the seat: clear of the craft's body before the rider can touch it */
#define EJ_LONGEST 180.0f    /* s */
#define EJ_STEP_MOST 0.05f   /* s: one update's drag */
#define EJ_ROW 0x84u         /* a motion record: velocity +0, in the air +0xC, in water +0xE */

typedef void (*EjSetFn)(void*, uint32_t, const float*);
typedef void (*EjExitFn)(void*, uint32_t);
typedef struct EjFall { uint32_t avatar; HfMoverEject def; HfEjectState now; } EjFall;
static EjFall g_ej;                     /* the game thread's */
static HfEjectState g_ejShown;          /* what eject_state gives, under g_ejLock */
static SRWLOCK g_ejLock = SRWLOCK_INIT;

static void EjShow(void)
{
    AcquireSRWLockExclusive(&g_ejLock);
    g_ejShown = g_ej.now;
    ReleaseSRWLockExclusive(&g_ejLock);
}

/* One update's drag on v: the body's, and the parachute's as it fills. Its air has no wind. */
static void EjDrag(HfEjectState* s, const HfMoverEject* d, float v[3], float dt)
{
    dt = MvClamp(dt, 0, EJ_STEP_MOST);
    s->time += dt;
    if (s->phase == HF_EJECT_RISING && (s->time >= d->chute_delay || (v[2] < 0 && s->time >= 0.2f))) s->phase = HF_EJECT_CHUTE;
    if (s->phase == HF_EJECT_CHUTE) s->open = fminf(1.0f, s->open + dt / EJ_FILL);
    const float body = MV_G / (EJ_BODY_SPEED * EJ_BODY_SPEED), chute = MV_G / (d->fall_speed * d->fall_speed);
    const float k = body + (chute - body) * s->open * s->open, speed = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const float brake = fminf(k * speed * speed, EJ_LOAD);
    const float keep = speed > 0.01f ? 1.0f / (1.0f + brake / speed * dt) : 1.0f;
    for (int i = 0; i < 3; i++) v[i] *= keep;
    const float left = EJ_DOWN_FROM - s->time; /* out of a dive: down to it by then, spread over the time left */
    if (v[2] < -EJ_DOWN_MOST) v[2] += (-EJ_DOWN_MOST - v[2]) * (left > dt ? dt / left : 1.0f);
    memcpy(s->velocity, v, sizeof s->velocity);
}

/* The motion record of a Helldiver, or 0. */
static uintptr_t EjMotion(uintptr_t game, uint32_t avatar)
{
    uintptr_t motion, rows;
    uint32_t index;
    if (!EvpPtr(game + SDK_GLOBAL_MotionManager, &motion) || !EvpHash(motion + 0x48A0, avatar, 8, 4, &index) || index >= 0x10000 || !EvpPtr(motion + 0x48C8, &rows)) return 0;
    return rows + (uintptr_t)index * EJ_ROW;
}

/* The vehicle a Helldiver sits in, or 0: its seater record names it, and has no node to go to once seated. */
static uint32_t EjSeatOf(uintptr_t game, uint32_t avatar)
{
    uint32_t node;
    const uint32_t craft = KitSeated(game, avatar, &node);
    return craft && EvpAlive(craft) ? craft : 0;
}

/* The game puts a rider who has ground under the feet down there, knocked over, and its short ray down also meets the
 * craft's own floor. Cleared, the rider leaves into the air. 1 done. */
static int EjNoGround(uintptr_t game, uint32_t avatar)
{
    uintptr_t manager, rows;
    uint32_t index;
    if (!PinMapped(SDK_PIN_SeaterGroundTest) || !EvpPtr(game + SDK_GLOBAL_GroundCheckManager, &manager)) return 0;
    if (!EvpHash(manager + 0x28, avatar, 8, 4, &index)) return 1; /* no ground check: nothing to clear */
    uint8_t ground;
    if (!EvpPtr(manager + 0x48, &rows) || SafeRead(rows + (uintptr_t)index * 0x3C + 0x38, &ground, 1) || ground > 1) return 0;
    *(uint8_t*)(rows + (uintptr_t)index * 0x3C + 0x38) = 0;
    return 1;
}

/* The way the seat goes: the craft's up, tipped back over the horizon when it flies on its back. */
static void EjWay(const float w[16], float way[3])
{
    float n = 0;
    way[0] = w[8]; way[1] = w[9]; way[2] = fmaxf(w[10], 0.3f);
    for (int i = 0; i < 3; i++) n += way[i] * way[i];
    n = sqrtf(n);
    for (int i = 0; i < 3; i++) way[i] /= n;
}

/* The craft's pose and speed. 1 with its speed read from its physics body, 2 when only the game's hand-over has it. */
static int EjCraft(HfMod* mod, uint32_t entity, float w[16], float v[3])
{
    AcquireSRWLockShared(&g_mvLock);
    const MvUnit* m = MvUnitOf(entity);
    const uint32_t unit = m != NULL ? m->unit : 0, body = m != NULL ? m->body : 0;
    ReleaseSRWLockShared(&g_mvLock);
    if (!unit || !ApiJointPose(&g_mvMod, unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12]))
    { ApiLog(mod, "mover_eject(%u): refused: not a unit here of a mover", entity); return 0; }
    float turn[3];
    if (!body || !HvReady() || !g_hvResolves(body) || g_hvUnit(body) != unit) return 2;
    g_hvVelocity(body, v, turn);
    return isfinite(v[0] + v[1] + v[2]) ? 1 : 2;
}

static const char* EjRefusal(const HfMoverEject* in, HfMoverEject* d)
{
    *d = (HfMoverEject){sizeof *d, 0, 0, 0};
    if (in != NULL && in->size < sizeof *in) return "size";
    if (in != NULL) memcpy(d, in, sizeof *d);
    if (d->up_speed == 0) d->up_speed = 15;
    if (d->fall_speed == 0) d->fall_speed = 6;
    if (d->chute_delay == 0) d->chute_delay = 1;
    if (!AiIn(d->up_speed, 3, 40)) return "up_speed 3 .. 40";
    if (!AiIn(d->fall_speed, 3, 9)) return "fall_speed 3 .. 9";
    return AiIn(d->chute_delay, 0.2f, 10) ? NULL : "chute_delay 0.2 .. 10";
}

/* Out of the seat, and off along the craft's up. 1 done. */
static int EjLeave(HfMod* mod, uintptr_t game, uint32_t entity, uint32_t avatar, uint32_t riderUnit)
{
    const EjExitFn leave = (EjExitFn)ApiFunction(mod, "PanicExitSeat");
    const EjSetFn put = (EjSetFn)ApiFunction(mod, "SetPosition"), push = (EjSetFn)ApiFunction(mod, "SetVelocity");
    float w[16], v[3] = {0}, way[3], at[3];
    const int craft = leave && put && push ? EjCraft(mod, entity, w, v) : 0;
    if (!craft) return 0;
    const uintptr_t row = EjMotion(game, avatar);
    if (!row || !EvpUnitPosition(riderUnit, at) || !EjNoGround(game, avatar))
    { ApiLog(mod, "mover_eject(%u): refused: the Helldiver's motion or ground check does not read", entity); return 0; }
    leave(NULL, avatar);
    if (craft == 2) SafeRead(row, v, sizeof v); /* what the game's exit gave the rider */
    EjWay(w, way);
    for (int i = 0; i < 3; i++) { at[i] += way[i] * EJ_CLEAR; v[i] += way[i] * g_ej.def.up_speed; }
    put(NULL, avatar, at);
    push(NULL, avatar, v);
    ApiLog(mod, "mover_eject(%u): out at %.0f %.0f %.0f, %.0f m/s (%.0f up)", entity, (double)at[0], (double)at[1], (double)at[2],
        (double)sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), (double)v[2]);
    memcpy(g_ej.now.velocity, v, sizeof v);
    return 1;
}

/* On foot (mover_eject's entity 0): the parachute opens where the Helldiver is; with up_speed it jumps first. 1 done. */
static int EjJump(HfMod* mod, uintptr_t game, uint32_t avatar, float up)
{
    const EjSetFn push = (EjSetFn)ApiFunction(mod, "SetVelocity");
    const uintptr_t row = EjMotion(game, avatar);
    float v[3];
    uint8_t air;
    if (!push || !row || SafeRead(row, v, sizeof v) || SafeRead(row + 0xC, &air, 1) || !isfinite(v[0] + v[1] + v[2])) return 0;
    if (!air && (up <= 0 || !EjNoGround(game, avatar))) return 0; /* standing: nothing to fall from */
    if (up > 0) { v[2] = fmaxf(v[2], 0) + up; push(NULL, avatar, v); }
    memcpy(g_ej.now.velocity, v, sizeof v);
    return 1;
}

static int ApiMoverEject(HfMod* mod, uint32_t entity, const HfMoverEject* in)
{
    if (!WcGameThread(mod, "mover_eject") || MvInDrive(mod, "mover_eject")) return 1;
    HfMoverEject d;
    const char* why = EjRefusal(in, &d);
    if (why != NULL) { ApiLog(mod, "mover_eject(%u): refused: %s", entity, why); return 1; }
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    ActHealth h;
    const uint32_t avatar = game ? ActLocalAvatar(game, 0, &h, &why) : 0;
    if (!avatar || EjSeatOf(game, avatar) != entity) return 1; /* not logged: every machine asks, one rider sits there */
    g_ej.def = d;
    if (!entity ? !EjJump(mod, game, avatar, in != NULL ? in->up_speed : 0) : !EjLeave(mod, game, entity, avatar, h.unit)) return 1;
    g_ej.avatar = avatar;
    g_ej.now.phase = HF_EJECT_RISING;
    g_ej.now.time = g_ej.now.open = 0;
    EjShow();
    return 0;
}

/* Down, or no longer falling on its own: why, else NULL with the velocity. */
static const char* EjEnded(uintptr_t game, uintptr_t* row, float v[3])
{
    ActHealth h;
    const char* why;
    uint8_t air[3];
    if (!game || ActLocalAvatar(game, 0, &h, &why) != g_ej.avatar) return "the Helldiver is down or gone";
    if (EjSeatOf(game, g_ej.avatar)) return "seated again";
    *row = EjMotion(game, g_ej.avatar);
    if (!*row || SafeRead(*row, v, 3 * sizeof *v) || SafeRead(*row + 0xC, air, sizeof air) || !isfinite(v[0] + v[1] + v[2])) return "no motion record";
    if (air[2]) return "in water";
    if (!air[0] && g_ej.now.time > 0.3f) return "landed";
    return g_ej.now.time > EJ_LONGEST ? "too long in the air" : NULL;
}

/* MvTick, without g_mvLock. */
static void EjTick(float dt)
{
    if (g_ej.now.phase == HF_EJECT_NONE) return;
    float v[3] = {0};
    uintptr_t row = 0;
    const char* ended = EjEnded((uintptr_t)GetModuleHandleW(L"game.dll"), &row, v);
    const EjSetFn push = ended == NULL ? (EjSetFn)ApiFunction(&g_mvMod, "SetVelocity") : NULL;
    if (push != NULL)
    {
        EjDrag(&g_ej.now, &g_ej.def, v, dt);
        push(NULL, g_ej.avatar, v);
    }
    else
    {
        ApiLog(&g_mvMod, "mover_eject: %s after %.1f s, last %.1f m/s down", ended ? ended : "off", (double)g_ej.now.time, (double)-g_ej.now.velocity[2]);
        memset(&g_ej, 0, sizeof g_ej);
    }
    EjShow();
}

/* A state copied out under its lock, its size set. 1 when the mod's struct is too small. */
static int EjCopy(void* out, uint32_t size, const void* shown, uint32_t whole)
{
    if (out == NULL || size < whole) return 1;
    AcquireSRWLockShared(&g_ejLock);
    memcpy(out, shown, whole);
    ReleaseSRWLockShared(&g_ejLock);
    memcpy(out, &whole, sizeof whole);
    return 0;
}

static int ApiEjectState(HfMod* mod, HfEjectState* state)
{
    (void)mod;
    return EjCopy(state, state != NULL ? state->size : 0, &g_ejShown, sizeof *state);
}
