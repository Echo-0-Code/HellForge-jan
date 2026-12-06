/* The apply cases of own network types (SDK 78, nettype_own.c). Included by netapply.c.
 *
 * Every vanilla case is a run of one 22-byte call per networked component, `mov edx,[rbp+28]; lea rcx,[rbx+manager];
 * lea r9,[rbp+20]; mov r8,rdi; call applier`, joined by `jmp`s into shared tails and ending at the switch's epilogue
 * (`mov rbx,[rsp+40]`). An own type's case is its base's calls, then each extra's, then a jmp to the switch's exit. */

#define NET_APPLY_WORLD_LOAD 0xBC2D85u /* 48 8B 1D rel32: mov rbx, [the world] */
#define NET_CASE_CALLS 64
#define NET_CALL_BYTES 22

static const uint8_t kNetCallHead[6] = {0x8B, 0x55, 0x28, 0x48, 0x8D, 0x8B};
static const uint8_t kNetCallMid[7] = {0x4C, 0x8D, 0x4D, 0x20, 0x4C, 0x8B, 0xC7};
static const uint8_t kNetCaseEnd[5] = {0x48, 0x8B, 0x5C, 0x24, 0x40};
static const uint8_t kNetWorldLoad[3] = {0x48, 0x8B, 0x1D};
static const uint8_t kNetHealthApplier[12] = {0x48, 0x89, 0x5C, 0x24, 0x20, 0x41, 0x56, 0x41, 0x57, 0x3B, 0x15, 0x51};

typedef struct NetCall { uint32_t manager, applier; } NetCall;

/* The calls of the case at `rva`, in order; their count, or -1 when the code is not the reviewed shape. */
static int NetCaseCalls(uintptr_t game, uint32_t rva, NetCall* calls)
{
    int count = 0;
    for (int steps = 0; steps < 4 * NET_CASE_CALLS; steps++)
    {
        uint8_t code[NET_CALL_BYTES];
        if (rva < NET_CASES_FIRST || rva + NET_CALL_BYTES > NET_SWITCH_TABLE || SafeRead(game + rva, code, sizeof code)) return -1;
        if (memcmp(code, kNetCaseEnd, sizeof kNetCaseEnd) == 0) return count;
        int32_t rel;
        if (code[0] == 0xE9) { memcpy(&rel, code + 1, 4); rva = (uint32_t)((int64_t)rva + 5 + rel); continue; }
        if (memcmp(code, kNetCallHead, 6) != 0 || memcmp(code + 10, kNetCallMid, 7) != 0 || code[17] != 0xE8 || count == NET_CASE_CALLS) return -1;
        memcpy(&calls[count].manager, code + 6, 4);
        memcpy(&rel, code + 18, 4);
        calls[count++].applier = (uint32_t)((int64_t)rva + NET_CALL_BYTES + rel);
        rva += NET_CALL_BYTES;
    }
    return -1;
}

/* Whether the extra's manager is where its call says in the apply switch's world, and its applier the reviewed code. */
static int NetExtraLive(uintptr_t game, const NetExtra* e)
{
    uint8_t load[7], code[sizeof kNetHealthApplier];
    int32_t rel;
    uintptr_t world = 0, manager = 0;
    if (SafeRead(game + NET_APPLY_WORLD_LOAD, load, sizeof load) || memcmp(load, kNetWorldLoad, 3) != 0) return 0;
    memcpy(&rel, load + 3, 4);
    if (SafeRead((uintptr_t)((int64_t)(game + NET_APPLY_WORLD_LOAD + 7) + rel), &world, 8) || world == 0 ||
        SafeRead(game + e->managerGlobal, &manager, 8) || manager != world + e->manager) return 0;
    return e->component == 224 && !SafeRead(game + e->applier, code, sizeof code) && memcmp(code, kNetHealthApplier, sizeof code) == 0;
}

/* One call of a case at `at`. */
static void NetPutCall(Emit* e, const NetCall* c, uintptr_t game)
{
    Put(e, kNetCallHead, 6);
    Put32(e, c->manager);
    Put(e, kNetCallMid, 7);
    Put8(e, 0xE8);
    PutRel32(e, (const uint8_t*)(game + c->applier));
}

/* The case's unwind data: a copy of its base's (chained to the switch's own, as every case's is), registered with
 * RVAs from game.dll so the chain still names the switch. A crash inside an applier then unwinds through the case. */
static void NetCaseUnwind(uintptr_t game, uint32_t baseRva, uint8_t* block, const uint8_t* end)
{
    DWORD64 image = 0;
    PRUNTIME_FUNCTION base = RtlLookupFunctionEntry(game + baseRva, &image, NULL);
    uint8_t info[64];
    if (base == NULL || image != game || SafeRead(game + base->UnwindData, info, 4) || (info[0] >> 3) != UNW_FLAG_CHAININFO)
    { Note("network: an own case has no unwind data (its base's is not a chained one)"); return; }
    size_t size = 4 + 2 * (((size_t)info[2] + 1) & ~(size_t)1) + sizeof(RUNTIME_FUNCTION);
    if (size > sizeof info || SafeRead(game + base->UnwindData, info, size)) return;
    memcpy(block + 0xC00, info, size);
    RUNTIME_FUNCTION* function = (RUNTIME_FUNCTION*)(block + 0xD00);
    *function = (RUNTIME_FUNCTION){(DWORD)((uintptr_t)block - game), (DWORD)((uintptr_t)end - game), (DWORD)((uintptr_t)block + 0xC00 - game)};
    if (!RtlAddFunctionTable(function, 1, (DWORD64)game)) Note("network: an own case's unwind data was not registered");
}

/* An own type's case: its base's (at baseRva) and its extras' calls. Its image-relative address, or 0 (logged). */
static uint32_t NetOwnCase(uintptr_t game, uint32_t baseRva, const NetworkType* t)
{
    NetCall calls[NET_CASE_CALLS + NET_EXTRAS];
    int count = NetCaseCalls(game, baseRva, calls);
    const char* why = count < 0 ? "its base's case is not the reviewed shape" : NULL;
    for (uint32_t x = 0; why == NULL && x < NET_EXTRAS; x++)
    {
        if (!((t->extras >> x) & 1)) continue;
        if (!NetExtraLive(game, &kNetExtras[x])) why = "an added component's manager or applier is not the reviewed one";
        else calls[count++] = (NetCall){kNetExtras[x].manager, kNetExtras[x].applier};
    }
    uint8_t* block = why == NULL ? AllocateNearGame(game, 0x1000) : NULL; /* code from 0, unwind data at 0xC00 */
    if (why == NULL && (block == NULL || (uintptr_t)block < game || (uintptr_t)block - game > 0xFFFFFFFFull)) why = "no memory above game.dll within 2 GB";
    if (why != NULL) { Note("network: type %u (%s) keeps the exit: %s", t->index, t->name, why); return 0; }
    Emit e = {block};
    for (int k = 0; k < count; k++) NetPutCall(&e, &calls[k], game);
    Put8(&e, 0xE9);
    PutRel32(&e, (const uint8_t*)(game + NET_SWITCH_EXIT));
    NetCaseUnwind(game, baseRva, block, e.at);
    DWORD old;
    if (!VirtualProtect(block, 0x1000, PAGE_EXECUTE_READ, &old)) { Note("network: type %u (%s) keeps the exit: its case could not be made executable", t->index, t->name); return 0; }
    FlushInstructionCache(GetCurrentProcess(), block, 0x1000);
    Note("network: type %u (%s) -> its own case at 0x%llx: %d calls (its base's case game.dll+0x%x and its added components')", t->index, t->name,
        (unsigned long long)(uintptr_t)block, count, baseRva);
    return (uint32_t)((uintptr_t)block - game);
}
