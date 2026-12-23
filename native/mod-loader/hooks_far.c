/* Hooks where MinHook finds no memory for its trampoline within 1 GB of the function: an overlay's stub taken over, or a
 * far jump and a trampoline anywhere, the function's first instructions rewritten to run there. Included by hooks.c. */

/* Every other thread of the process suspended (0 none could be), to patch code they may run; FarResume undoes it. */
#define FAR_THREADS 1024
static HANDLE g_farThreads[FAR_THREADS];
static int g_farThreadCount;
static void FarSuspend(void)
{
    FreezeBegin(); /* until FarResume */
    g_farThreadCount = 0;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 entry = {sizeof entry};
    DWORD self = GetCurrentThreadId(), process = GetCurrentProcessId();
    for (BOOL more = Thread32First(snapshot, &entry); more && g_farThreadCount < FAR_THREADS; more = Thread32Next(snapshot, &entry))
    {
        if (entry.th32OwnerProcessID != process || entry.th32ThreadID == self) continue;
        HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, entry.th32ThreadID);
        if (thread == NULL) continue;
        if (SuspendThread(thread) == (DWORD)-1) { CloseHandle(thread); continue; }
        g_farThreads[g_farThreadCount++] = thread;
    }
    CloseHandle(snapshot);
}
static int FarAnyIn(uintptr_t from, size_t size)
{
    for (int i = 0; i < g_farThreadCount; i++)
    {
        CONTEXT context = {0};
        context.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(g_farThreads[i], &context) && context.Rip >= from && context.Rip < from + size) return 1;
    }
    return 0;
}
static void FarResume(void)
{
    for (int i = 0; i < g_farThreadCount; i++) { ResumeThread(g_farThreads[i]); CloseHandle(g_farThreads[i]); }
    g_farThreadCount = 0;
    FreezeEnd();
}

/* Appends an absolute jump (jmp [rip+0]; target), 14 bytes. */
static size_t FarJump(uint8_t* at, uint64_t target)
{
    static const uint8_t jump[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(at, jump, 6);
    memcpy(at + 6, &target, 8);
    return 14;
}

/* A relative jump at the target: its destination hooked with MinHook. */
static int FarHookFollow(uintptr_t target, const uint8_t* code, void* detour, void** original, const char** how)
{
    int32_t rel = code[0] == 0xE9 ? 0 : (int8_t)code[1];
    if (code[0] == 0xE9) memcpy(&rel, code + 1, 4);
    uintptr_t next = target + (code[0] == 0xE9 ? 5 : 2) + (intptr_t)rel;
    MakeExecutable(next);
    MH_STATUS status = MH_CreateHook((void*)next, detour, original);
    if (status == MH_OK) status = HookEnable((void*)next);
    *how = status == MH_OK ? "a jump followed, its destination hooked" : "a jump followed, its destination not hookable either";
    return status == MH_OK ? 0 : 1;
}

/* A target that jumps at once: an overlay's stub's address or the pointer swapped, or a relative jump followed. -1 when
 * it does not start with a jump. */
static int FarHookJump(uintptr_t target, const uint8_t* code, void* detour, void** original, const char** how)
{
    if (code[0] == 0xFF && code[1] == 0x25) /* jmp [rip+disp32] */
    {
        int32_t disp; memcpy(&disp, code + 2, 4);
        *how = disp == 0 ? "an overlay's jump stub, its address swapped" : "a jump through a pointer, the pointer swapped";
        return SwapPointer(target + 6 + (intptr_t)disp, detour, original);
    }
    if (code[0] == 0x48 && code[1] == 0xB8 && code[10] == 0xFF && code[11] == 0xE0) /* mov rax, imm64; jmp rax */
    {
        *how = "an overlay's jump stub (mov rax), its address swapped";
        return SwapPointer(target + 2, detour, original);
    }
    if (code[0] == 0xE9 || code[0] == 0xEB) return FarHookFollow(target, code, detour, original, how); /* a relative jump: hook where it goes */
    return -1;
}

#define FAR_CODE 32   /* the bytes FarHook reads at its target */
#define FAR_PATCH 14  /* what its jump takes of them, at least */
#define FAR_TRAMPOLINE 256
#define FAR_JUMPS 8

/* The first instructions of a function on their way into a trampoline. */
typedef struct FarMoved
{
    uintptr_t target;           /* where they are */
    const uint8_t* code;        /* their bytes, FAR_CODE */
    uint8_t* trampoline;
    size_t used;                /* the trampoline's bytes written */
    size_t moved;               /* the target's bytes moved */
    uint8_t place[FAR_CODE];    /* by offset in the target: 1 + where that instruction went; 0 none starts there */
    size_t jumpAt[FAR_JUMPS];   /* the trampoline's absolute jumps' addresses, for those that lead back into the bytes moved */
    int jumps;
    int ended;                  /* the last instruction never runs on into the next */
    const char* why;            /* refused */
} FarMoved;

static int FarRefuse(FarMoved* m, const char* why) { m->why = why; return 0; }

static void FarPut(FarMoved* m, const void* bytes, size_t size)
{
    memcpy(m->trampoline + m->used, bytes, size);
    m->used += size;
}

/* A jump to `dest`, noted: FarSettleJumps sends one into the moved bytes to their copy. */
static int FarPutJump(FarMoved* m, uint64_t dest)
{
    if (m->jumps == FAR_JUMPS) return FarRefuse(m, "too many jumps in its first bytes");
    m->jumpAt[m->jumps++] = m->used + 6;
    m->used += FarJump(m->trampoline + m->used, dest);
    return 1;
}

/* Whether an earlier jump of the moved bytes leads to `at`. */
static int FarJumpedTo(const FarMoved* m, uint64_t at)
{
    for (int i = 0; i < m->jumps; i++)
        if (memcmp(m->trampoline + m->jumpAt[i], &at, 8) == 0) return 1;
    return 0;
}

static int FarSettleJumps(FarMoved* m)
{
    for (int i = 0; i < m->jumps; i++)
    {
        uint64_t dest;
        memcpy(&dest, m->trampoline + m->jumpAt[i], 8);
        if (dest < m->target || dest >= m->target + m->moved) continue;
        uint8_t place = m->place[dest - m->target];
        if (place == 0) return FarRefuse(m, "a jump into the middle of its first bytes");
        dest = (uint64_t)(uintptr_t)(m->trampoline + place - 1);
        memcpy(m->trampoline + m->jumpAt[i], &dest, 8);
    }
    return 1;
}

static int FarIsShortBranch(const hde64s* hs)
{
    return (hs->opcode >= 0x70 && hs->opcode <= 0x7F) || (hs->opcode >= 0xE0 && hs->opcode <= 0xE3); /* jcc; loop, jrcxz */
}
static int FarIsNearBranch(const hde64s* hs) { return hs->opcode == 0x0F && hs->opcode2 >= 0x80 && hs->opcode2 <= 0x8F; }

/* Where a relative jump, branch or call at `at` leads. */
static uint64_t FarDestination(const hde64s* hs, uintptr_t at)
{
    int64_t rel = (hs->flags & F_IMM8) ? (int64_t)(int8_t)hs->imm.imm8 : (int64_t)(int32_t)hs->imm.imm32;
    return at + hs->len + (uint64_t)rel;
}

/* A conditional branch: the same condition over a jump to its destination (jcc +2; jmp +14; the jump). */
static int FarMoveBranch(FarMoved* m, const hde64s* hs, uint64_t dest)
{
    uint8_t branch[4] = {FarIsNearBranch(hs) ? (uint8_t)(0x70 | (hs->opcode2 & 0x0F)) : hs->opcode, 0x02, 0xEB, FAR_PATCH};
    if (hs->p_67) FarPut(m, &hs->p_67, 1); /* jecxz */
    FarPut(m, branch, sizeof branch);
    return FarPutJump(m, dest);
}

/* Whether the instruction names rsp in its ModRM reg field: the scratch register's push would change what it reads. Not
 * an opcode extension, nor xmm4. */
static int FarNamesStack(const hde64s* hs)
{
    if (hs->modrm_reg != 4 || hs->rex_r) return 0;
    if (hs->opcode == 0x0F) return (hs->opcode2 >= 0x40 && hs->opcode2 <= 0x4F) || (hs->opcode2 >= 0xA3 && hs->opcode2 <= 0xC1);
    static const uint8_t extended[] = {0x80, 0x81, 0x83, 0xC0, 0xC1, 0xC6, 0xC7, 0xD0, 0xD1, 0xD2, 0xD3, 0xF6, 0xF7, 0xFE};
    return memchr(extended, hs->opcode, sizeof extended) == NULL && (hs->opcode & 0xF8) != 0xD8;
}

/* call [rip+disp] and jmp [rip+disp], through r11, which holds nothing across a call. */
static int FarMoveThroughPointer(FarMoved* m, const hde64s* hs, uint64_t address)
{
    const uint8_t load[2] = {0x49, 0xBB}, call[3] = {0x41, 0xFF, 0x13}, jump[3] = {0x41, 0xFF, 0x23};
    FarPut(m, load, 2); /* mov r11, address */
    FarPut(m, &address, 8);
    FarPut(m, hs->modrm_reg == 2 ? call : jump, 3);
    m->ended = hs->modrm_reg == 4;
    return 1;
}

/* An instruction with a RIP-relative operand: the operand's address in a register it doesn't name, saved around it (none
 * of the added instructions changes the flags; Windows has no red zone below rsp). */
static int FarMoveRelative(FarMoved* m, const hde64s* hs, uintptr_t at)
{
    const uint8_t* bytes = m->code + (at - m->target);
    size_t immediate = (hs->flags & F_IMM8 ? 1 : 0) + (hs->flags & F_IMM16 ? 2 : 0) + (hs->flags & F_IMM32 ? 4 : 0);
    size_t modrmAt = hs->len - immediate - 5, opcodeAt = modrmAt - (hs->opcode == 0x0F ? 2 : 1);
    uint64_t address = at + hs->len + (uint64_t)(int64_t)(int32_t)hs->disp.disp32;
    if (bytes[modrmAt] != hs->modrm || bytes[opcodeAt] != hs->opcode || hs->p_67) return FarRefuse(m, "code it cannot read");
    if (hs->opcode == 0xFF && (hs->modrm_reg == 2 || hs->modrm_reg == 4)) return FarMoveThroughPointer(m, hs, address);
    if ((hs->opcode == 0xFF && hs->modrm_reg > 1) || hs->opcode == 0x8F || FarNamesStack(hs))
        return FarRefuse(m, "a RIP-relative operand used with the stack in its first bytes");

    uint8_t scratch = hs->modrm_reg == 6 ? 7 : 6; /* rdi : rsi */
    uint8_t push = 0x50 | scratch, pop = 0x58 | scratch, load[2] = {0x48, (uint8_t)(0xB8 | scratch)}, rewritten[15];
    memcpy(rewritten, bytes, modrmAt);
    if (hs->flags & F_PREFIX_REX) rewritten[opcodeAt - 1] &= 0xFC; /* its X and B would name another register */
    rewritten[modrmAt] = (uint8_t)((hs->modrm & 0x38) | scratch);
    memcpy(rewritten + modrmAt + 1, bytes + modrmAt + 5, immediate);
    FarPut(m, &push, 1);
    FarPut(m, load, 2);
    FarPut(m, &address, 8);
    FarPut(m, rewritten, modrmAt + 1 + immediate);
    FarPut(m, &pop, 1);
    return 1;
}

/* The decoder knows no VEX, EVEX or three-byte opcodes, and takes some for other instructions. */
static int FarUnreadable(const hde64s* hs)
{
    return (hs->flags & F_ERROR) || hs->len == 0 || hs->opcode == 0xC4 || hs->opcode == 0xC5 || hs->opcode == 0x62 ||
        (hs->opcode == 0x0F && (hs->opcode2 == 0x38 || hs->opcode2 == 0x3A));
}

/* One of the target's first instructions into the trampoline, so that it does there what it did at `at`. 0 refused. */
static int FarMoveInstruction(FarMoved* m, const hde64s* hs, uintptr_t at)
{
    if (hs->opcode == 0xE8) /* call rel32: call [rip+2]; jmp +8; address */
    {
        static const uint8_t call[8] = {0xFF, 0x15, 0x02, 0, 0, 0, 0xEB, 0x08};
        uint64_t dest = FarDestination(hs, at);
        FarPut(m, call, 8);
        FarPut(m, &dest, 8);
        return 1;
    }
    if (hs->opcode == 0xE9 || hs->opcode == 0xEB) { m->ended = 1; return FarPutJump(m, FarDestination(hs, at)); }
    if (FarIsShortBranch(hs) || FarIsNearBranch(hs)) return FarMoveBranch(m, hs, FarDestination(hs, at));
    if ((hs->flags & F_MODRM) && hs->modrm_mod == 0 && hs->modrm_rm == 5) return FarMoveRelative(m, hs, at);
    m->ended = hs->opcode == 0xC3 || hs->opcode == 0xC2 || hs->opcode == 0xCC || (hs->opcode == 0xFF && (hs->modrm_reg == 4 || hs->modrm_reg == 5));
    FarPut(m, m->code + (at - m->target), hs->len);
    return 1;
}

/* The target's first instructions, FAR_PATCH bytes or more, moved into the trampoline (m->moved: the bytes they take),
 * then a jump to the rest. Past a function's end only padding may go. 0 refused (m->why). */
static int FarMove(FarMoved* m)
{
    while (m->moved < FAR_PATCH)
    {
        uint8_t first = m->code[m->moved];
        uintptr_t at = m->target + m->moved;
        if (m->ended && !FarJumpedTo(m, at))
        {
            if (first != 0xCC && first != 0x90) return FarRefuse(m, "a function shorter than the jump");
            m->moved++;
            continue;
        }
        hde64s hs;
        hde64_disasm(m->code + m->moved, &hs);
        if (FarUnreadable(&hs) || m->moved + hs.len > FAR_CODE - 4) return FarRefuse(m, "code it cannot read");
        m->place[m->moved] = (uint8_t)(m->used + 1);
        m->ended = 0;
        if (!FarMoveInstruction(m, &hs, at)) return 0;
        m->moved += hs.len;
    }
    if (!FarSettleJumps(m)) return 0;
    m->used += FarJump(m->trampoline + m->used, m->target + m->moved);
    return 1;
}

/* Whether code in [from, end) jumps back into (target, from), the bytes a far jump replaces: a loop to the function's
 * start. Code the decoder cannot read is stepped over a byte at a time. */
static int FarLoopsBack(uintptr_t target, uintptr_t from, uintptr_t end)
{
    for (uintptr_t at = from; at + 16 <= end;)
    {
        hde64s hs;
        hde64_disasm((const void*)at, &hs);
        if (FarUnreadable(&hs)) { at++; continue; }
        if (hs.opcode == 0xE9 || hs.opcode == 0xEB || FarIsShortBranch(&hs) || FarIsNearBranch(&hs))
        {
            uint64_t dest = FarDestination(&hs, at);
            if (dest > target && dest < from) return 1;
        }
        at += hs.len;
    }
    return 0;
}

/* The end of the function at `target` by its module's unwind table; `target` itself when it has no entry. */
static uintptr_t FarFunctionEnd(uintptr_t target)
{
    DWORD64 image = 0;
    PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(target, &image, NULL);
    return entry != NULL ? (uintptr_t)image + entry->EndAddress : target;
}

/* Every other thread suspended with none in the bytes a patch replaces: a few tries, a thread in them leaves at once. */
static int FarSuspendOutside(uintptr_t target, size_t size)
{
    for (int i = 0; i < 20; i++)
    {
        FarSuspend();
        if (!FarAnyIn(target, size)) return 1;
        FarResume();
        Sleep(1);
    }
    return 0;
}

/* The far jump to `detour` over the target's moved bytes. 0 written, else *how. */
static int FarPatch(uintptr_t target, size_t moved, void* detour, const char** how)
{
    uint8_t patch[FAR_CODE];
    memset(patch, 0x90, sizeof patch); /* the rest of the moved instructions: nops */
    FarJump(patch, (uint64_t)(uintptr_t)detour);
    if (!FarSuspendOutside(target, moved)) { *how = "a thread is running the code it would move"; return 1; }
    DWORD protect;
    int bad = !VirtualProtect((void*)target, moved, PAGE_EXECUTE_READWRITE, &protect);
    if (!bad)
    {
        memcpy((void*)target, patch, moved);
        VirtualProtect((void*)target, moved, protect, &protect);
        FlushInstructionCache(GetCurrentProcess(), (void*)target, moved);
    }
    FarResume();
    if (!bad) NoteRewrite(target, moved); /* it takes locks: a suspended thread may hold them */
    *how = bad ? "the code cannot be made writable" : "a far jump and a trampoline";
    return bad;
}

/* A hook where MinHook finds no memory near the target: the DLLs of Windows and allocated code (overlays' stubs) can lie
 * amid the GPU driver's reservations. A stub is taken over in place, as overlays chain (FarHookJump). Other code gets a
 * 14-byte absolute jump and a trampoline anywhere: what depends on its place (jumps, branches, calls, RIP-relative
 * operands) is rewritten to do the same there. 0 when hooked, *how saying which way, or why not. */
static int FarHook(uintptr_t target, void* detour, void** original, const char** how)
{
    uint8_t code[FAR_CODE];
    if (SafeRead(target, code, sizeof code)) { *how = "unreadable"; return 1; }
    int jumped = FarHookJump(target, code, detour, original, how);
    if (jumped >= 0) return jumped;
    uint8_t* trampoline = (uint8_t*)VirtualAlloc(NULL, FAR_TRAMPOLINE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (trampoline == NULL) { *how = "no memory for a trampoline"; return 1; }
    FarMoved m = {.target = target, .code = code, .trampoline = trampoline};
    int bad = !FarMove(&m);
    if (!bad && FarLoopsBack(target, target + m.moved, FarFunctionEnd(target))) { m.why = "a loop back into its first bytes"; bad = 1; }
    if (bad) *how = m.why;
    else
    {
        *original = trampoline; /* before the jump is written: a call may come through it at once */
        bad = FarPatch(target, m.moved, detour, how);
    }
    if (bad) VirtualFree(trampoline, 0, MEM_RELEASE);
    return bad;
}
