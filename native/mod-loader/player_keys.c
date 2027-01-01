/* SDK 126, key_held and screens_open: whether the player means a key for the game, or types it in its chat or moves about a menu. A mod
 * reading Windows itself sees every key, whoever it is for. */

#define PK_HUD 0x346D538u       /* game.dll: the HUD's object; the PlayerKeys pins show the cell and both bytes */
#define PK_HUD_CHAT 0x27E50u    /* 1 while the chat is typed in */
#define PK_HUD_MAP 0x46D8F2u    /* 1 while the map is open */
#define PK_WINDOW_CURSOR 0x88u  /* the engine's window: 1 while the mouse pointer shows, as in every menu */

static int PkInFront(void)
{
    DWORD process = 0;
    const HWND w = GetForegroundWindow();
    return w != NULL && GetWindowThreadProcessId(w, &process) && process == GetCurrentProcessId();
}

/* What is open over the game, as HF_OPEN_ bits. */
static uint32_t PkOpenIn(uintptr_t hud, uintptr_t window)
{
    uint8_t chat = 0, map = 0, pointer = 0;
    if (hud && SafeRead(hud + PK_HUD_CHAT, &chat, 1)) chat = 0;
    if (hud && SafeRead(hud + PK_HUD_MAP, &map, 1)) map = 0;
    if (window && SafeRead(window + PK_WINDOW_CURSOR, &pointer, 1)) pointer = 0;
    return (chat == 1 ? HF_OPEN_CHAT : 0) | (map == 1 ? HF_OPEN_MAP : 0) | (pointer == 1 ? HF_OPEN_MENU : 0) | (g_overlayModalOpen > 0 ? HF_OPEN_SCREEN : 0);
}

/* SDK 126, screens_open */
static uint32_t ApiScreensOpen(HfMod* mod)
{
    static int state;
    const uintptr_t game = ApiModuleBase("game.dll", NULL);
    uintptr_t hud = 0;
    if (game && state == 0)
    {
        state = PinSetReviewed(SDK_PINS_PlayerKeys, game) ? 1 : -1;
        if (state < 0) ApiLog(mod, "key_held, screens_open: the game's chat and map code is not the reviewed one, so they are taken as closed");
    }
    if (!game || state < 0) return PkOpenIn(0, 0);
    if (!EvpPtr(game + PK_HUD, &hud)) hud = 0;
    return PkOpenIn(hud, OverlayGameWindow((uintptr_t)GetModuleHandleW(NULL)));
}

/* 1 when a key that counts `when` does so with that open. */
static int PkCounts(uint32_t when, uint32_t open)
{
    if (when == HF_KEY_ANY) return 1;
    return !(open & (when == HF_KEY_MAP ? HF_OPEN_CHAT | HF_OPEN_SCREEN : ~0u));
}

static int ApiKeyHeld(HfMod* mod, uint32_t key, uint32_t when)
{
    if (key == 0 || key > 0xFE || when > HF_KEY_ANY) return 0;
    return (GetAsyncKeyState((int)key) & 0x8000) && PkInFront() && PkCounts(when, when == HF_KEY_ANY ? 0 : ApiScreensOpen(mod));
}
