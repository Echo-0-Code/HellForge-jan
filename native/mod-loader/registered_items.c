/* The session's registered-items.json: every weapon, stratagem, difficulty, booster, attachment and pattern mods
 * registered, for the backend (RegisteredItems.cs). Included by registry.c.
 *
 * Mods register hundreds of things while they set up, so the file is written once at the set-up's end and at each change
 * after it. Another program may hold it for a moment (a virus scanner or an indexer reads what was just written): the
 * watch loop then tries again until it is in, with what is registered by then. */

#define ITEMS_RETRY_MS 20
#define ITEMS_TELL_MS 2000 /* refused this long: an error, and a try a second from then on */

static SRWLOCK g_itemsLock = SRWLOCK_INIT; /* one writer at a time: the game's threads and the loader's write */
static volatile LONG g_itemsDue;           /* something changed since the file was last written whole */
static struct { ULONGLONG since, next; DWORD error; int tries, told; } g_itemsRefused; /* under g_itemsLock */

/* The text in a buffer that holds all of it (the caller frees it) and its length; NULL when it can never be. A fixed
 * buffer would stop, unsaid, partway through the items. */
static char* ItemsText(int* length)
{
    for (int size = 16384; size <= (1 << 24); size *= 2)
    {
        char* text = (char*)malloc((size_t)size);
        if (text == NULL) { Note("ERROR: registered-items.json not written: out of memory (%d bytes); the backend does not know the mods' items", size); return NULL; }
        *length = RegisteredItemsText(text, size);
        if (*length < size - REG_ITEM_ROOM) return text;
        free(text);
    }
    Note("ERROR: registered-items.json not written: its text is over 16 MiB; the backend does not know the mods' items");
    return NULL;
}

/* 0 once the whole text is in the file, else Windows' error. Nobody shares it meanwhile: the backend would read a part. */
static DWORD ItemsPut(const char* text, int length)
{
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%ls\\registered-items.json", g_logs);
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return GetLastError();
    DWORD written = 0;
    const DWORD error = !WriteFile(file, text, (DWORD)length, &written, NULL) ? GetLastError() : written != (DWORD)length ? ERROR_HANDLE_DISK_FULL : 0;
    CloseHandle(file);
    return error;
}

/* How the write went: a refusal is due again soon, and told once it lasts; the end of one is told too. */
static void ItemsOutcome(DWORD error)
{
    const ULONGLONG now = GetTickCount64();
    if (error == 0)
    {
        if (g_itemsRefused.tries > 0)
            Note("registered-items.json: written after %llu ms and %d refused tries (error %lu)", now - g_itemsRefused.since, g_itemsRefused.tries, g_itemsRefused.error);
        memset(&g_itemsRefused, 0, sizeof g_itemsRefused);
        return;
    }
    InterlockedExchange(&g_itemsDue, 1);
    if (g_itemsRefused.tries++ == 0) g_itemsRefused.since = now;
    g_itemsRefused.error = error;
    const int lasting = now - g_itemsRefused.since >= ITEMS_TELL_MS;
    g_itemsRefused.next = now + (lasting ? 1000 : ITEMS_RETRY_MS);
    if (!lasting || g_itemsRefused.told) return;
    g_itemsRefused.told = 1;
    Note("ERROR: registered-items.json could not be written (error %lu, still trying); the backend does not know the mods' items", error);
}

/* The watch loop, each pass: the file written when something is due and no refusal asks to wait. */
static void ItemsFlush(void)
{
    if (!g_itemsDue || g_modsSettingUp || g_logs[0] == 0) return;
    AcquireSRWLockExclusive(&g_itemsLock);
    if (GetTickCount64() >= g_itemsRefused.next && InterlockedExchange(&g_itemsDue, 0))
    {
        int length = 0;
        char* text = ItemsText(&length);
        if (text != NULL) ItemsOutcome(ItemsPut(text, length));
        free(text);
    }
    ReleaseSRWLockExclusive(&g_itemsLock);
}

/* What is registered changed: the file is written now, or at the set-up's end while the mods set up. */
static void WriteRegisteredItems(void)
{
    InterlockedExchange(&g_itemsDue, 1);
    ItemsFlush();
}
