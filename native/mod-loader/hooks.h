#pragma once
/* Interface of hooks.c, hooks_far.c, hooks_room.c. Every hook in the game's process, a mod's or HellForge's own: one chain per
 * function (docs/modding/hooks.md). Every call gives 0 when it did it, but where it says otherwise. */

/* HellForge's own hook: `what` names it in the log. *original is set before the hook is in place. */
static int LoaderHook(const char* what, uintptr_t target, void* detour, void** original);
/* A mod's (mod set) or HellForge's (what set), higher priority first. */
static int HookAdd(HfMod* mod, const char* what, uintptr_t target, void* detour, void** original, int32_t priority);
static int HookRemove(const HfMod* mod, uintptr_t target, void* detour);
static int HookRemoveMod(const HfMod* mod); /* how many it had */

/* Code as the game has it: a hooked function's first bytes as they were before its hook. */
static int HookedCode(uintptr_t at, uint8_t* bytes, size_t size);
/* 1 when the code there reads like "48 8B ?? E8", hooks read through. */
static int ApiCodeMatches(uintptr_t address, const char* pattern);
/* Whether a hook of game.dll covers any of these bytes. */
static int HookCovers(uint32_t rva, uint32_t size);

/* Hooks asked for between a begin and its end go in together, under one freeze; HooksFlush puts the queued ones in now. */
static void HooksBatchBegin(void);
static void HooksSetupEnd(void);
static void HooksUpdateEnd(void);
static void HooksFlush(const char* why);
static void HooksPassEnd(void); /* each pass of the watch loop */

/* Every other thread suspended (FarResume lets them run), and whether one of them is at, or returns into, these bytes. Nothing
 * that takes a lock between the two. */
static void FarSuspend(void);
static int FarAnyIn(uintptr_t from, size_t size);
static void FarResume(void);

/* Memory kept near D3D12Core.dll for its hooks, from the loader's start on. */
static void HookRoomStart(void);

/* A call for every DLL loaded or unloaded from now on, under the loader lock (1 when it will), and whether a notice is for the
 * DLL of that name. */
typedef struct { USHORT length, capacity; const wchar_t* text; } DllName; /* UNICODE_STRING */
typedef struct { ULONG flags; const DllName* full; const DllName* name; void* base; ULONG size; } DllNoticeData;
typedef void(CALLBACK* DllNoticeFn)(ULONG reason, const DllNoticeData* dll, void* context);
#define DLL_LOADED 1
#define DLL_UNLOADED 2
static int DllNoticeStart(DllNoticeFn fn);
static int DllNoticeIs(const DllNoticeData* dll, const wchar_t* name);
