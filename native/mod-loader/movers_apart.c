/* AI-driven movers keep apart, and clear of the movers others drive (walkers that follow one Helldiver took the same route to the same spot and stood in one
 * another). Each is a circle on the ground, MV_APART_REACH times its def's reach:
 *   - two that overlap move out of each other, a little round as well as apart, so two in line slide past;
 *   - one driving at another bends its way round it;
 *   - one that reaches a standing unit near the spot it was going to takes its place there, beside it.
 * A held one (mover_hold) does not give way. Included by movers.c before the driving. */

#define MV_APART_REACH 1.2f  /* a walker's feet spread a little past its reach */
#define MV_APART_LEVEL_M 2.5f /* further apart in height: one is above the other (a flyer, a ledge) */
#define MV_APART_RATE 8.0f   /* 1/s: an overlap closes at this share of itself a second, */
#define MV_APART_MIN_MS 1.5f /* up to this speed, or the unit's own when that is more, */
#define MV_APART_MAX_MS 3.0f /* and never more than this */
#define MV_APART_SLACK_M 0.03f /* an overlap this small is left: no trembling */
#define MV_APART_ROUND 0.52f /* radians the push is turned by (both turn it the same way, so it stays opposite) */
#define MV_APART_LOOK_M 1.0f /* it bends round a unit this far beyond touching, */
#define MV_APART_LOOK_S 0.4f /* plus what it drives in this time, */
#define MV_APART_BEND 0.9f   /* by this many radians at most, */
#define MV_APART_SLOW 0.3f   /* keeping this share of its speed when right behind the one in its way */
#define MV_APART_TOUCH_M 0.4f /* this near to touching counts as beside */
#define MV_APART_NEAR_M 4.0f  /* a standing unit this much beyond touching the goal is in the way, not at it */

/* The other mover in slot i that shares `m`'s ground, or NULL. Not one with decks: units are meant to drive up onto it. */
static int MvDecked(uint32_t entity); /* movers_deck.c */
static const MvUnit* MvApartOther(const MvUnit* m, int i)
{
    const MvUnit* o = &g_mvUnits[i];
    if (o == m || !o->entity || !o->started || MvDecked(o->entity) || fabsf(o->pos[2] - m->pos[2]) > MV_APART_LEVEL_M) return NULL;
    return o;
}

static float MvApartRoom(const MvUnit* a, const MvUnit* b) { return MV_APART_REACH * (g_mvDefs[a->def - 1].def.reach + g_mvDefs[b->def - 1].def.reach); }

/* The way out of every unit it overlaps, metres (x, y). */
static void MvApartOverlap(const MvUnit* m, float out[2])
{
    out[0] = out[1] = 0;
    for (int i = 0; i < MV_UNITS; i++)
    {
        const MvUnit* o = MvApartOther(m, i);
        if (!o) continue;
        const float dx = m->pos[0] - o->pos[0], dy = m->pos[1] - o->pos[1];
        const float d = sqrtf(dx * dx + dy * dy), over = MvApartRoom(m, o) - d;
        if (over <= MV_APART_SLACK_M) continue;
        const float share = o->hold || !g_mvDefs[o->def - 1].ai ? 1.0f : 0.5f; /* only AI-driven ones give way */
        /* on the same spot there is no way apart to read: each takes a bearing of its own */
        const float a = (float)fmod((double)m->entity * 2.39996323, 6.28318530718);
        out[0] += share * over * (d > 0.05f ? dx / d : cosf(a));
        out[1] += share * over * (d > 0.05f ? dy / d : sinf(a));
    }
}

/* This update's step out of the others, kept to ground it can take. */
static void MvApartPush(MvUnit* m, const MvDef* def, float dt)
{
    float out[2], g;
    if (m->hold) return;
    MvApartOverlap(m, out);
    const float length = sqrtf(out[0] * out[0] + out[1] * out[1]);
    if (length < 1e-4f) return;
    const float most = fminf(MV_APART_MAX_MS, fmaxf(MV_APART_MIN_MS, def->def.speed));
    const float step = fminf(length, fminf(most, length * MV_APART_RATE) * dt);
    const float c = cosf(MV_APART_ROUND), s = sinf(MV_APART_ROUND);
    const float ux = (out[0] * c - out[1] * s) / length, uy = (out[0] * s + out[1] * c) / length;
    const float x = m->pos[0] + ux * step, y = m->pos[1] + uy * step;
    if (MvWall(m, &def->def, ux, uy, step) || !MvSurface(m, &def->def, x, y, m->pos[2], &g) ||
        MvIncline(m, &def->def, ux, uy, step, g) > def->slopeTan) return;
    m->pos[0] = x; m->pos[1] = y; m->pos[2] = g;
}

/* 1: a unit standing near the goal is right here and nearer to it, so this one stays beside it instead of pushing on. */
static int MvApartArrived(const MvUnit* m, const float goal[2])
{
    const float gx = goal[0] - m->pos[0], gy = goal[1] - m->pos[1], mine = gx * gx + gy * gy;
    for (int i = 0; i < MV_UNITS; i++)
    {
        const MvUnit* o = MvApartOther(m, i);
        if (!o || (!o->hold && fabsf(o->speed) > 0.2f)) continue;
        const float dx = o->pos[0] - m->pos[0], dy = o->pos[1] - m->pos[1], room = MvApartRoom(m, o) + MV_APART_TOUCH_M;
        const float ox = goal[0] - o->pos[0], oy = goal[1] - o->pos[1];
        const float close = room + MV_APART_NEAR_M, theirs = ox * ox + oy * oy;
        if (dx * dx + dy * dy <= room * room && theirs < mine && theirs <= close * close) return 1;
    }
    return 0;
}

/* Turns `aim` round the nearest unit in its way. Returns the share of its speed to drive at: less the closer it is
 * behind that unit, 1 with nothing in the way, 0 when it has arrived beside one. */
static float MvApartAim(const MvUnit* m, float aim[2])
{
    if (MvApartArrived(m, aim)) return 0;
    const float dx = aim[0] - m->pos[0], dy = aim[1] - m->pos[1], dist = sqrtf(dx * dx + dy * dy);
    if (dist < 0.05f) return 1;
    const float fx = dx / dist, fy = dy / dist;
    float best = 1e9f, turn = 0, share = 1;
    for (int i = 0; i < MV_UNITS; i++)
    {
        const MvUnit* o = MvApartOther(m, i);
        if (!o) continue;
        const float rx = o->pos[0] - m->pos[0], ry = o->pos[1] - m->pos[1];
        const float along = rx * fx + ry * fy, left = fx * ry - fy * rx, room = MvApartRoom(m, o);
        if (along <= 0 || along >= best || along > room + MV_APART_LOOK_M + fabsf(m->speed) * MV_APART_LOOK_S || fabsf(left) >= room) continue;
        best = along;
        const float a = fminf(MV_APART_BEND, atan2f(room - fabsf(left), along));
        turn = left < -0.05f ? a : -a; /* away from its side; dead ahead: pass on the right */
        share = fmaxf(MV_APART_SLOW, fminf(1.0f, (along - room) / MV_APART_LOOK_M + MV_APART_SLOW));
    }
    if (turn == 0) return 1;
    const float c = cosf(turn), s = sinf(turn);
    aim[0] = m->pos[0] + (dx * c - dy * s);
    aim[1] = m->pos[1] + (dx * s + dy * c);
    return share;
}
