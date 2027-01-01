/* A hull keeps the contact material of its .physics file. Included by movers_hover.c.
 *
 * The game gives a driven or dropped vehicle's hull body one of its own soft materials (vehicle_car, vehicle_tank...),
 * but not the hull's shapes. A contact gets room for its soft part from the shapes' material, and the solver looks for
 * it by the body's. So a hull with a hard material in its file (vehicle_generic) crashes the game in its physics step
 * (helldivers2.exe+0xE598E9, a read of 0) at the first thing it rests on. Trace: docs/internals-world.md. */

#define HU_EXE_SET_MATERIAL 0x796650u /* helldivers2.exe: an actor's body gets the material of this name */
#define HU_EXE_MATERIALS 0x27C5CF0u   /* a pointer to the physics materials: +0x48 the rows, +0xC in one its flags */
#define HU_ROW 0x50u
#define HU_ROWS 0x100u        /* a shape names its material in 8 bits */
#define HU_SOFT 0x1400000u    /* soft contacts 0x1000000, a cap on a contact's push 0x400000 */
#define HU_KNOWN 256

typedef void (*HuSetMaterialFn)(uint64_t actor, uint32_t material);
static HuSetMaterialFn g_huNext;
static int g_huAsked;
static SRWLOCK g_huLock = SRWLOCK_INIT;
static struct { uint32_t actor; int hard; } g_huKnown[HU_KNOWN]; /* the oldest goes first; under g_huLock */
static uint32_t g_huCount;

/* 1 when the actor's body has a material with no soft part, 0 when it has one or can't be read (the game's way then). */
static int HuBodyHard(uint32_t actor)
{
    const uint8_t* body = HvBodyAt(actor);
    uintptr_t materials, rows;
    uint16_t row;
    uint32_t flags;
    if (body == NULL || SafeRead((uintptr_t)body + 0x6A, &row, 2) || row >= HU_ROWS) return 0;
    if (!EvpPtr((uintptr_t)GetModuleHandleW(NULL) + HU_EXE_MATERIALS, &materials) || !EvpPtr(materials + 0x48, &rows)) return 0;
    return !SafeRead(rows + (uintptr_t)HU_ROW * row + 0xC, &flags, 4) && !(flags & HU_SOFT);
}
static int (*g_huBodyHard)(uint32_t actor) = HuBodyHard;

/* Whether the actor's file gave it a hard material. Settled at the game's first change: later ones show the game's own. */
static int HuHard(uint32_t actor)
{
    int hard = -1;
    AcquireSRWLockExclusive(&g_huLock);
    for (uint32_t i = 0; i < g_huCount && i < HU_KNOWN; i++) if (g_huKnown[i].actor == actor) hard = g_huKnown[i].hard;
    if (hard < 0)
    {
        hard = g_huBodyHard(actor);
        g_huKnown[g_huCount % HU_KNOWN].actor = actor;
        g_huKnown[g_huCount % HU_KNOWN].hard = hard;
        g_huCount++;
        if (hard) Note("movers: actor %08x keeps its file's hard hull material (the game asked for another)", actor);
    }
    ReleaseSRWLockExclusive(&g_huLock);
    return hard;
}

static void HuSetMaterialDetour(uint64_t actor, uint32_t material)
{
    if (!HuHard((uint32_t)actor)) g_huNext(actor, material);
}

/* The engine gives an actor's id out again in a later mission, to another hull. */
static void HuForget(void) { AcquireSRWLockExclusive(&g_huLock); g_huCount = 0; ReleaseSRWLockExclusive(&g_huLock); }

/* From the vehicles' first motion update: the game's code is decoded and no vehicle has been changed yet. */
static void HuStart(void)
{
    if (g_huAsked) return;
    g_huAsked = 1;
    const uintptr_t at = (uintptr_t)GetModuleHandleW(NULL) + HU_EXE_SET_MATERIAL;
    if (!HvReady() || !ApiCodeMatches(at, "48 89 5C 24 10 55 56 57 41 56 41 57 48 83 EC 30 44 8B F2 8B F9 E8") ||
        LoaderHook("movers: hull materials", at, (void*)HuSetMaterialDetour, (void**)&g_huNext))
        Note("movers: a vehicle with a hard hull material can crash the game (the actors' set material is not hooked)");
}
