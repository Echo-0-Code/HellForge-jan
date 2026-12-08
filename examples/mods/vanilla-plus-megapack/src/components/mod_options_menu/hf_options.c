/* Mod Options Menu: HellForge's own mod options (SDK 30 add_option) as more categories of the MODS tab.
 *
 * The Lua menu took them from HellForge's bundled Lua mod over _G.ModOptionsMenu; this port has no Lua state, so it
 * reads the same loader exports that mod read. HellForge keeps and saves the values: a row shows the loader's value and
 * APPLY hands the pick back, which saves it and calls the mod's on_change on this (the game) thread. */
#include <windows.h>
#include "mom.h"

#define LOADER L"hellforge_modloader.dll"

typedef uint32_t (*OptionsFn)(uint32_t* revision);
typedef int (*OptionFn)(uint32_t index, HfLuaOption* out);
typedef int (*AppliedFn)(uint32_t index, double value);

static struct
{
    int looked;
    OptionsFn options;
    OptionFn option;
    AppliedFn applied;
} g_hf;

/* The loader's exports, looked up once: a HellForge without them (or tests) has no such categories. */
static int FindLoader(void)
{
    HMODULE loader = GetModuleHandleW(LOADER);
    if (loader == NULL) return 0;
    g_hf.options = (OptionsFn)(void*)GetProcAddress(loader, "hellforge_lua_options");
    g_hf.option = (OptionFn)(void*)GetProcAddress(loader, "hellforge_lua_option");
    g_hf.applied = (AppliedFn)(void*)GetProcAddress(loader, "hellforge_lua_option_applied");
    return g_hf.options != NULL && g_hf.option != NULL && g_hf.applied != NULL;
}

static int Ready(void)
{
    if (!g_hf.looked)
    {
        g_hf.looked = 1;
        if (!FindLoader()) memset(&g_hf, 0, sizeof g_hf), g_hf.looked = 1;
    }
    return g_hf.options != NULL;
}

uint32_t mom_hf_options(uint32_t* revision)
{
    if (revision != NULL) *revision = 0;
    return Ready() ? g_hf.options(revision) : 0;
}

int mom_hf_option(uint32_t index, HfLuaOption* out)
{
    if (!Ready()) return 0;
    memset(out, 0, sizeof *out);
    out->size = sizeof *out;
    return g_hf.option(index, out);
}

/* HellForge's value is a choice's 0-based index; the tab's, as the core's, 1-based. */
double mom_hf_to_tab(uint32_t kind, double value) { return kind == VPM_CHOICE ? value + 1 : value; }

int mom_hf_apply(uint32_t index, uint32_t kind, double value)
{
    return Ready() && g_hf.applied(index, kind == VPM_CHOICE ? value - 1 : value);
}
