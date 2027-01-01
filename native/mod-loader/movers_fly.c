/* SDK 43: fliers (HF_MOVE_HELI, HF_MOVE_PLANE; docs/modding/movers.md "Fly"). A flier is a physics body like a hover
 * and is pushed the same way, but it takes off and lands: it waits until it sits on the ground (a Pelican's drop),
 * flies when someone flies it, and comes down when nobody has for control.auto_land_s. A helicopter's thrust tilts toward the way
 * it speeds up; a plane's wings lift it from its airspeed (FlWings), and it banks to turn. Included by
 * movers_hover.c after HvControl. */

#define FL_TILT_MAX 0.52f /* radians: the most a helicopter tilts to speed up, 30 degrees */
#define FL_GEAR 0.5f      /* metres over height_min that still count as sitting on its gear */
/* SDK 62: what were FL_LAND_S, FL_PITCH_MAX, FL_PITCH_S and the plane's FL_PATH_GAIN, FL_PULL_UP, FL_PUSH_DOWN,
 * FL_ALPHA_MAX and FL_GLIDE are MvConf's auto_land_s, climb_max, spool_time, path_gain, pull_up, push_down, alpha_max
 * and glide (HfMoverControl, HfMoverHeli, HfMoverPlane). */

#define FL_CLIMB_OUT 15.0f /* metres over its gear: the climb-out after take-off (FlWings) */
#define FL_ROTATE_G 1.15f  /* the most a plane pulls climbing out, times its weight */

/* Nobody has flown it for auto_land_s (negative: it never comes down by itself). */
static int FlUnmanned(const MvUnit* m, const MvConf* d) { return d->auto_land_s >= 0 && m->flIdle > d->auto_land_s && !m->flAskOn; }
#include "movers_jet.c" /* SDK 86: sled, nozzles, nose snap, and the wings' shared load (FlUnmanned) */
#define FL_SETTLE_S 1.0f /* seconds a helicopter sits low with its collective down before it flattens, bouncing or not */
#define FL_STANDS 0.2f    /* m/s: slower than this on its gear, its wheel brakes hold the spot */
#define FL_SPOT_PULL 25.0f /* m/s2 back to the spot per metre off it: 0.5 m/s2 of slope moves it 2 cm */
#define FL_REST 2.0f      /* metres over height_min, its gear springs at full droop included, that count as resting */

/* Rays reach past its highest height, so a cruise over hills keeps reading the ground. */
static float FlReach(const MvConf* d) { return fminf(d->hover.height_max * 1.5f + 30.0f, 800.0f); }

/* Its gap over the surface. It takes hold once it sits on the ground; without a reading it holds over the last one. */
static float FlGap(MvUnit* m, const MvDef* def, const float p[3], float dt)
{
    const MvHover* h = &def->def.hover;
    const float reach = FlReach(&def->def), surface = HvSurface(m, p, reach);
    const int good = surface > -1e8f && p[2] - surface > -3.0f && p[2] - surface < reach;
    if (good) m->lastSurface = surface;
    const float gap = p[2] - (good || !m->engaged ? surface : m->lastSurface);
    m->height = good || m->engaged ? gap : 0;
    m->lost = good ? 0 : m->lost + dt;
    if (!m->engaged && good && gap < fmaxf(h->height_min, m->jet.launch != HF_LAUNCH_DONE ? def->def.launch.height : 0) + 1.0f) /* or up on its rail, taken over */
    {
        m->engaged = 1;
        m->targetHeight = m->flWant = h->height_min;
        m->flDatum = surface;
        m->flParked = 1;
        if (def->def.mode == HF_MOVE_HELI) m->flWant = -2.0f; /* collective down: it sits */
        ApiLog(def->mod, "mover: unit %u is on the ground (%.2f m): it flies when driven", m->entity, (double)gap);
    }
    return gap;
}

/* Its crew is aboard: hands off the keys, it still flies. Under g_mvLock. */
static int FlCrewed(const MvUnit* m) { return m->driver != HF_DRIVER_NONE || (SeatsTaken(m->entity, MvDefOf(m)->def.entity) & 1); }

static void FlIdle(MvUnit* m, float dt) { m->flIdle = FlCrewed(m) ? 0 : m->flIdle + dt; }

/* This machine had another's copy of it and now moves it, in the air: it flies on at the height it has. Without this it
 * would wait for the ground to take hold of, and fall. What a transport still carries is not flying yet. */
static void FlTakeOver(MvUnit* m, const MvDef* def, const float p[3], float gap)
{
    if (!m->zSeenOk || gap > FlReach(&def->def) || MvCarried(m->entity)) return;
    m->zSeenOk = 0;
    m->engaged = 1;
    m->flDatum = p[2] - gap;
    m->flWant = m->targetHeight = gap;
    m->flPitch = 1;
    m->flParked = 0; m->flIdle = 0;
    if (!m->jet.launch) m->jet.launch = HF_LAUNCH_DONE; /* it left its rail long ago */
    ApiLog(def->mod, "mover: unit %u is this machine's now, %.0f m up: it flies on", m->entity, (double)gap);
}

/* A plane's wings: realistic flight with our own short take-off and landing; the nose follows the crosshair
 * up to 30 degrees, trading speed. Its wings lift weight x (airspeed / stall_speed)^2 at their most: at stall_speed
 * they just carry it, slower they can't, faster they can pull more. The pilot asks for a climb angle, lift x
 * climb_max (the view's pitch, or Space and Control), and the wings turn the flight path onto it at path_gain, no
 * harder than they can or than pull_up / push_down. Nothing lifts it off its gear but its wings: on its gear they carry
 * at most 0.9 of its weight until the pilot pulls up at takeoff_speed or faster, as a real plane rotates (SDK 62). Height costs speed through gravity (and climb_rate
 * of spare thrust holds a climb at top speed, FlPlaneDrive); a dive gains it back. Nobody flying it for auto_land_s, it
 * glides down at `glide` (FlAutoLand holds landing_speed); a broken engine or control zone (znSink) sinks it at that rate. Above hover.height_max the
 * pilot can't climb. Returns the wings' upward and backward push (m/s2) and sets m->flThrust, m->flAoa. */
static void FlWings(MvUnit* m, const MvConf* d, const float v[3], int onGround, float dt, float* az, float* aBack)
{
    const MvHover* h = &d->hover;
    const float vh = sqrtf(v[0] * v[0] + v[1] * v[1]), V = sqrtf(vh * vh + v[2] * v[2]);
    const float gamma = vh > 1.0f ? atan2f(v[2], vh) : 0.0f, weight = 1.0f - h->carried, alt = m->pos[2] - m->flDatum;
    FlIdle(m, dt);
    if (m->jet.hover <= 0) m->flAskOn = 0; /* its nozzles hold an asked height, its wings don't */
    const float climbMax = d->climb_max;
    float want = m->lift * climbMax;
    if (FlUnmanned(m, d)) want = JtVtol(d) ? 0 : -d->glide; /* a jet with nozzles slows level, then sinks on them */
    if (m->znSink > 0) want = -asinf(MvClamp(m->znSink / fmaxf(V, 1.0f), 0, sinf(climbMax)));
    want = MvClamp(fminf(want, (h->height_max - alt) / 30.0f * climbMax), -climbMax, climbMax); /* its ceiling */
    const float most = weight * V * V / (d->stall_speed * d->stall_speed); /* the wings' most lift, in g */
    const float level = weight * cosf(gamma);
    float n = JtPull(m, d, V, level, level + V / MV_G * d->path_gain * (want - gamma), onGround);
    if (onGround) n = fmaxf(n, 0); /* on its gear the ground holds it down, not the wings */
    /* SDK 62: rolling on its gear its wings sit flat; only a pull-up at takeoff_speed or faster rotates it off */
    if (onGround && (V < d->takeoff_speed || want <= 0.01f)) n = fminf(n, 0.9f * weight);
    /* SDK 64: climbing out (just off its gear, under landing_speed, within FL_CLIMB_OUT m) it pulls no more than
     * FL_ROTATE_G: a real rotation holds about 1.1-1.2 g and the plane accelerates to its climb speed in ground effect,
     * rather than zooming up on the margin its wings first have at takeoff_speed (1.15 x stall: 1.32 g) */
    if (!onGround && V < d->landing_speed && m->height < h->height_min + FL_CLIMB_OUT) n = fminf(n, FL_ROTATE_G * weight);
    if (JtVtol(d)) m->jet.ask = MV_G * MvClamp(n, -d->push_down, d->pull_up) * cosf(gamma); /* its nozzles add what its wings can't */
    n = MvClamp(n, -fminf(d->push_down, 0.5f * most), fminf(d->pull_up, most));
    /* the bank's turn, g tan(bank), takes its share of the same wings */
    n = FlLoad(m, d, n, weight * cosf(gamma), most, V >= d->stall_speed ? tanf(m->steer * d->bank_max * MV_DEG) : 0);
    *az = MV_G * n * cosf(gamma);
    *aBack = MV_G * n * sinf(gamma); /* lift leans back with the climb */
    m->flThrust = n; /* SDK 56: what its wings carry, times its weight */
    m->flAoa = most > 0.01f ? MvClamp(n / most, -0.5f, 1) * d->alpha_max : 0;
    m->targetHeight = m->height;
}

#include "movers_sling.c" /* SDK 91: a load on its line (HvPush, HvFirstSurface) */

/* On its gear with the collective asking for less than its gear's height: it has landed. Until the collective comes up
 * again nothing but its brake moves it: its rotor is all that could push or turn it, and that carries nothing. */
static int FlLanded(const MvUnit* m, const MvConf* d)
{
    return m->height < d->hover.height_min + FL_GEAR && m->targetHeight < d->hover.height_min;
}

/* Landed (the collective `over` metres over the ground) with the keys let go, the pilot lowers it the rest of the way, or
 * it stays light on its gear and slides. Metres this update. */
static float FlLower(const MvUnit* m, const MvHover* h, float over, float dt)
{
    return m->height < h->height_min + FL_GEAR && over < h->height_min && m->lift <= 0 ? h->climb_rate * dt : 0;
}

/* Where its collective goes this update: down for a broken rotor or with nobody aboard, to a height mover_height asked, or
 * as its pilot moves it. alt, groundAlt: its own and the ground's altitude over flDatum. */
static void FlCollective(MvUnit* m, const MvConf* d, float alt, float groundAlt, float dt)
{
    const MvHover* h = &d->hover;
    FlIdle(m, dt);
    if (fabsf(m->lift) > 0.02f) m->flAskOn = 0;
    if (m->znSink > 0) m->flWant = fminf(m->flWant, alt) - m->znSink * dt; /* it can only come down */
    else if (m->flAskOn) m->flWant = MvToward(m->flWant, m->flAsk, SlClimb(m, h->climb_rate) * dt);
    else if (FlUnmanned(m, d)) m->flWant -= d->land_rate * dt; /* nobody flies it: it lowers the collective at land_rate */
    else m->flWant += m->lift * SlClimb(m, h->climb_rate) * dt;
    m->flWant -= FlLower(m, h, m->flWant - groundAlt, dt);
    m->flWant = MvClamp(m->flWant, groundAlt - 2.0f, h->height_max); /* 2 m under the ground: it sits on its gear */
    m->targetHeight = m->flWant - groundAlt;
}

/* A helicopter's collective (Jan's design): the keys move the altitude where its thrust equals its weight, and it stays
 * there when they let go. Thrust falls with air density, exp(-alt / H). Real air's H is 8.4 km; H = height_max / ln
 * thrust_max puts its ceiling at height_max over flDatum. No ground effect: at this H its real 10 % would hold it 15 m
 * up. A broken zone (znSink) lowers the collective and sinks it at znSink: autorotation, or a fall for a lost rotor. */
static float FlHeliHeave(MvUnit* m, const MvConf* d, const float p[3], float gap, float vz, float dt)
{
    const MvHover* h = &d->hover;
    const float scale = h->height_max / logf(d->thrust_max), alt = p[2] - m->flDatum, groundAlt = alt - gap;
    const float wn = sqrtf(MV_G / scale); /* thinning air acts as a spring of g / H, damped by damping x critical */
    FlCollective(m, d, alt, groundAlt, dt);
    /* The collective's floor still gives ~97 % of its weight at this H, so it would ride its gear springs at full droop.
     * Resting there with the collective down, it flattens its blades, as a pilot does, and its weight settles it. */
    const int down = m->flWant <= groundAlt - 1.95f, low = gap < h->height_min + FL_REST;
    /* A heavy craft bounces on its gear springs carrying only a few % of its weight, so vz never settles: after
     * FL_SETTLE_S down and low it flattens anyway. Once begun, a gear bounce can't stop it. */
    m->flLow = down && low ? m->flLow + dt : 0;
    /* Parked (set down by a Pelican, or flattened on its gear) and nobody has driven it since: nobody raises the
     * collective, so a bounce off its gear (a heavy drop) doesn't spool its blades and float it (Garuda run 70). */
    if (m->driver != HF_DRIVER_NONE || (m->flAskOn && m->flAsk > groundAlt + h->height_min)) m->flParked = 0;
    const int flatten = m->flParked || (down && low && (fabsf(vz) < 0.25f || m->flLow > FL_SETTLE_S || m->flPitch < 1.0f));
    m->flPitch = MvClamp(m->flPitch + (flatten ? -dt : dt) / d->spool_time, 0, 1);
    if (m->flPitch <= 0 && down && low && m->driver == HF_DRIVER_NONE) m->flParked = 1;
    /* SDK 85 mover_thrust: a craft that lost engines has less of thrust_max; its ceiling, where the thinner air leaves
     * it no more than its weight, falls to H ln(share x thrust_max), and under share 1 / thrust_max it can't hover. */
    const float most = d->thrust_max * (1.0f - m->flThrustCut);
    const float thrust = m->flPitch * fminf(expf((m->flWant - alt) / scale), most); /* times its weight */
    m->flThrust = thrust * (1.0f - h->carried); /* SDK 56: mover_state's thrust, the share its rotor carries */
    float az = (1.0f - h->carried) * MV_G * thrust - 2 * h->damping * wn * vz;
    if (m->znSink > 0) return fmaxf(fminf(az, (1.0f - h->carried) * MV_G + 2.0f * (-m->znSink - vz)), 0); /* sinks at znSink */
    return SlLift(m, az, (1.0f - h->carried) * MV_G * m->flPitch * most);
}

/* A plane's horizontal push: thrust up to speed against quadratic drag, throttle below 0 brakes (air brakes aloft,
 * wheel brakes rolling, reverse_speed taxiing), parking brake on its gear, and sideslip damped by side_drag. Aloft its
 * steer banks it and the bank sets the turn, g tan(bank) / speed; on its gear it steers like a car. */
static void FlPlaneDrive(MvUnit* m, const MvDef* def, const float fl[2], const float v[3], float dt, float a[2], float* yawRate)
{
    const MvConf* d = &def->def;
    const int onGround = m->height < d->hover.height_min + FL_GEAR;
    const float vf = v[0] * fl[0] + v[1] * fl[1], side = -fl[1] * v[0] + fl[0] * v[1], vh = sqrtf(v[0] * v[0] + v[1] * v[1]);
    const float t = m->throttle, top = MvTop(m, d, dt);
    float push = t > 0 ? t * d->acceleration * (top * top) / (d->speed * d->speed) : 0;
    if (t < -0.05f && vf > 0.1f) push = fmaxf(t * (onGround ? d->wheel_brake : d->air_brake), -vf / dt); /* SDK 62: wheel or air brakes */
    else if (t < -0.05f && onGround) push = t * d->acceleration * (d->reverse_speed * d->reverse_speed) / (d->speed * d->speed);
    else if (onGround && fabsf(t) < 0.05f && fabsf(vf) < 1.5f) push = -MvClamp(vf / dt, -d->wheel_brake, d->wheel_brake);
    *yawRate = onGround || vf < d->stall_speed ? m->steer * MvRate(d, vf) : MV_G * m->jet.turn / vf;
    if (d->drive != NULL) { const HfMoverPush p = MvPush(m, def, dt); push = p.forward; *yawRate = p.turn; }
    /* spare thrust: at top speed, full throttle holds a climb of climb_rate (g x climb_rate / speed); drag matches it
     * level, so the top speed stays `speed`. Climbing past it, gravity takes the speed; diving gives it back. */
    const float spare = MV_G * d->hover.climb_rate / d->speed;
    if (t > 0 && d->drive == NULL) push += t * spare * (top * top) / (d->speed * d->speed);
    const float cd = (d->acceleration + spare) / (d->speed * d->speed);
    if (push > 0) push *= 1.0f - m->flThrustCut; /* SDK 86 mover_thrust: engines lost */
    m->jet.engine = fmaxf(push, 0);
    a[0] = push * fl[0] - cd * vh * v[0] + d->hover.side_drag * side * fl[1];
    a[1] = push * fl[1] - cd * vh * v[1] - d->hover.side_drag * side * fl[0];
}

/* The up it rights itself to: a helicopter's thrust along the push it wants plus its weight, at most FL_TILT_MAX
 * (or tilt_limit) off vertical; a plane's banked into the turn and pitched along its climb. */
static void FlUp(const MvUnit* m, const MvConf* d, const float fl[2], const float v[3], const float a[2], float yawRate, float n[3])
{
    if (d->mode == HF_MOVE_PLANE)
    {
        const float vf = fmaxf(v[0] * fl[0] + v[1] * fl[1], d->stall_speed), h = m->jet.hover, lat = (1.0f - h) * vf * yawRate;
        /* its path, and the wing's angle to it; hovering on its nozzles, the view's pitch */
        const float nose = (1.0f - h) * (MvClamp(atan2f(v[2], vf), -d->climb_max, d->climb_max) + m->flAoa) + h * m->viewPitch + m->jet.nose[0];
        const float climb = tanf(MvClamp(nose, -1.2f, 1.2f)) * MV_G;
        n[0] = -fl[1] * lat - fl[0] * climb; n[1] = fl[0] * lat - fl[1] * climb; n[2] = MV_G;
    }
    else
    {
        const float lim = tanf(d->tilt_limit > 0 ? fminf(d->tilt_limit * MV_DEG, 1.2f) : FL_TILT_MAX) * MV_G, ah = sqrtf(a[0] * a[0] + a[1] * a[1]);
        const float k = ah > lim ? lim / ah : 1.0f;
        n[0] = a[0] * k; n[1] = a[1] * k; n[2] = MV_G;
    }
    const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    n[0] /= l; n[1] /= l; n[2] /= l;
}

/* SDK 64, heli.mouse_pitch NOSE: a pilot's cyclic. Its rotor's thrust tilts with its nose, m->flCyclic forward (the
 * view's ask, ViewSteer), so its forward push is g tan(tilt) while the collective holds its weight. Air drag, quadratic,
 * tops it out at `speed` with the nose at its most tilt (body.tilt_limit, default 30 degrees); its sideways slide dies
 * at side_drag, turning its path with its heading. aTilt (what FlUp tilts its rotor by) is the push without the drag. */
static void FlCyclic(MvUnit* m, const MvConf* d, const float fl[2], const float v[3], float a[2], float aTilt[2], float* yawRate)
{
    const float tmax = d->tilt_limit > 0 ? fminf(d->tilt_limit * MV_DEG, 1.2f) : FL_TILT_MAX;
    const float vf = v[0] * fl[0] + v[1] * fl[1], side = -fl[1] * v[0] + fl[0] * v[1], vh = sqrtf(v[0] * v[0] + v[1] * v[1]);
    const float pace = fminf(fabsf(vf) / d->speed, 1.0f);
    *yawRate = m->steer * MvRate(d, vf) * (1.0f + (d->turn_rate_top / d->turn_rate - 1.0f) * pace);
    const float push = MV_G * tanf(MvClamp(m->flCyclic, -tmax, tmax)), cd = MV_G * tanf(tmax) / (d->speed * d->speed);
    const float cap = d->side_grip * MV_G, grip = cap > 0 ? MvClamp(d->hover.side_drag * side, -cap, cap) : d->hover.side_drag * side;
    aTilt[0] = push * fl[0] + grip * fl[1];
    aTilt[1] = push * fl[1] - grip * fl[0];
    /* slowed (mover_speed, a broken zone), less push reaches the air, but the nose and its guns still go where it looks */
    const float lost = push * (1.0f - MvShare(m) * MvShare(m));
    a[0] = aTilt[0] - lost * fl[0] - cd * vh * v[0];
    a[1] = aTilt[1] - lost * fl[1] - cd * vh * v[1];
}

/* A helicopter's wheel brakes. Cancelling its speed each update (HvDrive) leaves the bit gravity adds in between, so on
 * a slope it creeps: once it stands, they also pull it back to its spot, together no harder than its brake. */
static void FlWheelBrakes(MvUnit* m, const MvConf* d, const float* p, const float v[3], float a[2])
{
    if (!m->holding || v[0] * v[0] + v[1] * v[1] > FL_STANDS * FL_STANDS || (m->flSpot[0] == 0 && m->flSpot[1] == 0))
    {
        m->flSpot[0] = p[0]; m->flSpot[1] = p[1];
        return;
    }
    a[0] += FL_SPOT_PULL * (m->flSpot[0] - p[0]); a[1] += FL_SPOT_PULL * (m->flSpot[1] - p[1]);
    const float all = sqrtf(a[0] * a[0] + a[1] * a[1]);
    if (all > d->brake) { a[0] *= d->brake / all; a[1] *= d->brake / all; }
}

/* Landed, it brakes to a stop from any speed, whatever its throttle lever and strafe ask, and its pedals turn it only as
 * far as its blades still have pitch. HvDrive brakes under 1.5 m/s with the lever closed: a landing at 12 m/s slid 180 m,
 * and with the lever left open it drove off over the ground at 35 m/s (Jan's Bee, 24 Dec). */
static void FlLandedPush(MvUnit* m, const MvConf* d, const float v[3], float dt, float a[4], float* yawRate)
{
    const float vh = sqrtf(v[0] * v[0] + v[1] * v[1]), b = vh > 1e-3f ? fminf(d->brake, vh / dt) / vh : 0;
    a[0] = a[2] = -b * v[0];
    a[1] = a[3] = -b * v[1];
    *yawRate = m->steer * MvRate(d, 0) * m->flPitch;
    m->holding = 1;
}

/* A helicopter's horizontal push (a[0..1]) and what its rotor tilts by (a[2..3]): its cyclic while the view flies its
 * nose aloft (SDK 64), else HvDrive's push, which it tilts by whole. */
static void FlHeliPush(MvUnit* m, const MvDef* def, const float fl[2], const float v[3], float dt, float a[4], float* yawRate)
{
    const int onGround = m->height < def->def.hover.height_min + FL_GEAR;
    if (m->flCyclicOn && def->def.drive == NULL && !onGround) FlCyclic(m, &def->def, fl, v, a, a + 2, yawRate);
    else if (def->def.drive == NULL && FlLanded(m, &def->def)) FlLandedPush(m, &def->def, v, dt, a, yawRate);
    else { HvDrive(m, def, fl, v, dt, a, yawRate); a[2] = a[0]; a[3] = a[1]; }
    if (onGround && m->deck.share <= 0) FlWheelBrakes(m, &def->def, m->pos, v, a); /* on a deck: DkStay */
    else m->flSpot[0] = m->flSpot[1] = 0;
    m->flCyclicOn = 0; /* ViewSteer sets it again next update while the view flies it */
}

/* SDK 56: another machine's flier, a physics body the engine replicates: its vertical speed from its root's height and
 * its thrust over its weight from its climb's change, (g + dvz/dt) / g, both eased over FL_COPY_S so a frame's jitter
 * doesn't flicker a wing beat or a rotor sound. */
#define FL_COPY_S 0.3f
static void FlCopyClimb(MvUnit* m, float dt)
{
    float p[3];
    if (dt <= 0 || !m->unit || !EvpUnitPosition(m->unit, p) || !isfinite(p[2])) { m->zSeenOk = 0; return; }
    const float k = fminf(1.0f, dt / FL_COPY_S);
    if (m->zSeenOk)
    {
        const float vz = (p[2] - m->zSeen) / dt, was = m->vz;
        m->vz += (MvClamp(vz, -80, 80) - m->vz) * k;
        m->flThrust += (MvClamp(1.0f + (m->vz - was) / (dt * MV_G), 0, 3) - m->flThrust) * k;
    }
    m->zSeen = p[2];
    m->zSeenOk = 1;
}

/* SDK 62: a plane with nobody aboard comes in at landing_speed and brakes to a stop. */
static void FlLandUnmanned(MvUnit* m, const MvConf* d, int onGround, float vf)
{
    if (!FlUnmanned(m, d) || d->drive != NULL) return;
    if (JtVtol(d)) { m->throttle = vf > (onGround ? 1.5f : d->vtol.hover_speed) ? -1.0f : 0.0f; return; } /* it slows, hovers and sinks */
    m->throttle = onGround ? (vf > 1.5f ? -1.0f : 0.0f) : MvClamp((d->landing_speed - vf) / 5.0f, -1, 1);
}

/* The up a helicopter on its gear rights itself to: as it lies, up to tilt_limit off vertical (default 30 degrees), past
 * that back to it. Not the slope under its root (HvTargetUp): a long hull on rocks lies otherwise, and turning it to that
 * slope pries it up off them, so it hops. */
static void FlRestUp(const MvUnit* m, const MvConf* d, const float* w, float n[3])
{
    if (DkOn(m, d)) { memcpy(n, m->deck.up, 3 * sizeof *n); return; }
    const float lim = (d->tilt_limit > 0 ? d->tilt_limit : 30.0f) * MV_DEG, side = sqrtf(w[8] * w[8] + w[9] * w[9]);
    n[0] = n[1] = 0; n[2] = 1;
    if (m->waterDepth > 0) return;
    if (w[10] >= cosf(lim)) { memcpy(n, w + 8, 12); return; }
    if (side > 1e-4f) { n[0] = w[8] / side * sinf(lim); n[1] = w[9] / side * sinf(lim); n[2] = cosf(lim); }
}

/* A plane's push: its wings, engine and drag, and with vtol its nozzles. Returns the up part, m/s2. */
static float FlPlane(MvUnit* m, const MvDef* def, float fl[2], float dt, float a[2], float* yawRate)
{
    const MvConf* d = &def->def;
    const float* v = m->jet.v;
    const float* air = m->deck.share > 0 ? m->deck.air : v; /* on a moving deck its wings feel the wind over it */
    const int onGround = m->height < d->hover.height_min + FL_GEAR;
    const float vh = sqrtf(v[0] * v[0] + v[1] * v[1]);
    float az, back, noseYaw = 0, swing[2] = {0, 0};
    const int off = JtNose(m, d, v, dt, fl, swing, &noseYaw);
    if (JtVtol(d)) JtNozzles(m, d, sqrtf(vh * vh + v[2] * v[2]), dt);
    FlWings(m, d, air, onGround, dt, &az, &back);
    FlLandUnmanned(m, d, onGround, v[0] * fl[0] + v[1] * fl[1]);
    FlPlaneDrive(m, def, fl, v, dt, a, yawRate);
    if (vh > 1.0f) { a[0] -= back * v[0] / vh; a[1] -= back * v[1] / vh; }
    if (off) { a[0] += swing[0]; a[1] += swing[1]; *yawRate = noseYaw; }
    DkPlaneBrake(m, d, v, dt, a);
    return JtVtol(d) && d->drive == NULL ? JtPush(m, d, fl, az, dt, a, yawRate) : az;
}

#include "movers_arrive.c" /* SDK 90: a helicopter flown in to its landing spot (HvRead, FlUp, HvAttitude) */

/* One update of a flier on the machine that simulates it, at the pose w and speeds v, om. */
static void FlStep(MvUnit* m, const MvDef* def, const float w[16], float v[3], float om[3], float dt)
{
    const MvConf* d = &def->def;
    const float gap = FlGap(m, def, w + 12, dt), mass = d->hover.mass;
    m->vz = v[2];
    if (FaFlies(m, def, w, v, om, gap, dt)) return;
    if (!m->engaged) FlTakeOver(m, def, w + 12, gap);
    DkEnter(m, def, w, v, om, dt);
    if (!m->engaged) { m->status = HF_MOVER_WAITING; m->flThrust = 0; return; }
    m->status = HF_MOVER_MOVING;
    float fl[2] = {-sinf(m->yaw), cosf(m->yaw)}, a[4] = {0, 0, 0, 0}, yawRate = 0, n[3];
    const int plane = d->mode == HF_MOVE_PLANE, onGround = gap < d->hover.height_min + FL_GEAR;
    const float vf = v[0] * fl[0] + v[1] * fl[1];
    float az;
    memcpy(m->jet.v, v, sizeof m->jet.v);
    if (JtLaunch(m, def, w, dt, a, &yawRate, n))
    {
        const float push[3] = {a[0] * mass * dt, a[1] * mass * dt, a[2] * mass * dt};
        HvPush(m, push, NULL);
        HvAttitude(m, d, w, om, n, yawRate, dt);
        m->speed = vf; m->turning = om[2];
        return;
    }
    CtPilot(m, d, v, dt);
    if (plane) az = FlPlane(m, def, fl, dt, a, &yawRate);
    else { SlCarry(m, w, m->deck.air, m->deck.airTurn, mass, dt); az = FlHeliHeave(m, d, w + 12, gap, v[2], dt); FlHeliPush(m, def, fl, v, dt, a, &yawRate); }
    yawRate += m->znSpin; /* a broken tail rotor's torque turns it whatever the pedals do */
    DkStayDown(m, d, w + 12, v, dt, a, &yawRate);
    CtPush(m, v, dt, a, &yawRate);
    const float j[3] = {a[0] * mass * dt, a[1] * mass * dt, az * mass * dt};
    HvPush(m, j, NULL);
    DkBear(m, d, v[2], dt);
    if (plane && onGround && m->flThrust < 0.95f * (1.0f - d->hover.carried)) HvTargetUp(m, d, w, n);
    else if (!plane && (m->flParked || (onGround && m->targetHeight <= FL_GEAR))) FlRestUp(m, d, w, n);
    else FlUp(m, d, fl, v, plane ? a : a + 2, yawRate, n);
    HvAttitude(m, d, w, om, n, yawRate, dt);
    m->speed = vf;
    m->turning = om[2];
    m->deck.speed = hypotf(v[0], v[1]);
}
