/* HellForge's own calls into mapped game functions (mappings/functions.json): the row by its SDK_FN_<Name> index, so a
 * game build changes one file and a name the mappings lack fails the build. Proven as a mod's hf_fn_ is: its code
 * through the hooks in front of it. Its own pins (mappings/pins.json, PinMapped) are the same for code that is not a
 * whole function: an instruction inside one, or a function's first bytes before the mappings name it. Included at the
 * end of globals.c. */

/* The function's address once its code reads as reviewed; 0 not (yet). */
static uintptr_t FnMapped(int row)
{
    AcquireSRWLockExclusive(&g_fnLock);
    FnEntry* e = FnFind(kSdkFunctions[row].name);
    const uintptr_t at = e != NULL ? FnAddress(e) : 0;
    ReleaseSRWLockExclusive(&g_fnLock);
    return at;
}

typedef struct SdkPin { const char* name; const char* module; uint32_t rva; const char* code; } SdkPin;
#include "sdk_pins.h"

/* Whether a pin's code reads as reviewed (through hooks in front of it), on the pins' game build only. Asked again
 * each time: a caller may check later that nothing rewrote it. */
static int PinMapped(int row)
{
    const SdkPin* p = &kSdkPins[row];
    const uintptr_t base = strcmp(g_build, SDK_PINS_BUILD) ? 0 : ApiModuleBase(p->module, NULL);
    return base != 0 && ApiCodeMatches(base + p->rva, p->code);
}
