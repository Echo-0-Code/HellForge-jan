/* A vehicle's own shots pass through it, as vanilla's do. Vanilla: mounting a gun (0x5A8AA0, 0x812540) adds the unit it
 * is mounted on to the gun's ignored units (0x756B80: WeaponData instance +0xE8, count +0xF8), ProjectileFire hands that
 * list to SpawnProjectile, and the projectile update (0x13AC1F0, test 0x13B11E0) flies a round on through each unit on
 * it and through whatever is attached to one: mounted guns, the seated crew. FireProjectile 0x13A8F50 passes no list,
 * so its last step (0x13A9700, no weapon effects) is made here with one. Included by actions.c before its projectile. */

/* SpawnProjectile's arguments, as FireProjectile fills them (kind 2) */
typedef struct OwnShot
{
    const float* position; /* +0x00 */
    const float* direction;
    uintptr_t row;         /* +0x10 the ProjectileSettings row */
    uint32_t weapon, owner; /* +0x18 */
    uint64_t creditor;     /* +0x20 a peer id */
    uint32_t kind, pad;    /* +0x28 */
} OwnShot;
typedef struct OwnShotExtra
{
    uint64_t zero0;
    uint32_t ignored, pad;    /* +0x08 how many units (4 at most) */
    const uint32_t* ignores;  /* +0x10 */
    uint8_t skip_owner, b19, own_blast, b1b; /* +0x18 */
    uint32_t pad1c;
    uint64_t zero20;
    uint32_t none;            /* +0x28 the game's "no entity" */
    float scales[3];          /* +0x2C */
    uint64_t zero38[4];
    uint64_t flag58;
} OwnShotExtra;
_Static_assert(offsetof(OwnShot, creditor) == 0x20 && offsetof(OwnShot, kind) == 0x28, "SpawnProjectile's descriptor");
_Static_assert(offsetof(OwnShotExtra, ignores) == 0x10 && offsetof(OwnShotExtra, none) == 0x28 &&
    offsetof(OwnShotExtra, zero38) == 0x38 && offsetof(OwnShotExtra, flag58) == 0x58, "SpawnProjectile's extra");
#define OWN_NO_ENTITY 0x3483C34u
#define OWN_NO_SLOT 0xFFFFFFFFu
static uint32_t g_ownShotSlot = OWN_NO_SLOT; /* the pool slot of the last round OwnShotFire fired */

/* The extra arguments of a round that passes through *unit; unit must outlive the call. */
static void OwnShotExtraFill(OwnShotExtra* extra, uint32_t none, const uint32_t* unit)
{
    memset(extra, 0, sizeof *extra);
    extra->ignored = 1;
    extra->ignores = unit;
    extra->skip_owner = extra->own_blast = 1;
    extra->none = none;
    for (int k = 0; k < 3; k++) extra->scales[k] = 1.0f;
}

/* Fires `shot` (its creditor is looked up here) through `unit`; 0 when the game's functions are not the reviewed ones
 * (logged). */
static int OwnShotFire(HfMod* mod, uintptr_t game, uintptr_t system, OwnShot* shot, uint32_t unit)
{
    const uintptr_t spawn = FnMappedFor(mod, SDK_FN_SpawnProjectile, "spawn_projectile"),
        creditor = FnMappedFor(mod, SDK_FN_CreditorOf, "spawn_projectile");
    if (!spawn || !creditor) return 0;
    OwnShotExtra extra;
    OwnShotExtraFill(&extra, EvpU32(game + OWN_NO_ENTITY, 0), &unit);
    shot->creditor = ((uint64_t (*)(void*, uint32_t))creditor)(NULL, shot->owner);
    g_ownShotSlot = ((uint32_t (*)(void*, OwnShot*, OwnShotExtra*))spawn)((void*)system, shot, &extra);
    return 1;
}

/* Fires `shot`, of ProjectileSettings row `type`, once the projectiles run: through `unit`, or plainly for unit 0. */
static int ActFire(HfMod* mod, uintptr_t game, uint32_t type, OwnShot* shot, uint32_t unit)
{
    uintptr_t system;
    uint8_t active = 0;
    uintptr_t fn = ActFunction(mod, game, &g_actProjectile, "spawn_projectile");
    if (!fn) return 0;
    if (!EvpPtr(game + 0x347CEA8u, &system) || SafeRead(system + 0x28, &active, 1) || active != 1) { ApiLog(mod, "spawn_projectile: projectiles are not running"); return 0; }
    if (unit) return OwnShotFire(mod, game, system, shot, unit) ? HF_ACT_REQUESTED : 0;
    ((void (*)(void*, uint32_t, const float*, const float*, uint32_t, uint32_t, uint64_t))fn)((void*)system, type, shot->position, shot->direction, shot->owner, 0, 0);
    return HF_ACT_REQUESTED;
}
