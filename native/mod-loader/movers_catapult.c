/* SDK 128, deck_launch: a catapult on a carrier's deck (docs/modding/decks.md "Catapult"). The plane is drawn to the track's
 * start and held there; its pilot's throttle fires it, it runs along the track against the deck, and is let go at the
 * end with its nose up for a moment, as a carrier pilot flies hands off. Works where the plane is moved, in the deck's
 * axes, on what DkEnter and DkStay leave. Included by movers_deck.c. */

#define CT_HOOK_M 6.0f      /* metres from the start it may be hooked at; dragged further off, it is let go */
#define CT_HOOK_YAW 0.52f   /* radians */
#define CT_DRAW 1.0f        /* m/s and */
#define CT_DRAW_TURN 0.3f   /* rad/s it is drawn into place with */
#define CT_READY 0.3f       /* metres, */
#define CT_READY_YAW 0.05f  /* and radians off the track that count as in place */
#define CT_PUSH_MOST 35.0f  /* m/s2: 3.6 g, a steam catapult's peak */
#define CT_SIDE 15.0f       /* m/s2 the track holds it to its line with */
#define CT_LATE 2.0f        /* times as long as its run should take: something is in its way */
#define CT_CLIMB 0.14f      /* radians it climbs out at, 8 degrees, */
#define CT_CLIMB_S 2.5f     /* for this long, unless its pilot pulls up more or brakes */

/* The track's own axes in the deck's: where the plane is ahead of its start and left of its line. */
static void CtTrack(const MvUnit* m, float* ahead, float* left)
{
    const HfDeckLaunch* l = &m->thrown.on;
    const float x = m->deck.at[0] - l->at[0], y = m->deck.at[1] - l->at[1], fx = -sinf(l->yaw), fy = cosf(l->yaw);
    *ahead = x * fx + y * fy;
    *left = -x * fy + y * fx;
}

static void CtTo(MvUnit* m, uint32_t state, const char* why)
{
    m->thrown.state = state;
    m->thrown.run = 0;
    if (why) ApiLog(MvDefOf(m)->mod, "deck_launch: plane %u %s", m->entity, why);
}

static int CtOnDeck(const MvUnit* m) { return m->deck.share > 0 && m->deck.carrier == m->thrown.on.carrier && m->deck.index == m->thrown.on.index; }

static int FlCrewed(const MvUnit* m); /* movers_fly.c */

/* Held at the start: whether it stays, and fires. crewed: a pilot who waits with no key down counts too. */
static void CtHeld(MvUnit* m, float ahead, float left, int crewed)
{
    MvThrow* t = &m->thrown;
    const float throttle = m->throttle, off = hypotf(ahead, left), turned = fabsf(MvWrap(m->deck.yaw - t->on.yaw));
    if (!CtOnDeck(m) || off > CT_HOOK_M || (!crewed && t->run > 1)) { CtTo(m, HF_LAUNCH_NONE, "is off the catapult again"); return; }
    if (throttle < -0.5f && t->quiet) { CtTo(m, HF_LAUNCH_NONE, "backs off the catapult"); return; }
    if (throttle <= 0.3f && throttle >= -0.3f) t->quiet = 1;
    if (throttle <= 0.5f || !t->quiet || off > CT_READY || turned > CT_READY_YAW) return;
    CtTo(m, HF_LAUNCH_BURN, "runs along the catapult");
    MvSound(m->entity, MV_CONF(m)->sounds.boost);
}

/* On the track: to its end, off the deck, or stopped by something. v: against the deck. */
static void CtRuns(MvUnit* m, const float v[3], float ahead)
{
    MvThrow* t = &m->thrown;
    const float speed = hypotf(v[0], v[1]);
    if (ahead >= t->on.stroke || !CtOnDeck(m))
    {
        CtTo(m, HF_LAUNCH_DONE, NULL);
        ApiLog(MvDefOf(m)->mod, "deck_launch: plane %u leaves the catapult after %.1f m at %.1f m/s", m->entity, (double)ahead, (double)speed);
    }
    else if (t->run > CT_LATE * sqrtf(2 * t->on.stroke / t->accel)) CtTo(m, HF_LAUNCH_NONE, "was stopped on the catapult and is let go");
}

/* Before its wings and engine: its state, and what they get of its pilot's keys. */
static void CtPilot(MvUnit* m, const MvConf* d, const float v[3], float dt)
{
    MvThrow* t = &m->thrown;
    if (t->state == HF_LAUNCH_NONE) return;
    float ahead, left;
    CtTrack(m, &ahead, &left);
    t->run += dt;
    if (t->state == HF_LAUNCH_RAIL) CtHeld(m, ahead, left, FlCrewed(m));
    else if (t->state == HF_LAUNCH_BURN) CtRuns(m, v, ahead);
    if (t->state == HF_LAUNCH_RAIL) m->throttle = m->steer = m->lift = 0;
    else if (t->state == HF_LAUNCH_BURN) { m->throttle = 1; m->steer = 0; m->lift = 0; }
    else if (t->state == HF_LAUNCH_DONE && t->run < CT_CLIMB_S && m->throttle > -0.5f && m->driver != HF_DRIVER_NONE)
    {
        m->throttle = 1;
        m->lift = fmaxf(m->lift, fminf(1, CT_CLIMB / d->climb_max));
    }
}

/* Its level push and turn, over what its engine and brakes gave: into place, or along the track. v: against the deck. */
static void CtPush(MvUnit* m, const float v[3], float dt, float a[2], float* yawRate)
{
    MvThrow* t = &m->thrown;
    if (t->state != HF_LAUNCH_RAIL && t->state != HF_LAUNCH_BURN) return;
    const DkHit hit = DkUnder(m, m->pos[0], m->pos[1], m->pos[2] + DK_UNDER);
    if (hit.c == NULL || !CtOnDeck(m)) return;
    float ahead, left;
    CtTrack(m, &ahead, &left);
    const float turn = MvWrap(t->on.yaw - m->deck.yaw), yaw = DkYaw(hit.k) + t->on.yaw, fx = -sinf(yaw), fy = cosf(yaw), k = fmaxf(dt, 0.1f);
    const float along = v[0] * fx + v[1] * fy, aside = -v[0] * fy + v[1] * fx; /* ahead and left, in the world */
    const float side = MvClamp((MvClamp(-3 * left, -CT_DRAW, CT_DRAW) - aside) / k, -CT_SIDE, CT_SIDE);
    const float push = t->state == HF_LAUNCH_BURN ? t->accel : MvClamp((MvClamp(-3 * ahead, -CT_DRAW, CT_DRAW) - along) / k, -CT_SIDE, CT_SIDE);
    a[0] = push * fx - side * fy;
    a[1] = push * fy + side * fx;
    *yawRate = MvClamp(3 * turn, -CT_DRAW_TURN, CT_DRAW_TURN);
    m->deck.held = t->state == HF_LAUNCH_RAIL;
    m->deck.keeps = 0;
}

static const char* CtRefusal(const HfDeckLaunch* l)
{
    if (l->size < sizeof *l) return "no HfDeckLaunch or its size";
    if (l->index >= HF_DECKS) return "index 0 .. 15";
    if (!isfinite(l->at[0] + l->at[1] + l->yaw)) return "at and yaw numbers";
    if (!AiIn(l->stroke, 5, 200)) return "stroke 5 .. 200 m";
    return l->speed == 0 || AiIn(l->speed, 5, 120) ? NULL : "speed 5 .. 120 m/s, or 0";
}

/* The plane m hooked to the catapult l. NULL, or why not. */
static const char* CtHook(MvUnit* m, const HfDeckLaunch* l)
{
    const MvConf* d = MV_CONF(m);
    MvThrow t = {.state = HF_LAUNCH_RAIL, .on = *l};
    if (m->deck.carrier != l->carrier || m->deck.index != l->index || !DkOn(m, d)) return "it doesn't stand on that deck";
    if (hypotf(m->deck.at[0] - l->at[0], m->deck.at[1] - l->at[1]) > CT_HOOK_M || fabsf(MvWrap(m->deck.yaw - l->yaw)) > CT_HOOK_YAW)
        return "over 6 m from the start or 30 degrees off the track";
    t.speed = l->speed > 0 ? l->speed : 1.5f * d->stall_speed;
    t.accel = fminf(t.speed * t.speed / (2 * l->stroke), CT_PUSH_MOST);
    m->thrown = t;
    return NULL;
}

/* deck_launch's work under g_mvLock: hooked to l, or let go without one. */
static const char* CtSet(MvUnit* m, const HfDeckLaunch* l, float* accel)
{
    if (m == NULL || MV_CONF(m)->mode != HF_MOVE_PLANE) return "not a plane of add_mover";
    if (MvElsewhere(m)) return "another machine moves it: launch it there";
    if (l == NULL) { m->thrown.state = HF_LAUNCH_NONE; return NULL; }
    const char* why = CtHook(m, l);
    *accel = m->thrown.accel;
    return why;
}

/* SDK 128, deck_launch. 0 done, 1 refused. */
static int ApiDeckLaunch(HfMod* mod, uint32_t entity, const HfDeckLaunch* launch)
{
    if (!WcGameThread(mod, "deck_launch") || MvInDrive(mod, "deck_launch")) return 1;
    const char* why = launch != NULL ? CtRefusal(launch) : NULL;
    float accel = 0;
    AcquireSRWLockExclusive(&g_mvLock);
    if (!why) why = CtSet(MvUnitOf(entity), launch, &accel);
    ReleaseSRWLockExclusive(&g_mvLock);
    if (why) ApiLog(mod, "deck_launch(%u): refused: %s", entity, why);
    else if (launch != NULL) ApiLog(mod, "deck_launch(%u): on the catapult, %.1f m/s2 to %.1f m/s", entity, (double)accel, (double)sqrtf(2 * accel * launch->stroke));
    return why != NULL;
}

/* mover_get's HF_MOVER_CATAPULT. Under g_mvLock. */
static int CtState(const MvUnit* m, uint32_t part, float* value)
{
    *value = (float)m->thrown.state;
    return part == 0 && !MvElsewhere(m);
}
