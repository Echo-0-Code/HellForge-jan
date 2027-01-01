/* HellForge mod SDK 10, 15 and 16: the session's mods (mods), the MOD SYNC offer (sync_state) and the lobby browser
 * (browse_state). Included by hellforge_mod.h. */
#ifndef HELLFORGE_SESSION_H
#define HELLFORGE_SESSION_H

#include <stdint.h>

/* A mod of the session (SDK 10, mods): what get_live names as a holder is its id. Set size before the call. */
#define HF_MOD_CODE 1u   /* a code mod (a DLL) */
#define HF_MOD_STATS 2u  /* a stats mod (stats files, no DLL) */
#define HF_MOD_LUA 3u    /* a Lua mod, through the Lua bridge (an HD2Runtime mod) */
#define HF_MOD_EDITOR 4u /* the editors: the F8 editor and Local Stats, where the editors save */
typedef struct HfModInfo
{
    uint32_t size;
    uint32_t kind;      /* HF_MOD_... */
    const char* id;     /* "skyeshade.vanilla-plus", "lua.mods-azura-railgun_repenetrated" */
    const char* folder; /* a code or stats mod's folder (UTF-8), "" for a Lua mod */
    const char* name;   /* a Lua mod's name as its runtime gave it ("mods/azura/railgun_repenetrated"), else "" */
    uint32_t loaded;    /* 1: it loaded (a mod whose hellforge_mod_init declined, or whose DLL failed, is 0) */
} HfModInfo;

/* Mod sync (SDK 14, sync_state): a join refused because the host runs other gameplay mods. The session's backend plans
 * the difference and offers to download the host's mods and restart with them (docs/mods.md "Playing with other mods");
 * an editor shows the offer and sends the player's answer (sync_answer). version changes with every new offer; a
 * download's progress (done) changes without it. */
#define HF_SYNC_NONE 0u        /* no offer */
#define HF_SYNC_OFFER 1u       /* the lobby needs mods: HF_SYNC_ACCEPT downloads them (or, with bytes 0, restarts) */
#define HF_SYNC_BLOCKED 2u     /* the lobby cannot be joined as it is: a blocked mod, one to install by hand, or mods the
                                * player must trust first (HF_SYNC_MOD_TRUST rows); the message says */
#define HF_SYNC_DOWNLOADING 3u /* downloading from the host: done of bytes */
#define HF_SYNC_READY 4u       /* everything is here: HF_SYNC_RESTART restarts the session with the host's mods */
#define HF_SYNC_FAILED 5u      /* the download or its checks failed (message says why) */
#define HF_SYNC_LIVE 1u        /* flags: HF_SYNC_RESTART changes the running game's mods instead of restarting it */
typedef struct HfSyncState
{
    uint32_t size;      /* sizeof(HfSyncState): set by the caller */
    uint32_t state;     /* HF_SYNC_... */
    uint32_t version;   /* the offer's: sync_answer names it */
    uint32_t mods;      /* the mods sync_mod lists */
    uint64_t bytes;     /* the bytes to download */
    uint64_t done;      /* downloaded so far */
    char host[64];      /* the host's name (UTF-8) */
    char message[192];  /* what the backend says about it (UTF-8), or "" */
    uint32_t flags;     /* SDK 16: HF_SYNC_LIVE (an older loader leaves it 0) */
} HfSyncState;

/* One mod of an offer (sync_mod): what happens to it. */
#define HF_SYNC_MOD_HAVE 0u     /* this machine has it (installed or synced before) */
#define HF_SYNC_MOD_DOWNLOAD 1u /* downloads from the host */
#define HF_SYNC_MOD_MANUAL 2u   /* the player installs it by hand (code or unchecked data from a host who is not a Steam
                                 * friend, or the host does not share); url, when set, says where to get it */
#define HF_SYNC_MOD_BLOCKED 3u  /* on the player's blocklist */
#define HF_SYNC_MOD_UPDATE 4u   /* part of HellForge, another version: both players need the same HellForge */
#define HF_SYNC_MOD_OFF 5u      /* one of this machine's own, off for the synced session (the host does not run it) */
#define HF_SYNC_MOD_TRUST 6u    /* code or unchecked data HellForge has not verified, from a Steam friend who shares (or,
                                 * in a sandboxed game, a stranger: HF_SYNC_FLAG_STRANGER): downloads once the player trusts
                                 * it (HF_SYNC_TRUST), or the player installs it by hand */
#define HF_SYNC_FLAG_STRANGER 1u /* flags: the host is not the player's Steam friend. Warn harder before HF_SYNC_TRUST:
                                  * the sandbox stops the mod's writes and network, not its reads, and the host gets the
                                  * game's traffic. Never set by a backend before it */
#define HF_SYNC_FLAG_SANDBOX_ONLY 2u /* flags: the game is sandboxed, so HF_SYNC_TRUST answered here counts only while the
                                      * sandbox is on (any code in the game can send sync_answer; the launcher's prompt,
                                      * outside the sandbox, gives a trust that counts everywhere). Set with
                                      * HF_SYNC_FLAG_STRANGER too. Never set by a loader before it */
#define HF_SYNC_CLASS_CONTENT 0u /* what HellForge checks: data specs, schema stats, network field types */
#define HF_SYNC_CLASS_CODE 1u    /* a DLL, sources HellForge builds, or Lua */
#define HF_SYNC_CLASS_BUNDLED 2u /* shipped with HellForge (the in-game editor) */
#define HF_SYNC_CLASS_RAW 3u     /* data HellForge cannot check: data patches, raw stats or component writes */
typedef struct HfSyncMod
{
    uint32_t size;      /* sizeof(HfSyncMod): set by the caller */
    uint32_t action;    /* HF_SYNC_MOD_... */
    uint32_t kind;      /* HF_SYNC_CLASS_... */
    uint32_t flags;     /* HF_SYNC_FLAG_STRANGER, HF_SYNC_FLAG_SANDBOX_ONLY */
    uint64_t bytes;     /* its size */
    char id[65];
    char name[81];      /* UTF-8 */
    char version[33];
    char url[201];      /* where players get it: an https:// address from its manifest ("url"), or "" */
} HfSyncMod;

/* The player's answer to an offer (sync_answer). */
#define HF_SYNC_ACCEPT 1u  /* download (HF_SYNC_OFFER) */
#define HF_SYNC_DECLINE 2u /* no: the offer goes (a download stops) */
#define HF_SYNC_RESTART 3u /* play with the host's mods (HF_SYNC_READY, or an offer with nothing to download): the session
                            * restarts with them, or with HF_SYNC_LIVE the running game takes them */
#define HF_SYNC_BLOCK 4u   /* put mod_id on the blocklist; the offer goes */
#define HF_SYNC_TRUST 5u   /* trust mod_id (an HF_SYNC_MOD_TRUST row: that exact content) and download it once nothing else
                            * waits; a new offer follows. Ask the player first: the mod runs its own code on their PC */
#define HF_SYNC_OPEN 6u    /* open mod_id's url in the player's browser (the backend opens only an https:// address) */

/* The lobby browser (SDK 16, browse_state): every HellForge lobby the session's backend finds, with no planet or
 * difficulty filter, and friends' lobbies, each with whether this machine can join it and why not (docs/multiplayer.md
 * "The lobby browser"). An editor asks for a list (HF_BROWSE_REFRESH) and joins one (HF_BROWSE_JOIN); the backend answers
 * with a new version of the list, or with the state of the same version (a search under way, a join's outcome). */
#define HF_BROWSE_NONE 0u        /* nothing asked yet, or no backend connected */
#define HF_BROWSE_SEARCHING 1u   /* a search runs: the lobbies are the last list's */
#define HF_BROWSE_READY 2u       /* the list is in */
#define HF_BROWSE_UNAVAILABLE 3u /* this session plays without multiplayer (message says) */
#define HF_BROWSE_INVITED 4u     /* the join's invitation is in the game: the player accepts it there (a lobby with other
                                  * shared mods brings the MOD SYNC prompt) */
#define HF_BROWSE_FAILED 5u      /* the search or the join did not go (message says why) */
typedef struct HfBrowseState
{
    uint32_t size;      /* sizeof(HfBrowseState): set by the caller */
    uint32_t state;     /* HF_BROWSE_... */
    uint32_t version;   /* the list's: a new one with every search */
    uint32_t lobbies;   /* the lobbies browse_lobby lists */
    uint32_t terminal;  /* how many times the ship's information terminal opened the browser in this game (build 25480438):
                         * an editor shows its browser when it goes up */
    char message[192];  /* what the backend says about it (UTF-8), or "" */
    uint32_t camera;    /* HF_BROWSE_CAMERA_...: the terminal's camera, which zooms into its screen; an editor shows its
                         * browser once it is HELD there (or at once with NONE), and says so with HF_BROWSE_SHOWN */
    char owner[80];     /* the id of the mod that claimed the browser (HF_BROWSE_CLAIM), or "": HellForge's in-game editor
                         * shows its own browser only while no mod has claimed it */
} HfBrowseState;
#define HF_BROWSE_CAMERA_NONE 0u      /* no terminal camera (another build, or turned off) */
#define HF_BROWSE_CAMERA_IDLE 1u      /* the player's own view */
#define HF_BROWSE_CAMERA_MOVING 2u    /* gliding to the terminal's screen */
#define HF_BROWSE_CAMERA_HELD 3u      /* on the terminal's screen, until HF_BROWSE_HIDDEN */
#define HF_BROWSE_CAMERA_RETURNING 4u /* gliding back to the player's view */

/* One lobby of the list (browse_lobby): what joining it would take. */
#define HF_LOBBY_READY 0u      /* joins as it is: the same shared mods (per-player ones never need to match) */
#define HF_LOBBY_DOWNLOAD 1u   /* joins after downloading the host's shared mods (download_bytes; the MOD SYNC prompt) */
#define HF_LOBBY_TRUST 2u      /* joins once the player trusts mods HellForge has not verified (the MOD SYNC prompt) */
#define HF_LOBBY_UNJOINABLE 3u /* cannot be joined with this machine's mods (reason says why) */
#define HF_LOBBY_BLOCKED 4u    /* the host runs a mod on the player's blocklist */
#define HF_LOBBY_FULL 5u
#define HF_LOBBY_LOCKED 6u     /* the host locked it */
#define HF_LOBBY_UNKNOWN 7u    /* a friend's lobby heard through presence: its mods are known on joining */
#define HF_LOBBY_FLAG_FRIEND 1u   /* the host is the player's Steam friend */
#define HF_LOBBY_FLAG_MISSION 2u  /* the lobby is on a mission now */
#define HF_LOBBY_FLAG_JOINABLE 4u /* HF_BROWSE_JOIN can be asked for it (READY, DOWNLOAD, TRUST or UNKNOWN, not full or locked) */
typedef struct HfBrowseLobby
{
    uint32_t size;           /* sizeof(HfBrowseLobby): set by the caller */
    uint32_t verdict;        /* HF_LOBBY_... */
    uint32_t flags;          /* HF_LOBBY_FLAG_... */
    uint32_t members, max_members;
    int32_t difficulty;      /* 1 and up, or -1 not known */
    int32_t planet;          /* the planet's index, or -1 not known (on the ship, or not said) */
    uint32_t mods;           /* the host's shared mods */
    uint64_t download_bytes; /* to download before joining (HF_LOBBY_DOWNLOAD) */
    char lobby_id[65];       /* what HF_BROWSE_JOIN names */
    char host[64];           /* the host's name (UTF-8), or "" */
    char reason[192];        /* why it cannot be joined (UTF-8), or "" */
    char players[128];       /* the players' names, comma separated (UTF-8), or "" */
    char mod_list[256];      /* the host's shared mods a join would change, each with what happens to it ("Tanks 2.0:
                              * download; Guns 1.1: trust"), semicolon separated (UTF-8), or "". Those in the way come
                              * first; a lobby that cannot be joined (UNJOINABLE, BLOCKED) lists only those, by name and
                              * version ("Guns 1.1; Tanks 2.0"). Whole names only: a last item "+N more" counts the rest */
    uint32_t fix;            /* HF_LOBBY_FIX_...: the player's setting that would let it in (the reason says why it is out) */
} HfBrowseLobby;
#define HF_LOBBY_FIX_NONE 0u
#define HF_LOBBY_FIX_STRANGERS 1u    /* a stranger's while Play with strangers is off: HF_BROWSE_ALLOW_STRANGERS */
#define HF_LOBBY_FIX_EDITED_STATS 2u /* its host shares edited stats, which are hidden: HF_BROWSE_SHOW_EDITED_STATS */
#define HF_LOBBY_FIX_RELAYS 3u       /* Linux: co-op over Steam relays is off, so no join reaches a host (every lobby has it):
                                      * HF_BROWSE_TURN_ON_RELAYS */

/* What an editor asks the backend for (browse_ask). */
#define HF_BROWSE_REFRESH 1u /* search again (at most one search every 2 s, whoever asks: a sooner one shares the last) */
#define HF_BROWSE_JOIN 2u    /* join lobby_id, a lobby of a list from the last 2 minutes: the game gets its invitation */
#define HF_BROWSE_SHOWN 3u   /* the editor's browser shows (the terminal's camera stays on its screen); this machine only */
#define HF_BROWSE_HIDDEN 4u  /* it went: the terminal's camera glides back to the player; this machine only */
#define HF_BROWSE_QUICK 5u   /* Quick Play: join the best joinable lobby of a fresh list (a friend's first, then the fewest
                              * downloads); browse_state says INVITED with the host's name, or FAILED when there is none */
#define HF_BROWSE_ALLOW_STRANGERS 6u   /* Play with strangers (HF_LOBBY_FIX_STRANGERS). Only the player turns it on, in the
                                        * launcher: once it is on a new list follows, else FAILED, whose message says where
                                        * to turn it on. Show the player the launcher's warning first */
#define HF_BROWSE_SHOW_EDITED_STATS 7u /* show lobbies whose host shares edited stats (HF_LOBBY_FIX_EDITED_STATS) for this
                                        * session, never saved */
#define HF_BROWSE_CLAIM 8u   /* this mod draws the lobby browser: HellForge's editor's own steps aside (browse_state's owner).
                              * 1 when this mod holds it, 0 when another mod claimed it first; this machine only */
#define HF_BROWSE_RELEASE 9u /* gives the browser back to HellForge's editor; 1 when this mod held it */
#define HF_BROWSE_TURN_ON_RELAYS 10u /* Linux: turn co-op over Steam relays on (HF_LOBBY_FIX_RELAYS), the launcher's setting,
                                      * which it keeps: UDP to Valve's Steam relays only, opened while the session runs when
                                      * it can (browse_state SEARCHING, then a new list), else from the next session
                                      * (FAILED, the message says why). Ask only after telling the player what it opens */

#endif
