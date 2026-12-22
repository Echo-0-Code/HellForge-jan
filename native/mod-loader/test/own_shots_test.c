/* A vehicle's own shots (own_shots.c): SpawnProjectile's arguments byte for byte as FireProjectile's last step fills
 * them (0x13A9700), but for the one ignored unit. Included by stats_test.c. */
static void OwnShotsFixture(void)
{
    static const float at[3] = {1, 2, 3}, along[3] = {0, 1, 0};
    const uint32_t unit = 0x1234, one = 1, two = 2, none = 0xFFFFFFFFu, entity = 77;
    const float full = 1.0f;
    const uint64_t peer = 0x110000100000011ull;
    const uintptr_t row = 0x5000;
    const float *pAt = at, *pAlong = along;
    const uint32_t* pUnit = &unit;
    uint8_t shotWant[0x30] = {0}, extraWant[0x60] = {0};
    memcpy(shotWant, &pAt, 8); memcpy(shotWant + 8, &pAlong, 8); memcpy(shotWant + 0x10, &row, 8);
    memcpy(shotWant + 0x18, &entity, 4); memcpy(shotWant + 0x1C, &entity, 4);
    memcpy(shotWant + 0x20, &peer, 8); memcpy(shotWant + 0x28, &two, 4);
    memcpy(extraWant + 8, &one, 4); memcpy(extraWant + 0x10, &pUnit, 8);
    extraWant[0x18] = extraWant[0x1A] = 1;
    memcpy(extraWant + 0x28, &none, 4);
    for (int k = 0; k < 3; k++) memcpy(extraWant + 0x2C + 4 * k, &full, 4);
    const OwnShot shot = {at, along, row, entity, entity, peer, 2, 0};
    OwnShotExtra extra;
    memset(&extra, 0xCC, sizeof extra);
    OwnShotExtraFill(&extra, none, &unit);
    assert(sizeof shot == sizeof shotWant && !memcmp(&shot, shotWant, sizeof shotWant));
    assert(sizeof extra == sizeof extraWant && !memcmp(&extra, extraWant, sizeof extraWant));
}
