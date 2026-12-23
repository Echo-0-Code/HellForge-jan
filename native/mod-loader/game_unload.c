/* game.dll unloads before the exe's own threads end. At quit the exe's WinHTTP thread still calls two functions
 * game.dll gave it, which are then unmapped code: the log sink (called by 0x30D2E0) and the callback for a failed web
 * request (by 0x30D260; game.dll+0x147E7F0). HellForge clears both as game.dll unloads; the exe skips one that is 0. */

#define GU_SINK 0x2360A48u
#define GU_WEB_ERROR 0x2360BA8u

/* The function pointer at exe + slot, cleared where it points into game.dll's image [base, base + size) and the exe's
 * code that sets and calls it is the reviewed one. 1 cleared, 0 left (another build's code, or not game.dll's). */
static int GameUnloadClear(uintptr_t exe, uint32_t slot, int setPin, int callPin, uintptr_t base, size_t size)
{
    uintptr_t call = 0;
    if (!PinMappedAt(setPin, exe) || !PinMappedAt(callPin, exe)) return 0;
    if (SafeRead(exe + slot, &call, sizeof call) || call < base || call >= base + size) return 0;
    InterlockedExchangePointer((void* volatile*)(exe + slot), NULL);
    return 1;
}

static int GameUnloadSink(uintptr_t exe, uintptr_t base, size_t size)
{
    return GameUnloadClear(exe, GU_SINK, SDK_PIN_LogSinkSet, SDK_PIN_LogSinkCall, base, size);
}

static int GameUnloadWebError(uintptr_t exe, uintptr_t base, size_t size)
{
    return GameUnloadClear(exe, GU_WEB_ERROR, SDK_PIN_WebErrorSet, SDK_PIN_WebErrorCall, base, size);
}

/* Under the loader lock, as game.dll is unmapped: only flags and the two writes. */
static void CALLBACK GameUnloadNotice(ULONG reason, const DllNoticeData* dll, void* context)
{
    (void)context;
    if (reason != DLL_UNLOADED || !DllNoticeIs(dll, L"game.dll")) return;
    InterlockedExchange(&g_gameUnloaded, 1);
    if (strcmp(g_build, SDK_PINS_BUILD) != 0) return;
    const uintptr_t exe = (uintptr_t)GetModuleHandleW(NULL), base = (uintptr_t)dll->base;
    if (GameUnloadSink(exe, base, dll->size))
        Note("game.dll unloads: HellForge cleared its log sink in the exe, which the exe's web thread would call after it");
    if (GameUnloadWebError(exe, base, dll->size))
        Note("game.dll unloads: HellForge cleared its web error callback in the exe, which the web thread would call after it");
}

static void GameUnloadStart(void)
{
    if (!DllNoticeStart(GameUnloadNotice)) Note("game.dll unloads: no DLL notice; its log sink and web error callback stay");
}
