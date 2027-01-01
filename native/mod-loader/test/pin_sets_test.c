/* The reviewed code by set (pin_sets.c, mappings/pins.json). Included by stats_test.c before the features' tests, which
 * lay their set into an image of their own with PinSetPlant. */

/* A set's pin by its place in it, NULL past the end. */
static const SdkPin* PinSetAt(int set, size_t i)
{
    return i < kSdkPinSets[set].count ? &kSdkSetPins[kSdkPinSets[set].first + i] : NULL;
}

static void PinPlant(int row, uint8_t* image)
{
    uint8_t bytes[PIN_BYTES], fixed[PIN_BYTES];
    const size_t size = PinBytes(&kSdkPins[row], bytes, fixed);
    for (size_t b = 0; b < size; b++) if (fixed[b]) image[kSdkPins[row].rva + b] = bytes[b];
}

static void PinSetPlant(int set, uint8_t* game, uint8_t* exe)
{
    uint8_t bytes[PIN_BYTES], fixed[PIN_BYTES];
    const SdkPin* p;
    for (size_t i = 0; (p = PinSetAt(set, i)) != NULL; i++)
    {
        uint8_t* image = PinOfGame(p) ? game : exe;
        const size_t size = PinBytes(p, bytes, fixed);
        if (image == NULL) continue;
        for (size_t b = 0; b < size; b++) if (fixed[b]) image[p->rva + b] = bytes[b];
    }
}

/* Every byte a set fixes refuses it when it is another build's, and a pin over that byte is the one named. */
static void PinSetEachRefuses(int set, uint8_t* game, uint8_t* exe)
{
    uint8_t bytes[PIN_BYTES], fixed[PIN_BYTES], skip[PIN_BYTES];
    const SdkPin* p;
    assert(PinSetDiffers(set, (uintptr_t)game, (uintptr_t)exe) == NULL && PinSetMismatch(set, (uintptr_t)game, (uintptr_t)exe) == NULL);
    for (size_t i = 0; (p = PinSetAt(set, i)) != NULL; i++)
    {
        uint8_t* image = PinOfGame(p) ? game : exe;
        const size_t size = PinBytes(p, bytes, fixed);
        for (uint32_t at = p->rva; at < p->rva + size; at++)
        {
            if (!fixed[at - p->rva]) continue;
            image[at] ^= 0x20;
            const SdkPin* d = PinSetDiffers(set, (uintptr_t)game, (uintptr_t)exe);
            image[at] ^= 0x20;
            assert(d != NULL && d->name[0] && PinOfGame(d) == PinOfGame(p) && at - d->rva < PinBytes(d, bytes, skip));
        }
    }
}

#define PST_IMAGE 0x3800000u

/* Every set of plain code, each in clean images: complete it passes, and no pin of it is overlooked. */
static void PinSetsFixture(void)
{
    uint8_t* game = (uint8_t*)VirtualAlloc(NULL, PST_IMAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    uint8_t* exe = (uint8_t*)VirtualAlloc(NULL, PST_IMAGE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(game != NULL && exe != NULL);
    uint8_t bytes[PIN_BYTES], fixed[PIN_BYTES];
    for (int set = 0; set < SDK_PIN_SETS; set++)
    {
        const SdkPin* p;
        size_t count = 0;
        for (; (p = PinSetAt(set, count)) != NULL; count++)
            assert(p->rva + PinBytes(p, bytes, fixed) <= PST_IMAGE && PinBytes(p, bytes, fixed) == (strlen(p->code) + 1) / 3);
        assert(count == kSdkPinSets[set].count && PinSetDiffers(set, (uintptr_t)game, (uintptr_t)exe) != NULL);
        PinSetPlant(set, game, exe);
        if (!kSdkPinSets[set].moved) PinSetEachRefuses(set, game, exe);
        assert(PinSetDiffers(set, 0, 0) != NULL); /* a module that is not loaded */
    }
    const SdkPin wild = {"wild", "game.dll", 0x100u, "0F ?? 84 ??"};
    memcpy(game + 0x100, "\x0F\x11\x84\x22", 4);
    assert(PinReads(&wild, (uintptr_t)game, 0));
    game[0x102] = 0;
    assert(!PinReads(&wild, (uintptr_t)game, 0));
    VirtualFree(game, 0, MEM_RELEASE);
    VirtualFree(exe, 0, MEM_RELEASE);
}
