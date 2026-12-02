/* SDK 48: mouse_steer (docs/modding/movers.md "Mouse steering"). A mover with HfMoverDef.mouse_steer 1, driven from its
 * seat by this machine's Helldiver, turns and climbs toward where this machine's camera looks (terminal_camera.c reads
 * the world's last render pose). A/D steer by hand while held (a plane's roll), and W/S move a throttle lever that stays
 * where it is left, so a pilot can fly with the mouse alone. Another machine's driver has no camera here: that seat
 * drives with the keys as before. Included by movers.c after movers_kit.c (KitLocalRoot). */

#define VW_SEAT_R 1.6f       /* metres from the unit's driver seat joint that count as sitting in it */
#define VW_LEVER_RATE 0.6f   /* the throttle lever's travel a second with W or S held */
#define VW_TURN_GAIN 0.5f    /* a plane's turn rate, rad/s, per radian between its heading and the view's */
#define VW_TURN_MAX 0.6f     /* the fastest turn the view asks of a plane, rad/s (bank_max caps it anyway) */
#define VW_ROLL_RATE 90.0f   /* degrees a second a plane rolls at most, a light jet's; slower than this reads calmer */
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
#define VW_PLAYERS 0x3326D20u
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

/* Whether this machine's Helldiver sits in the unit's driver seat (its attach_driver joint; else near its root). */
static int ViewLocalDriver(const MvUnit* m)
{
    float root[3], w[16], at[3];
    if (!KitLocalRoot(root)) return 0;
    if (g_vwDriverNode == 0) g_vwDriverNode = (uint32_t)(ApiResourceHash("attach_driver") >> 32);
    if (ApiJointPose(&g_mvMod, m->unit, g_vwDriverNode, HF_POSE_WORLD, w)) { at[0] = w[12]; at[1] = w[13]; at[2] = w[14]; }
    else { at[0] = m->pos[0]; at[1] = m->pos[1]; at[2] = m->pos[2] + 1.0f; }
    const float dx = root[0] - at[0], dy = root[1] - at[1], dz = root[2] - at[2];
    return dx * dx + dy * dy + dz * dz < VW_SEAT_R * VW_SEAT_R;
}

/* HvSeat's input, for a mouse_steer mover this machine's Helldiver drives: W/S move the throttle lever (S with the
 * lever closed brakes, and reverses on the ground as the game's lever does), A/D are kept apart for ViewSteer. Returns 0
 * when the seat drives as before. Under g_mvLock. */
static int ViewSeat(MvUnit* m, const float in[3], uint32_t lever, float dt)
{
    const MvDef* def = m->def ? &g_mvDefs[m->def - 1] : NULL;
    m->seatLocal = def != NULL && def->def.mouse_steer && ViewLocalDriver(m);
    if (!m->seatLocal) { m->seatLever = 0; return 0; }
    const float keys = lever == 0 ? -fmaxf(in[1], in[2]) : in[1] - in[2];
    float throttle;
    if (keys > 0.02f) m->seatLever = fminf(1.0f, m->seatLever + keys * VW_LEVER_RATE * dt);
    else if (keys < -0.02f && m->seatLever > 0) m->seatLever = fmaxf(0.0f, m->seatLever + keys * VW_LEVER_RATE * dt);
    throttle = keys < -0.02f && m->seatLever <= 0 ? keys : m->seatLever;
    m->seatThrottle = MvClamp(throttle, -1, 1);
    m->seatKeys = MvClamp(-in[0], -1, 1);
    m->seatSteer = m->seatKeys;
    m->seatLift = HvLiftKeys();
    /* this machine's pilot sits in it: it is flown, lever closed and hands off included, so a hovering helicopter
     * neither lands by itself after FL_LAND_S nor stops following the view */
    m->seatAge = 0;
    return 1;
}

/* The steer that turns it onto the view's heading, e radians to its left: a plane aloft banks for a turn rate that
 * grows with e (g tan(bank) / speed, as movers_fly.c turns it); anything else steers like wheels. */
static float ViewTurn(const MvUnit* m, const HfMoverDef* d, float e)
{
    const int aloft = d->mode == HF_MOVE_PLANE && m->speed >= d->stall_speed && m->height > d->hover.height_min + 0.5f;
    if (!aloft) return MvClamp((e - m->turning * VW_YAW_LAG) / VW_STEER_SPAN, -1, 1); /* aimed where its spin takes it: no overshoot */
    const float rate = MvClamp(VW_TURN_GAIN * e, -VW_TURN_MAX, VW_TURN_MAX);
    return MvClamp(atanf(rate * m->speed / MV_G) / (d->bank_max * 0.0174533f), -1, 1);
}

/* A flier's lift for the view's pitch: a plane climbs along it, a helicopter moves its collective. Near level it holds
 * height, fading in over VW_DEAD: a pitch past it is followed as it is, not VW_DEAD short of it. */
static float ViewLift(const MvUnit* m, const HfMoverDef* d, float pitch)
{
    pitch *= MvClamp(fabsf(pitch) / (0.5f * VW_DEAD) - 1.0f, 0, 1);
    if (d->mode != HF_MOVE_PLANE) return MvClamp(pitch / VW_HELI_SPAN, -1, 1);
    return MvClamp(pitch / FL_PITCH_MAX, -1, 1); /* a plane: the climb angle its wings turn it onto (movers_fly.c FlWings) */
}

static float ViewEase(float now, float want, float rate, float dt) { return now + MvClamp(want - now, -rate * dt, rate * dt); }

/* MvDriver, a seated mouse_steer driver: steer (and a flier's lift) toward the view, unless A/D (or Space/Control)
 * are held. A plane aloft rolls at VW_ROLL_RATE at most: the view's every small move would otherwise snap its bank. */
static void ViewSteer(MvUnit* m, const MvDef* def, float dt)
{
    const HfMoverDef* d = &def->def;
    float v[16];
    if (!TcamView(v)) return;
    const float* f = v + 4;
    const float h = sqrtf(f[0] * f[0] + f[1] * f[1]);
    if (h < 1e-3f) return;
    const float e = remainderf(atan2f(-f[0], f[1]) - m->yaw, 6.28318531f); /* yaw: counter-clockwise from +Y */
    ViewCenteringOff(def);
    const float roll = d->mode == HF_MOVE_PLANE && d->bank_max > 0 ? VW_ROLL_RATE / d->bank_max : 1e3f;
    m->viewSteer = ViewEase(m->viewSteer, fabsf(m->seatKeys) < 0.1f ? ViewTurn(m, d, e) : m->steer, roll, dt);
    if (fabsf(m->seatKeys) < 0.1f) m->steer = m->viewSteer;
    if (d->mode != HF_MOVE_PLANE && d->mode != HF_MOVE_HELI) return;
    if (d->mode == HF_MOVE_HELI && KitViewGun(d->entity)) return; /* SDK 56: the view's pitch aims its chin gun */
    m->viewLift = ViewEase(m->viewLift, m->seatLift == 0 ? ViewLift(m, d, atan2f(f[2], h)) : m->lift, VW_LIFT_RATE, dt);
    if (m->seatLift == 0) m->lift = m->viewLift;
    if ((m->viewLogAge += dt) >= 2.0f) /* test logging (SDK 61): the view against the craft, until Jan's flight test passes */
    {
        m->viewLogAge = 0;
        ApiLog(def->mod, "mover: unit %u view %+.1f deg off its heading, pitch %+.1f deg (craft %+.1f); steer %+.2f, lift %+.2f, keys %+.2f / %+.0f, centering %s",
            m->entity, (double)(e * 57.29578f), (double)(atan2f(f[2], h) * 57.29578f), (double)(m->pitch * 57.29578f), (double)m->steer,
            (double)m->lift, (double)m->seatKeys, (double)m->seatLift, g_vwCenterAt ? "held off" : "the player's");
    }
}
