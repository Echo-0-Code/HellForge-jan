#pragma once
/* Interface of pin_sets.c. Whether the game's code is the reviewed one: what a feature asks before it installs itself. Code
 * behind a hook reads as it was before the hook. */
typedef struct SdkPin { const char* name; const char* module; uint32_t rva; const char* code; } SdkPin;

/* 1 when the bytes at an address are these: for the few checks with bytes of their own, of no set. */
static int PinMatches(uintptr_t at, const uint8_t* pin, size_t size);

/* The first place of the set (a PINS_ number, mappings/pins.json) that differs in the images at game and exe: its pin, or its
 * name; NULL when all read as reviewed. The build's number is not asked: BuildReviewed. */
static const SdkPin* PinSetDiffers(int set, uintptr_t game, uintptr_t exe);
static const char* PinSetMismatch(int set, uintptr_t game, uintptr_t exe);
/* 1 when the set reads as reviewed in game.dll at game and in the process's executable. */
static int PinSetReviewed(int set, uintptr_t game);
