/* A mover's speed from its power, its grip and the slope (docs/modding/movers.md "tracks", SDK 36 and 63). Included by
 * movers.c before MvSpeedTurn. */

#define MV_HULL_GRADE_S 0.5f /* seconds: a hull's slope is averaged over this, so a rock doesn't slow it */

/* A driven axle's share of the weight on a grade. The load moves to the rear by about (centre of mass height /
 * wheelbase) x (a/g + sin slope), 0.25 x for a car, so a rear drive climbs best and a front drive worst. */
static float MvDrivenShare(uint32_t axles, float grade, float accel)
{
    const float rear = MvClamp(0.5f + 0.25f * (accel / MV_G + grade / sqrtf(1 + grade * grade)), 0.1f, 0.9f);
    return axles == (HF_AXLE_FRONT | HF_AXLE_REAR) ? 1.0f : axles == HF_AXLE_REAR ? rear : 1.0f - rear;
}

/* SDK 63 tracks with power: the push is the tracks' grip or the power over the speed, whichever is less; the slope and
 * rolling take theirs; drive.acceleration (a) caps what is left (a smooth ride for riders on the deck). */
static float MvPowerAccel(const MvUnit* m, const MvConf* d, float v, float want, float a)
{
    const float c = 1.0f / sqrtf(1 + m->grade * m->grade), dir = want > v ? 1.0f : -1.0f;
    const float push = fminf(d->grip * MV_G * c, d->power / (d->hover.mass * fmaxf(fabsf(v), 0.3f)));
    return fminf(a, push - MV_G * (m->grade * c * dir + d->crr * c));
}

/* Wheels or tracks on the ground: every wheel brakes, only the driven ones push; uphill takes some of it, downhill adds. */
static float MvGripAccel(const MvDef* def, float grade, float v, float want, float a, int slowing)
{
    const float c = 1.0f / sqrtf(1 + grade * grade), dir = want > v ? 1.0f : -1.0f;
    const float grip = def->def.grip * MV_G * c;
    a = slowing ? fminf(a, grip) : fminf(a, grip * MvDrivenShare(def->axles, grade, a * dir));
    return a - MV_G * grade * c * dir;
}

/* A tracked vehicle its physics body carries (MvBodyTick). */
static int MvBodyTracks(const MvUnit* m, const MvDef* def) { return m->physics && def->asked == HF_MOVE_TRACKS; }

/* Its slope is its hull's: no step over the ground reads one for it, and its power has to lift it uphill. */
static void MvBodyGrade(MvUnit* m, const MvDef* def, const float w[16], float dt)
{
    if (!MvBodyTracks(m, def)) return;
    const float rise = w[6] / fmaxf(sqrtf(w[4] * w[4] + w[5] * w[5]), 0.1f);
    m->grade += (rise - m->grade) * fminf(1.0f, dt / MV_HULL_GRADE_S);
}

/* The most speed it may have after dt: a top speed that fell (its boost ended, a part broke) is braked down to. */
static float MvMost(const MvUnit* m, const MvConf* d, float top, float dt) { return fmaxf(top, m->speed - d->brake * dt); }

/* The speed after dt toward `want`: acceleration speeding up, brake slowing down or turning about. With a drivetrain,
 * the tyres' grip caps both, and a grade adds gravity's pull along it. */
static float MvSpeedToward(const MvUnit* m, const MvDef* def, float want, float top, float dt)
{
    const MvConf* d = &def->def;
    const float v = m->speed;
    const int slowing = fabsf(want) < fabsf(v) || want * v < 0;
    float a = slowing ? d->brake : d->acceleration;
    if (def->axles)
    {
        /* a body on tracks slows by its brake alone: the physics gives it the slope's pull */
        const float grade = slowing && MvBodyTracks(m, def) ? 0 : m->grade;
        a = d->power > 0 && !slowing ? MvPowerAccel(m, d, v, want, a) : MvGripAccel(def, grade, v, want, a, slowing);
        if (a < 0 && fabsf(v) < 0.05f) return 0; /* too steep for its power or grip: it holds where it is */
    }
    const float dv = a * dt; /* negative when a grade beats its grip or brakes: it loses ground or runs away downhill */
    return MvClamp(MvToward(v, want, dv), -d->reverse_speed, MvMost(m, d, top, dt));
}
