/* SDK 76, damage_penetration: the armour penetration of the hit an HF_ON_DAMAGE or HF_ON_DAMAGE_PRE callback is told
 * about. The DamageEvent the drain hands on has no penetration; the hit event ProduceDamage (0x129DD30) turns into it
 * does (hit +0x9C, the DamageInfo row's direct-angle value), and ProduceDamage stores its key at DamageEvent +0x20.
 * So the hits made on this machine are remembered by key and target until the drain reaches them. */

#define DAP_HITS 512
typedef void (*DapProduceFn)(uint64_t unused, float* values, uint8_t* hit, uint32_t key);
typedef struct DapHit { uint32_t key, target, penetration, used; } DapHit;

static DapHit g_dapHits[DAP_HITS]; /* the game thread: hits are made and drained there */
static uint32_t g_dapNext;
static DapProduceFn g_dapProduce;
static int g_dapHooked;            /* 0 not yet, 1 hooked, -1 refused */

static void DapProduceDetour(uint64_t unused, float* values, uint8_t* hit, uint32_t key)
{
    if (hit != NULL)
    {
        DapHit* h = &g_dapHits[g_dapNext++ % DAP_HITS];
        h->key = key; h->used = 1;
        memcpy(&h->target, hit + 0x20, 4);
        memcpy(&h->penetration, hit + 0x9C, 4);
    }
    g_dapProduce(unused, values, hit, key);
}

/* Called from the drain (event_sources.c) as a mod first listens for damage, so hits made from then on are known. After
 * the mods' hooks: a hit is kept under the key and target the game gets, or the drain would not find it. */
static void DapStart(void)
{
    if (g_dapHooked == 0) g_dapHooked = ApiHookFunction(&g_wcMod, "ProduceDamage", (void*)DapProduceDetour, (void**)&g_dapProduce, HOOK_AFTER_MODS) ? -1 : 1;
}

static uint32_t ApiDamagePenetration(HfMod* mod)
{
    const uint8_t* event = g_dapEvent;
    uint32_t key, target;
    if (event == NULL || GetCurrentThreadId() != g_gameThread) return HF_PENETRATION_UNKNOWN;
    memcpy(&target, event, 4);
    memcpy(&key, event + 0x20, 4);
    for (uint32_t i = 0; i < DAP_HITS; i++)
    {
        const DapHit* h = &g_dapHits[(g_dapNext - 1 - i) % DAP_HITS];
        if (h->used && h->key == key && h->target == target) return h->penetration;
    }
    return HF_PENETRATION_UNKNOWN;
}
