/* Memory kept free for MinHook near D3D12Core.dll. MinHook needs a page within 1 GB of a function for its trampoline, and
 * takes it at the first hook that finds its earlier pages full or out of reach. By then the GPU driver may have reserved
 * all of that range, so whether a hook of D3D12's went in hung on how many hooks came before it. HellForge reserves
 * regions there as the DLL loads, before a device exists, and hands one to MinHook when it finds none (HookRoomGive).
 * Included by hooks.c. */

typedef struct { USHORT length, capacity; const wchar_t* text; } DllName; /* UNICODE_STRING */
typedef struct { ULONG flags; const DllName* full; const DllName* name; void* base; ULONG size; } DllNoticeData;
typedef void(CALLBACK* DllNoticeFn)(ULONG reason, const DllNoticeData* dll, void* context);
#define DLL_LOADED 1
#define DLL_UNLOADED 2

/* Calls `fn` for every DLL loaded or unloaded from now on, under the loader lock. 1 when it will. */
static int DllNoticeStart(DllNoticeFn fn)
{
    void* cookie;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    LONG(NTAPI* reg)(ULONG, DllNoticeFn, void*, void**) = NULL;
    if (ntdll != NULL) reg = (LONG(NTAPI*)(ULONG, DllNoticeFn, void*, void**))(void*)GetProcAddress(ntdll, "LdrRegisterDllNotification");
    return reg != NULL && reg(0, fn, NULL, &cookie) == 0;
}

/* Whether the notice is for the DLL named `name`. */
static int DllNoticeIs(const DllNoticeData* dll, const wchar_t* name)
{
    size_t length = wcslen(name);
    return dll != NULL && dll->name != NULL && dll->name->text != NULL && dll->name->length == length * sizeof(wchar_t) &&
        _wcsnicmp(dll->name->text, name, length) == 0;
}

#define ROOM_DLL L"D3D12Core.dll"
#define ROOM_BYTES 0x10000u     /* one region: a page of MinHook's holds some 60 hooks */
#define ROOM_REGIONS 4
#define ROOM_REACH 0x3FF00000u  /* short of MinHook's 1 GB (its buffer.c, MAX_MEMORY_RANGE) */
static volatile uintptr_t g_room[ROOM_REGIONS];

/* A free region of ROOM_BYTES within [low, high) reserved, the first there is; 0 none. */
static uintptr_t RoomReserve(uintptr_t low, uintptr_t high)
{
    MEMORY_BASIC_INFORMATION m;
    for (uintptr_t at = low; at < high && VirtualQuery((void*)at, &m, sizeof m) == sizeof m;)
    {
        uintptr_t end = (uintptr_t)m.BaseAddress + m.RegionSize;
        if (end > high) end = high;
        for (uintptr_t from = (at + 0xFFFF) & ~(uintptr_t)0xFFFF; m.State == MEM_FREE && from + ROOM_BYTES <= end; from += ROOM_BYTES)
            if (VirtualAlloc((void*)from, ROOM_BYTES, MEM_RESERVE, PAGE_NOACCESS) != NULL) return from;
        at = (uintptr_t)m.BaseAddress + m.RegionSize;
    }
    return 0;
}

/* Regions kept within reach of the whole image at `base`; how many are held. */
static int HookRoomKeep(uintptr_t base, size_t size)
{
    int held = 0;
    uintptr_t low = base + size > ROOM_REACH + 0x10000u ? base + size - ROOM_REACH : 0x10000u;
    for (int i = 0; i < ROOM_REGIONS; i++)
    {
        if (g_room[i] == 0) g_room[i] = RoomReserve(low, base + ROOM_REACH);
        held += g_room[i] != 0;
    }
    return held;
}

/* A kept region within MinHook's reach of `target` freed, for MinHook to take at once. 0 none is left. */
static int HookRoomGive(uintptr_t target)
{
    for (int i = 0; i < ROOM_REGIONS; i++)
    {
        uintptr_t at = g_room[i], apart = at > target ? at - target : target - at;
        if (at == 0 || apart > ROOM_REACH + 0x80000u) continue;
        g_room[i] = 0;
        if (VirtualFree((void*)at, 0, MEM_RELEASE)) return 1;
    }
    return 0;
}

static void RoomKeepNoted(uintptr_t base, size_t size, const char* when)
{
    int held = HookRoomKeep(base, size);
    Note("hooks: D3D12Core.dll at 0x%llx (%s): %d of %d regions kept near it for MinHook", (unsigned long long)base, when, held, ROOM_REGIONS);
}

static void CALLBACK HookRoomNotice(ULONG reason, const DllNoticeData* dll, void* context)
{
    (void)context;
    if (reason == DLL_LOADED && DllNoticeIs(dll, ROOM_DLL)) RoomKeepNoted((uintptr_t)dll->base, dll->size, "just loaded");
}

/* Before any mod is set up: a mod may make the game's device. */
static void HookRoomStart(void)
{
    if (!DllNoticeStart(HookRoomNotice)) Note("hooks: no DLL notice; no memory is kept near D3D12Core.dll");
    uint8_t* loaded = (uint8_t*)GetModuleHandleW(ROOM_DLL);
    if (loaded == NULL) return;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(loaded + ((IMAGE_DOS_HEADER*)loaded)->e_lfanew);
    RoomKeepNoted((uintptr_t)loaded, nt->OptionalHeader.SizeOfImage, "loaded before HellForge");
}

/* What fills MinHook's range around `target`, in modloader.log for the first few functions without room: the free
 * memory and the largest allocation there. */
static void HookRoomReport(uintptr_t target)
{
    static int reported;
    if (reported++ >= 4) return;
    const uintptr_t reach = 0x40000000u, low = target > reach + 0x10000u ? target - reach : 0x10000u, high = target + reach;
    uintptr_t base = 0, largest = 0;
    size_t bytes = 0, most = 0, spare = 0;
    DWORD type = 0;
    MEMORY_BASIC_INFORMATION m;
    for (uintptr_t at = low; at < high && VirtualQuery((void*)at, &m, sizeof m) == sizeof m; at = (uintptr_t)m.BaseAddress + m.RegionSize)
    {
        uintptr_t end = (uintptr_t)m.BaseAddress + m.RegionSize;
        size_t inside = (end < high ? end : high) - at;
        if (m.State == MEM_FREE) { spare += inside; continue; }
        if ((uintptr_t)m.AllocationBase != base) { base = (uintptr_t)m.AllocationBase; bytes = 0; }
        bytes += inside;
        if (bytes > most) { most = bytes; largest = base; type = m.Type; }
    }
    Note("hooks: no room for MinHook within 1 GB of 0x%llx: %llu KB free there; the largest allocation is %llu MB at 0x%llx (%s)",
        (unsigned long long)target, (unsigned long long)(spare >> 10), (unsigned long long)(most >> 20), (unsigned long long)largest,
        type == MEM_IMAGE ? "a DLL" : type == MEM_MAPPED ? "mapped" : "private");
}
