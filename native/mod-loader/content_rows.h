/* Interface of content_rows.c. Content a mod adds, as rows of a kind: what every add_ call, content(), find() and a live change
 * share. Each kind declares one ContentKind by its array and checks only what is its own. Rows begin with their mod and are
 * never moved. */
#ifndef HELLFORGE_CONTENT_ROWS_H
#define HELLFORGE_CONTENT_ROWS_H

/* The numbered kinds first: every machine numbers their rows alike, and a live change can add them (live_content.c).
 * Weapons and entities keep their own list (registry.c). The last ones can only be added at a start. */
enum { LC_STRATAGEM, LC_PROJECTILE, LC_DAMAGE, LC_BEHAVIOUR, LC_ABILITY, LC_EXPLOSION, LC_BEAM, LC_ARC, LC_KINDS,
    LC_WEAPON = LC_KINDS, LC_BOOSTER, LC_ATTACHMENT, LC_PATTERN, LC_ALL };

typedef struct ContentKind
{
    int kind;              /* LC_... */
    const char *name, *call; /* "damage", "add_damage" */
    const char* many;      /* "mods added <max> <many>" when there is no more room */
    uint32_t handle;       /* HF_KIND_... in content(), or 0 */
    void* rows;
    size_t stride;
    size_t nameAt, nameSize; /* 0: rows without a name */
    size_t idAt;           /* a second id no two rows may share (a hash of the name), or 0 */
    size_t rowAt;          /* the game's row of it once installed, or 0 */
    uint32_t* count;
    uint32_t max, first;   /* first: the number of row 0 */
    const int* state;      /* 0 waiting, 1 installed, -1 refused; NULL for a kind that installs row by row */
    HfEvent closes;        /* fired: too late to add one, but for a live change's set-ups */
    size_t logAt;          /* another HfMod* of a row, the mod told of it (LiveReturn), or 0 */
    const char* table;     /* the settings table edits name its rows in by their number (fields.c), or NULL */
} ContentKind;

/* A row's name as its mod gives it, under the mod's id; "(unnamed)" without one. */
static const char* ContentName(HfMod* mod, const char* given, char* identity, size_t size);
/* 1 (logged) when a mod cannot add one now: too late, or no room. name: NULL for a kind without. */
static int ContentClosed(const ContentKind* k, HfMod* mod, const char* name);
/* 1 (logged) when a row that stays has this name, or this id where the kind has one. */
static int ContentTaken(const ContentKind* k, HfMod* mod, const char* name, uint32_t id);
/* The new row, its mod and name filled in and the rest zero, and its place; NULL refused (logged). Whole, it goes to
 * ContentAdded, which shows it to readers. */
static void* ContentNew(const ContentKind* k, HfMod* mod, const char* name, uint32_t* place);
static void ContentAdded(const ContentKind* k, uint32_t place);
/* The number of the row a mod added under this name, or 0. */
static uint64_t ContentNamed(const ContentKind* k, const char* name);
/* The game's row of an installed number, or 0. */
static uintptr_t ContentRow(const ContentKind* k, uint32_t number);
/* The index-th row that no mod taken out left, or NULL with index taken off for the next kind. */
static void* ContentNth(const ContentKind* k, uint32_t* index);

/* For a live change: whether it is setting this mod up, a row by its place, and whether that row has this name. */
static int ContentLive(const HfMod* mod);
static uint8_t* ContentPlace(const ContentKind* k, uint32_t place);
static int ContentSameName(const ContentKind* k, uint32_t place, const char* name);

/* live_content.c: the place a boot would give a live set-up's row, and the rows of mods taken out. */
static void* LiveEntry(int kind, HfMod* mod, const char* name, uint32_t* place);
static int LiveTomb(int kind, uint32_t place); /* left by a mod taken out */
static int LiveGone(int kind, uint32_t place); /* or by one the change under way takes out */
static int LiveStaged(int kind, uint32_t place); /* added by the change under way, not installed yet */
static void LiveEntomb(int kind, uint32_t index); /* makes a row one of those */
/* Refuse the whole live change, never part of a mod's content. */
static void LiveRefuse(HfMod* mod, const char* kind, const char* name, const char* why);
static void LiveRefuseRoom(HfMod* mod, const char* what, const char* name, const char* why);
/* A row of a kind only a start can add, which this mod's earlier load added under the same name: it stays as it is and
 * is this load's once the change is made. NULL when there is none. call: the add_ call, for the log; is: the rows it may
 * be, or NULL for all (weapon patterns are rows of the attachments). */
static void* LiveReturn(const ContentKind* k, const char* call, HfMod* mod, const char* name, int (*is)(const void* row));

#endif
