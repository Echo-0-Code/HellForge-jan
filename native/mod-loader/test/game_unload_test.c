/* game.dll's log sink and web error callback in the exe (game_unload.c) on a synthetic exe image: each cleared only
 * where its setter and caller are the reviewed code and it points into the unloading image. Included by stats_test.c. */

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

typedef int (*GameUnloadFn)(uintptr_t exe, uintptr_t base, size_t size);

static void GameUnloadCheck(GameUnloadFn clear, uint8_t* image, uint32_t at, int setPin, int callPin)
{
    const uintptr_t exe = (uintptr_t)image, game = 0x7ff900000000ull, gameSize = 0x2000000;
    uint8_t *set = image + kSdkPins[setPin].rva + 3, *call = image + kSdkPins[callPin].rva + 3;
    GameUnloadPut(image, setPin);
    GameUnloadPut(image, callPin);
    uintptr_t* slot = (uintptr_t*)(image + at);
    *slot = game + 0x13E7D40;
    assert(clear(exe, game, gameSize) == 1 && *slot == 0); /* game.dll's own: cleared */
    *slot = game + gameSize; /* just past the image: another module's */
    assert(clear(exe, game, gameSize) == 0 && *slot == game + gameSize);
    *slot = 0;
    assert(clear(exe, game, gameSize) == 0); /* none set */
    *slot = game + 0x10;
    *call ^= 1; /* another build's caller */
    assert(clear(exe, game, gameSize) == 0 && *slot == game + 0x10);
    *call ^= 1;
    *set ^= 1; /* another build's setter */
    assert(clear(exe, game, gameSize) == 0 && *slot == game + 0x10);
}

static void GameUnloadFixture(void)
{
    uint8_t* image = (uint8_t*)VirtualAlloc(NULL, GU_WEB_ERROR + 0x10, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(image != NULL);
    GameUnloadCheck(GameUnloadSink, image, GU_SINK, SDK_PIN_LogSinkSet, SDK_PIN_LogSinkCall);
    GameUnloadCheck(GameUnloadWebError, image, GU_WEB_ERROR, SDK_PIN_WebErrorSet, SDK_PIN_WebErrorCall);
    VirtualFree(image, 0, MEM_RELEASE);
    puts("PASS game unload: game.dll's log sink and web error callback in the exe cleared as it unloads, only its own and only on the reviewed code");
}
