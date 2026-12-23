/* get_ping (pings.c): which entry of the game's marker ring is a Helldiver's newest ping. The ring is written here as
 * bytes at the game's offsets, as its marker_add and update leave it. Included by stats_test.c. */

#define PT_ME 0x401u
#define PT_FRIEND 0x402u
#define PT_NONE 0xF2D0EE24u
static uint8_t g_ptRing[0x10 + 128 * 0x58];

static void PtPut(size_t at, const void* value) { memcpy(g_ptRing + at, value, 4); }

static void PtSpan(uint32_t oldest, uint32_t end)
{
    memset(g_ptRing, 0, sizeof g_ptRing);
    g_ptRing[0] = 1;
    PtPut(8, &oldest);
    PtPut(0xC, &end);
}

/* An entry as marker_add writes it, `age` seconds later; its x is its index. */
static void PtAdd(uint32_t index, uint32_t type, uint32_t pinger, uint32_t unit, float age)
{
    const size_t at = 0x10 + index * 0x58;
    const uint32_t flags = 0x4300;
    const float life = type >= 5 && type <= 8 ? 9999.0f : 8.0f, x = (float)index;
    PtPut(at, &type); PtPut(at + 4, &x); PtPut(at + 0x10, &life); PtPut(at + 0x14, &age);
    PtPut(at + 0x18, &pinger); PtPut(at + 0x1C, &flags); PtPut(at + 0x20, &unit);
}

/* A squad member's first answer, `after` seconds ago: the age starts at -8 again and flag bit 9 goes. */
static void PtAnswer(uint32_t index, float after)
{
    const uint32_t flags = 0x4101;
    const float age = after - 8.0f;
    PtPut(0x10 + index * 0x58 + 0x14, &age);
    PtPut(0x10 + index * 0x58 + 0x1C, &flags);
}

static int PtNewest(uint32_t player)
{
    PgSystem s;
    assert(sizeof s == sizeof g_ptRing);
    memcpy(&s, g_ptRing, sizeof s);
    const PgEntry* e = PgNewest(&s, player);
    return e != NULL ? (int)(e - s.ring) : -1;
}

static void PingsRingFixture(void)
{
    PtSpan(3, 3);
    PtAdd(3, 0, PT_ME, PT_NONE, 1); /* what an empty ring still holds is no ping */
    assert(PtNewest(PT_ME) == -1);

    PtSpan(126, 3); /* round the ring's end */
    PtAdd(126, 0, PT_ME, PT_NONE, 7);
    PtAdd(127, 2, PT_ME, 0x501, 5);
    PtAdd(0, 0, PT_FRIEND, PT_NONE, 4);
    PtAdd(1, 17, PT_ME, PT_NONE, 3);
    PtAdd(2, 1, PT_FRIEND, 0x502, 1);
    PtAdd(3, 0, PT_ME, PT_NONE, 0); /* past the end */
    assert(PtNewest(PT_ME) == 1 && PtNewest(PT_FRIEND) == 2 && PtNewest(0x403) == -1);

    PtAdd(1, 17, PT_ME, PT_NONE, 8); /* over, or taken back: the one before it */
    assert(PtNewest(PT_ME) == 127);
    g_ptRing[0] = 0; /* no HUD, so nothing ages */
    assert(PtNewest(PT_ME) == -1);
    PtSpan(0, 128);
    assert(PtNewest(PT_ME) == -1);

    /* squad marks, items, beacons and callouts are not aimed at */
    static const uint32_t kNot[] = {9, 10, 11, 12, 13, 14, 15, 19, 20, 21, 22, 23, 24};
    PtSpan(0, 14);
    PtAdd(0, 0, PT_ME, PT_NONE, 5);
    for (uint32_t i = 0; i < 13; i++) PtAdd(i + 1, kNot[i], PT_ME, 0x501, 1);
    assert(PtNewest(PT_ME) == 0);
}

static void PingsOrderFixture(void)
{
    /* two in one update: the later entry */
    PtSpan(0, 2);
    PtAdd(0, 1, PT_ME, 0x501, 2);
    PtAdd(1, 1, PT_ME, 0x502, 2);
    assert(PtNewest(PT_ME) == 1);
    /* the first unit pinged again after its marker went: it keeps its place, its age starts again */
    PtAdd(0, 1, PT_ME, 0x501, 0.5f);
    assert(PtNewest(PT_ME) == 0);
    /* an answer to the older ping does not make it the newest, right away or later */
    PtAdd(1, 0, PT_ME, PT_NONE, 3);
    PtAnswer(0, 0.1f);
    assert(PtNewest(PT_ME) == 1);
    PtAnswer(0, 10);
    assert(PtNewest(PT_ME) == 1);
    /* the newest one answered: still the newest, unless the other is pinged again since */
    PtAdd(0, 1, PT_ME, 0x501, 6);
    PtAnswer(1, 2);
    assert(PtNewest(PT_ME) == 1);
    PtAdd(0, 1, PT_ME, 0x501, 1);
    assert(PtNewest(PT_ME) == 0);
}

static void PingsTellFixture(void)
{
    HfPing ping = {sizeof ping};
    PgSystem s;
    PtSpan(0, 3);
    PtAdd(1, 0, PT_ME, PT_NONE, 3);
    PtAdd(2, 6, PT_ME, 0x501, 20);
    memcpy(&s, g_ptRing, sizeof s);
    PgTell(&s.ring[1], 0, &ping);
    assert(ping.size == sizeof ping && ping.type == HF_PING_GROUND && !ping.entity && ping.position[0] == 1 && ping.age == 3 && ping.seconds_left == 5);
    PgTell(&s.ring[2], 0x501, &ping);
    assert(ping.type == 6 && ping.entity == 0x501 && ping.age == 20 && ping.seconds_left > 9000);
    PtAnswer(1, 2);
    memcpy(&s, g_ptRing, sizeof s);
    PgTell(&s.ring[1], 0, &ping);
    assert(ping.age == 2 && ping.seconds_left == 14);

    /* no game.dll: refused, and nothing written */
    HfMod mod = {0};
    ping = (HfPing){sizeof ping, 77};
    assert(ApiGetPing(&mod, PT_ME, &ping) == 1 && ping.type == 77);
    ping.size = 4;
    assert(ApiGetPing(&mod, PT_ME, &ping) == 1 && ApiGetPing(&mod, PT_ME, NULL) == 1 && ApiGetPing(&mod, 0, &ping) == 1);
}

static void PingsFixture(void)
{
    PingsRingFixture();
    PingsOrderFixture();
    PingsTellFixture();
}
