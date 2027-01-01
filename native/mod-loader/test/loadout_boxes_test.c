/* Closing the Armory (loadout_boxes.c LbCloseDetour) with the game's image list and calls stood in for: our box's image
 * has left the list before the game takes the boxes off their Gui. Included by stats_test.c. */

enum { LBT_SIZE = 0x3480000, LBT_OTHERS = 3 };
static uint8_t g_lbtRenderer[0x2B80 + 0x100];
static int g_lbtClosed, g_lbtFreed;

static uint32_t* LbtCount(void) { return (uint32_t*)(g_lbtRenderer + 0x2B80); }
static uintptr_t* LbtList(void) { return (uintptr_t*)(g_lbtRenderer + 0x2B88); }
static int LbtListed(uintptr_t image)
{
    for (uint32_t i = 0; i < *LbtCount(); i++)
        if (LbtList()[i] == image) return 1;
    return 0;
}

/* game.dll+0x1943710: the transform's image out of the list, the last entry in its place */
static void LbtLetGo(uintptr_t transform)
{
    for (uint32_t i = 0; i < *LbtCount(); i++)
        if (LbtList()[i] == transform + 0x110u) { LbtList()[i] = LbtList()[--*LbtCount()]; return; }
}
static void LbtFreeSlot(uintptr_t renderer, uint32_t slot) { assert(renderer == (uintptr_t)g_lbtRenderer && slot == 1); g_lbtFreed++; }
static void LbtClose(uintptr_t o) { (void)o; g_lbtClosed += 1 + LbtListed(LbBoxAt(0) + LB_BOX_IMAGE) * 100; }

static void LbtJump(uint8_t* game, uint32_t rva, void* to)
{
    static const uint8_t jump[6] = {0xFF, 0x25};
    memcpy(game + rva, jump, 6);
    memcpy(game + rva + 6, &to, 8);
}

static void LbtOpen(uintptr_t o)
{
    for (uint32_t i = 0; i < LBT_OTHERS; i++) LbtList()[i] = LbGameBox(o, i) + LB_BOX_IMAGE;
    LbtList()[LBT_OTHERS] = LbBoxAt(0) + LB_BOX_IMAGE;
    *LbtCount() = LBT_OTHERS + 1;
    g_lbO = o, g_lbShown = 1, g_lbSlots[0] = 1, g_lbtClosed = g_lbtFreed = 0;
}

/* Six boxes of ours beside the game's three: left and right through all, up and down by rows. */
static void LbtMoves(void)
{
    g_lbCount = HF_LOADOUT_EXTRA;
    const uint32_t columns = LbColumns(), last = 2 + g_lbCount;
    assert(LbMove(0, 3) == 0 && LbMove(last, 4) == last && LbMove(2, 4) == 3 && LbMove(3, 3) == 2);
    for (uint32_t i = 0; i <= last; i++)
    {
        const uint32_t down = LbMove(i, 2), up = LbMove(i, 1);
        assert(down <= last && (down == i) == (i / columns == last / columns) && (up == i) == (i < columns));
        if (i + columns <= last) assert(down == i + columns && LbMove(down, 1) == i);
    }
    g_lbCount = 1;
    assert(LbMove(2, 4) == 3 || LbMove(1, 2) == 3); /* the one box can be reached */
}

/* Two rows of ours take two preview slots, but never the last one free. */
static void LbtSlots(uint8_t* renderer)
{
    for (uint32_t i = 0; i < LB_SLOTS; i++) *(uint32_t*)(renderer + 0x728u + i * 0x718u) = i < LB_SLOTS - 2;
    assert(LbSlotsFree((uintptr_t)renderer) == 2);
    assert(LbTakeSlot((uintptr_t)renderer) == LB_SLOTS - 2 && LbSlotsFree((uintptr_t)renderer) == 1);
    assert(LbTakeSlot((uintptr_t)renderer) == LB_SLOTS - 1 && LbTakeSlot((uintptr_t)renderer) == LB_NONE);
}

static void LoadoutBoxesCloseFixture(void)
{
    uint8_t* game = VirtualAlloc(NULL, LBT_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    assert(game);
    LbtJump(game, 0x1943710u, (void*)LbtLetGo);
    LbtJump(game, 0x13918E0u, (void*)LbtFreeSlot);
    *(void**)(game + LB_RENDERER) = g_lbtRenderer;
    const uintptr_t gameWas = g_game, o = 0x10000;
    const uint32_t countWas = g_lbCount;
    g_game = (uintptr_t)game, g_lbCount = 1, g_lbClose = LbtClose;

    LbtMoves();
    uint8_t* renderer = calloc(1, 0x10000);
    assert(renderer);
    LbtSlots(renderer);
    free(renderer);

    LbtOpen(o);
    LbCloseDetour(o);
    assert(g_lbtClosed == 1 && g_lbtFreed == 1 && *LbtCount() == LBT_OTHERS && !g_lbShown && g_lbSlots[0] == LB_NONE);
    LbCloseDetour(o); /* nothing left to let go of */
    assert(g_lbtClosed == 2 && g_lbtFreed == 1 && *LbtCount() == LBT_OTHERS);

    LbtOpen(o);
    LbCloseDetour(o + 0x1000); /* an overview without our boxes */
    assert(g_lbtClosed == 101 && g_lbtFreed == 0 && *LbtCount() == LBT_OTHERS + 1);

    g_game = gameWas, g_lbCount = countWas, g_lbClose = NULL;
    g_lbO = 0, g_lbShown = 0, g_lbParked = 0, g_lbSlots[0] = LB_NONE;
    VirtualFree(game, 0, MEM_RELEASE);
    puts("PASS loadout boxes: our image leaves the game's list when the Armory closes");
}
