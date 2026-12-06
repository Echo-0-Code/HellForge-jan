/* SDK 79 shield_set (docs/modding/world.md "Shields on and off"): what the SH-51's controller does for a player's wall
 * (0x6581A0): ShieldSet 0x653CB0(manager, entity, 3 on / 1 off), bit 1 the state kept at the shield row's +0x65. The
 * vanilla controller serves only a player's backpack, so a mod's wall needs this. The entity must have a Shield row:
 * the call indexes it unchecked. Included by world_calls.c after entity_spawn.c (ActFunction, WcGameThread). */

#define SS_MANAGER 0x3326630u /* game.dll: the Shield manager; its entity map at +0x30 */

static ActNative g_ssSet = {0x653CB0u, "48894c24085355565741544155415641574883ec7833ff458bf83b1550ffe202488be9744f448b49", 0};

static int ApiShieldSet(HfMod* mod, uint32_t entity, uint32_t on)
{
    if (!WcGameThread(mod, "shield_set")) return 1;
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t manager;
    uint32_t row;
    if (!game || !EvpPtr(game + SS_MANAGER, &manager) || !EvpHash(manager + 0x30, entity, 8, 4, &row))
    { ApiLog(mod, "shield_set(%u): refused: no such entity with a shield here", entity); return 1; }
    const uintptr_t fn = ActFunction(mod, game, &g_ssSet, "shield_set");
    if (!fn) return 1;
    ((void (*)(void*, uint32_t, uint32_t))fn)((void*)manager, entity, on ? 3u : 1u);
    ApiLog(mod, "shield_set(%u): %s", entity, on ? "on" : "off");
    return 0;
}
