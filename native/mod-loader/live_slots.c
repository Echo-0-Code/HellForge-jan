/* A slot of a table whose handles are places (a mover, its guns and legs, a turret, a status effect, a WEAPONRY box),
 * when its mod is taken out or updated while the game runs. Included by live_code.c.
 * A live set-up runs while the version before still holds its slots, and may yet be refused. So its definition waits
 * in the slot's `next`: taking the old version out (ForgetOnGameThread) moves it in, taking the new one out drops it. */

/* 1 while `mod` is being set up live. */
static int SlotSetup(const HfMod* mod) { return g_liveSetup != NULL && g_liveSetup == mod; }

/* 1 when `owner` is the running version of the mod being set up: its slot is the new version's once the change is made. */
static int SlotWaits(const HfMod* owner, const HfMod* mod)
{
    return SlotSetup(mod) && owner != NULL && owner != mod && !ModGone(owner) && !strcmp(owner->id, mod->id);
}

/* `size` bytes kept for later, in `next` when the slot has one already. NULL: out of memory. */
static void* SlotKeep(void* next, const void* from, size_t size)
{
    if (next == NULL) next = malloc(size);
    if (next != NULL) memcpy(next, from, size);
    return next;
}

/* A table row of one entity, its HfMod* first, with what waits for it in *next. Under the table's lock. 0: out of memory. */
static int SlotRowPut(const HfMod* mod, void* row, const void* value, size_t size, void** next)
{
    if (SlotWaits(*(HfMod* const*)row, mod)) return (*next = SlotKeep(*next, value, size)) != NULL;
    memcpy(row, value, size);
    return 1;
}

/* A mod taken out: the row waiting for its place moves in, or goes when it is the mod's own. 1 when one moved in. */
static int SlotRowForget(const HfMod* mod, void* row, size_t size, void** next)
{
    const int own = *next != NULL && *(HfMod* const*)*next == mod, taken = *next != NULL && *(HfMod* const*)row == mod;
    if (!own && !taken) return 0;
    if (!own) memcpy(row, *next, size);
    free(*next);
    *next = NULL;
    return !own;
}

typedef struct SlotCopy { void* to; const void* from; size_t size; SRWLOCK* lock; } SlotCopy;
static void SlotCopyRun(void* arg)
{
    const SlotCopy* c = (const SlotCopy*)arg;
    if (c->lock) AcquireSRWLockExclusive(c->lock);
    memcpy(c->to, c->from, c->size);
    if (c->lock) ReleaseSRWLockExclusive(c->lock);
}

/* A slot its mod no longer holds, written on the game thread (its readers there take no lock), under `lock` when given.
 * NULL, or why not. */
static const char* SlotPut(const HfMod* mod, void* to, const void* from, size_t size, SRWLOCK* lock)
{
    SlotCopy copy = {to, from, size, lock};
    if (g_gameThread != 0 && GetCurrentThreadId() == g_gameThread) { SlotCopyRun(&copy); return NULL; }
    if (!SlotSetup(mod)) return "a mod taken out had it (take it over on the game thread)";
    return g_liveOnGameThread(SlotCopyRun, &copy) ? NULL : "the game thread did not take it";
}
