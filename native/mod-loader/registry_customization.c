/* A registered weapon's own customization record. Included by registry_load.c, after WeaponLoad. */

/* The mastery package the entity's customization record names, 0 for none. */
static uint32_t MasteryPackageOf(uint8_t* table, uint64_t entity)
{
    const uint32_t slots = SlotsOf(REG_CUSTOMIZATION);
    const uint8_t* row = FindRow(table, slots, 16, entity);
    uint32_t record, package = 0;
    if (row == NULL) return 0;
    memcpy(&record, row + 8, 4);
    memcpy(&package, table + (size_t)slots * 16 + (size_t)record * REG_CUSTOMIZATION_STRIDE + REG_MASTERY_PACKAGE_AT, 4);
    return package;
}

/* Its own customization record, a copy of its base's or its part's (HfWeapon.parts), naming its own mastery package; NULL
 * when it has none. The package comes from its base even then: the local backend derives the same id from the base. */
static uint8_t* OwnCustomization(uint8_t* state, const Weapon* w, uint64_t baseEntity)
{
    uint8_t* table = StatePointer(state, REG_TABLES + 8 * REG_CUSTOMIZATION);
    const uint64_t from = Donor(w, REG_CUSTOMIZATION, baseEntity);
    if (w->plain || table == NULL || FindRow(table, SlotsOf(REG_CUSTOMIZATION), 16, from) == NULL) return NULL;
    uint32_t package = MasteryPackageOf(table, baseEntity);
    if (package == 0) package = MasteryPackageOf(table, from);
    uint8_t* customization = OwnRecord(state, REG_CUSTOMIZATION, REG_CUSTOMIZATION_STRIDE, from, w->entity);
    if (customization != NULL && package != 0)
    {
        uint32_t own = Rehome(package, w->base, w->id);
        memcpy(customization + REG_MASTERY_PACKAGE_AT, &own, 4);
        ApiLog(w->mod, "%s: its own customization record (mastery package %u, the base's %u)", w->name, own, package);
    }
    else if (customization == NULL) ApiLog(w->mod, "%s: could not give it its own customization record; customizing it may crash", w->name);
    return customization;
}
