/* game_map.c's one reader on a map built here: found, absent at an empty bucket, a value of 0xFFFFFFFF absent, a probe
 * past a collision, and the headers the game does not build. Included by stats_test.c. */

static void GameMapFixture(void)
{
    static uint32_t buckets[8 * 2];
    for (int i = 0; i < 8; i++) { buckets[2 * i] = 0xFFFFFFFFu; buckets[2 * i + 1] = 0; }
    /* multiplier 1, capacity 8: key 3 in slot 3, key 11 collides with it and lies in slot 4, key 5 holds no row */
    buckets[6] = 3; buckets[7] = 30;
    buckets[8] = 11; buckets[9] = 110;
    buckets[10] = 5; buckets[11] = 0xFFFFFFFFu;
    uint8_t header[20];
    uint64_t at = (uint64_t)(uintptr_t)buckets;
    uint32_t fields[3] = {8, 0xFFFFFFFFu, 1}, v = 0;
    memcpy(header, &at, 8); memcpy(header + 8, fields, 12);
    assert(GameMapFind((uintptr_t)header, 3, 8, 4, &v) && v == 30);
    assert(GameMapFind((uintptr_t)header, 11, 8, 4, &v) && v == 110);
    assert(!GameMapFind((uintptr_t)header, 5, 8, 4, &v));
    assert(!GameMapFind((uintptr_t)header, 2, 8, 4, &v));
    assert(EvpHash((uintptr_t)header, 3, 8, 4, &v) && v == 30 && AiMapFind((uintptr_t)header, 11) == 110);
    fields[0] = 6; /* not a power of 2 */
    memcpy(header + 8, fields, 4);
    assert(!GameMapFind((uintptr_t)header, 3, 8, 4, &v) && AiMapFind((uintptr_t)header, 3) == -1);
    assert(!GameMapFind(0, 3, 8, 4, &v));
}
