/* The session's registered-items.json: every weapon, stratagem, difficulty, booster, attachment and pattern mods
 * registered, for the backend (RegisteredItems.cs). Included by registry.c.
 *
 * Mods register hundreds of things while they set up, so the file is written once at the set-up's end and at each change
 * after it. It is replaced whole: a program that reads it sees the old list or the new one, never a part. A mod may add
 * to the file itself: while it has it open the watch loop tries again, and when it puts back a list it read before the
 * last write (an older "revision", or none) the file is written again. */

#define ITEMS_RETRY_MS 20
#define ITEMS_TELL_MS 2000 /* refused this long: an error, and a try a second from then on */
#define ITEMS_CHECK_MS 100

static SRWLOCK g_itemsLock = SRWLOCK_INIT; /* one writer at a time: the game's threads and the loader's write */
static volatile LONG g_itemsDue;           /* something changed since the file was last written whole */
static struct { ULONGLONG since, next; DWORD error; int tries, told; } g_itemsRefused; /* under g_itemsLock */
static struct { ULONGLONG next; FILETIME seen; int restored; } g_itemsCheck;           /* under g_itemsLock */

static void ItemsPath(wchar_t* path, const wchar_t* suffix) { swprintf(path, MAX_PATH, L"%ls\\registered-items.json%ls", g_logs, suffix); }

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

/* 0 once the whole text is the file, else Windows' error. */
static DWORD ItemsPut(const char* text, int length)
{
    wchar_t path[MAX_PATH], fresh[MAX_PATH];
    ItemsPath(path, L"");
    ItemsPath(fresh, L".new");
    HANDLE file = CreateFileW(fresh, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return GetLastError();
    DWORD written = 0;
    const DWORD error = !WriteFile(file, text, (DWORD)length, &written, NULL) ? GetLastError() : written != (DWORD)length ? ERROR_HANDLE_DISK_FULL : 0;
    CloseHandle(file);
    if (error != 0) return error;
    return MoveFileExW(fresh, path, MOVEFILE_REPLACE_EXISTING) ? 0 : GetLastError();
}

/* Whether the file holds the last write's list, with what a mod added to it: its head has that write's revision. */
static int ItemsCurrent(const wchar_t* path)
{
    char head[64], want[64];
    DWORD got = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    if (!ReadFile(file, head, sizeof head - 1, &got, NULL)) got = 0;
    CloseHandle(file);
    head[got] = 0;
    snprintf(want, sizeof want, "{\"format\":1,\"revision\":%d,", g_itemsRevision);
    return !strncmp(head, want, strlen(want));
}

/* Whether a write time is over a second old. Two writes in one tick of the system clock (up to 16 ms) have the same
 * time, so an unchanged time says nothing before that. */
static int ItemsSettled(const FILETIME* time)
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    const ULONGLONG n = (ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime, t = (ULONGLONG)time->dwHighDateTime << 32 | time->dwLowDateTime;
    return n > t && n - t > 10000000ull;
}

/* A file someone wrote since the last look: due again when an older list is back. Under g_itemsLock. */
static void ItemsLook(void)
{
    const ULONGLONG now = GetTickCount64();
    if (g_itemsRevision == 0 || g_itemsDue || now < g_itemsCheck.next) return;
    g_itemsCheck.next = now + ITEMS_CHECK_MS;
    wchar_t path[MAX_PATH];
    ItemsPath(path, L"");
    WIN32_FILE_ATTRIBUTE_DATA is = {0};
    if (GetFileAttributesExW(path, GetFileExInfoStandard, &is) && CompareFileTime(&is.ftLastWriteTime, &g_itemsCheck.seen) == 0 &&
        ItemsSettled(&is.ftLastWriteTime)) return;
    g_itemsCheck.seen = is.ftLastWriteTime;
    if (ItemsCurrent(path)) return;
    InterlockedExchange(&g_itemsDue, 1);
    if (g_itemsCheck.restored++ < 8) Note("registered-items.json: another program put an older list back; written again");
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
    if (g_modsSettingUp || g_logs[0] == 0) return;
    AcquireSRWLockExclusive(&g_itemsLock);
    ItemsLook();
    if (GetTickCount64() >= g_itemsRefused.next && InterlockedExchange(&g_itemsDue, 0))
    {
        int length = 0;
        g_itemsRevision++;
        memset(&g_itemsCheck.seen, 0, sizeof g_itemsCheck.seen); /* looked at once more, whoever wrote it last */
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
