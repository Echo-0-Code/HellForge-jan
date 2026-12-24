/* SDK 48: mouse_steer (docs/modding/movers.md "Mouse steering"). A mover with MvConf.mouse_steer 1, driven from its
 * seat by this machine's Helldiver, turns and climbs toward where this machine's camera looks (terminal_camera.c reads
 * the world's last render pose). A/D steer by hand while held (a plane's roll), and W/S move a throttle lever that stays
 * where it is left, so a pilot can fly with the mouse alone. Another machine's driver has no camera here: that seat
 * drives with the keys as before. Included by movers.c after movers_kit.c (KitLocalRoot). */

#define VW_SEAT_R 1.6f       /* metres from the driver seat joint that count as sitting in it, without the game's seat records */
#define VW_LEVER_RATE 0.6f   /* the throttle lever's travel a second with W or S held */
/* SDK 62: the plane's view turn gain, view turn max and roll rate are HfMoverControl's (view_turn_gain, view_turn_max,
 * roll_rate) */
#define VW_LIFT_RATE 1.5f    /* lift's change a second at most: the nose eases into a climb or dive */
#define VW_STEER_SPAN 0.35f  /* on the ground (or not a plane): radians off the view's heading for full steer */
#define VW_YAW_LAG 0.4f     /* seconds HvAttitude takes to reach a yaw rate */
#define VW_DEAD 0.05f        /* radians of view pitch, about 3 degrees: under half of it asks for no climb */
#define VW_HELI_SPAN 0.35f   /* a helicopter: view pitch, radians, for full lift */

static uint32_t g_vwDriverNode;

/* The game's "vehicle camera centering" option: settings byte +0xF6 behind the avatar manager [game.dll+0x3326D20] +0x40.
 * Traced in game.dll 0xa7d700, the seated player's camera update: with it on, once the
 * look input has stayed under 0.25 for 1 s and the vehicle moves over 3 m/s, the camera swings to look along the
 * vehicle's velocity. A mouse_steer craft steers toward the camera, so that swing put its aim back on its nose a second
 * after each mouse move: an A-1 Wren at 100 m/s stopped turning and climbing. While this machine's Helldiver flies one,
 * HellForge holds the option off, and gives the player's setting back VW_CENTER_BACK_MS after they stop. */
#define VW_PLAYERS SDK_GLOBAL_AvatarManager
#define VW_OPTIONS 0x40u
#define VW_CENTERING 0xF6u
#define VW_CENTER_BACK_MS 500
static uintptr_t g_vwCenterAt; /* the option's byte while HellForge holds it off; 0 it doesn't */
static uint8_t g_vwCenterWas;
static ULONGLONG g_vwCenterSeen;

static uintptr_t ViewCenteringByte(void)
{
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    uintptr_t players, options;
    if (!game || !EvpPtr(game + VW_PLAYERS, &players) || !EvpPtr(players + VW_OPTIONS, &options)) return 0;
    return options + VW_CENTERING;
}

static void ViewCenteringOff(const MvDef* def)
{
    g_vwCenterSeen = GetTickCount64();
    if (g_vwCenterAt) return;
    const uintptr_t at = ViewCenteringByte();
    uint8_t on;
    if (!at || SafeRead(at, &on, 1) || on == 0) return;
    g_vwCenterWas = on;
    *(volatile uint8_t*)at = 0;
    g_vwCenterAt = at;
    ApiLog(def->mod, "mover: vehicle camera centering held off while a mouse-steered craft is flown here");
}

/* MvTick, every update: the player's setting back once nobody here has flown by mouse for VW_CENTER_BACK_MS (unless
 * they changed it meanwhile). */
static void ViewCenteringBack(void)
{
    if (!g_vwCenterAt || GetTickCount64() - g_vwCenterSeen < VW_CENTER_BACK_MS) return;
    uint8_t now;
    if (ViewCenteringByte() == g_vwCenterAt && !SafeRead(g_vwCenterAt, &now, 1) && now == 0) *(volatile uint8_t*)g_vwCenterAt = g_vwCenterWas;
    g_vwCenterAt = 0;
    Note("movers: vehicle camera centering given back");
}

/* Whether this machine's Helldiver sits in the unit's driver seat, node 0 of the game's seat map (from the moment they are
 * on it, sitting down). Being near is not enough: a Helldiver standing on a helicopter's roof started its engine and flew
 * it. Only where the seat records are not the reviewed ones: near its attach_driver joint, else near its root. */
static int ViewLocalDriver(const MvUnit* m)
{
    float root[3], w[16], at[3];
    const uint32_t node = KitLocalNode(m, 1); /* it also reviews the records (g_kitSeaters) */
    if (g_kitSeaters > 0) return node == 1;
    if (!KitLocalRoot(root)) return 0;
    if (g_vwDriverNode == 0) g_vwDriverNode = (uint32_t)(ApiResourceHash("attach_driver") >> 32);
    if (ApiJointPose(&g_mvMod, m->unit, g_vwDriverNode, HF_POSE_WORLD, w)) { at[0] = w[12]; at[1] = w[13]; at[2] = w[14]; }
    else { at[0] = m->pos[0]; at[1] = m->pos[1]; at[2] = m->pos[2] + 1.0f; }
    const float dx = root[0] - at[0], dy = root[1] - at[1], dz = root[2] - at[2];
    return dx * dx + dy * dy + dz * dz < VW_SEAT_R * VW_SEAT_R;
}

#define MV_ENGINE_EMPTY_S 3.0f /* the seat empty this long: the engine HellForge started stops */
/* A mover's driver doesn't always reach the game's engine start (its seat's keys go to HellForge), and without it the
 * engine sound, its start key on the engine source, doesn't play. While a driver sits in it, HellForge turns the game's
 * own engine on, and off again once the seat has been empty MV_ENGINE_EMPTY_S if it was HellForge that started it. */
/* Its engine on, once per seating: a start the game drops is not posted again every frame. */
static void MvEngineStart(MvUnit* m)
{
    m->engAsked = 1;
    const int now = SkEngine(m->entity, 1);
    m->engOurs = now == 1;
    if (!(m->engTold & 1)) ApiLog(&g_mvMod, "mover: unit %u has a driver and its engine was off: HellForge starts it (%s)", m->entity, now == 1 ? "running" : "refused");
    m->engTold |= 1;
}

static void MvEngineOn(MvUnit* m, float dt)
{
    const int seated = ViewLocalDriver(m) || m->driver == HF_DRIVER_SEAT;
    m->engEmpty = seated ? 0 : m->engEmpty + dt;
    if (!seated && m->engEmpty > MV_ENGINE_EMPTY_S) m->engAsked = 0;
    const int on = SkEngine(m->entity, -1);
    if (on < 0) return;
    if (seated && !on && !m->engAsked) MvEngineStart(m);
    else if (seated && on && !m->engOurs && !(m->engTold & 2)) { m->engTold |= 2; ApiLog(&g_mvMod, "mover: unit %u has a driver; the game runs its engine", m->entity); }
    else if (!seated && on && m->engOurs && m->engEmpty > MV_ENGINE_EMPTY_S) { SkEngine(m->entity, 0); m->engOurs = 0; }
}

/* SDK 69: hf_engine_power and hf_engine_speed on its engine sound. The machine that moves it knows the throttle; a copy
 * has only its speed and a flier's thrust, so its power follows those (15 m/s reads as full). Spools over ~0.6 s. */
static void MvEngine(MvUnit* m)
{
    const uint64_t now = GetTickCount64();
    const float dt = m->engAt ? fminf((float)(now - m->engAt) / 1000.0f, 0.25f) : 0.0f;
    m->engAt = now;
    const float lift = m->flThrust > 0 ? MvClamp(m->flThrust / 1.5f, 0, 1) : 0;
    const float keys = fmaxf(fabsf(m->throttle), fabsf(m->lift));
    const float own = m->status == HF_MOVER_REMOTE ? fmaxf(keys, fminf(fabsf(m->speed) / 15.0f, 1.0f)) : keys;
    m->engPower += (fmaxf(own, lift) - m->engPower) * (1.0f - expf(-dt / 0.6f));
    MvEngineOn(m, dt);
    SkEngineParameters(m->entity, MvClamp(m->engPower, 0, 1), fabsf(m->speed));
}

/* SDK 64: control's camera (HfMoverCamera). While this machine's Helldiver sits in the driver's seat (SDK 88: or in one of
 * camera.seats) of a mover with camera.back or camera.up, the camera unit (terminal_camera.c: the main world's unit whose pose the frame renders
 * with) is moved back along its view and up, just before each frame renders (joint_poses.c's render step), after the
 * game has set it. The view's direction stays the game's, so the mouse aims as before. The way back is cast from the
 * game's own camera spot: ground or a wall between stops it VW_CAM_GAP short. A craft so fast that it leaves the
 * obstacle behind within VW_CAM_PASS_S keeps its camera out: pulled in, it hangs inside a big hull for those frames
 * (F-4 Shade run 222: 0.2 s at 75 m/s on its launch, past a rock). */
#define VW_CAM_GAP 0.4f
#define VW_CAM_OUT 12.0f /* m/s: the camera eases back out after an obstacle pulled it in (in, it snaps) */
#define VW_CAM_PASS_S 0.5f /* s: an obstacle gone sooner than this doesn't pull a fast craft's camera in */
#define VW_CAM_INSIDE 0.05f /* m: a hit this near means the ray began inside that body */
#define VW_CAM_LOGS 12
#define VW_CAM_HOLD_MS 200 /* the driver unseen this long: the game's camera again */
static volatile LONG g_vwCamHooked; /* 0 not yet, 1 its render callback added, -1 refused */
static uint32_t g_vwCamUnit, g_vwCamRef;
static float g_vwCamBack, g_vwCamUp, g_vwCamNow, g_vwCamSpeed;
static float g_vwCamBlocked; /* s: how long something has stood in the way */
static uint32_t g_vwCamEntity, g_vwCamLogs;
static volatile ULONGLONG g_vwCamSeen;
static ULONGLONG g_vwCamLast;

/* Why a unit in the camera's way doesn't stop it, or NULL when it does: this machine's Helldiver, what hangs on the craft
 * (riders, their gear, its guns), or a body the game's camera spot is already inside. Seraph run 291: a unit that moves
 * with the player, most likely their Helldiver, was in that spot after a switch of seats, and the view stayed under the
 * hull until they left the seat. */
static const char* ViewCameraPasses(uint32_t unit, float distance)
{
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    ActHealth h;
    const char* why;
    if (unit == 0) return NULL;
    if (game && ActLocalAvatar(game, 0, &h, &why) && h.unit == unit) return "this machine's Helldiver";
    if (JpHangsOn(unit, g_vwCamUnit)) return "it hangs on the craft";
    return distance < VW_CAM_INSIDE ? "the game's camera is inside it" : NULL;
}

/* How far the camera can go from `at` along dir (unit length), up to want: ground or a wall stops it VW_CAM_GAP short
 * (*hit what it is). */
static float ViewCameraRoom(const float at[3], const float dir[3], float want, HfSightHit* hit)
{
    static uint32_t told;
    const float to[3] = {at[0] + dir[0] * want, at[1] + dir[1] * want, at[2] + dir[2] * want};
    HfSight how = {sizeof how, {g_vwCamUnit, 0, 0, 0}, 0, 0};
    for (int k = 1; ; k++)
    {
        memset(hit, 0, sizeof *hit);
        if (ApiLineOfSight(&g_mvMod, at, to, &how, hit) != HF_SIGHT_BLOCKED || !isfinite(hit->distance)) return want;
        const char* pass = k < 4 ? ViewCameraPasses(hit->unit, hit->distance) : NULL;
        if (pass == NULL) return fmaxf(0, hit->distance - VW_CAM_GAP);
        if (told != hit->unit && g_vwCamLogs < VW_CAM_LOGS)
        {
            told = hit->unit; g_vwCamLogs++;
            ApiLog(&g_mvMod, "mover: unit %u: its camera looks past unit %u, %.1f m along its way back: %s", g_vwCamEntity, hit->unit, (double)hit->distance, pass);
        }
        how.ignore[k] = hit->unit;
    }
}

/* The camera's way back this frame, from last frame's `now`: in at once, out at VW_CAM_OUT. blocked: seconds something
 * has stood in the way, this frame included (0: nothing does). */
static float ViewCameraStep(float now, float want, float room, float blocked, float speed, float dt)
{
    if (blocked > 0 && blocked < VW_CAM_PASS_S && fabsf(speed) * VW_CAM_PASS_S > want) room = want;
    return room < now ? room : fminf(room, now + VW_CAM_OUT * dt);
}

/* What stood in the camera's way, once it is clear again or has pulled the camera in: a jump in the view then has a name. */
static void ViewCameraTell(const HfSightHit* hit, float want, float blocked, int in)
{
    if (g_vwCamLogs >= VW_CAM_LOGS) return;
    g_vwCamLogs++;
    ApiLog(&g_mvMod, "mover: unit %u at %.0f m/s: %s %u %.1f m along its camera's way back (%.1f m), at %.1f %.1f %.1f, %s after %.2f s", g_vwCamEntity,
        (double)g_vwCamSpeed, hit->unit ? "unit" : "the ground or a static object", hit->unit, (double)hit->distance, (double)want,
        (double)hit->position[0], (double)hit->position[1], (double)hit->position[2], in ? "pulls the camera in" : "gone", (double)blocked);
}

/* This frame's way back into g_vwCamNow, with what stands in it (hit) told. */
static void ViewCameraMove(const HfSightHit* hit, float want, float room, float dt)
{
    static HfSightHit last;
    const float before = g_vwCamBlocked, was = g_vwCamNow;
    g_vwCamBlocked = room < want ? before + fmaxf(dt, 0.001f) : 0;
    g_vwCamNow = ViewCameraStep(was, want, room, g_vwCamBlocked, g_vwCamSpeed, dt);
    if (g_vwCamBlocked > 0) last = *hit;
    if (g_vwCamNow < was - 1.0f) ViewCameraTell(&last, want, g_vwCamBlocked, 1);
    else if (before > 0 && g_vwCamBlocked <= 0 && was >= want) ViewCameraTell(&last, want, before, 0);
}

/* The game's camera again: nobody was seen in a seat of the camera block for VW_CAM_HOLD_MS, or there is no world. */
static void ViewCameraLeave(int tell)
{
    if (tell && g_vwCamNow > 0 && g_vwCamLogs < VW_CAM_LOGS)
    {
        g_vwCamLogs++;
        ApiLog(&g_mvMod, "mover: unit %u: the game's camera again, no seat of its camera block is taken here (last at %.0f m/s)", g_vwCamEntity, (double)g_vwCamSpeed);
    }
    g_vwCamRef = 0; g_vwCamNow = g_vwCamBlocked = 0;
}

static void ViewCameraRender(HfMod* mod, void* user)
{
    (void)mod; (void)user;
    const ULONGLONG now = GetTickCount64();
    const uintptr_t world = g_tcamWorld ? g_tcamWorld() : 0;
    if (now - g_vwCamSeen > VW_CAM_HOLD_MS || world == 0) { ViewCameraLeave(world != 0); return; }
    float nearest, game[16], pose[16];
    if (g_vwCamRef == 0 && (g_vwCamRef = TcamFindCamera(world, &nearest)) == 0) return; /* found while still the game's */
    const uintptr_t unit = g_tcamUnit(g_vwCamRef), poses = TcamPose(unit);
    if (poses == 0 || !TcamInWorld(world, unit) || SafeRead(poses, game, sizeof game)) { g_vwCamRef = 0; return; }
    if (!isfinite(game[3] + game[4] + game[5] + game[9] + game[10] + game[11])) return;
    const float* f = game + 3, * at = game + 9;
    const float want = sqrtf(g_vwCamBack * g_vwCamBack + g_vwCamUp * g_vwCamUp);
    if (want < 0.01f) return;
    const float dir[3] = {-f[0] * g_vwCamBack / want, -f[1] * g_vwCamBack / want, -f[2] * g_vwCamBack / want + g_vwCamUp / want};
    HfSightHit hit;
    const float room = ViewCameraRoom(at, dir, want, &hit), dt = g_vwCamLast ? MvClamp((float)(now - g_vwCamLast) * 0.001f, 0, 0.1f) : 0;
    g_vwCamLast = now;
    ViewCameraMove(&hit, want, room, dt);
    memcpy(pose, game, sizeof pose);
    for (int k = 0; k < 3; k++) pose[9 + k] = at[k] + dir[k] * g_vwCamNow;
    g_tcamSetPose(g_vwCamRef, 0, pose);
    g_tcamUpdate(world, unit);
}

/* This machine's Helldiver sits where the mover's camera block applies. */
static void ViewCameraSeen(const MvUnit* m, const MvConf* d)
{
    if (g_vwCamHooked == 0)
    {
        const LONG ok = ApiOnRender(&g_mvMod, ViewCameraRender, NULL) ? 1 : -1;
        InterlockedExchange(&g_vwCamHooked, ok);
        if (ok > 0) Note("movers: a mover's camera (camera.back / camera.up) set before each frame renders");
    }
    if (g_vwCamHooked < 0) return;
    g_vwCamUnit = m->unit; g_vwCamBack = d->cam_back; g_vwCamUp = d->cam_up;
    g_vwCamSpeed = m->speed; g_vwCamEntity = m->entity;
    g_vwCamSeen = GetTickCount64();
}

/* Every update of a mover: its camera block applies in the driver's seat, or (SDK 88) in the seats camera.seats names. A
 * rider who switches seats counts from the start of the move: it outlasts VW_CAM_HOLD_MS, and the view would fall to the
 * game's spot, under a tall hull, and ease back out. */
static void ViewCameraTick(const MvUnit* m)
{
    const MvConf* d = &g_mvDefs[m->def - 1].def;
    if (d->cam_back <= 0 && d->cam_up == 0) return;
    const uint32_t others = d->cam_seats & ~1u, node = KitLocalNode(m, 1); /* node 1: the driver, by the game's own record too */
    if ((node > 1 && node <= 32 && (others >> (node - 1) & 1)) || ((d->cam_seats == 0 || (d->cam_seats & 1)) && (node == 1 || ViewLocalDriver(m))))
        ViewCameraSeen(m, d);
}

/* No gear row for a HellForge-moved vehicle (traced 5 Dec, game-code/VEHICLE-GEARS-TRACE.md). The game's driver HUD
 * (VehicleHudUpdate, game.dll 0x18232A0) shows speed, RPM and the gear row R N D 1 2 for any driver's seat of a vehicle
 * with a VehicleMotion component; its byte +0x48A4 is 1 while hidden. HvSeat calls ViewGearHud every update in which
 * this machine's Helldiver sits in a mover's driver seat (WHEELS and GAME movers keep their gears); for VW_GEAR_HOLD_MS
 * after, the HUD takes the game's own hide path (FadeElement 1 -> 0 over 0.1 s) instead of showing. */
#define VW_GEAR_HOLD_MS 300
typedef void (*VwHudFn)(void* hud, float dt);
typedef float (*VwFadeFn)(void* element, float from, float to, uint8_t towards_to, float seconds, float delay, const float* curve);
static volatile LONG g_vwHudHooked; /* 0 not yet, 1 hooked, -1 refused */
static VwHudFn g_vwHudNext;
static VwFadeFn g_vwFade;
static volatile ULONGLONG g_vwGearSeen;

static void ViewHudDetour(void* hud, float dt)
{
    if (hud != NULL && g_vwFade != NULL && GetTickCount64() - g_vwGearSeen < VW_GEAR_HOLD_MS)
    {
        uint8_t* hidden = (uint8_t*)hud + 0x48A4;
        if (*hidden != 1)
        {
            static const float kLinear[4];
            *hidden = 1;
            g_vwFade(hud, 1.0f, 0.0f, 1, 0.1f, 0.0f, kLinear);
        }
        return;
    }
    g_vwHudNext(hud, dt);
}

static void ViewGearHud(void)
{
    g_vwGearSeen = GetTickCount64();
    if (g_vwHudHooked != 0) return;
    g_vwFade = (VwFadeFn)ApiFunction(&g_mvMod, "FadeElement");
    /* after the mods' hooks: ViewHudDetour ends the call while the row is hidden, and theirs must still run */
    const LONG ok = g_vwFade != NULL && !ApiHookFunction(&g_mvMod, "VehicleHudUpdate", (void*)ViewHudDetour, (void**)&g_vwHudNext, HOOK_AFTER_MODS) ? 1 : -1;
    InterlockedExchange(&g_vwHudHooked, ok);
    Note(ok > 0 ? "movers: a mover's driver sees no gear row (VehicleHudUpdate hooked)" : "movers: the gear row still shows in movers (VehicleHudUpdate or FadeElement missing)");
}

/* SDK 67, mouse_steer KEYS: W/S as a car's, held; A/D strafe, so the mouse always steers. */
static void ViewSeatKeys(MvUnit* m, const float in[3])
{
    m->seatThrottle = MvClamp(in[1] - in[2], -1, 1);
    m->seatKeys = m->seatSteer = 0;
    m->seatStrafe = MvClamp(-in[0], -1, 1);
}

/* mouse_steer 1: W/S move a lever that stays where it is left; S with it closed brakes or reverses. A/D steer. */
static void ViewLever(MvUnit* m, const float in[3], float dt)
{
    const float keys = in[1] - in[2]; /* held keys: the game's gear lever stays in N (HvNoGears) */
    if (keys > 0.02f) m->seatLever = fminf(1.0f, m->seatLever + keys * VW_LEVER_RATE * dt);
    else if (keys < -0.02f && m->seatLever > 0) m->seatLever = fmaxf(0.0f, m->seatLever + keys * VW_LEVER_RATE * dt);
    m->seatThrottle = MvClamp(keys < -0.02f && m->seatLever <= 0 ? keys : m->seatLever, -1, 1);
    m->seatKeys = MvClamp(-in[0], -1, 1);
    m->seatSteer = m->seatKeys;
    m->seatStrafe = 0;
}

/* HvSeat's input, for a mouse_steer mover this machine's Helldiver drives: W/S move the throttle lever (S with the
 * lever closed brakes, and reverses on the ground), A/D are kept apart for ViewSteer (KEYS:
 * W/S held, A/D strafe). Returns 0
 * when the seat drives as before. Under g_mvLock. */
static int ViewSeat(MvUnit* m, const float in[3], float dt)
{
    const MvDef* def = m->def ? &g_mvDefs[m->def - 1] : NULL;
    m->seatLocal = def != NULL && def->def.mouse_steer && ViewLocalDriver(m);
    if (!m->seatLocal) { m->seatLever = 0; m->viewBearOk = 0; m->viewBearRate = 0; m->seatStrafe = 0; return 0; }
    m->seatLift = HvLiftKeys();
    /* this machine's pilot sits in it: it is flown, lever closed and hands off included, so a hovering helicopter
     * neither lands by itself after control.auto_land_s nor stops following the view */
    m->seatAge = 0;
    if (def->def.mouse_steer == HF_MOUSE_STEER_KEYS) { ViewSeatKeys(m, in); return 1; }
    ViewLever(m, in, dt);
    /* SDK 64: a helicopter whose nose follows the view: W/S move its height too (its speed is the nose's), so they are no
     * throttle: a lever left open by a climb drove it over the ground once it landed */
    if (def->def.mode == HF_MOVE_HELI && def->def.heli_pitch == HF_HELI_PITCH_NOSE)
    {
        m->seatLever = m->seatThrottle = 0;
        if (m->seatLift == 0) m->seatLift = MvClamp(in[1] - in[2], -1, 1);
    }
    return 1;
}

/* The steer that turns it onto the view's heading, e radians to its left: a plane aloft banks for a turn rate that
 * grows with e (g tan(bank) / speed, as movers_fly.c turns it); anything else steers like wheels. */
static float ViewTurn(const MvUnit* m, const MvConf* d, float e)
{
    const int aloft = d->mode == HF_MOVE_PLANE && m->speed >= d->stall_speed && m->height > d->hover.height_min + 0.5f;
    if (!aloft) return MvClamp((e - m->turning * VW_YAW_LAG) / VW_STEER_SPAN, -1, 1); /* aimed where its spin takes it: no overshoot */
    /* SDK 64: plus the aimed point's own drift (m->viewBearRate): a point held under the crosshair while the craft
     * flies past it moves across its nose, and a turn on the error alone always trails it ("it avoids my aim") */
    const float rate = MvClamp(d->view_turn_gain * e + m->viewBearRate, -d->view_turn_max, d->view_turn_max);
    return MvClamp(atanf(rate * m->speed / MV_G) / (d->bank_max * MV_DEG), -1, 1);
}

/* A flier's lift for the view's pitch: a plane climbs along it, a helicopter moves its collective. Near level it holds
 * height, fading in over VW_DEAD: a pitch past it is followed as it is, not VW_DEAD short of it. */
static float ViewLift(const MvUnit* m, const MvConf* d, float pitch)
{
    pitch *= MvClamp(fabsf(pitch) / (0.5f * VW_DEAD) - 1.0f, 0, 1);
    if (d->mode != HF_MOVE_PLANE) return MvClamp(pitch / VW_HELI_SPAN, -1, 1);
    return MvClamp(pitch / d->climb_max, -1, 1); /* a plane: the climb angle its wings turn it onto (movers_fly.c FlWings) */
}

static float ViewEase(float now, float want, float rate, float dt) { return now + MvClamp(want - now, -rate * dt, rate * dt); }

/* SDK 64: the point under the crosshair: the first thing the camera's ray hits within VW_AIM_REACH (not the craft
 * nor its crew), else that far along it. The craft steers its nose at this point, not along the camera's direction:
 * the game's vehicle camera orbits a pivot ~4 m off the craft (vehicles/FINDINGS.md), so a nose parallel to the view
 * hits that far off the crosshair, and more where the ground is near. */
#define VW_AIM_REACH 800.0f
#define VW_BEAR_S 0.3f /* seconds the aimed point's bearing rate is eased over */
#define VW_RIDER_R 4.0f /* metres: a unit hit this near its root is a rider or a part of it, passed */
static void ViewAimPoint(MvUnit* m, const MvConf* d, const float v[16], float out[3])
{
    const float* f = v + 4;
    float to[3];
    for (int k = 0; k < 3; k++) to[k] = v[12 + k] + f[k] * VW_AIM_REACH;
    HfSight how = {sizeof how, {m->unit, 0, 0, 0}, 0.5f, 0};
    /* Jan's run 4 Dec (AH-4 Eagle, 24 m hull, camera.back 12): the ray stopped on its own parts 6-7 m from its root, so
     * the nose was asked +26 deg, then -20 deg once the ray cleared them: it rocked. A big craft's camera.back is sized
     * to its hull's reach aft, so its pass reach grows by that much. */
    const float reach = VW_RIDER_R + d->cam_back;
    m->viewAimUnit = 0;
    for (int k = 1; k <= 3; k++)
    {
        HfSightHit hit;
        memset(&hit, 0, sizeof hit);
        if (ApiLineOfSight(&g_mvMod, v + 12, to, &how, &hit) != HF_SIGHT_BLOCKED || !isfinite(hit.position[2])) break;
        const float dx = hit.position[0] - m->pos[0], dy = hit.position[1] - m->pos[1], dz = hit.position[2] - m->pos[2];
        if (hit.unit == 0 || dx * dx + dy * dy + dz * dz > reach * reach) { memcpy(to, hit.position, sizeof to); m->viewAimUnit = hit.unit; break; }
        how.ignore[k] = hit.unit;
    }
    memcpy(out, to, sizeof to);
}

/* From the craft to the point under the crosshair (its guns sit on its root's line), its level length *h, and the
 * point's bearing and how fast it drifts (m->viewBear, m->viewBearRate). 0: no direction this update. */
static int ViewAimDir(MvUnit* m, const MvConf* d, const float v[16], float dt, float to[3], float* h)
{
    const float* f = v + 4;
    float aim[3];
    ViewAimPoint(m, d, v, aim);
    for (int k = 0; k < 3; k++) to[k] = aim[k] - m->pos[k];
    *h = sqrtf(to[0] * to[0] + to[1] * to[1]);
    if (*h < 3.0f) { memcpy(to, f, 3 * sizeof(float)); *h = sqrtf(f[0] * f[0] + f[1] * f[1]); } /* the point is on top of it: the view's direction */
    if (*h < 1e-3f) return 0;
    const float bear = atan2f(-to[0], to[1]); /* yaw: counter-clockwise from +Y */
    const float drift = m->viewBearOk && dt > 0 ? MvClamp(remainderf(bear - m->viewBear, 6.28318531f) / dt, -2, 2) : 0;
    m->viewBearRate = m->viewBearOk ? m->viewBearRate + (drift - m->viewBearRate) * fminf(1.0f, dt / VW_BEAR_S) : 0;
    m->viewBear = bear;
    m->viewBearOk = 1;
    return 1;
}

/* SDK 64, heli.mouse_pitch NOSE: the nose points at the crosshair's point (pitch: radians, + up), so looking down
 * tips it forward and it flies that way (movers_fly.c FlCyclic). Within level_zone of level it hovers: the nose
 * tilts against its drift, at most VW_HOLD_A, to bring it to rest, as a hover hold does. Past it the ask blends into
 * the point's own pitch over a second level_zone, with no jump. Its height is the keys' (Space/Control, W/S): with
 * them let go it holds it. */
#define VW_HOLD_A 2.0f /* m/s2: the most a hover hold decelerates */
#define VW_HOLD_S 1.5f /* seconds a hover hold takes its drift out in */
#define VW_FREE_LOOK (3.0f * MV_DEG) /* looking this much further from level than the view began: the pilot means it */
#define VW_FREE_S 1.0f /* seconds the nose then takes to answer the whole view */
/* Whoever sits down or lifts off mostly still looks down at the craft or the ground, which is no order to fly off nose
 * down. So on its gear, and for a new pilot aloft, the view starts at rest: the craft holds still like under a level
 * look, until the pilot looks level or looks VW_FREE_LOOK further away from level than the nearest to level the view has
 * been. `look`: the view's own pitch, `pitch`: its point's. */
static void ViewFree(MvUnit* m, const MvConf* d, int fresh, float look, float pitch, float dt)
{
    if (fresh || m->height < d->hover.height_min + FL_GEAR) { m->viewRest = look; m->viewFree = 0; }
    if (fabsf(look) < fabsf(m->viewRest) || look * m->viewRest < 0) m->viewRest = look;
    if (fabsf(pitch) <= fmaxf(d->level_zone, 0)) m->viewFree = 1; /* the same ask either way: no jump */
    else if (m->viewFree > 0 || fabsf(look - m->viewRest) > VW_FREE_LOOK) m->viewFree = fminf(1.0f, m->viewFree + dt / VW_FREE_S);
}

static void ViewCyclic(MvUnit* m, const MvConf* d, float pitch)
{
    const float hold = atanf(MvClamp(-m->speed / VW_HOLD_S, -VW_HOLD_A, VW_HOLD_A) / MV_G);
    const float w = m->viewFree * (d->level_zone > 0 ? MvClamp(fabsf(pitch) / d->level_zone - 1.0f, 0, 1) : 1.0f);
    m->flCyclic = w * -pitch + (1.0f - w) * hold; /* nose down (+) to look down */
    m->flCyclicOn = 1;
    m->viewLift = 0;
    m->lift = m->seatLift; /* the collective: only the keys move it, so a level look holds its height */
}

/* Test logging (SDK 61), every 2 s: the aimed point against the craft, until Jan's flight test passes. */
static void ViewLogLine(MvUnit* m, const MvDef* def, float e, const float to[3], float h, float dt)
{
    if ((m->viewLogAge += dt) < 2.0f) return;
    m->viewLogAge = 0;
    ApiLog(def->mod, "mover: unit %u aim %.0f m away (unit %u), %+.1f deg off its heading (drifting %+.1f deg/s), pitch %+.1f deg (craft %+.1f, wing %+.1f); steer %+.2f, lift %+.2f, keys %+.2f / %+.0f, centering %s",
        m->entity, (double)sqrtf(h * h + to[2] * to[2]), m->viewAimUnit, (double)(e * MV_RAD), (double)(m->viewBearRate * MV_RAD),
        (double)(atan2f(to[2], h) * MV_RAD), (double)(m->pitch * MV_RAD), (double)(m->flAoa * MV_RAD), (double)m->steer,
        (double)m->lift, (double)m->seatKeys, (double)m->seatLift, g_vwCenterAt ? "held off" : "the player's");
}

/* SDK 67, hover.nose_follow: the nose-up the hover rights toward (movers_hover.c HvNoseFollow), radians. */
static void ViewNose(MvUnit* m, const MvConf* d, float pitch)
{
    if (d->mode == HF_MOVE_HOVER) m->viewPitch = MvClamp(pitch, -d->nose_follow, d->nose_follow);
    else if (JtVtol(d)) m->viewPitch = MvClamp(pitch, -JT_HOVER_PITCH, JT_HOVER_PITCH);
}

/* MvDriver, a seated mouse_steer driver: steer (and a flier's lift) toward the point under the crosshair, unless A/D
 * (or Space/Control) are held. A plane aloft rolls at control.roll_rate at most: the view's every small move would
 * otherwise snap its bank. */
static void ViewSteer(MvUnit* m, const MvDef* def, float dt)
{
    const MvConf* d = &def->def;
    float v[16], to[3], h;
    const int fresh = !m->viewBearOk;
    if (!TcamView(v) || !ViewAimDir(m, d, v, dt, to, &h)) return;
    const float e = remainderf(m->viewBear - m->yaw, 6.28318531f);
    /* a plane's nose rides its wing's angle of attack over its flight path (movers_fly.c FlUp): the path is asked that
     * much under the point, so the nose and its guns, not the path, land on it */
    const float pitch = atan2f(to[2], h) - (d->mode == HF_MOVE_PLANE ? m->flAoa * (1.0f - JtDown(m)) : 0.0f);
    ViewCenteringOff(def);
    const float roll = d->mode == HF_MOVE_PLANE && d->bank_max > 0 ? d->roll_rate / d->bank_max : 1e3f;
    m->viewSteer = ViewEase(m->viewSteer, fabsf(m->seatKeys) < 0.1f ? ViewTurn(m, d, e) : m->steer, roll, dt);
    if (fabsf(m->seatKeys) < 0.1f) m->steer = m->viewSteer;
    ViewNose(m, d, atan2f(to[2], h));
    if (d->mode != HF_MOVE_PLANE && d->mode != HF_MOVE_HELI) return;
    if (d->mode == HF_MOVE_HELI && KitViewGun(d->entity)) { ViewLogLine(m, def, e, to, h, dt); return; } /* SDK 56: the view's pitch aims its chin gun */
    if (d->mode == HF_MOVE_HELI && d->heli_pitch == HF_HELI_PITCH_NOSE) { ViewFree(m, d, fresh, asinf(MvClamp(v[6], -1, 1)), atan2f(to[2], h), dt); ViewCyclic(m, d, atan2f(to[2], h)); ViewLogLine(m, def, e, to, h, dt); return; }
    m->viewLift = ViewEase(m->viewLift, m->seatLift == 0 ? ViewLift(m, d, pitch) * (1.0f - m->jet.hover) : m->lift, VW_LIFT_RATE, dt);
    if (m->seatLift == 0) m->lift = m->viewLift;
    ViewLogLine(m, def, e, to, h, dt);
}
