/* Writes into the game's memory, and the record of them (game_memory.h). Included by hellforge_modloader.c after safe_read.c. */

/* Every range of game.dll HellForge has written (the Lua bridge's hellforge_lua_rewrites): its rva and size, a range
 * that touches the last one joined to it. A Lua runtime proving game code against reviewed bytes asks for them. A mod's
 * own writes (HfApi.write, g_modWriting) are not HellForge's: a pin over one reads as the difference it is. */
#define REWRITE_MAX 16384
static uint32_t g_rewriteRva[REWRITE_MAX], g_rewriteSize[REWRITE_MAX];
static int g_rewriteCount;
static SRWLOCK g_rewriteLock = SRWLOCK_INIT;
static void NoteRewrite(uintptr_t address, size_t size)
{
    HMODULE game = GetModuleHandleA("game.dll");
    if (game == NULL || size == 0 || g_modWriting) return;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)((uint8_t*)game + ((IMAGE_DOS_HEADER*)game)->e_lfanew);
    uintptr_t base = (uintptr_t)game;
    if (address < base || address + size > base + nt->OptionalHeader.SizeOfImage) return;
    uint32_t rva = (uint32_t)(address - base);
    AcquireSRWLockExclusive(&g_rewriteLock);
    int last = g_rewriteCount - 1;
    if (last >= 0 && rva <= g_rewriteRva[last] + g_rewriteSize[last] && rva + size >= g_rewriteRva[last])
    {
        uint32_t start = rva < g_rewriteRva[last] ? rva : g_rewriteRva[last];
        uint32_t end = rva + (uint32_t)size > g_rewriteRva[last] + g_rewriteSize[last] ? rva + (uint32_t)size : g_rewriteRva[last] + g_rewriteSize[last];
        g_rewriteRva[last] = start;
        g_rewriteSize[last] = end - start;
    }
    else if (g_rewriteCount < REWRITE_MAX) { g_rewriteRva[g_rewriteCount] = rva; g_rewriteSize[g_rewriteCount++] = (uint32_t)size; }
    ReleaseSRWLockExclusive(&g_rewriteLock);
}

/* Whether HellForge wrote any of these bytes of game.dll (ApiWrite, pointer swaps, far hooks). */
static int GameRewritten(uint32_t rva, uint32_t size)
{
    int written = 0;
    AcquireSRWLockShared(&g_rewriteLock);
    for (int i = 0; i < g_rewriteCount && !written; i++) written = rva < g_rewriteRva[i] + g_rewriteSize[i] && g_rewriteRva[i] < rva + size;
    ReleaseSRWLockShared(&g_rewriteLock);
    return written;
}

static int ApiWrite(uintptr_t address, const void* data, size_t size)
{
    if (g_writeQueueThread != 0 && g_writeQueueThread == GetCurrentThreadId()) return g_writeQueue(address, data, size);
    DWORD previous;
    if (!VirtualProtect((void*)address, size, PAGE_EXECUTE_READWRITE, &previous)) return 1;
    memcpy((void*)address, data, size);
    VirtualProtect((void*)address, size, previous, &previous);
    FlushInstructionCache(GetCurrentProcess(), (void*)address, size);
    NoteRewrite(address, size);
    RecordPatch(address, data, size);
    return 0;
}

static int ApiWriteU32If(HfMod* mod, uintptr_t address, uint32_t expect, uint32_t value)
{
    uint32_t current;
    if (address == 0 || SafeRead(address, &current, 4)) return 1;
    if (current == value) return 0;
    if (current != expect)
    {
        ApiLog(mod, "left alone: 0x%llx holds %u, expected %u", (unsigned long long)address, current, expect);
        return 1;
    }
    if (ApiWrite(address, &value, 4)) return 1;
    ApiLog(mod, "0x%llx: %u -> %u", (unsigned long long)address, expect, value);
    return 0;
}
