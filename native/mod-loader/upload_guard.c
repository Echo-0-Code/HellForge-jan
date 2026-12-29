/* A hang of the game's renderer, build 25480438: d3d12_upload_page_alloc (exe 0x7009C0), which every thread that copies
 * something to the graphics card goes through. A thread that finds the upload page full makes a new one and links it
 * behind the page in use. When another thread linked one first, it tries the same "next" again and again and never
 * looks for room again, so with every uploading thread in that loop no new page is ever taken into use: eight threads
 * stood there while the game waited for them (the 128 MiB limit on one buffer is another fault of this function;
 * game-code/MODEL-BUFFER-LIMIT-TRACE.md in the project files). The loop is rewritten in place to walk to the end of the
 * list and link there. Included by render_guards.c: PinMatches (packages.c), JournalPut (live_code.c), Note, g_build,
 * g_fired. */

#define UP_AT 0x700AEAu /* an alignment nop, the loop (mov, xor, lock cmpxchg, jnz) and the jmp back to the retry */
static const uint8_t kUpPin[] = {0x66,0x0f,0x1f,0x44,0x00,0x00, 0x48,0x8b,0x0b, 0x33,0xc0, 0xf0,0x48,0x0f,0xb1,0x71,0x20,
    0x75,0xf3, 0xe9,0xee,0xfe,0xff,0xff};
/* mov rcx,[rbx]; next: xor eax,eax; lock cmpxchg [rcx+0x20],rsi; je done; mov rcx,rax; jmp next; nop; done: (the jmp).
 * A failed cmpxchg leaves the page linked there in rax. */
static const uint8_t kUpLink[] = {0x48,0x8b,0x0b, 0x33,0xc0, 0xf0,0x48,0x0f,0xb1,0x71,0x20, 0x74,0x06, 0x48,0x8b,0xc8,
    0xeb,0xf1, 0x90};

static int g_upState; /* 0 waiting, 1 installed, -1 not */
static int g_upTries;
static ULONGLONG g_upLoadedAt;

static int UploadGuardInstallAt(uintptr_t at)
{
    return PinMatches(at, kUpPin, sizeof kUpPin) && !JournalPut(at, kUpLink, sizeof kUpLink);
}

/* From the start, as the render guards: the first uploads run before the game has loaded. */
static void UploadGuardInstall(void)
{
    if (g_upState != 0) return;
    if (strcmp(g_build, "25480438")) { g_upState = -1; return; }
    const uintptr_t at = (uintptr_t)GetModuleHandleW(NULL) + UP_AT;
    if (!PinMatches(at, kUpPin, sizeof kUpPin))
    {
        if (!g_fired[HF_EVENT_GAME_LOADED]) return;
        if (g_upLoadedAt == 0) g_upLoadedAt = GetTickCount64();
        if (GetTickCount64() - g_upLoadedAt < 60000) return;
        g_upState = -1;
        Note("upload guard: not installed; the upload pages' code is not the reviewed one");
        return;
    }
    if (UploadGuardInstallAt(at))
    {
        g_upState = 1;
        Note("upload guard: a thread that loses the race for a new upload page links its own behind it");
    }
    else if (++g_upTries >= 100) /* a thread stood in the loop, or the write was refused */
    {
        g_upState = -1;
        Note("upload guard: not installed; its code could not be rewritten");
    }
}
