/* <session>/entities.tsv: every entity of the game's entity map with its short id and component list, so mod authors
 * (and offline research) can pick a base by what it has, such as Health and Deposit without VehicleMotion. The data
 * file on disk is packed; only the loaded map says this. Component indices are named where the plan names them.
 * Included by registry_load.c before WriteArsenal. */

static void EntityListLine(HANDLE file, const uint8_t* row)
{
    uint64_t entity, count;
    uintptr_t list;
    uint32_t shortId;
    memcpy(&entity, row, 8); memcpy(&list, row + 8, 8); memcpy(&count, row + 16, 8); memcpy(&shortId, row + 24, 4);
    char line[4096];
    int n = snprintf(line, sizeof line, "%016llx\t%d\t", (unsigned long long)entity, shortId == REG_NO_SHORT_ID ? -1 : (int)shortId);
    for (uint64_t k = 0; k < count && n > 0 && n < (int)sizeof line - 8; k++)
    {
        uint16_t c = 0;
        if (SafeRead(list + k * 2, &c, 2)) break;
        n += snprintf(line + n, sizeof line - (size_t)n, k ? ",%u" : "%u", c);
    }
    if (n <= 0 || n >= (int)sizeof line - 1) return;
    line[n++] = '\n';
    DWORD written;
    WriteFile(file, line, (DWORD)n, &written, NULL);
}

static void WriteEntityList(void)
{
    uint8_t* map = StatePointer(EntityState(), REG_MAP);
    if (g_logs[0] == 0 || map == NULL) return;
    HANDLE file = CreateSessionFile(L"entities.tsv");
    if (file == INVALID_HANDLE_VALUE) return;
    char line[160];
    DWORD written;
    for (int i = 0; i < g_componentCount; i++)
    {
        const int n = snprintf(line, sizeof line, "#component\t%u\t%s\n", g_components[i].index, g_components[i].name);
        if (n > 0 && n < (int)sizeof line) WriteFile(file, line, (DWORD)n, &written, NULL);
    }
    const int n = snprintf(line, sizeof line, "#entity\tshort_id\tcomponents\n");
    WriteFile(file, line, (DWORD)n, &written, NULL);
    for (uint32_t r = 0; r < REG_MAP_SLOTS; r++)
        if (*(const uint64_t*)(map + (size_t)r * 32) != 0) EntityListLine(file, map + (size_t)r * 32);
    CloseHandle(file);
}
