/* Low TLS slots for mods that need them. Windows has 1088 TLS slots, but only the first 64 sit in the thread block
 * itself (TEB TlsSlots, gs:[0x1480 + i*8]); code that reads its slot straight from gs: (generated stubs, hot loops)
 * needs an index under 64. By the time a mission loads, the game, its plugins and the mods have taken all 64, so such
 * a mod's late TlsAlloc gets 64 or more and it falls back to slow paths (Complex Operations: one stamp-planning
 * runner instead of several, no scatter boxes; its 16 km maps then spend ~110 s in planning).
 * HellForge takes up to TLS_LOW_RESERVE slots under 64 as soon as its loader starts and hands them out, lowest first,
 * to the TlsAlloc calls of the mods that need them: the mods listed here, and any whose manifest says
 * "needs": ["low_tls"]. Their import of KERNEL32's TlsAlloc is pointed at TlsLowAlloc right after LoadLibrary, before
 * their init runs; their code is not changed. Once the reserve is empty, TlsAlloc answers as before. */
#define TLS_LOW_RESERVE 4
static const char* const kTlsLowMods[] = {"cowboybingus.complex-operations"};
static DWORD g_tlsLow[TLS_LOW_RESERVE];
static volatile LONG g_tlsLowCount, g_tlsLowGiven;

static int TlsLowWanted(const HfMod* mod);
static void TlsLowReserve(void)
{
    int wanted = 0;
    for (int i = 0; i < g_modCount; i++) wanted |= TlsLowWanted(&g_mods[i]);
    if (!wanted) return;
    DWORD taken[64];
    int n = 0, kept = 0;
    /* TlsAlloc hands out the lowest free index: take until one comes back at 64 or more, then keep the lowest few */
    while (n < 64)
    {
        DWORD i = TlsAlloc();
        if (i == TLS_OUT_OF_INDEXES) break;
        taken[n++] = i;
        if (i >= 64) break;
    }
    for (int k = 0; k < n; k++)
        if (taken[k] < 64 && kept < TLS_LOW_RESERVE) g_tlsLow[kept++] = taken[k];
        else TlsFree(taken[k]);
    g_tlsLowCount = kept;
    int lowFree = 0;
    for (int k = 0; k < n; k++) lowFree += taken[k] < 64;
    if (kept == 0) Note("low TLS slots: none under 64 was free at the loader's start; mods that need one get what TlsAlloc gives");
    else Note("low TLS slots: %d kept for mods that need them (first %lu), %d of 64 were free at the loader's start", kept, (unsigned long)g_tlsLow[0], lowFree);
}

/* Lowest reserved first, so the reserve hands out slots in the order TlsAlloc itself would have. */
static DWORD WINAPI TlsLowAlloc(void)
{
    LONG given = InterlockedIncrement(&g_tlsLowGiven) - 1;
    if (given < g_tlsLowCount) return g_tlsLow[given];
    return TlsAlloc();
}

static int TlsLowWanted(const HfMod* mod)
{
    for (size_t k = 0; k < sizeof kTlsLowMods / sizeof kTlsLowMods[0]; k++)
        if (strcmp(mod->id, kTlsLowMods[k]) == 0) return 1;
    char path[MAX_PATH * 3 + 32];
    wchar_t wide[MAX_PATH * 2];
    static char json[65536];
    snprintf(path, sizeof path, "%s\\hellforge-mod.json", mod->folder);
    if (!mod->folder[0] || !MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, MAX_PATH * 2)) return 0;
    FILE* f = _wfopen(wide, L"rb");
    if (f == NULL) return 0;
    size_t n = fread(json, 1, sizeof json - 1, f);
    fclose(f);
    json[n] = 0;
    const char* at = strstr(json, "\"needs\"");
    const char* end = at ? strchr(at, ']') : NULL;
    const char* hit = at ? strstr(at, "\"low_tls\"") : NULL;
    return hit != NULL && end != NULL && hit < end;
}

/* Points the module's KERNEL32!TlsAlloc import (by name) at TlsLowAlloc. 1 done, 0 no such import. */
static int TlsLowPatchImport(HMODULE module)
{
    uint8_t* base = (uint8_t*)module;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0) return 0;
    for (IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name != 0; d++)
    {
        if (_stricmp((const char*)(base + d->Name), "KERNEL32.dll") != 0 || d->OriginalFirstThunk == 0) continue;
        IMAGE_THUNK_DATA64* names = (IMAGE_THUNK_DATA64*)(base + d->OriginalFirstThunk);
        IMAGE_THUNK_DATA64* slots = (IMAGE_THUNK_DATA64*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData != 0; names++, slots++)
        {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME* byName = (IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData);
            if (strcmp((const char*)byName->Name, "TlsAlloc") != 0) continue;
            DWORD old;
            if (!VirtualProtect(&slots->u1.Function, 8, PAGE_READWRITE, &old)) return 0;
            slots->u1.Function = (ULONGLONG)(uintptr_t)TlsLowAlloc;
            VirtualProtect(&slots->u1.Function, 8, old, &old);
            return 1;
        }
    }
    return 0;
}

/* After LoadLibrary, before the mod's init. */
static void TlsLowGive(const HfMod* mod)
{
    if (mod->module == NULL || !TlsLowWanted(mod)) return;
    if (g_tlsLowCount == 0) { Note("%s: needs TLS slots under 64; none are kept (see the loader's start)", mod->id); return; }
    if (TlsLowPatchImport(mod->module)) Note("%s: its TlsAlloc gets the kept TLS slots under 64 first (%ld kept)", mod->id, (long)g_tlsLowCount);
    else Note("%s: needs TLS slots under 64, but it imports no KERNEL32 TlsAlloc by name", mod->id);
}
