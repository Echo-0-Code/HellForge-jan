/* A copy of the SH-51 Directional Shield's wall (registry_load.c): its ShieldHitFilter table (component 194) has two index
 * rows, one of them vanilla. The first copy takes the free row and its base's record; a second finds the table full and is
 * refused before anything is written. Without the table's slot count every copy was refused. Included by stats_test.c. */

static void ShieldFilterFixture(void)
{
    const uint64_t wall = 0xB56FA3F5510000ABull;
    const uint16_t components[1] = {194};
    uint8_t* state = (uint8_t*)calloc(1, REG_TABLES + 8 * (194 + 1));
    uint64_t table[6] = {0}; /* 2 index rows of 16 bytes, then the records */
    uint8_t* rows = (uint8_t*)table;
    assert(state != NULL && SlotsOf(194) == 2);
    memcpy(state + REG_TABLES + 8 * 194, &rows, 8);
    memcpy(rows + (wall % 2) * 16, &wall, 8); /* the vanilla row, on record 0 */
    WeaponLoad load = {0};
    load.state = state;
    Weapon first = {0}, second = {0};
    first.mod = second.mod = &g_mods[0];
    first.plain = second.plain = 1;
    first.entity = 0x1111ull;
    second.entity = 0x2222ull;
    strcpy(first.name, "test/wall");
    strcpy(second.name, "test/second_wall");

    assert(ComponentsUnderstood(state, &first, wall, components, 1));
    ShareComponentRows(&load, &first, wall, components, 1);
    uint8_t* row = FindRow(rows, 2, 16, first.entity);
    uint32_t record = 9;
    assert(row != NULL && row < rows + 32 && FindRow(rows, 2, 16, wall) != NULL);
    memcpy(&record, row + 8, 4);
    assert(record == 0 && table[4] == 0 && table[5] == 0); /* its base's record, and nothing past the index */
    assert(!ComponentsUnderstood(state, &second, wall, components, 1));
    free(state);
}
