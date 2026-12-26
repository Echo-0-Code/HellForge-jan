/* What a walker's feet and hull pass besides the 32 living units nearest to it (MvListMobile): anything with a side, alive or
 * dead, a corpse, and whatever stood elsewhere before. Taken for ground or a wall, an enemy that slips past the list lifts a foot
 * or holds the walker (MvSolid). Included by movers_legs.c. */

#define LG_SEEN 32
#define LG_SEEN_MS 1000u /* a unit's verdict holds this long */
#define LG_SEEN_M 0.5f   /* m from where it was first met: it moves by itself */
#define LG_CORPSES 4096u /* more than the game keeps: not the reviewed table */

typedef struct LgSeen { uint32_t unit; int pass, placed; uint64_t at; float first[3]; } LgSeen;
static LgSeen g_lgSeen[LG_SEEN];

/* Whether the game lists the unit as a corpse. */
static int LgCorpse(uint32_t unit)
{
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t manager, rows, row;
    if (!game || !EvpPtr(game + SDK_GLOBAL_Corpses, &manager) || !EvpPtr(manager + 0x40, &rows)) return 0;
    const uint32_t n = EvpU32(manager + 0x18, 0);
    for (uint32_t i = 0; i < n && n <= LG_CORPSES; i++)
        if (EvpPtr(rows + (uintptr_t)i * 8, &row) && EvpU32(row + 12, 0) == unit) return 1;
    return 0;
}

/* The verdict on a unit that stands at `at` (NULL: unknown) and is `alive`: a character or a corpse. One that moved once is passed for good. */
static int LgSeenPass(LgSeen* s, uint32_t unit, int alive, const float at[3], uint64_t now)
{
    if (s->unit != unit) { memset(s, 0, sizeof *s); s->unit = unit; }
    if (at && !s->placed) { memcpy(s->first, at, sizeof s->first); s->placed = 1; }
    if (alive || (at && hypotf(at[0] - s->first[0], at[1] - s->first[1]) > LG_SEEN_M)) s->pass = 1;
    s->at = now;
    return s->pass;
}

/* MvSolid's question for a walker with feet, on the game thread. */
static int LgMoves(uint32_t unit)
{
    const uint64_t now = GetTickCount64();
    LgSeen* s = g_lgSeen;
    for (int i = 0; i < LG_SEEN; i++)
    {
        if (g_lgSeen[i].unit == unit) { s = &g_lgSeen[i]; break; }
        if (g_lgSeen[i].at < s->at) s = &g_lgSeen[i];
    }
    if (s->unit == unit && now - s->at < LG_SEEN_MS) return s->pass;
    float at[3];
    const int placed = EvpUnitPosition(unit, at);
    return LgSeenPass(s, unit, HvCharacter(unit) || LgCorpse(unit), placed ? at : NULL, now);
}

static int (*g_lgMoves)(uint32_t unit) = LgMoves; /* the fixtures' own */
