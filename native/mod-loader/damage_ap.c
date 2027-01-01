/* SDK 76, damage_penetration: the armour penetration of the hit an HF_ON_DAMAGE or HF_ON_DAMAGE_PRE callback is told
 * about. The DamageEvent the drain hands on has no penetration; the hit event ProduceDamage (0x129DD30) turns into it
 * does (hit +0x9C, the DamageInfo row's direct-angle value), and ProduceDamage stores its key at DamageEvent +0x20.
 * So the hits made on this machine are remembered by key and target until the drain reaches them.
 * The DamageEvent's amount is what the armour it hit let through, 0 when the round can't penetrate it
 * (damage_values_kind0 0x129C9F0). A damage zone with an armour class of its own (HfDamageZoneDef.armor) works a
 * round's amount out again from the hit: damage +0x98 x speed factor +0x94 x the armour's share. */

#define DAP_HITS 512
#define DAP_KEEP_MS 3000u /* a hit is drained within a few updates: an older one has its key and target by chance */
typedef void (*DapProduceFn)(uint64_t unused, float* values, uint8_t* hit, uint32_t key);
typedef struct DapHit { uint32_t key, target, penetration, used; float raw, share; int bullet; ULONGLONG at; } DapHit; /* raw: before armour; share: what the armour it hit let through */

static DapHit g_dapHits[DAP_HITS]; /* the game thread: hits are made and drained there */
static uint32_t g_dapNext;
static DapProduceFn g_dapProduce;
static int g_dapHooked;            /* 0 not yet, 1 hooked, -1 refused */

static void DapProduceDetour(uint64_t unused, float* values, uint8_t* hit, uint32_t key)
{
    if (hit != NULL)
    {
        DapHit* h = &g_dapHits[g_dapNext++ % DAP_HITS];
        h->key = key; h->used = 1; h->at = GetTickCount64();
        memcpy(&h->target, hit + 0x20, 4);
        uint32_t kind; float speed, damage, ap; /* four floats, the penetration too */
        memcpy(&kind, hit, 4); memcpy(&speed, hit + 0x94, 4); memcpy(&damage, hit + 0x98, 4); memcpy(&ap, hit + 0x9C, 4);
        h->penetration = ap > 0 && ap < 1000 ? (uint32_t)lroundf(ap) : 0;
        h->bullet = kind <= 1;
        h->raw = damage * speed;
        h->share = values ? values[1] : 0;
    }
    g_dapProduce(unused, values, hit, key);
}

/* Called from the drain (event_sources.c) as a mod first listens for damage, so hits made from then on are known. After
 * the mods' hooks: a hit is kept under the key and target the game gets, or the drain would not find it. */
static void DapStart(void)
{
    if (g_dapHooked == 0) g_dapHooked = ApiHookFunction(&g_wcMod, "ProduceDamage", (void*)DapProduceDetour, (void**)&g_dapProduce, HOOK_AFTER_MODS) ? -1 : 1;
}

/* The remembered hit a DamageEvent came from, the newest first, or NULL: made on another machine or before DapStart. */
static const DapHit* DapHitOf(const uint8_t* event)
{
    uint32_t key, target;
    memcpy(&target, event, 4);
    memcpy(&key, event + 0x20, 4);
    for (uint32_t i = 0; i < DAP_HITS; i++)
    {
        const DapHit* h = &g_dapHits[(g_dapNext - 1 - i) % DAP_HITS];
        if (h->used && h->key == key && h->target == target) return GetTickCount64() - h->at < DAP_KEEP_MS ? h : NULL;
    }
    return NULL;
}

static uint32_t ApiDamagePenetration(HfMod* mod)
{
    const uint8_t* event = g_dapEvent;
    (void)mod;
    if (event == NULL || GetCurrentThreadId() != g_gameThread) return HF_PENETRATION_UNKNOWN;
    const DapHit* h = DapHitOf(event);
    return h ? h->penetration : HF_PENETRATION_UNKNOWN;
}

/* SDK 124, damage_hit: 1 with the hit filled in, 0 as damage_penetration answers unknown. */
static int ApiDamageHit(HfMod* mod, HfHitInfo* info)
{
    const uint8_t* event = g_dapEvent;
    if (info == NULL || info->size < sizeof *info) { ApiLog(mod, "damage_hit: refused: no HfHitInfo, or its size is not set"); return 0; }
    const DapHit* h = event != NULL && GetCurrentThreadId() == g_gameThread ? DapHitOf(event) : NULL;
    if (h == NULL) return 0;
    *info = (HfHitInfo){sizeof *info, h->penetration, h->raw, h->share, h->bullet ? 1u : 0u};
    return 1;
}

/* What a round's hit deals to armour of class `armor`, by the game's own rule: all of it above the class, 0.65 at it,
 * nothing below. Any other hit, or one not remembered, deals the event's own amount. */
static int32_t DapAgainst(const uint8_t* event, uint32_t armor)
{
    int32_t amount;
    memcpy(&amount, event + 0x2C, 4);
    const DapHit* h = DapHitOf(event);
    if (h == NULL || !h->bullet || amount < 0) return amount;
    const float share = h->penetration > armor ? 1.0f : h->penetration == armor ? 0.65f : 0.0f;
    /* through armour, the amount also has the game's other factors: only the armour's share changes */
    return (int32_t)floorf(amount > 0 && h->share > 0 ? (float)amount * share / h->share : h->raw * share);
}
