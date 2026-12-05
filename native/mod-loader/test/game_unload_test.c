/* game.dll's log sink in the exe (game_unload.c) on a synthetic exe image: cleared only where the setter and the
 * caller are the reviewed code and the sink points into the unloading image. Included by stats_test.c. */

static void GameUnloadFixture(void)
{
    const size_t size = GU_SINK + 0x10;
    uint8_t* image = (uint8_t*)VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(image != NULL);
    const uintptr_t exe = (uintptr_t)image, game = 0x7ff900000000ull, gameSize = 0x2000000;
    memcpy(image + GU_SET, kGuSetPin, sizeof kGuSetPin);
    memcpy(image + GU_CALL, kGuCallPin, sizeof kGuCallPin);
    uintptr_t* sink = (uintptr_t*)(image + GU_SINK);
    *sink = game + 0x13E7D40;
    assert(GameUnloadSink(exe, game, gameSize) == 1 && *sink == 0); /* game.dll's own: cleared */
    *sink = game + gameSize; /* just past the image: another module's */
    assert(GameUnloadSink(exe, game, gameSize) == 0 && *sink == game + gameSize);
    *sink = 0;
    assert(GameUnloadSink(exe, game, gameSize) == 0); /* none set */
    *sink = game + 0x10;
    image[GU_CALL + 3] ^= 1; /* another build's caller */
    assert(GameUnloadSink(exe, game, gameSize) == 0 && *sink == game + 0x10);
    image[GU_CALL + 3] ^= 1;
    image[GU_SET + 3] ^= 1; /* another build's setter */
    assert(GameUnloadSink(exe, game, gameSize) == 0 && *sink == game + 0x10);
    VirtualFree(image, 0, MEM_RELEASE);
    puts("PASS game unload: game.dll's log sink in the exe cleared as it unloads, only its own and only on the reviewed code");
}
