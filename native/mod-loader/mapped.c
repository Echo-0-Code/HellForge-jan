/* HellForge's own calls into mapped game functions (mappings/functions.json): the row by its SDK_FN_<Name> index, so a
 * game build changes one file and a name the mappings lack fails the build. Proven as a mod's hf_fn_ is: its code
 * through the hooks in front of it. Included at the end of globals.c. */

/* The function's address once its code reads as reviewed; 0 not (yet). */
static uintptr_t FnMapped(int row)
{
    AcquireSRWLockExclusive(&g_fnLock);
    FnEntry* e = FnFind(kSdkFunctions[row].name);
    const uintptr_t at = e != NULL ? FnAddress(e) : 0;
    ReleaseSRWLockExclusive(&g_fnLock);
    return at;
}

/* As FnMapped, for an HfApi call: the mod's log says why it is refused. */
static uintptr_t FnMappedFor(HfMod* mod, int row, const char* what)
{
    const uintptr_t at = FnMapped(row);
    if (at == 0) ApiLog(mod, "%s: the game's function is not the reviewed one", what);
    return at;
}

typedef struct SdkPin { const char* name; const char* module; uint32_t rva; const char* code; } SdkPin;
typedef struct SdkPinSet { const char* name; uint16_t first, count; uint8_t moved; } SdkPinSet;
#include "sdk_pins.h"
#include "sdk_pin_sets.h"

static int BuildReviewed(void) { return strcmp(g_build, SDK_PINS_BUILD) == 0; }

/* Whether a pin's code reads as reviewed in the module loaded at base (through hooks in front of it); 0 for no base. */
static int PinMappedAt(int row, uintptr_t base)
{
    return base != 0 && ApiCodeMatches(base + kSdkPins[row].rva, kSdkPins[row].code);
}

/* Whether a pin's code reads as reviewed (through hooks in front of it), on the pins' game build only. Asked again
 * each time: a caller may check later that nothing rewrote it. */
static int PinMapped(int row)
{
    const SdkPin* p = &kSdkPins[row];
    return PinMappedAt(row, BuildReviewed() ? ApiModuleBase(p->module, NULL) : 0);
}
