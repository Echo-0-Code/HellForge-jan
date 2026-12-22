/* The session's registered-items.json as a file (registered_items.c): written once the mods are set up, again until it is
 * in while a mod has it open, and again when a mod puts an older list back. Included by stats_test.c. */

/* The file's text into text (size bytes); 0 when there is no file. */
static int RiRead(const wchar_t* path, char* text, size_t size)
{
    FILE* file = _wfopen(path, L"rb");
    if (file == NULL) return 0;
    text[fread(text, 1, size - 1, file)] = 0;
    fclose(file);
    return 1;
}

static void RiWrite(const wchar_t* path, const char* text)
{
    FILE* file = _wfopen(path, L"wb");
    assert(file != NULL);
    fwrite(text, 1, strlen(text), file);
    fclose(file);
}

/* The watch loop's passes until the file is in: a scanner may refuse the first try. */
static void RiPasses(void)
{
    g_itemsCheck.next = 0; /* the first one looks */
    for (int i = 0; i < 100; i++)
    {
        ItemsFlush();
        if (!g_itemsDue) return;
        Sleep(ITEMS_RETRY_MS + 5);
    }
    assert(!"the file never went in");
}

/* The file's write time as the last look saw it: a write in the same tick of the clock. */
static void RiSameTick(const wchar_t* path)
{
    HANDLE file = CreateFileW(path, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    assert(file != INVALID_HANDLE_VALUE && SetFileTime(file, NULL, NULL, &g_itemsCheck.seen));
    CloseHandle(file);
}

/* A mod that reads the list, adds its own items and writes it back (Scope of Authority): what it adds to the last list
 * stays; an older list, or one of its own items alone, does not. */
static void RiOtherWriter(const wchar_t* path, const char* older)
{
    static char text[1 << 16], added[1 << 16];
    assert(RiRead(path, text, sizeof text));
    char* open = strchr(strstr(text, "\"items\""), '[') + 1;
    snprintf(added, sizeof added, "%.*s{\"mixId\":5,\"copyOf\":6}%s", (int)(open - text), text, open);
    const int last = g_itemsRevision;
    RiWrite(path, added);
    RiPasses();
    assert(g_itemsRevision == last && RiRead(path, text, sizeof text) && !strcmp(text, added));
    const char* lists[2] = {older, "{\"format\":1,\"items\":[{\"mixId\":5,\"copyOf\":6}]}\n"};
    for (int i = 0; i < 2; i++)
    {
        const int revision = g_itemsRevision;
        g_itemsCheck.next = 0;
        ItemsFlush(); /* a look that finds the file as it should be */
        RiWrite(path, lists[i]);
        RiSameTick(path);
        RiPasses();
        RegisteredItemsText(added, sizeof added);
        assert(g_itemsRevision > revision && RiRead(path, text, sizeof text) && !strcmp(text, added));
    }
}

static void RegisteredItemsFileFixture(void)
{
    static char text[1 << 16], expected[1 << 16], older[1 << 16];
    wchar_t savedLogs[MAX_PATH], path[MAX_PATH];
    wcscpy(savedLogs, g_logs);
    const int painted = g_paintCount, revision = g_itemsRevision, settingUp = g_modsSettingUp;
    const uint32_t paint = g_painted[0];
    GetTempPathW(MAX_PATH, g_logs);
    swprintf(g_logs + wcslen(g_logs), MAX_PATH - wcslen(g_logs), L"hellforge-items-%lu", GetCurrentProcessId());
    CreateDirectoryW(g_logs, NULL);
    swprintf(path, MAX_PATH, L"%ls\\registered-items.json", g_logs);
    DeleteFileW(path);
    g_itemsDue = 0;
    memset(&g_itemsRefused, 0, sizeof g_itemsRefused);
    memset(&g_itemsCheck, 0, sizeof g_itemsCheck);

    /* while the mods set up nothing is written; the set-up's end writes all of it */
    g_modsSettingUp = 1;
    WriteRegisteredItems();
    assert(g_itemsDue && !RiRead(path, text, sizeof text));
    g_modsSettingUp = 0;
    RiPasses();
    RegisteredItemsText(expected, sizeof expected);
    assert(RiRead(path, text, sizeof text) && !strcmp(text, expected));

    strcpy(older, expected);

    /* a mod has it open to write: the change waits, the file stays whole, and the next pass after it writes */
    HANDLE held = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(held != INVALID_HANDLE_VALUE);
    g_painted[0] = 0x7E57; g_paintCount = 1;
    WriteRegisteredItems();
    assert(g_itemsDue && g_itemsRefused.tries == 1 && g_itemsRefused.error != 0 && !g_itemsRefused.told);
    g_itemsRefused.next = GetTickCount64() + 60000;
    ItemsFlush(); /* too soon: no second try */
    assert(g_itemsDue && g_itemsRefused.tries == 1);
    g_itemsRefused.since -= ITEMS_TELL_MS; g_itemsRefused.next = 0;
    ItemsFlush();
    assert(g_itemsRefused.tries == 2 && g_itemsRefused.told);
    CloseHandle(held);
    g_itemsRefused.next = 0;
    RiPasses();
    RegisteredItemsText(expected, sizeof expected);
    assert(g_itemsRefused.tries == 0 && RiRead(path, text, sizeof text) && !strcmp(text, expected));
    assert(strstr(text, "\"paintItems\":[32343]") != NULL);

    RiOtherWriter(path, older);

    DeleteFileW(path);
    RemoveDirectoryW(g_logs);
    wcscpy(g_logs, savedLogs);
    g_painted[0] = paint; g_paintCount = painted; g_modsSettingUp = settingUp;
    g_itemsRevision = revision;
    printf("PASS registered items file: written once at the set-up's end, again after a mod let go of it, and over an older list\n");
}
