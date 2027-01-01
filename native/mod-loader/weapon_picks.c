/* Customization picks: SDK 25 weapon_pick/set_weapon_pick (a weapon's), SDK 58 item_pick/set_item_pick (also a pack's
 * or emplacement's card's paint, and an entry of its own). Included by attachments.c; its tick runs on attachments.c's game-thread update. game.dll 25480438: the
 * ItemCustomizationManager [game + 0x347CEF8] keeps at +0x178A4EC 512 entries of 0x94 bytes, {u32 item, u32 kind,
 * u32 template, u32 picks[3][10] by slot number, ...}. EquipCustomizationItem (0x1035370) is what the customize screen
 * calls: it stores the pick and, for kind 0 or 1, copies the weapon's picks into the loadout and sends it (0x1034180).
 * Calling it on the game thread keeps the game's own path; it does not check the game's state, so neither do we. Kind
 * as the entry builder (0x1034BD0) sets it: 0 primary, 1 secondary, 3 neither. An entry HellForge makes for an item the
 * game made none for is kind 3: kept, saved and shown (an Armory tile spawns with its paint, 0x878700), not sent.
 * SDK 125 item_pick_template/set_item_pick_template: also the two configs not shown. Layout and reasons: docs/internals-customization.md "Item picks". */

#define WP_MANAGER 0x347CEF8u
#define WP_STORE 0x178A4ECu
#define WP_ENTRIES 512u
#define WP_ENTRY 0x94u
#define WP_PICKS 0x0Cu
#define WP_TEMPLATES 3u
#define WP_SLOTS 10u
#define WP_EQUIP kSdkPins[SDK_PIN_WeaponEquip].rva
#define WP_TEMPLATE_SET kSdkPins[SDK_PIN_WeaponTemplate].rva
#define WP_QUEUE 16
#define WP_KIND_SECONDARY 1u /* kinds up to it are in the loadout; the game saves only their configs itself */
#define WP_KIND_OTHER 3u
#define WP_PAINT_SLOT 3u
#define WP_TYPE_SUPPORT 2u /* LoadoutEntryComponentData +4: 1 primary, 2 support, 3 secondary, 4 throwable */


typedef void (*WpEquipFn)(uint8_t* store, uint32_t weapon, uint32_t item, uint32_t slot, uint32_t pickTemplate, uint8_t refresh);
static WpEquipFn g_wpEquip; /* the game's, once its bytes are the reviewed ones (a fixture sets its own) */

/* Sets a config's ten picks and saves it, without showing it (the presets' own call). */
typedef void (*WpTemplateFn)(uint8_t* store, uint32_t weapon, uint32_t pickTemplate, const uint32_t picks[WP_SLOTS]);
static WpTemplateFn g_wpSetTemplate;

typedef struct WpRequest { HfMod* mod; uint32_t weapon, slot, item, create, config; } WpRequest; /* config: 1 to 3, 0 the one shown */
static WpRequest g_wpQueue[WP_QUEUE];
static int g_wpQueued;
static SRWLOCK g_wpLock = SRWLOCK_INIT;

/* The manager's entry of a weapon, or NULL (no manager yet, or the weapon has none). */
static uint8_t* WpEntry(uintptr_t game, uint32_t weapon)
{
    uint8_t* manager = NULL;
    if (game == 0 || weapon == 0 || SafeRead(game + WP_MANAGER, &manager, 8) || manager == NULL) return NULL;
    uint8_t* store = manager + WP_STORE;
    for (uint32_t i = 0; i < WP_ENTRIES; i++)
    {
        uint32_t id;
        if (SafeRead((uintptr_t)(store + (size_t)i * WP_ENTRY), &id, 4)) return NULL;
        if (id == weapon) return store + (size_t)i * WP_ENTRY;
    }
    return NULL;
}

/* The template the entry shows (CYCLE WEAPON CONFIG 1..3), 0 when it has none yet (the game's defaults: -1). */
static uint32_t WpTemplate(const uint8_t* entry)
{
    uint32_t t;
    memcpy(&t, entry + 8, 4);
    return t < WP_TEMPLATES ? t : 0;
}

/* SDK 125, item_pick_template: a config's pick (config 0 the one shown); slot 0 is which config is shown. */
static uint32_t ApiItemPickTemplate(HfMod* mod, uint32_t weapon, uint32_t config, uint32_t slot)
{
    (void)mod;
    const uint8_t* entry = g_wpEquip != NULL && slot < WP_SLOTS && config <= WP_TEMPLATES ? WpEntry(g_game, weapon) : NULL;
    if (entry == NULL) return 0;
    uint32_t item, shown;
    memcpy(&shown, entry + 8, 4);
    if (slot == 0) return shown < WP_TEMPLATES ? shown + 1 : 0;
    memcpy(&item, entry + WP_PICKS + 4u * (WP_SLOTS * (config ? config - 1 : WpTemplate(entry)) + slot), 4);
    return item;
}

static uint32_t ApiItemPick(HfMod* mod, uint32_t weapon, uint32_t slot) { return slot ? ApiItemPickTemplate(mod, weapon, 0, slot) : 0; }

/* The item's loadout record: 1 with its type and whether it is one of the game's own records, 0 when it has none. */
static int WpLoadout(uint32_t item, uint32_t* type, int* vanilla)
{
    uint32_t count = 0;
    uint8_t* loadout = LoadoutTable(EntityState(), &count);
    if (loadout == NULL || item == 0) return 0;
    const uint8_t* records = loadout + (size_t)SlotsOf(REG_LOADOUT) * 16;
    for (uint32_t r = 0; r < count; r++)
    {
        uint32_t id;
        memcpy(&id, records + (size_t)r * REG_LOADOUT_STRIDE, 4);
        if (id != item) continue;
        memcpy(type, records + (size_t)r * REG_LOADOUT_STRIDE + 4, 4);
        *vanilla = r < REG_LOADOUT_RECORDS;
        return 1;
    }
    return 0;
}

/* The weapon's customization record (component 271) in the table the game reads now, or NULL: the one its armory
 * entity's row names. */
static const uint8_t* WpRecord(uint32_t weapon)
{
    uint8_t* state = EntityState();
    uint32_t count = 0, slots = SlotsOf(REG_CUSTOMIZATION);
    uint8_t* loadout = LoadoutTable(state, &count);
    uint8_t* table = StatePointer(state, REG_TABLES + 8 * REG_CUSTOMIZATION);
    if (loadout == NULL || table == NULL || slots == 0) return NULL;
    const uint8_t* records = loadout + (size_t)SlotsOf(REG_LOADOUT) * 16;
    for (uint32_t r = 0; r < count; r++)
    {
        uint32_t id, record;
        memcpy(&id, records + (size_t)r * REG_LOADOUT_STRIDE, 4);
        if (id != weapon) continue;
        uint64_t entity = ArmoryEntity(loadout, r);
        const uint8_t* row = entity != 0 ? FindRow(table, slots, 16, entity) : NULL;
        if (row == NULL) return NULL;
        memcpy(&record, row + 8, 4);
        return table + (size_t)slots * 16 + (size_t)record * REG_CUSTOMIZATION_STRIDE;
    }
    return NULL;
}

/* Whether the game's catalogue has the item as a child of the weapon, WeaponChild(item, weapon): the customize screen
 * offers a weapon's vanilla items from those (0x1493770). */
static int WpCatalogued(uintptr_t game, uint32_t weapon, uint32_t item)
{
    uint8_t* manager = NULL;
    uint32_t count = 0, child = WeaponChild(item, weapon);
    if (SafeRead(game + WP_MANAGER, &manager, 8) || manager == NULL || SafeRead((uintptr_t)manager + g_catalogue.count, &count, 4)) return 0;
    for (uint32_t i = 0; i < count && i < g_catalogue.items; i++)
    {
        uint32_t mixId; /* an index entry: {record, mixId, itemId, ...} (ownership.c) */
        if (SafeRead((uintptr_t)manager + g_catalogue.index + (size_t)i * 24 + 4, &mixId, 4)) return 0;
        if (mixId == child) return 1;
    }
    return 0;
}

/* Whether a weapon's customize screen has cards for a slot: it names a package, and the slot is one the player may
 * change. NULL it has, else why not. */
static const char* WpSlotWhy(uint32_t weapon, uint32_t slot)
{
    uint32_t slots[10], package;
    const uint8_t* at = WpRecord(weapon);
    if (at == NULL || SafeRead((uintptr_t)at + REG_SLOTS_AT, slots, sizeof slots) || SafeRead((uintptr_t)at + REG_MASTERY_PACKAGE_AT, &package, 4))
        return "the game has no weapon with that id that can be customized";
    if (package == 0) return "it has no package, so its customize screen has no cards";
    for (int k = 0; k < 10; k++) if (slots[k] == slot) return NULL;
    return "the player may not change that slot on this weapon";
}

/* A vanilla item on a weapon; NULL fine, else why not. EquipCustomizationItem checks neither the weapon's slots nor
 * what it offers, and the pick is saved and sent to the other players, who would build a weapon with a part it has no
 * place for. So only the weapon's own default of the slot, or an item the catalogue has under the weapon in a slot
 * its record lets the player change. */
static const char* WpVanillaWhy(uintptr_t game, uint32_t weapon, uint32_t slot, uint32_t item)
{
    uint32_t record[(REG_SLOTS_AT + 40) / 4]; /* 10 default {slot, item} pairs, then the 10 slots the player may change */
    const uint8_t* at = WpRecord(weapon);
    if (at == NULL || SafeRead((uintptr_t)at, record, sizeof record)) return "the weapon has no customization record";
    int listed = 0;
    for (int k = 0; k < REG_DEFAULT_PAIRS; k++)
    {
        if (record[2 * k] == slot && record[2 * k + 1] == item) return NULL;
        listed |= record[REG_SLOTS_AT / 4 + k] == slot;
    }
    if (!listed) return "the player may not change that slot on this weapon";
    return WpCatalogued(game, weapon, item) ? NULL : "that item is not offered on this weapon";
}

/* A paint for an item with no customization record (a pack's or emplacement's card): one of the game's paints, or a
 * mod's weapon pattern, in the paint slot. NULL fine, else why not. */
static const char* WpPaintWhy(uintptr_t game, uint32_t slot, uint32_t item)
{
    if (slot != WP_PAINT_SLOT) return "an item with no customization record takes a paint only (slot 3)";
    for (int i = 0; i < g_attachmentCount; i++)
        if (g_attachments[i].id == item) return g_attachments[i].state != 1 ? "that pattern is not in the game" : g_attachments[i].slot == WP_PAINT_SLOT ? NULL : "that attachment is not a paint";
    const uint8_t* vanilla = AttVanillaItem(game, item);
    return vanilla == NULL ? "no customization item has that id" : AttSlot(vanilla) == WP_PAINT_SLOT ? NULL : "that item is not a paint";
}

/* The customization item `item` in slot `slot`, offered on `weapon`; NULL fine, else why not. */
static const char* WpItemWhy(uintptr_t game, uint32_t weapon, uint32_t slot, uint32_t item)
{
    for (int i = 0; i < g_attachmentCount; i++)
    {
        const Attachment* a = &g_attachments[i];
        if (a->id != item) continue;
        if (a->state != 1) return "that attachment is not in the game";
        if (a->slot != slot) return "that attachment is for another slot";
        for (uint32_t w = 0; w < a->weaponCount; w++) if (a->weapons[w] == weapon) return NULL;
        return "that attachment is not offered on this weapon";
    }
    const uint8_t* vanilla = AttVanillaItem(game, item);
    if (vanilla == NULL) return "no customization item has that id";
    return AttSlot(vanilla) == slot ? WpVanillaWhy(game, weapon, slot, item) : "that item is for another slot";
}

/* Why an item with no entry in the store gets none (NULL: it gets one, kind 3). A vanilla support weapon's hellpod gives
 * no pickup prompt once the weapon has an entry (seen in game), and an item with no loadout record is no item. */
static const char* WpNewEntryWhy(uint32_t weapon)
{
    uint32_t type = 0;
    int vanilla = 0;
    if (!WpLoadout(weapon, &type, &vanilla)) return "the game has no such item";
    return vanilla && type == WP_TYPE_SUPPORT ? "a vanilla support weapon takes no entry: its hellpod would give no pickup prompt" : NULL;
}

/* Why a pick is refused (NULL: it is fine; *create 1 when the item needs an entry of its own first). */
static const char* WpWhy(uintptr_t game, int general, uint32_t weapon, uint32_t slot, uint32_t item, uint32_t* create)
{
    const char* why = NULL;
    if (game == 0 || g_wpEquip == NULL) return "the game's customization manager is not the reviewed one, or not loaded yet";
    if (slot == 0 || slot >= WP_SLOTS) return "slots are 1 to 9";
    if (WpEntry(game, weapon) == NULL && !general) return "the game has no customization entry for this weapon";
    if (WpEntry(game, weapon) == NULL && (why = WpNewEntryWhy(weapon)) != NULL) return why;
    *create = WpEntry(game, weapon) == NULL;
    return general && WpRecord(weapon) == NULL ? WpPaintWhy(game, slot, item) : WpItemWhy(game, weapon, slot, item);
}

/* set_weapon_pick (general 0: a weapon with an entry) or set_item_pick (general 1). 0 queued, 1 refused. */
static int WpSet(const char* what, int general, WpRequest r)
{
    const char* why = WpWhy(g_game, general, r.weapon, r.slot, r.item, &r.create);
    if (why == NULL && r.config > WP_TEMPLATES) why = "configs are 1 to 3, 0 the one shown";
    if (why == NULL && r.config != 0 && g_wpSetTemplate == NULL) why = "the game's call that sets a config is not the reviewed one";
    if (why == NULL)
    {
        AcquireSRWLockExclusive(&g_wpLock);
        if (g_wpQueued < WP_QUEUE) g_wpQueue[g_wpQueued++] = r;
        else why = "too many picks wait for the game thread";
        ReleaseSRWLockExclusive(&g_wpLock);
    }
    if (why != NULL) { ApiLog(r.mod, "%s(%08x, slot %u, %08x): %s", what, r.weapon, r.slot, r.item, why); return 1; }
    return 0;
}

static int ApiSetWeaponPick(HfMod* mod, uint32_t weapon, uint32_t slot, uint32_t item) { return WpSet("set_weapon_pick", 0, (WpRequest){mod, weapon, slot, item, 0, 0}); }
static int ApiSetItemPick(HfMod* mod, uint32_t item, uint32_t slot, uint32_t pick) { return WpSet("set_item_pick", 1, (WpRequest){mod, item, slot, pick, 0, 0}); }
static int ApiSetItemPickTemplate(HfMod* mod, uint32_t item, uint32_t config, uint32_t slot, uint32_t pick)
{ return WpSet("set_item_pick_template", 1, (WpRequest){mod, item, slot, pick, 0, config}); }
static uint32_t ApiWeaponPick(HfMod* mod, uint32_t weapon, uint32_t slot) { return ApiItemPick(mod, weapon, slot); }

/* A new entry of kind 3 for an item in the first free place (id 0), or NULL when the store is full. Game thread. */
static uint8_t* WpNewEntry(uintptr_t game, uint32_t weapon)
{
    uint8_t* manager = NULL;
    if (SafeRead(game + WP_MANAGER, &manager, 8) || manager == NULL) return NULL;
    uint8_t* store = manager + WP_STORE;
    for (uint32_t i = 0; i < WP_ENTRIES; i++)
    {
        uint8_t* entry = store + (size_t)i * WP_ENTRY;
        uint32_t id, kind = WP_KIND_OTHER;
        if (SafeRead((uintptr_t)entry, &id, 4)) return NULL;
        if (id != 0) continue;
        memset(entry, 0, WP_ENTRY);
        memcpy(entry + 4, &kind, 4);
        memcpy(entry, &weapon, 4);
        return entry;
    }
    return NULL;
}

/* Whether EquipCustomizationItem's bytes are the reviewed ones (once; logged when not). */
static void WpProve(uintptr_t game)
{
    static int proven;
    if (proven || game == 0) return;
    proven = 1;
    if (g_wpSetTemplate == NULL && PinMapped(SDK_PIN_WeaponTemplate)) g_wpSetTemplate = (WpTemplateFn)(game + WP_TEMPLATE_SET);
    if (g_wpEquip == NULL && PinMapped(SDK_PIN_WeaponEquip)) g_wpEquip = (WpEquipFn)(game + WP_EQUIP);
    else if (g_wpEquip == NULL) Note("item picks: the game's EquipCustomizationItem is not the reviewed one; set_item_pick is off");
}

/* One pick into config t (0 to 2) of an entry. Into one not shown, EquipCustomizationItem with refresh would mark the pick
 * on the customize screen, which shows another config; the presets' call saves it and leaves the loadout alone. That call
 * is for kinds 0 and 1 only. */
static void WpApply(uint8_t* store, const uint8_t* entry, const WpRequest* r, uint32_t t)
{
    uint32_t picks[WP_SLOTS], kind, shown; /* shown: none of the three while the item has the game's defaults */
    memcpy(&kind, entry + 4, 4), memcpy(&shown, entry + 8, 4);
    const uint8_t isShown = r->config == 0 || t == shown;
    if (isShown || kind > WP_KIND_SECONDARY) { g_wpEquip(store, r->weapon, r->item, r->slot, t, isShown); return; }
    memcpy(picks, entry + WP_PICKS + 4u * WP_SLOTS * t, sizeof picks);
    if (picks[r->slot] == r->item) return;
    picks[r->slot] = r->item;
    g_wpSetTemplate(store, r->weapon, t, picks);
}

/* On the game thread: the waiting picks, through the game's own call. */
static void WeaponPicksTick(uintptr_t game)
{
    WpProve(game);
    WpRequest todo[WP_QUEUE];
    AcquireSRWLockExclusive(&g_wpLock);
    int n = g_wpQueued;
    memcpy(todo, g_wpQueue, sizeof todo);
    g_wpQueued = 0;
    ReleaseSRWLockExclusive(&g_wpLock);
    for (int i = 0; i < n; i++)
    {
        WpRequest* r = &todo[i];
        uint8_t* entry = WpEntry(game, r->weapon);
        if (entry == NULL && r->create) entry = WpNewEntry(game, r->weapon);
        if (entry == NULL || g_wpEquip == NULL)
        { ApiLog(r->mod, "item picks (%08x, slot %u, %08x): dropped, the item's entry is gone or the store is full", r->weapon, r->slot, r->item); continue; }
        uint32_t t = r->config ? r->config - 1 : WpTemplate(entry), shown;
        memcpy(&shown, entry + 8, 4);
        WpApply(*(uint8_t**)(game + WP_MANAGER) + WP_STORE, entry, r, t);
        ApiLog(r->mod, "item picks: item %08x slot %u loads %08x (template %u%s%s)", r->weapon, r->slot, r->item, t + 1,
            shown < WP_TEMPLATES ? "" : "; it showed the game's defaults", r->create ? "; a new entry" : "");
    }
}
