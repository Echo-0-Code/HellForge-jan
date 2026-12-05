/* game.dll unloads before the exe's own threads end. At quit the exe's WinHTTP thread still logs through the sink
 * game.dll gave it (exe+0x2360A48, set by C API slot 0x30D5F0; read and called by 0x30D2E0), which then calls into
 * unmapped code and crashes. HellForge clears that sink as game.dll unloads; the exe skips a sink that is 0. */

#define GU_SINK 0x2360A48u
#define GU_SET 0x30D5F0u  /* mov [sink], rcx */
#define GU_CALL 0x30D2F4u /* cmp qword [sink], 0 */
static const uint8_t kGuSetPin[] = {0x48, 0x89, 0x0d, 0x51, 0x34, 0x05, 0x02};
static const uint8_t kGuCallPin[] = {0x48, 0x83, 0x3d, 0x4c, 0x37, 0x05, 0x02, 0x00};

/* The sink, cleared where it points into game.dll's image [base, base + size) and the exe's code is the reviewed one.
 * 1 cleared, 0 left (another build's code, or a sink outside game.dll). */
static int GameUnloadSink(uintptr_t exe, uintptr_t base, size_t size)
{
    uintptr_t sink = 0;
    if (!PinMatches(exe + GU_SET, kGuSetPin, sizeof kGuSetPin) || !PinMatches(exe + GU_CALL, kGuCallPin, sizeof kGuCallPin)) return 0;
    if (SafeRead(exe + GU_SINK, &sink, sizeof sink) || sink < base || sink >= base + size) return 0;
    InterlockedExchangePointer((void* volatile*)(exe + GU_SINK), NULL);
    return 1;
}

typedef struct { USHORT length, capacity; const wchar_t* text; } GuString; /* UNICODE_STRING */
typedef struct { ULONG flags; const GuString* full; const GuString* name; void* base; ULONG size; } GuDll;
typedef LONG(NTAPI* GuRegisterFn)(ULONG flags, void(CALLBACK* fn)(ULONG reason, const GuDll* dll, void* context), void* context, void** cookie);

/* Under the loader lock, as game.dll is unmapped: only flags and the one write. */
static void CALLBACK GameUnloadNotice(ULONG reason, const GuDll* dll, void* context)
{
    (void)context;
    if (reason != 2 || dll == NULL || dll->name == NULL || dll->name->text == NULL) return; /* 2: unloaded */
    if (dll->name->length != 16 || _wcsnicmp(dll->name->text, L"game.dll", 8) != 0) return;
    InterlockedExchange(&g_gameUnloaded, 1);
    if (strcmp(g_build, "25480438") == 0 && GameUnloadSink((uintptr_t)GetModuleHandleW(NULL), (uintptr_t)dll->base, dll->size))
        Note("game.dll unloads: HellForge cleared its log sink in the exe, which the exe's web thread would call after it");
}

static void GameUnloadStart(void)
{
    static void* cookie;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    GuRegisterFn reg = ntdll ? (GuRegisterFn)(void*)GetProcAddress(ntdll, "LdrRegisterDllNotification") : NULL;
    if (reg == NULL || reg(0, GameUnloadNotice, NULL, &cookie) != 0) Note("game.dll unloads: no DLL notice; its log sink stays");
}
