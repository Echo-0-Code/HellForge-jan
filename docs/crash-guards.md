# Crash guards in the renderer

<!-- diataxis: explanation -->

The game's renderer crashes in two places on build 25480438. Both happen most on a slow PC under Direct3D 11
(`--use-d3d11`). The loader guards both from the start of the session (`native/mod-loader/render_guards.c`). Each
guard sends the crashing case to the path the game already has, so it adds no new drawing or skipping.

| Crash | What the game does | The guard |
|---|---|---|
| `helldivers2.exe+0x732040` | A material still binds a resource that has been freed. Its slot reads `0xFFFFFFFF`, and the binding reads entry -1 | A freed slot takes the path of the null handle: the slot is bound empty, or nothing is bound |
| `helldivers2.exe+0x626296` | The job pool (8192 jobs) is full for a moment. Its allocator gives up after 33 spins without writing the new job's handle, and the caller reads the handle anyway | The thread waits 1 ms at a time while workers finish jobs. It gives up as the game did when no job finishes for 0.5 s (the game quitting, or stuck) or after 10 s. When the game is quitting, or the session runner is stopping it, it ends the game there with the game's own exit code instead |

## What is guarded

Every lookup of a handle read from a material's data that has a null-handle path: eight in all.

- the material binding loop: textures, other views, buffers, and buffers and UAVs;
- the view lookup;
- the compute binding: buffers, views and structured buffers.

The guard acts only on `0xFFFFFFFF`. A slot that was freed and then reused would bind another resource; it would not
crash.

## What is not guarded

- **Constant buffers of a material** (`0x73197D`, `0x730701`). Their null path reads data inside the material, which
  is not a safe stand-in for a resource that was freed.
- **Copy, update and command lookups.** They take handles from the command the game is issuing, not from a material,
  and no crash report shows them.
- **The cause.** Why a resource is freed while a material still binds it is unknown.

## In the log

`modloader.log` says what the guards caught, at most every 10 s:

- `render guards: ... bound as empty in the ...`: a freed resource was caught.
- `the job pool ran full`: how often, and the longest wait.
- `saw no job finish`: the wait stopped because nothing finished, and the game crashes next.
- `the game is quitting and a full job pool saw no job finish`: the game was quitting, or the session runner was
  stopping it, and its job workers had stopped, where it used to crash. HellForge ended it with the game's exit code.
- `still full after 10 s`: the wait ran out during play. The game crashes next: please attach the crash report.

## The web thread at quit

At quit the game unloads `game.dll` while the exe's WinHTTP thread still runs. That thread calls two functions `game.dll`
gave the exe, and crashes in unmapped code, which shows as a fault in no module:

| Function | Kept at | Called |
|---|---|---|
| log sink | `helldivers2.exe+0x2360A48` | when the thread logs |
| web error callback | `helldivers2.exe+0x2360BA8` | when a web request fails, such as a server that has already stopped |

As `game.dll` unloads, the loader clears both (`native/mod-loader/game_unload.c`), and the exe skips one that is 0. The
log says `game.dll unloads: HellForge cleared its log sink` and the same for `its web error callback`.

## `game.dll` across a 4 GB boundary

Windows picks where `game.dll` is mapped. When the image lies across a 4 GB boundary, such as `0x7FFB00000000`, its
copy protection leaves the pointers inside it unmoved. The game then dies seconds after the start, in
`ntdll.dll`, reading `0x182113AD8`.

Before the game loads it, `native/steam-cloud/game_room.c` holds 64 KB below each boundary, so Windows maps it elsewhere.
The memory is let go once `game.dll` is mapped. `near game.dll: the image at ...` in `modloader.log` gives its place.

## Contact points of very large vehicles

`game.dll+0x6F795A` crashes when a unit makes more than 64 contact points in one tick, as a 155 m Leviathan hull does
against terrain. The game appends each point to a 64-entry list without checking it is full. The 65th overwrites the
count and the next point reads past the unit's record.

From the game's load, `contact_guard.c` drops a point that finds the list full, so the count stays at 64. The game folds
at most 64 points a tick anyway. `contact guard: ... dropped so far` in `modloader.log` counts them.

The analysis behind each guard is in the comments of `render_guards.c`. Its test,
`native/mod-loader/test/render_guards_test.c`, runs every guard on a synthetic image.
