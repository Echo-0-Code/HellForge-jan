/* The session's registered-items.json as a file (registered_items.c): written once the mods are set up, and again until
 * it is in while another program holds it. Included by stats_test.c. */

/* The file's text into text (size bytes); 0 when there is no file. */
static int RiRead(const wchar_t* path, char* text, size_t size)
{
    FILE* file = _wfopen(path, L"rb");
    if (file == NULL) return 0;
    text[fread(text, 1, size - 1, file)] = 0;
    fclose(file);
    return 1;
}

static void RegisteredItemsFileFixture(void)
{
    static char text[1 << 16], expected[1 << 16];
    wchar_t savedLogs[MAX_PATH], path[MAX_PATH];
    wcscpy(savedLogs, g_logs);
    const int painted = g_paintCount, settingUp = g_modsSettingUp;
    const uint32_t paint = g_painted[0];
    GetTempPathW(MAX_PATH, g_logs);
    swprintf(g_logs + wcslen(g_logs), MAX_PATH - wcslen(g_logs), L"hellforge-items-%lu", GetCurrentProcessId());
    CreateDirectoryW(g_logs, NULL);
    swprintf(path, MAX_PATH, L"%ls\\registered-items.json", g_logs);
    DeleteFileW(path);
    g_itemsDue = 0;
    memset(&g_itemsRefused, 0, sizeof g_itemsRefused);

    /* while the mods set up nothing is written; the set-up's end writes all of it */
    g_modsSettingUp = 1;
    WriteRegisteredItems();
    assert(g_itemsDue && !RiRead(path, text, sizeof text));
    g_modsSettingUp = 0;
    ItemsFlush();
    RegisteredItemsText(expected, sizeof expected);
    assert(!g_itemsDue && RiRead(path, text, sizeof text) && !strcmp(text, expected));

    /* a reader that lets nobody write: the change waits, the file stays whole, and the next pass after it writes */
    HANDLE held = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(held != INVALID_HANDLE_VALUE);
    g_painted[0] = 0x7E57; g_paintCount = 1;
    WriteRegisteredItems();
    assert(g_itemsDue && g_itemsRefused.tries == 1 && g_itemsRefused.error == ERROR_SHARING_VIOLATION && !g_itemsRefused.told);
    ItemsFlush(); /* too soon: no second try */
    assert(g_itemsDue && g_itemsRefused.tries == 1);
    assert(RiRead(path, text, sizeof text) && !strcmp(text, expected));
    g_itemsRefused.since -= ITEMS_TELL_MS; g_itemsRefused.next = 0;
    ItemsFlush();
    assert(g_itemsRefused.tries == 2 && g_itemsRefused.told);
    CloseHandle(held);
    g_itemsRefused.next = 0;
    ItemsFlush();
    RegisteredItemsText(expected, sizeof expected);
    assert(!g_itemsDue && g_itemsRefused.tries == 0 && RiRead(path, text, sizeof text) && !strcmp(text, expected));
    assert(strstr(text, "\"paintItems\":[32343]") != NULL);

    DeleteFileW(path);
    RemoveDirectoryW(g_logs);
    wcscpy(g_logs, savedLogs);
    g_painted[0] = paint; g_paintCount = painted; g_modsSettingUp = settingUp;
    printf("PASS registered items file: written once at the set-up's end, and again after another program let go of it\n");
}
