/* Content a mod adds, as rows of a kind (content_rows.h). Included by hellforge_modloader.c before the kinds. */

static const char* ContentName(HfMod* mod, const char* given, char* identity, size_t size)
{
    return given != NULL && given[0] ? Identity(mod, given, identity, size) : "(unnamed)";
}

static int ContentLive(const HfMod* mod) { return g_liveSetup != NULL && g_liveSetup == mod; }
static uint8_t* ContentPlace(const ContentKind* k, uint32_t place) { return (uint8_t*)k->rows + place * k->stride; }
static const char* ContentNameAt(const ContentKind* k, uint32_t place) { return (const char*)ContentPlace(k, place) + k->nameAt; }

static int ContentClosed(const ContentKind* k, HfMod* mod, const char* name)
{
    char call[300];
    if (ContentLive(mod) && k->kind < LC_KINDS) return 0; /* LiveEntry numbers it, or refuses the change */
    snprintf(call, sizeof call, name != NULL ? "%s(%s)" : "%s", k->call, name);
    if ((k->state != NULL && *k->state != 0) || g_fired[k->closes]) { ApiLog(mod, "%s: too late; call it from hellforge_mod_init", call); return 1; }
    if (*k->count >= k->max) { ApiLog(mod, "%s: mods added %u %s already", call, k->max, k->many); return 1; }
    return 0;
}

/* Names are compared as far as a row keeps them, so one too long for it cannot be added twice. */
static int ContentSameName(const ContentKind* k, uint32_t place, const char* name)
{
    return k->nameSize != 0 && !strncmp(ContentNameAt(k, place), name, k->nameSize - 1);
}

static int ContentTaken(const ContentKind* k, HfMod* mod, const char* name, uint32_t id)
{
    for (uint32_t i = 0; i < *k->count; i++)
    {
        const uint8_t* row = ContentPlace(k, i);
        if (LiveGone(k->kind, i) || (!ContentSameName(k, i, name) && (k->idAt == 0 || *(const uint32_t*)(row + k->idAt) != id))) continue;
        ApiLog(mod, "%s(%s): already added by %s", k->call, name, (*(HfMod* const*)row)->id);
        return 1;
    }
    return 0;
}

static void* ContentNew(const ContentKind* k, HfMod* mod, const char* name, uint32_t* place)
{
    *place = *k->count;
    uint8_t* row = ContentLive(mod) && k->kind < LC_KINDS ? (uint8_t*)LiveEntry(k->kind, mod, name, place) : ContentPlace(k, *place);
    if (row == NULL) return NULL;
    memset(row, 0, k->stride);
    *(HfMod**)row = mod;
    if (k->nameSize != 0) snprintf((char*)row + k->nameAt, k->nameSize, "%s", name);
    return row;
}

static void ContentAdded(const ContentKind* k, uint32_t place)
{
    MemoryBarrier(); /* the row is whole before the count shows it */
    if (place == *k->count) ++*k->count;
}

static uint64_t ContentNamed(const ContentKind* k, const char* name)
{
    for (uint32_t i = 0; i < *k->count; i++)
        if (!LiveTomb(k->kind, i) && ContentSameName(k, i, name)) return k->first + i;
    return 0;
}

static uintptr_t ContentRow(const ContentKind* k, uint32_t number)
{
    const uint32_t place = number - k->first;
    if (*k->state != 1 || number < k->first || place >= *k->count || LiveTomb(k->kind, place)) return 0;
    return *(const uintptr_t*)(ContentPlace(k, place) + k->rowAt);
}

static void* ContentNth(const ContentKind* k, uint32_t* index)
{
    for (uint32_t i = 0; i < *k->count; i++)
    {
        /* numbered, but the game has no room for it (explosions past the network field) */
        const int refused = k->rowAt != 0 && *k->state == 1 && *(const uintptr_t*)(ContentPlace(k, i) + k->rowAt) == 0 && !LiveStaged(k->kind, i);
        if (!refused && !LiveTomb(k->kind, i) && (*index)-- == 0) return ContentPlace(k, i);
    }
    return NULL;
}
