/* The reviewed code one feature relies on, as a named set of mappings/pins.json: the feature asks for its set and gets
 * yes, or the first place that differs. Included by globals.c after mapped.c. */
#define PIN_BYTES 512 /* SdkPins.MaxBytes */

static int MfPinMatches(uintptr_t game, uint32_t rva, const uint8_t* bytes, size_t size); /* moved_fields.c */
__declspec(dllexport) int hellforge_lua_rewrites(uint32_t rva, uint32_t size);            /* lua_bridge.c */

static int PinMatches(uintptr_t at, const uint8_t* pin, size_t size)
{
    uint8_t bytes[PIN_BYTES];
    return at != 0 && size <= sizeof bytes && !HookedCode(at, bytes, size) && !memcmp(bytes, pin, size); /* a hook in front is no change */
}

/* A pin's bytes, and for each 1, or 0 where any byte is fine (??). How many. */
static size_t PinBytes(const SdkPin* p, uint8_t bytes[PIN_BYTES], uint8_t fixed[PIN_BYTES])
{
    size_t count = 0;
    for (const char* c = p->code; c[0] && count < PIN_BYTES; c += c[2] == ' ' ? 3 : 2, count++)
    {
        fixed[count] = c[0] != '?';
        bytes[count] = fixed[count] ? (uint8_t)(Hex(c[0]) << 4 | Hex(c[1])) : 0;
    }
    return count;
}

/* Whether the code at a set's pin reads as reviewed in the module at base. A hook in front is no change (HookedCode). In
 * a set of moved code, what HellForge rewrote itself is none either, nor a field a mod moved (moved_fields.c). */
static int PinReads(const SdkPin* p, uintptr_t base, int moved)
{
    uint8_t want[PIN_BYTES], fixed[PIN_BYTES], got[PIN_BYTES];
    const size_t size = PinBytes(p, want, fixed);
    if (base == 0) return 0;
    if (moved && hellforge_lua_rewrites(p->rva, (uint32_t)size)) return 1;
    if (moved) return MfPinMatches(base, p->rva, want, size);
    if (HookedCode(base + p->rva, got, size)) return 0;
    for (size_t i = 0; i < size; i++) if (fixed[i] && got[i] != want[i]) return 0;
    return 1;
}

static int PinOfGame(const SdkPin* p) { return !strcmp(p->module, "game.dll"); }

/* The set's first pin that differs in the images at game and exe, or NULL: all read as reviewed. Its name is what the
 * place is. The build's number is not asked here: BuildReviewed. */
static const SdkPin* PinSetDiffers(int set, uintptr_t game, uintptr_t exe)
{
    const SdkPinSet* s = &kSdkPinSets[set];
    for (const SdkPin* p = &kSdkSetPins[s->first]; p < &kSdkSetPins[s->first + s->count]; p++)
        if (!PinReads(p, PinOfGame(p) ? game : exe, s->moved && PinOfGame(p))) return p;
    return NULL;
}

static const char* PinSetMismatch(int set, uintptr_t game, uintptr_t exe)
{
    const SdkPin* p = PinSetDiffers(set, game, exe);
    return p != NULL ? p->name : NULL;
}

/* The same for a set of game.dll's and the executable's code, the executable being the process's own. */
static int PinSetReviewed(int set, uintptr_t game) { return PinSetDiffers(set, game, (uintptr_t)GetModuleHandleW(NULL)) == NULL; }
