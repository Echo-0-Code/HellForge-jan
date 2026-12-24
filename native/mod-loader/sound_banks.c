/* Mods' sound banks (data spec "sounds"): loaded into Wwise once their package is resident. Included by packages.c.
 *
 * A session package is requested at the start, and its wwise_bank's bring_in does not load the bank (a probe found
 * the bank absent from Wwise with the package resident), so HellForge loads it as the game's Lua Wwise.load_bank does:
 * wwise_pluginw64_release.dll's bank loader (+0x1BCF0) with the plugin's manager ([+0x5757E8]), both read through the
 * load_bank binding (+0xB440, its 96 bytes checked). The loader finds the resource, calls LoadBankMemoryView, takes a
 * bank already loaded as success, and records it, so the package's bring_out unloads it. Only on the game thread. */
#define BANK_MAX 64
#define WWISE_PLUGIN "wwise_pluginw64_release.dll"
#define WWISE_LOAD_BANK_BINDING 0xB440u
#define WWISE_BANK_LOADER 0x1BCF0u
#define WWISE_MANAGER 0x5757E8u

static const uint8_t kLoadBankBindingPin[96] = {0x48, 0x83, 0xec, 0x48, 0x48, 0x8b, 0x05, 0x75, 0x25, 0x64, 0x00, 0x45, 0x33,
    0xc0, 0x4c, 0x8b, 0x48, 0x08, 0x41, 0x8d, 0x50, 0x01, 0x41, 0xff, 0x91, 0x28, 0x01, 0x00, 0x00, 0x48, 0x83, 0x3d, 0x83,
    0xa3, 0x56, 0x00, 0x00, 0x74, 0x38, 0x48, 0x85, 0xc0, 0x74, 0x33, 0x48, 0xc7, 0xc2, 0xff, 0xff, 0xff, 0xff, 0x48, 0xff,
    0xc2, 0x80, 0x3c, 0x10, 0x00, 0x75, 0xf7, 0x48, 0x8b, 0xc8, 0xe8, 0x7c, 0xbf, 0xff, 0xff, 0x48, 0x8b, 0x0d, 0x5d, 0xa3,
    0x56, 0x00, 0x4c, 0x8d, 0x44, 0x24, 0x58, 0x48, 0x8d, 0x54, 0x24, 0x20, 0x48, 0x89, 0x44, 0x24, 0x58, 0xe8, 0x51, 0x08,
    0x01, 0x00, 0x33};
static const uint8_t kBankLoaderPin[48] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c, 0x24, 0x20, 0x56, 0x57, 0x41, 0x56,
    0x48, 0x83, 0xec, 0x40, 0x48, 0x8b, 0x81, 0xf0, 0x05, 0x00, 0x00, 0x48, 0x8b, 0xfa, 0x49, 0x8b, 0x10, 0x4c, 0x8b, 0xf1,
    0x48, 0x8b, 0x0d, 0x7f, 0x1c, 0x63, 0x00, 0x49, 0x8b, 0xf0, 0x48, 0x8b, 0x58, 0x30};

/* The loader's answer: the Wwise bank id (0 when it failed), the bank's memory and its size. */
typedef struct WwiseBankLoad { uint32_t bank; uint32_t pad; void* data; uint32_t size; uint32_t pad2; } WwiseBankLoad;
typedef WwiseBankLoad* (*WwiseBankLoaderFn)(uintptr_t manager, WwiseBankLoad* out, const uint64_t* resource);

typedef struct ModBank { char mod[64]; uint64_t package, name; int done; } ModBank;
static ModBank g_banks[BANK_MAX];
static int g_bankCount;
static uintptr_t g_wwisePlugin; /* the native fixture's plugin image, else the loaded one */
static WwiseBankLoaderFn g_bankLoader; /* the native fixture's loader, else the plugin's */

/* bank <mod id> <package id hex> <bank resource name hex>: a bank a mod's package holds. */
static int BankPlanLine(char** f, int n)
{
    char *endP = NULL, *endN = NULL;
    uint64_t package = n == 4 && strlen(f[2]) == 16 ? strtoull(f[2], &endP, 16) : 0;
    uint64_t name = n == 4 && strlen(f[3]) == 16 ? strtoull(f[3], &endN, 16) : 0;
    if (package == 0 || name == 0 || endP == NULL || *endP || endN == NULL || *endN) return 1;
    if (g_bankCount >= BANK_MAX) { Note("ERROR: the plan names more than %d sound banks; %016llx is left out", BANK_MAX, (unsigned long long)name); return 1; }
    ModBank* b = &g_banks[g_bankCount++];
    snprintf(b->mod, sizeof b->mod, "%s", f[1]);
    b->package = package;
    b->name = name;
    b->done = 0;
    return 1;
}

/* The plugin's manager once Wwise is set up and its code is as reviewed; 0 while it is not, *why when it never will be. */
static uintptr_t WwiseManager(const char** why)
{
    static int proven;
    uintptr_t plugin = g_wwisePlugin ? g_wwisePlugin : ApiModuleBase(WWISE_PLUGIN, NULL), manager = 0;
    if (plugin == 0) return 0;
    if (!proven)
    {
        if (!PinMatches(plugin + WWISE_LOAD_BANK_BINDING, kLoadBankBindingPin, sizeof kLoadBankBindingPin) ||
            !PinMatches(plugin + WWISE_BANK_LOADER, kBankLoaderPin, sizeof kBankLoaderPin))
        { *why = "the Wwise plugin's load_bank is not the reviewed one"; return 0; }
        proven = 1;
    }
    if (SafeRead(plugin + WWISE_MANAGER, &manager, 8)) return 0;
    return manager;
}

/* One bank through the plugin's loader. */
static void SoundBankLoad(ModBank* b, uintptr_t manager)
{
    WwiseBankLoad out = {0};
    uintptr_t plugin = g_wwisePlugin ? g_wwisePlugin : ApiModuleBase(WWISE_PLUGIN, NULL);
    WwiseBankLoaderFn load = g_bankLoader ? g_bankLoader : (WwiseBankLoaderFn)(plugin + WWISE_BANK_LOADER);
    load(manager, &out, &b->name);
    b->done = 1;
    if (out.bank != 0) Note("sound bank %016llx (%s) loaded: Wwise bank %08x, %u bytes", (unsigned long long)b->name, b->mod, out.bank, out.size);
    else Note("ERROR: sound bank %016llx (%s) not loaded: Wwise refused it or its package lacks it", (unsigned long long)b->name, b->mod);
}

/* On the game thread: each bank loaded once its package is resident and Wwise is set up. A package that goes takes its bank
 * out of Wwise, so a loaded bank is watched, one a check, and loaded again when its package comes back. */
static void SoundBanksTick(void)
{
    static int failed, watched;
    static ULONGLONG last;
    ULONGLONG now = GetTickCount64();
    if (g_bankCount == 0 || failed || now - last < 500) return; /* each check walks the engine's package list */
    last = now;
    const char* why = NULL;
    uintptr_t manager = 0;
    ModBank* b = &g_banks[watched++ % g_bankCount];
    if (b->done && PackageResident(b->package) != PKG_RESIDENT) b->done = 0;
    for (int i = 0; i < g_bankCount; i++)
    {
        if (g_banks[i].done || PackageResident(g_banks[i].package) != PKG_RESIDENT) continue;
        if (manager == 0) manager = WwiseManager(&why);
        if (manager != 0) { SoundBankLoad(&g_banks[i], manager); continue; }
        if (why != NULL) { failed = 1; Note("sound banks not loaded: %s", why); }
        return;
    }
}
