/* Hooks where MinHook finds no memory near the function (hooks_far.c), and the memory kept near D3D12Core.dll so that it
 * does (hooks_room.c). Included by stats_test.c. */

/* An overlay's jump stubs are taken over in place (their address becomes the detour, the old one the original); plain
 * code gets a far jump and a trampoline that still runs it. */
typedef int (*FarFn)(void);
static FarFn g_farOriginal;
static int FarTarget(void) { return 8; }
static int FarDetour(void) { return g_farOriginal() + 100; }
static void FarStubsFixture(void)
{
    uint8_t* code = (uint8_t*)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    assert(code);
    const char* how = NULL;
    void* original = NULL;
    /* jmp [rip+0]; address */
    uint64_t to = (uint64_t)(uintptr_t)FarTarget;
    uint8_t stub[14] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(stub + 6, &to, 8);
    memcpy(code, stub, 14);
    assert(FarHook((uintptr_t)code, (void*)FarDetour, &original, &how) == 0 && original == (void*)FarTarget);
    g_farOriginal = (FarFn)original;
    assert(((FarFn)code)() == 108 && strstr(how, "swapped"));
    /* mov rax, imm64; jmp rax */
    uint8_t* stub2 = code + 64;
    stub2[0] = 0x48; stub2[1] = 0xB8; memcpy(stub2 + 2, &to, 8); stub2[10] = 0xFF; stub2[11] = 0xE0;
    assert(FarHook((uintptr_t)stub2, (void*)FarDetour, &original, &how) == 0 && original == (void*)FarTarget);
    assert(((FarFn)stub2)() == 108);
    /* plain code: mov eax, 7; add eax, 1; mov rax, rax; mov rax, rax; ret (8) */
    static const uint8_t body[] = {0xB8, 7, 0, 0, 0, 0x83, 0xC0, 1, 0x48, 0x89, 0xC0, 0x48, 0x89, 0xC0, 0xC3};
    uint8_t* fn = code + 128;
    memcpy(fn, body, sizeof body);
    assert(((FarFn)fn)() == 8);
    assert(FarHook((uintptr_t)fn, (void*)FarDetour, &original, &how) == 0 && strstr(how, "trampoline"));
    g_farOriginal = (FarFn)original;
    assert(((FarFn)fn)() == 108 && g_farOriginal() == 8);
    VirtualFree(original, 0, MEM_RELEASE);
    VirtualFree(code, 0, MEM_RELEASE);
}

/* What suspends threads waits for one that already does: two at once can suspend each other for ever. Each runs on a
 * thread of its own while this one holds the freeze, and must not get past it. */
__attribute__((noinline)) static int FreezeTarget(int a) { return a + 1; }
static int (*g_freezeOriginal)(int);
static int FreezeDetour(int a) { return g_freezeOriginal(a) + 100; }
static DWORD WINAPI FreezeByWrite(void* at) { uint8_t byte = 7; return (DWORD)JournalPut((uintptr_t)at, &byte, 1); }
static DWORD WINAPI FreezeByHook(void* at) { return (DWORD)HookEnable(at); }
static DWORD WINAPI FreezeByGrowth(void* at) { (void)at; return (DWORD)ApplyGrowthPatches(NULL, 0, NULL, 0); }
static void FreezeOrderFixture(void)
{
    static uint8_t byte;
    assert(MH_CreateHook((void*)FreezeTarget, (void*)FreezeDetour, (void**)&g_freezeOriginal) == MH_OK);
    const struct { LPTHREAD_START_ROUTINE run; void* at; } kinds[] = {{FreezeByWrite, &byte}, {FreezeByHook, (void*)FreezeTarget}, {FreezeByGrowth, NULL}};
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++)
    {
        FreezeBegin();
        HANDLE thread = CreateThread(NULL, 0, kinds[i].run, kinds[i].at, 0, NULL);
        assert(thread != NULL && WaitForSingleObject(thread, 100) == WAIT_TIMEOUT);
        FreezeEnd();
        DWORD result = 1;
        assert(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0 && GetExitCodeThread(thread, &result) && result == 0);
        CloseHandle(thread);
    }
    int (*volatile target)(int) = FreezeTarget;
    assert(*(volatile uint8_t*)&byte == 7 && target(1) == 102);
    puts("PASS freeze order: one thread at a time suspends the others");
}

/* D3D12Core.dll 10.0.19041.7291's functions that mods hook: their first bytes as they are in the DLL, as many as a far
 * jump must move. The code after them here takes the stack down again and returns the argument, or, for one that loads
 * the security cookie, what it loaded. */
typedef uint64_t (*FarArgFn)(uint64_t);
typedef struct FarCore
{
    uint32_t rva;
    uint8_t moved, cookie;
    uint8_t code[24];
    uint8_t restSize, rest[32];
} FarCore;
static const FarCore kFarCore[] = {
    {0x12ff90, 19, 1, {0x40, 0x53, 0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xC8, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x8D, 0xDE, 0x06, 0x00},
        12, {0x48, 0x81, 0xC4, 0xC8, 0x00, 0x00, 0x00, 0x5F, 0x5E, 0x5D, 0x5B, 0xC3}},
    {0x40b60, 20, 0, {0x48, 0x83, 0xEC, 0x38, 0x80, 0xB9, 0x18, 0x01, 0x00, 0x00, 0x02, 0x73, 0x24, 0x48, 0x8B, 0x89, 0x58, 0x01, 0x00, 0x00},
        8, {0x48, 0x89, 0xC8, 0x48, 0x83, 0xC4, 0x38, 0xC3}},
    {0xc4190, 20, 1, {0x40, 0x53, 0x56, 0x57, 0x41, 0x56, 0x48, 0x81, 0xEC, 0xC8, 0x03, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x8C, 0x9C, 0x0D, 0x00},
        13, {0x48, 0x81, 0xC4, 0xC8, 0x03, 0x00, 0x00, 0x41, 0x5E, 0x5F, 0x5E, 0x5B, 0xC3}},
    {0x41ba0, 19, 1, {0x40, 0x53, 0x55, 0x56, 0x57, 0x48, 0x81, 0xEC, 0xE8, 0x03, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x7D, 0xC2, 0x15, 0x00},
        12, {0x48, 0x81, 0xC4, 0xE8, 0x03, 0x00, 0x00, 0x5F, 0x5E, 0x5D, 0x5B, 0xC3}},
    {0x1311e0, 20, 0, {0x48, 0x81, 0xC1, 0xE0, 0xFE, 0xFF, 0xFF, 0xE9, 0x88, 0x0A, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC},
        0, {0}},
    {0x12fc90, 16, 0, {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x68},
        16, {0x48, 0x89, 0xC8, 0x48, 0x83, 0xC4, 0x68, 0x41, 0x5F, 0x41, 0x5E, 0x5F, 0x5E, 0x5B, 0x5D, 0xC3}},
    {0x1301d0, 14, 0, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56},
        8, {0x48, 0x89, 0xC8, 0x41, 0x5E, 0x5F, 0x5E, 0xC3}},
    {0x12c330, 15, 0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x8B, 0xFA, 0x48, 0x8B, 0xD9},
        14, {0x48, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x30, 0x5F, 0x48, 0x8B, 0x5C, 0x24, 0x08, 0xC3}},
    {0x12c2c0, 15, 0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x8B, 0xFA, 0x48, 0x8B, 0xD9},
        14, {0x48, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x30, 0x5F, 0x48, 0x8B, 0x5C, 0x24, 0x08, 0xC3}},
    {0x39750, 15, 0, {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x70},
        11, {0x48, 0x89, 0xC8, 0x48, 0x83, 0xC4, 0x70, 0x5F, 0x5E, 0x5D, 0xC3}},
    {0x349e0, 14, 0, {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x81, 0xEC, 0xD0, 0x03, 0x00, 0x00},
        17, {0x48, 0x89, 0xC8, 0x48, 0x81, 0xC4, 0xD0, 0x03, 0x00, 0x00, 0x41, 0x5E, 0x5F, 0x5E, 0x5D, 0x5B, 0xC3}},
    {0xc3680, 19, 0, {0x40, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x40, 0x01, 0x00, 0x00},
        22, {0x48, 0x89, 0xC8, 0x48, 0x81, 0xC4, 0x40, 0x01, 0x00, 0x00, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5B, 0xC3}},
    {0xc42b0, 14, 0, {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x81, 0xEC, 0xD0, 0x03, 0x00, 0x00},
        17, {0x48, 0x89, 0xC8, 0x48, 0x81, 0xC4, 0xD0, 0x03, 0x00, 0x00, 0x41, 0x5E, 0x5F, 0x5E, 0x5D, 0x5B, 0xC3}},
    {0xb58f0, 15, 0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18},
        4, {0x48, 0x89, 0xC8, 0xC3}},
};
#define FAR_CORE_IMAGE 0x1D0000u
#define FAR_COOKIE 0x2B992DDFA232ull
static FarArgFn g_farArg;
static uint64_t FarArgDetour(uint64_t x) { return g_farArg(x) + 1000; }

/* The function at its place in a stand-in image, its cookie where its own operand points. */
static uint8_t* FarCorePut(uint8_t* image, const FarCore* f)
{
    uint8_t* at = image + f->rva;
    memcpy(at, f->code, f->moved);
    memcpy(at + f->moved, f->rest, f->restSize);
    if (f->cookie)
    {
        int32_t disp;
        memcpy(&disp, at + f->moved - 4, 4);
        memcpy(at + f->moved + disp, &(uint64_t){FAR_COOKIE}, 8);
    }
    return at;
}

static void FarCoreFixture(void)
{
    uint8_t* image = (uint8_t*)VirtualAlloc(NULL, FAR_CORE_IMAGE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    assert(image);
    static const uint8_t two[] = {0xB8, 2, 0, 0, 0, 0x48, 0x83, 0xC4, 0x38, 0xC3}; /* +0x40b60's branch: mov eax, 2; add rsp, 38h; ret */
    static const uint8_t tail[] = {0x48, 0x8D, 0x81, 0x20, 1, 0, 0, 0xC3};         /* +0x1311e0's jump: lea rax, [rcx+120h]; ret */
    memcpy(image + 0x40b60 + 0x31, two, sizeof two);
    memcpy(image + 0x1311ec + 0xA88, tail, sizeof tail);
    static uint8_t object[0x200];
    for (size_t i = 0; i < sizeof kFarCore / sizeof *kFarCore; i++)
    {
        const FarCore* f = &kFarCore[i];
        FarArgFn fn = (FarArgFn)(void*)FarCorePut(image, f);
        uint64_t x = (uint64_t)(uintptr_t)object, want = f->cookie ? FAR_COOKIE : x;
        if (f->rva == 0x40b60) memcpy(&want, object + 0x158, 8);
        assert(fn(x) == want || f->rva == 0x40b60);
        const char* how = NULL;
        void* original = NULL;
        int bad = FarHook((uintptr_t)fn, (void*)FarArgDetour, &original, &how);
        if (bad) printf("D3D12Core.dll+0x%x: %s\n", (unsigned)f->rva, how);
        assert(!bad && strstr(how, "trampoline"));
        g_farArg = (FarArgFn)original;
        if (f->rva == 0x40b60)
        {
            object[0x118] = 2; /* not below 2: the branch */
            assert(fn(x) == 1002);
            object[0x118] = 1;
            memcpy(object + 0x158, &x, 8); /* rcx = [rcx+158h], which it returns here */
            want = x;
        }
        assert(fn(x) == want + 1000 && g_farArg(x) == want);
        VirtualFree(original, 0, MEM_RELEASE);
    }
    VirtualFree(image, 0, MEM_RELEASE);
}

/* One small function, hooked far: its result for x before and after, or the reason it was refused (NULL hooked). The
 * page's bytes +0x100 to +0x13F are its data. */
static const char* FarTry(const uint8_t* bytes, size_t size, uint64_t x, uint64_t want)
{
    uint8_t* page = (uint8_t*)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    uint64_t callee = (uint64_t)(uintptr_t)FarTarget;
    assert(page);
    memcpy(page, bytes, size);
    page[0x100] = 7;
    memcpy(page + 0x110, &callee, 8);
    const char* how = NULL;
    void* original = NULL;
    int bad = FarHook((uintptr_t)page, (void*)FarArgDetour, &original, &how);
    g_farArg = (FarArgFn)original;
    if (bad) assert(memcmp(page, bytes, size) == 0);
    else
    {
        assert(((FarArgFn)(void*)page)(x) == want + 1000);
        VirtualFree(original, 0, MEM_RELEASE);
    }
    VirtualFree(page, 0, MEM_RELEASE);
    return bad ? how : NULL;
}
#define FAR_TRY(x, want, ...) FarTry((const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}), x, want)

/* The other instructions that depend on where they are. */
static void FarFormsFixture(void)
{
    /* cmp byte [100h], 7; lea rax, [110h]; sete al; movzx eax, al; ret: the flags outlive the lea's added code */
    assert(!FAR_TRY(0, 1, 0x80, 0x3D, 0xF9, 0, 0, 0, 7, 0x48, 0x8D, 0x05, 2, 1, 0, 0, 0x0F, 0x94, 0xC0, 0x0F, 0xB6, 0xC0, 0xC3));
    /* mov dword [120h], 12345678h; movaps xmm4, [120h]; movd eax, xmm4; ret */
    assert(!FAR_TRY(0, 0x12345678, 0xC7, 0x05, 0x16, 1, 0, 0, 0x78, 0x56, 0x34, 0x12, 0x0F, 0x28, 0x25, 0x0F, 1, 0, 0, 0x66, 0x0F, 0x7E, 0xE0, 0xC3));
    /* push rsi; mov rsi, [100h]; mov rax, rsi; pop rsi; nop; nop; ret; then the same with rdi, and with r8 (REX.R) */
    assert(!FAR_TRY(0, 7, 0x56, 0x48, 0x8B, 0x35, 0xF8, 0, 0, 0, 0x48, 0x89, 0xF0, 0x5E, 0x90, 0x90, 0xC3));
    assert(!FAR_TRY(0, 7, 0x57, 0x48, 0x8B, 0x3D, 0xF8, 0, 0, 0, 0x48, 0x89, 0xF8, 0x5F, 0x90, 0x90, 0xC3));
    assert(!FAR_TRY(0, 7, 0x4C, 0x8B, 0x05, 0xF9, 0, 0, 0, 0x4C, 0x89, 0xC0, 0x90, 0x90, 0x90, 0x90, 0xC3));
    /* sub rsp, 28h; call [110h]; add rsp, 28h; ret: FarTarget's 8 */
    assert(!FAR_TRY(0, 8, 0x48, 0x83, 0xEC, 0x28, 0xFF, 0x15, 6, 1, 0, 0, 0x48, 0x83, 0xC4, 0x28, 0xC3));
    /* jmp [110h] after a nop, then padding */
    assert(!FAR_TRY(0, 8, 0x90, 0xFF, 0x25, 9, 1, 0, 0, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC));
    for (int x = 0; x < 2; x++)
    {
        /* xor eax, eax; test ecx, ecx; je +5; mov eax, 1; add eax, 5; ret: a branch within the bytes moved */
        assert(!FAR_TRY(x, 5 + x, 0x31, 0xC0, 0x85, 0xC9, 0x74, 5, 0xB8, 1, 0, 0, 0, 0x83, 0xC0, 5, 0xC3));
        /* the same with a near je, to the first byte that stays */
        assert(!FAR_TRY(x, 5 + x, 0x31, 0xC0, 0x85, 0xC9, 0x0F, 0x84, 5, 0, 0, 0, 0xB8, 1, 0, 0, 0, 0x83, 0xC0, 5, 0xC3));
        /* xor eax, eax; jrcxz +5; mov eax, 1; add eax, 5; nop; nop; ret */
        assert(!FAR_TRY(x, 5 + x, 0x31, 0xC0, 0xE3, 5, 0xB8, 1, 0, 0, 0, 0x83, 0xC0, 5, 0x90, 0x90, 0xC3));
        /* mov eax, ecx; test ecx, ecx; je +1; ret; add eax, 1; add eax, 4; nop; ret: code past a return that a branch reaches */
        assert(!FAR_TRY(x, x ? 1 : 5, 0x89, 0xC8, 0x85, 0xC9, 0x74, 1, 0xC3, 0x83, 0xC0, 1, 0x83, 0xC0, 4, 0x90, 0xC3));
    }
    /* xor eax, eax; ret, then padding; then with another function right behind it */
    assert(!FAR_TRY(0, 0, 0x31, 0xC0, 0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC));
    assert(strstr(FAR_TRY(0, 0, 0x31, 0xC0, 0xC3, 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x90, 0x90, 0x90, 0x90, 0x90), "shorter"));
    /* je +2, into the middle of mov eax, 7 */
    assert(strstr(FAR_TRY(0, 0, 0x74, 2, 0xB8, 7, 0, 0, 0, 0x83, 0xC0, 1, 0x48, 0x89, 0xC0, 0x48, 0x89, 0xC0, 0xC3), "middle"));
    /* cmp rsp, [100h]; push [100h]; vmovaps xmm0, [100h] */
    assert(strstr(FAR_TRY(0, 0, 0x48, 0x3B, 0x25, 0xF9, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0xC3), "stack"));
    assert(strstr(FAR_TRY(0, 0, 0xFF, 0x35, 0xFA, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0xC3), "stack"));
    assert(strstr(FAR_TRY(0, 0, 0xC5, 0xF8, 0x28, 0x05, 0xF8, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0xC3), "cannot read"));

    /* a loop back into the bytes a jump would replace (jmp -8 at +16: to +10), and one to the function's start (+0) */
    uint8_t loop[64];
    memset(loop, 0x90, sizeof loop);
    loop[16] = 0xEB; loop[17] = 0xF8;
    uintptr_t at = (uintptr_t)loop;
    assert(FarLoopsBack(at, at + 14, at + sizeof loop));
    loop[17] = 0xEE;
    assert(!FarLoopsBack(at, at + 14, at + sizeof loop));
}

static void FarHookFixture(void)
{
    FarStubsFixture();
    FreezeOrderFixture();
    FarCoreFixture();
    FarFormsFixture();
    puts("PASS far hooks: stubs taken over; D3D12Core.dll's 14 hooked functions and every form that depends on its place moved; refusals leave the code");
}

/* A page of code in the middle of 3 GB of free address space, the search from `from` up. */
static uint8_t* RoomPage(uintptr_t from)
{
    for (uintptr_t at = from; at < from + ((uintptr_t)1 << 44); at += (uintptr_t)1 << 32)
    {
        void* free = VirtualAlloc((void*)at, (size_t)3 << 30, MEM_RESERVE, PAGE_NOACCESS);
        if (free == NULL) continue;
        VirtualFree(free, 0, MEM_RELEASE);
        return (uint8_t*)VirtualAlloc((void*)(at + ((uintptr_t)3 << 29)), 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    }
    return NULL;
}

/* All that is free within 1 GB of `page` and a little more reserved, as a GPU driver does. */
static int RoomFill(uint8_t* page, void* taken[64])
{
    int count = 0;
    MEMORY_BASIC_INFORMATION m;
    uintptr_t low = (uintptr_t)page - 0x40100000u, high = (uintptr_t)page + 0x40100000u;
    for (uintptr_t at = low; at < high && VirtualQuery((void*)at, &m, sizeof m); at = (uintptr_t)m.BaseAddress + m.RegionSize)
    {
        uintptr_t from = (at + 0xFFFF) & ~(uintptr_t)0xFFFF, end = (uintptr_t)m.BaseAddress + m.RegionSize;
        if (end > high) end = high;
        if (m.State != MEM_FREE || from >= end) continue;
        assert(count < 64);
        taken[count++] = VirtualAlloc((void*)from, end - from, MEM_RESERVE, PAGE_NOACCESS);
    }
    return count;
}

/* The session's fault, both ways out: a D3D12Core.dll function hooked with the memory around it full goes in by a far
 * jump; with regions kept before it filled, MinHook hooks it as usual, and the next ones on the same page. */
static void HookRoomFixture(void)
{
    const FarCore* f = NULL;
    for (size_t i = 0; i < sizeof kFarCore / sizeof *kFarCore; i++) if (kFarCore[i].rva == 0x1301d0) f = &kFarCore[i];
    for (int kept = 0; kept < 2; kept++)
    {
        uint8_t* page = RoomPage(0x200000000000ull);
        assert(page && f);
        for (int i = 0; i < 2; i++) { memcpy(page + i * 64, f->code, f->moved); memcpy(page + i * 64 + f->moved, f->rest, f->restSize); }
        if (kept) assert(HookRoomKeep((uintptr_t)page, 0x10000) == ROOM_REGIONS);
        void* taken[64];
        int count = RoomFill(page, taken);
        for (int i = 0; i < 2; i++)
        {
            uintptr_t target = (uintptr_t)page + i * 64;
            assert(LoaderHook("room test", target, (void*)FarArgDetour, (void**)&g_farArg) == 0);
            assert(((FarArgFn)target)(5) == 1005 && g_farArg(5) == 5);
            assert((strstr(HookTargetOf(target)->how, "far jump") != NULL) == !kept);
        }
        int held = 0;
        for (int i = 0; i < ROOM_REGIONS; i++) held += g_room[i] != 0;
        assert(held == (kept ? ROOM_REGIONS - 1 : 0)); /* one region for both hooks */
        while (HookRoomGive((uintptr_t)page)) {}
        for (int i = 0; i < count; i++) VirtualFree(taken[i], 0, MEM_RELEASE); /* the page stays: it is hooked */
    }
    puts("PASS hook room: with the memory within 1 GB full, a far jump; with regions kept there, MinHook");
}
