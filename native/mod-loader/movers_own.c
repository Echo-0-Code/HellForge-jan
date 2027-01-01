/* SDK 126: values of its def one unit has of its own (mover_set's def rows, movers_props.c). Such a unit is moved by its
 * own copy of the def (g_mvOwn), so the mode code reads one def and knows nothing of this. Any def value may be a row here
 * that the modes read each update, as add_mover's redefinition needs too. Included by movers.c after movers_conf.c. */

static const size_t kMvOwn[] = {offsetof(MvConf, speed), offsetof(MvConf, reverse_speed), offsetof(MvConf, strafe_speed), offsetof(MvConf, acceleration),
    offsetof(MvConf, brake), offsetof(MvConf, turn_rate), offsetof(MvConf, cam_back), offsetof(MvConf, cam_up)};
_Static_assert(sizeof kMvOwn / sizeof kMvOwn[0] == MV_OWN, "MvUnit.own has a value for each");

static float MvOwnRead(const MvUnit* m, uint32_t own) { return *(const float*)(const void*)((const char*)&MvDefOf(m)->def + kMvOwn[own]); }

/* The unit's copy of its def made again. NULL, or why add_mover would refuse it. Game thread. */
static const char* MvOwnMake(MvUnit* m, uint32_t set, const float own[MV_OWN])
{
    const MvDef* base = &g_mvDefs[m->def - 1];
    MvDef made = *base;
    for (uint32_t i = 0; i < MV_OWN; i++) if (set >> i & 1u) *(float*)(void*)((char*)&made.def + kMvOwn[i]) = own[i];
    made.def.turn_rate_top *= base->def.turn_rate > 0 ? made.def.turn_rate / base->def.turn_rate : 1; /* its rate at speed goes with it */
    const char* why = set ? MvConfRefusal(&made.def) : NULL;
    if (why != NULL) return why;
    if (set) g_mvOwn[m - g_mvUnits] = made;
    if (own != m->own) memcpy(m->own, own, sizeof m->own);
    m->ownSet = set;
    return NULL;
}

/* One value of the unit's own, or with on 0 its def's again. */
static const char* MvOwnSet(MvUnit* m, uint32_t own, float value, int on)
{
    float values[MV_OWN];
    memcpy(values, m->own, sizeof values);
    values[own] = value;
    return MvOwnMake(m, on ? m->ownSet | 1u << own : m->ownSet & ~(1u << own), values);
}

/* ai_drive's part of the def in this slot, for the copies of it. A drive function's thread holds g_mvLock already. */
static void MvOwnAi(LONG slot)
{
    const int held = g_mvPushThread == GetCurrentThreadId();
    if (!held) AcquireSRWLockExclusive(&g_mvLock);
    for (int i = 0; i < MV_UNITS; i++)
        if (g_mvUnits[i].entity && g_mvUnits[i].ownSet && g_mvUnits[i].def == slot + 1) { g_mvOwn[i].ai = g_mvDefs[slot].ai; g_mvOwn[i].arrive = g_mvDefs[slot].arrive; }
    if (!held) ReleaseSRWLockExclusive(&g_mvLock);
}

/* The def in this slot changed (drop: another mod's, or none): its units' copies follow it. Game thread. */
static void MvOwnAgain(LONG slot, int drop)
{
    for (int i = 0; i < MV_UNITS; i++)
    {
        MvUnit* m = &g_mvUnits[i];
        if (m->entity == 0 || m->ownSet == 0 || m->def != slot + 1) continue;
        const char* why = drop ? NULL : MvOwnMake(m, m->ownSet, m->own);
        if (drop || why != NULL) m->ownSet = 0;
        if (why != NULL) ApiLog(g_mvDefs[slot].mod, "mover: unit %u has its def's values again: with its own %s", m->entity, why);
    }
}
