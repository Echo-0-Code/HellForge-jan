#pragma once
/* Interface of safe_read.c, game_writes.c. Reading and writing the game's memory. Every call gives 0 when it did it. */

/* A read that fails on memory it cannot read, instead of a crash. */
static int SafeRead(uintptr_t address, void* buffer, size_t size);
/* Whether an exception at this instruction is SafeRead's own, which a crash handler leaves alone. */
static int SafeReadOwns(DWORD64 rip);

/* A write into any page, recorded as HellForge's own. Code another thread may be running goes through JournalPut. */
static int ApiWrite(uintptr_t address, const void* data, size_t size);
static int ApiWriteU32If(HfMod* mod, uintptr_t address, uint32_t expect, uint32_t value);
/* The same for code another thread may be running: with the others suspended and none of them in it (live_code.c). */
static int JournalPut(uintptr_t address, const uint8_t* bytes, size_t size);
/* Where content installs write: ApiWrite at boot, a live change's batch (live_content.c LivePut). */
typedef int (*PutFn)(uintptr_t address, const void* bytes, size_t size);

/* Bytes of game.dll HellForge changed by other means, to be recorded too; and whether it changed any of these. */
static void NoteRewrite(uintptr_t address, size_t size);
static int GameRewritten(uint32_t rva, uint32_t size);
/* Above 0 while this thread writes for a mod: not one of HellForge's rewrites, so its pins over it see the difference. */
static _Thread_local int g_modWriting;

/* A live change's install of a boot-time patch (live_content.c, the difficulty's): that thread's writes are queued for the
 * change's freeze instead. */
static volatile DWORD g_writeQueueThread;
static int (*g_writeQueue)(uintptr_t address, const void* data, size_t size);
