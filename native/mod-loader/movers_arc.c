/* SDK 88, mover_seat_arc: a passenger's own weapon fires only inside the arc of its seat. The game has no limit of its
 * own: SeatCollection's per-seat hash only turns the vehicle's window with the passenger's aim. Traced in game.dll
 * (0xA3E620, the update of each Helldiver played here): 0xA59290 runs the trigger every frame and asks 0xA58F00 whether
 * it may fire. HellForge answers no while the camera looks outside the arc, and ends a burst that leaves it. Only the
 * shooter's machine decides, as in the game: the others copy its trigger. Included by movers.c after movers_eject.c. */

#define SA_ROWS (MV_DEFS * 2)
#define SA_SLACK 1.0f /* degrees back inside the arc before a stopped trigger works again */

#define SA_SIZE_88 offsetof(HfSeatArc, flags)

typedef struct SaRow { HfMod* mod; uint64_t entity; HfSeatArc arc; } SaRow;
static SaRow g_saRows[SA_ROWS];
static volatile LONG g_saCount;
static SRWLOCK g_saLock = SRWLOCK_INIT; /* the rows and g_saShown */
static HfSeatArcState g_saShown;
static ULONGLONG g_saSeen;
static volatile LONG g_saHooked; /* 1 asked for, -1 refused */

typedef void (*SaUpdateFn)(uint8_t* trigger, float dt);
typedef uint8_t (*SaAskFn)(uint8_t* trigger);
static SaUpdateFn g_saUpdate;
static SaAskFn g_saMayFire, g_saFiring;
typedef uint8_t (*SaStopFn)(uint8_t* trigger, void* unused);
static SaStopFn g_saStop;

/* Where the view's forward f points in the craft's frame w: degrees right of its nose, and up. */
static void SaAngles(const float w[16], const float f[3], float* yaw, float* pitch)
{
    const float x = f[0] * w[0] + f[1] * w[1] + f[2] * w[2], y = f[0] * w[4] + f[1] * w[5] + f[2] * w[6];
    const float z = f[0] * w[8] + f[1] * w[9] + f[2] * w[10];
    *yaw = atan2f(x, y) * MV_RAD;
    *pitch = atan2f(z, sqrtf(x * x + y * y)) * MV_RAD;
}

/* 1 while the arc stops fire at yaw and pitch: outside it, or inside a blocked one. One it stopped fires again SA_SLACK
 * degrees past the edge. */
static int SaOutside(const HfSeatArc* a, float yaw, float pitch, int was)
{
    const int blocked = (a->flags & HF_ARC_BLOCKED) != 0;
    const float in = !was ? 0 : blocked ? -SA_SLACK : SA_SLACK;
    const float off = fabsf(remainderf(yaw - a->center, 360.0f));
    const int out = (a->yaw < 180.0f && off > a->yaw - in) || (a->pitch_min > -90.0f && pitch < a->pitch_min + in) ||
        (a->pitch_max < 90.0f && pitch > a->pitch_max - in);
    return out != blocked;
}

/* The arcs of the seat this machine's Helldiver sits in, and that craft's unit: how many, 0 without one. */
static int SaSeat(uint32_t avatar, HfSeatArc arcs[SA_ROWS], uint32_t* unit)
{
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    uint32_t node = 0;
    const uint32_t craft = game ? KitSeated(game, avatar, &node) : 0;
    if (!craft) return 0;
    AcquireSRWLockShared(&g_mvLock);
    const MvUnit* m = MvUnitOf(craft);
    const uint64_t entity = m != NULL ? g_mvDefs[m->def - 1].def.entity : 0;
    *unit = m != NULL ? m->unit : 0;
    ReleaseSRWLockShared(&g_mvLock);
    if (!entity || !*unit) return 0;
    int found = 0;
    AcquireSRWLockShared(&g_saLock);
    for (LONG i = 0; i < g_saCount; i++)
        if (g_saRows[i].entity == entity && g_saRows[i].arc.seat == node) arcs[found++] = g_saRows[i].arc;
    ReleaseSRWLockShared(&g_saLock);
    return found;
}

/* This frame's state, from the seat and the camera. A view or craft that does not read leaves the weapon alone. */
static HfSeatArcState SaLook(uint32_t avatar)
{
    HfSeatArcState s = {sizeof s, 0, 0, 0, 0, 0};
    HfSeatArc arcs[SA_ROWS];
    uint32_t unit;
    float w[16], v[16];
    const int n = SaSeat(avatar, arcs, &unit);
    if (!n || !TcamView(v) || !ApiJointPose(&g_mvMod, unit, 0, HF_POSE_WORLD, w)) return s;
    SaAngles(w, v + 4, &s.yaw, &s.pitch);
    if (!isfinite(s.yaw + s.pitch)) return (HfSeatArcState){sizeof s, 0, 0, 0, 0, 0};
    s.active = 1;
    s.seat = arcs[0].seat;
    const int was = g_saShown.outside && g_saShown.seat == s.seat;
    for (int i = 0; i < n; i++) s.outside |= (uint32_t)SaOutside(&arcs[i], s.yaw, s.pitch, was);
    return s;
}

/* The Helldiver a trigger record belongs to, when it is this machine's own; else 0. */
static uint32_t SaMine(const uint8_t* trigger)
{
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    ActHealth h;
    const char* why;
    uint32_t avatar;
    memcpy(&avatar, trigger + 0xC, 4);
    return game && avatar && avatar == ActLocalAvatar(game, 0, &h, &why) ? avatar : 0;
}

/* Lets go of the trigger while it fires. The two calls are read here, in game: a mod asks for its arcs as it starts,
 * before the game's code can be read. */
static void SaLetGo(uint8_t* trigger)
{
    static int told;
    if (g_saFiring == NULL) g_saFiring = (SaAskFn)ApiFunction(&g_mvMod, "HelldiverIsFiring");
    if (g_saStop == NULL) g_saStop = (SaStopFn)ApiFunction(&g_mvMod, "HelldiverStopFiring");
    if (g_saFiring != NULL && g_saStop != NULL) { if (g_saFiring(trigger) & 1) g_saStop(trigger, NULL); }
    else if (!told++) Note("movers: seat arcs: a held burst can't be stopped; the game's calls for it are not the reviewed ones");
}

static void SaUpdateDetour(uint8_t* trigger, float dt)
{
    const uint32_t avatar = SaMine(trigger);
    if (avatar)
    {
        const HfSeatArcState s = SaLook(avatar);
        AcquireSRWLockExclusive(&g_saLock);
        g_saShown = s;
        g_saSeen = GetTickCount64();
        ReleaseSRWLockExclusive(&g_saLock);
        if (s.outside) SaLetGo(trigger);
    }
    g_saUpdate(trigger, dt);
}

static uint8_t SaMayFireDetour(uint8_t* trigger)
{
    const uint8_t may = g_saMayFire(trigger);
    return may && g_saShown.outside && SaMine(trigger) ? 0 : may;
}

/* Hooked once a mover asks. After the mods' hooks: a mod's own answer about the trigger comes first. */
static int SaHook(HfMod* mod)
{
    if (InterlockedCompareExchange(&g_saHooked, 1, 0) == 0 &&
        (ApiHookFunction(&g_mvMod, "HelldiverMayFire", (void*)SaMayFireDetour, (void**)&g_saMayFire, HOOK_AFTER_MODS) ||
         ApiHookFunction(&g_mvMod, "HelldiverTriggerUpdate", (void*)SaUpdateDetour, (void**)&g_saUpdate, HOOK_AFTER_MODS)))
        InterlockedExchange(&g_saHooked, -1);
    if (g_saHooked < 0) ApiLog(mod, "mover_seat_arc: refused: the game's trigger code is not the reviewed one");
    return g_saHooked > 0;
}

static const char* SaRefusal(const HfMod* mod, uint64_t entity, const HfSeatArc* in)
{
    if (in == NULL || in->size < SA_SIZE_88) return "size";
    if (in->size >= sizeof *in && (in->flags & ~HF_ARC_BLOCKED)) return "unknown flags";
    if (in->seat >= 22) return "seat 0 .. 21";
    if (!AiIn(in->center, -180, 180)) return "center -180 .. 180";
    if (!AiIn(in->yaw, 0, 180)) return "yaw 0 .. 180";
    if (!AiIn(in->pitch_min, -90, 90) || !AiIn(in->pitch_max, -90, 90) || (in->yaw > 0 && in->pitch_max - in->pitch_min < 4 * SA_SLACK))
        return "pitch_min and pitch_max -90 .. 90, 4 apart or more";
    if (in->yaw > 0 && in->yaw < 2 * SA_SLACK) return "yaw 2 or more, or 0 for no arc";
    const LONG slot = MvSlotOf(entity, g_mvDefCount);
    return slot < 0 || MvDefFor(mod, slot)->mod != mod ? "add_mover it first, from this mod" : NULL;
}

/* Whether the row is the one this arc replaces: a seat has one allowed arc, and a blocked one for each centre. */
static int SaSame(const SaRow* r, uint64_t entity, const HfSeatArc* a)
{
    return r->entity == entity && r->arc.seat == a->seat && r->arc.flags == a->flags && (!a->flags || a->yaw == 0 || r->arc.center == a->center);
}

static void SaDrop(LONG i) { g_saRows[i] = g_saRows[g_saCount - 1]; g_saCount--; }

/* The row in place of the ones it replaces; yaw 0 only takes those away. 1 without room. Under g_saLock. */
static int SaPut(const SaRow* row)
{
    for (LONG i = g_saCount; i-- > 0;) if (SaSame(&g_saRows[i], row->entity, &row->arc)) SaDrop(i);
    if (row->arc.yaw > 0 && g_saCount == SA_ROWS) return 1;
    if (row->arc.yaw > 0) g_saRows[g_saCount++] = *row;
    return 0;
}

/* A mod taken out live. */
static void SaForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_saLock);
    for (LONG i = g_saCount; i-- > 0;) if (g_saRows[i].mod == mod) SaDrop(i);
    ReleaseSRWLockExclusive(&g_saLock);
}

/* 0 done, 1 refused (logged). */
static int ApiMoverSeatArc(HfMod* mod, uint64_t entity, const HfSeatArc* given)
{
    if (MvInDrive(mod, "mover_seat_arc")) return 1;
    HfSeatArc arc = {0};
    const HfSeatArc* in = &arc;
    if (given != NULL) memcpy(&arc, given, given->size < sizeof arc ? SA_SIZE_88 : sizeof arc);
    const char* why = given == NULL || given->size < SA_SIZE_88 ? "size" : SaRefusal(mod, entity, in);
    arc.size = sizeof arc;
    if (why == NULL && in->yaw > 0 && !SaHook(mod)) return 1;
    AcquireSRWLockExclusive(&g_saLock);
    if (why == NULL && SaPut(&(SaRow){mod, entity, arc})) why = "no room for another seat's arc";
    ReleaseSRWLockExclusive(&g_saLock);
    if (why != NULL) { ApiLog(mod, "mover_seat_arc(%016llx): refused: %s", (unsigned long long)entity, why); return 1; }
    ApiLog(mod, "mover_seat_arc(%016llx): seat %u %s %.0f degrees either side of %.0f, %.0f to %.0f up", (unsigned long long)entity,
        in->seat, in->flags & HF_ARC_BLOCKED ? "holds fire" : "fires", (double)in->yaw, (double)in->center, (double)in->pitch_min, (double)in->pitch_max);
    return 0;
}

static int ApiSeatArcState(HfMod* mod, HfSeatArcState* state)
{
    (void)mod;
    if (state == NULL || state->size < sizeof *state) return 1;
    AcquireSRWLockShared(&g_saLock);
    *state = GetTickCount64() - g_saSeen < 250 ? g_saShown : (HfSeatArcState){0}; /* no Helldiver alive here: none */
    ReleaseSRWLockShared(&g_saLock);
    state->size = sizeof *state;
    return 0;
}

/* Whether the asking player is in the seat that fires this gun, where the gun names one (game_seat). */
static int KitPeerAtGun(uint64_t from, const MvUnit* m, uint32_t slot)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uint32_t node = 0;
    for (LONG i = 0; i < g_kitGunCount; i++)
    {
        const KitGun* g = &g_kitGuns[i];
        if (g->slot != slot || g->def.entity != g_mvDefs[m->def - 1].def.entity) continue;
        if (!g->def.game_seat || !KitSeatersReviewed(game)) return 1;
        return KitSeatAt(game, PeerAvatar(from), 1, &node) == m->entity && node + 1 == g->def.game_seat;
    }
    return 0;
}
