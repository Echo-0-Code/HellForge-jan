/* game.dll's log sink in the exe (game_unload.c) on a synthetic exe image: cleared only where the setter and the
 * caller are the reviewed code and the sink points into the unloading image. Included by stats_test.c. */

/* A pin's reviewed code written at base (its ?? bytes left as they are). */
static void GameUnloadPut(uint8_t* base, int row)
{
    const char* c = kSdkPins[row].code;
    for (uint8_t* at = base + kSdkPins[row].rva; *c; at++)
    {
        if (c[0] != '?') *at = (uint8_t)strtoul(c, NULL, 16);
        c += c[2] == ' ' ? 3 : 2;
    }
}

static void GameUnloadFixture(void)
{
    const uint32_t set = kSdkPins[SDK_PIN_LogSinkSet].rva, call = kSdkPins[SDK_PIN_LogSinkCall].rva;
    const size_t size = GU_SINK + 0x10;
    uint8_t* image = (uint8_t*)VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(image != NULL);
    const uintptr_t exe = (uintptr_t)image, game = 0x7ff900000000ull, gameSize = 0x2000000;
    GameUnloadPut(image, SDK_PIN_LogSinkSet);
    GameUnloadPut(image, SDK_PIN_LogSinkCall);
    uintptr_t* sink = (uintptr_t*)(image + GU_SINK);
    *sink = game + 0x13E7D40;
    assert(GameUnloadSink(exe, game, gameSize) == 1 && *sink == 0); /* game.dll's own: cleared */
    *sink = game + gameSize; /* just past the image: another module's */
    assert(GameUnloadSink(exe, game, gameSize) == 0 && *sink == game + gameSize);
    *sink = 0;
    assert(GameUnloadSink(exe, game, gameSize) == 0); /* none set */
    *sink = game + 0x10;
    image[call + 3] ^= 1; /* another build's caller */
    assert(GameUnloadSink(exe, game, gameSize) == 0 && *sink == game + 0x10);
    image[call + 3] ^= 1;
    image[set + 3] ^= 1; /* another build's setter */
    assert(GameUnloadSink(exe, game, gameSize) == 0 && *sink == game + 0x10);
    VirtualFree(image, 0, MEM_RELEASE);
    puts("PASS game unload: game.dll's log sink in the exe cleared as it unloads, only its own and only on the reviewed code");
}
