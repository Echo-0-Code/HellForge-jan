/* One thread at a time suspends others. Two that do so at once can suspend each other, and then nothing in the process
 * runs again: the watch thread's code writes met the game thread's hooks like that while a game started. Included by
 * hellforge_modloader.c, before all that suspends.
 *
 * Taken before the first SuspendThread and let go after the last ResumeThread. Whoever holds it takes no other lock and
 * calls nothing that does (the heap, the DLL loader, Note) while threads are suspended: one of them may hold it. It does
 * not nest. A mod or DLL with a MinHook of its own is not covered. */
static SRWLOCK g_freezeLock = SRWLOCK_INIT;
static void FreezeBegin(void) { AcquireSRWLockExclusive(&g_freezeLock); }
static void FreezeEnd(void) { ReleaseSRWLockExclusive(&g_freezeLock); }
