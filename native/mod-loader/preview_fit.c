/* SDK 46, set_preview_fit (build 25480438; docs/modding/ui.md). Included after loadout_preview.c.
 * The Armory preview's update (0x18EA830) fits its camera to a box (+0x890 size, +0x87C centre; +0x88C/+0x83C the box
 * it blends from) only when the item's kind changes, so every support card kept the first one's fit. A new item (+0x7E4,
 * its loadout id) zeroes the size for a few updates, which makes the game fit that item's own box; fits then scale it.
 * Grid thumbnails (0x1392D10, a weapon or throwable request) fit to that same box query, so their box takes the fit too.
 * Until its refits are done a new item would show at the last item's box, or at the box of a unit still streaming in
 * (smaller, so the camera comes closer): an item with a fit shows its last fitted box meanwhile, and a refit never
 * shrinks it, as a box only grows while its parts stream in. The boxes are kept across sessions (preview-boxes.txt). */
#define PREVIEW_FIT_UPDATE kSdkPins[SDK_PIN_PreviewUpdate].rva
#define PREVIEW_FIT_ITEM 0x7E4u
#define PREVIEW_FIT_KIND 0x7DCu /* the view kind asked for: the update fits anew, to the box of (slot, kind), when it changes */
#define PREVIEW_FIT_UNIT 0x7F8u /* the item's row: +8 its unit resource */
#define PREVIEW_FIT_DELAY 0x89Cu
#define PREVIEW_FIT_PREV_CENTRE 0x83Cu
#define PREVIEW_FIT_CENTRE 0x87Cu
#define PREVIEW_FIT_PREV_SIZE 0x88Cu
#define PREVIEW_FIT_SIZE 0x890u
#define PREVIEW_FIT_REFITS 20 /* updates after a pick: the new unit spawns and streams in meanwhile */
#define PREVIEW_FIT_THUMB kSdkPins[SDK_PIN_ThumbCamera].rva
#define PREVIEW_FIT_MAX 128u
#define PREVIEW_FIT_LOGS 160

typedef void (*PreviewFitUpdateFn)(uint8_t* preview, uint32_t unit, float dt);
typedef struct PreviewFitRow { const HfMod* mod; uint32_t item; float scale; float offset[3]; float thumb; float thumbOffset[3]; } PreviewFitRow;
static PreviewFitRow g_previewFits[2 * PREVIEW_FIT_MAX]; /* a mod's fit of an item once, the one that counts last; twice the room while a mod is updated */
static uint32_t g_previewFitCount;
static SRWLOCK g_previewFitLock = SRWLOCK_INIT;
static PreviewFitUpdateFn g_previewFitOriginal;
static int g_previewFitState; /* 0 not yet, 1 hooked, -1 off */
static uint8_t* g_previewFitObject;
static uint32_t g_previewFitItem, g_previewFitKind;
static int g_previewFitRefits;
static int g_previewFitLogs;
/* A box is the game's for an item's view kind (a paint picked in CUSTOMIZE asks for another kind), so each kind keeps
 * its own: one kind's box held over another's would never let the smaller one show. */
typedef struct PreviewFitSeen { uint32_t item, kind; float size, centre[3], scale, offset[3]; } PreviewFitSeen; /* + the fit it was taken with */
static PreviewFitSeen g_previewFitSeen[PREVIEW_FIT_MAX]; /* the game thread's: each fitted item's last box, per kind */
static uint32_t g_previewFitSeenCount;
typedef void (*PreviewFitThumbFn)(uintptr_t manager, int32_t* request, uint64_t target, uint32_t layer);
static PreviewFitThumbFn g_previewFitThumbOriginal;
static _Thread_local uint32_t g_previewFitThumbItem; /* the thumbnail being framed on this thread, or 0 */


static int PreviewFitFind(uint32_t item, PreviewFitRow* out)
{
    int found = 0;
    AcquireSRWLockShared(&g_previewFitLock);
    for (uint32_t i = g_previewFitCount; i-- > 0;)
        if (g_previewFits[i].item == item) { *out = g_previewFits[i]; found = 1; break; }
    ReleaseSRWLockShared(&g_previewFitLock);
    return found;
}

static uint64_t PreviewFitUnit(const uint8_t* preview)
{
    uint64_t row = 0, unit = 0;
    if (!SafeRead((uintptr_t)(preview + PREVIEW_FIT_UNIT), &row, sizeof row) && row) SafeRead((uintptr_t)row + 8, &unit, sizeof unit);
    return unit;
}

static void PreviewFitScale(uint8_t* preview, uint32_t item)
{
    float* size = (float*)(preview + PREVIEW_FIT_SIZE);
    float* centre = (float*)(preview + PREVIEW_FIT_CENTRE);
    PreviewFitRow fit;
    const int has = PreviewFitFind(item, &fit);
    if (g_previewFitRefits == 0 && g_previewFitLogs < PREVIEW_FIT_LOGS)
    {
        g_previewFitLogs++;
        Note("preview fit: item %08x unit %016llx box size %.3f m, centre (%.3f, %.3f, %.3f)%s", item,
            (unsigned long long)PreviewFitUnit(preview), (double)*size, (double)centre[0], (double)centre[1], (double)centre[2],
            has ? ", scaled by its set_preview_fit" : "");
    }
    if (!has) return;
    /* The camera's distance follows the size, and the item moves by minus the centre. No blend: the fit is the item's. */
    *size /= fit.scale;
    for (int k = 0; k < 3; k++) centre[k] -= fit.offset[k];
    *(float*)(preview + PREVIEW_FIT_PREV_SIZE) = *size;
    memcpy(preview + PREVIEW_FIT_PREV_CENTRE, centre, 3 * sizeof(float));
}

/* The boxes persist across sessions in mod-options\\hellforge.preview-boxes.txt (mod_options.c's folder), so a card's
 * first view in a session shows its last box at once instead of the last item's box. A line counts only while its
 * item's fit is the one it was taken with. */
static int OptionFilePath(const char* modId, wchar_t* out, size_t count, int make); /* mod_options.c */
#define PREVIEW_FIT_BOXES "hellforge.preview-boxes"
static void PreviewFitSeenLoad(void)
{
    static int loaded;
    wchar_t path[MAX_PATH];
    if (loaded || !OptionFilePath(PREVIEW_FIT_BOXES, path, MAX_PATH, 0)) return;
    loaded = 1;
    FILE* f = _wfopen(path, L"r");
    if (f == NULL) return;
    char line[256];
    PreviewFitSeen s;
    while (g_previewFitSeenCount < PREVIEW_FIT_MAX && fgets(line, sizeof line, f))
        if (sscanf(line, "%x %u %f %f %f %f %f %f %f %f", &s.item, &s.kind, &s.size, &s.centre[0], &s.centre[1], &s.centre[2],
                &s.scale, &s.offset[0], &s.offset[1], &s.offset[2]) == 10 && s.size > 0 && s.size == s.size)
            g_previewFitSeen[g_previewFitSeenCount++] = s;
    fclose(f);
}
/* Nine digits give a float back as it was: the scale and offsets read are compared with the fit's. */
static void PreviewFitSeenSave(void)
{
    wchar_t path[MAX_PATH], temp[MAX_PATH];
    if (!OptionFilePath(PREVIEW_FIT_BOXES, path, MAX_PATH, 1) || swprintf(temp, MAX_PATH, L"%ls.new", path) < 0) return;
    FILE* f = _wfopen(temp, L"w");
    if (f == NULL) return;
    for (uint32_t i = 0; i < g_previewFitSeenCount; i++)
    {
        const PreviewFitSeen* s = &g_previewFitSeen[i];
        if (s->size > 0)
            fprintf(f, "%08x %u %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", s->item, s->kind, (double)s->size, (double)s->centre[0],
                (double)s->centre[1], (double)s->centre[2], (double)s->scale, (double)s->offset[0], (double)s->offset[1], (double)s->offset[2]);
    }
    if (fclose(f) == 0) MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING);
    else DeleteFileW(temp);
}

static PreviewFitSeen* PreviewFitSeenOf(uint32_t item, uint32_t kind, int create)
{
    PreviewFitSeenLoad();
    for (uint32_t i = 0; i < g_previewFitSeenCount; i++)
        if (g_previewFitSeen[i].item == item && g_previewFitSeen[i].kind == kind) return &g_previewFitSeen[i];
    if (!create || g_previewFitSeenCount == PREVIEW_FIT_MAX) return NULL;
    g_previewFitSeen[g_previewFitSeenCount] = (PreviewFitSeen){item, kind, 0, {0, 0, 0}, 0, {0, 0, 0}};
    return &g_previewFitSeen[g_previewFitSeenCount++];
}

/* The box the camera fits and the one it blends from, both this one: no blend. */
static void PreviewFitShow(uint8_t* preview, float size, const float centre[3])
{
    *(float*)(preview + PREVIEW_FIT_SIZE) = size;
    *(float*)(preview + PREVIEW_FIT_PREV_SIZE) = size;
    memcpy(preview + PREVIEW_FIT_CENTRE, centre, 3 * sizeof(float));
    memcpy(preview + PREVIEW_FIT_PREV_CENTRE, centre, 3 * sizeof(float));
}

/* The box the refits ended on, kept for the item's next view (saved when it changed). */
static void PreviewFitKeep(PreviewFitSeen* seen, const uint8_t* preview, const PreviewFitRow* fit)
{
    const float size = *(const float*)(preview + PREVIEW_FIT_SIZE);
    const int changed = seen->size != size || memcmp(seen->centre, preview + PREVIEW_FIT_CENTRE, sizeof seen->centre);
    seen->size = size;
    memcpy(seen->centre, preview + PREVIEW_FIT_CENTRE, sizeof seen->centre);
    seen->scale = fit->scale;
    memcpy(seen->offset, fit->offset, sizeof seen->offset);
    if (changed) PreviewFitSeenSave();
}

/* While the refits run: an item with a fit shows its last box, and a refit's box never comes out smaller. Once they
 * are done, the box is kept for the item's next view. */
static void PreviewFitHold(uint8_t* preview, uint32_t item, int fitted)
{
    PreviewFitRow fit;
    if (!item || !PreviewFitFind(item, &fit)) return;
    PreviewFitSeen* seen = PreviewFitSeenOf(item, *(uint32_t*)(preview + PREVIEW_FIT_KIND), fitted && g_previewFitRefits == 0);
    float* size = (float*)(preview + PREVIEW_FIT_SIZE);
    if (seen != NULL && (seen->scale != fit.scale || memcmp(seen->offset, fit.offset, sizeof fit.offset))) seen->size = 0; /* another fit */
    if (seen != NULL && seen->size > 0 && (!fitted || *size < seen->size))
        PreviewFitShow(preview, seen->size, fitted ? (const float*)(preview + PREVIEW_FIT_CENTRE) : seen->centre);
    if (seen != NULL && fitted && g_previewFitRefits == 0) PreviewFitKeep(seen, preview, &fit);
}

/* The refits start over when the game is about to fit anew to its own box: another preview, another item, or another
 * view kind for the same item, which would otherwise leave the item without its scale and offset until the next pick. */
static void PreviewFitStart(uint8_t* preview, uint32_t item)
{
    const uint32_t kind = *(uint32_t*)(preview + PREVIEW_FIT_KIND);
    const int same = preview == g_previewFitObject && item == g_previewFitItem;
    if (same && kind != g_previewFitKind && g_previewFitLogs < PREVIEW_FIT_LOGS)
    {
        g_previewFitLogs++;
        Note("preview fit: item %08x view kind %u -> %u: its fit is given again", item, g_previewFitKind, kind);
    }
    if (!same || kind != g_previewFitKind) g_previewFitRefits = PREVIEW_FIT_REFITS;
    g_previewFitObject = preview;
    g_previewFitItem = item;
    g_previewFitKind = kind;
}

static void PreviewFitDetour(uint8_t* preview, uint32_t unit, float dt)
{
    if (!preview) { g_previewFitOriginal(preview, unit, dt); return; }
    const uint32_t item = *(uint32_t*)(preview + PREVIEW_FIT_ITEM);
    PreviewFitStart(preview, item);
    float* size = (float*)(preview + PREVIEW_FIT_SIZE);
    const float kept = *size;
    const int refit = g_previewFitRefits > 0 && item && *(float*)(preview + PREVIEW_FIT_DELAY) <= 0;
    if (refit) *size = 0;
    g_previewFitOriginal(preview, unit, dt);
    if (refit && *size != 0)
    {
        g_previewFitRefits--;
        PreviewFitScale(preview, item);
        PreviewFitHold(preview, item, 1);
        /* The update placed the camera on the game's own box before the fit above, so every refit frame showed the
         * unfitted size. A second pass without time places it on the fitted box: no kind change or zero size is left
         * to refit, and the blend timer does not move. */
        g_previewFitOriginal(preview, unit, 0.0f);
        return;
    }
    if (refit) *size = kept; /* the unit is not up yet: the update stopped before its fit */
    if (g_previewFitRefits > 0) PreviewFitHold(preview, item, 0);
}

/* Request: +0x18 the item's 64-bit id, whose high half is its loadout id; +0x64 its kind (0 weapon, 1 throwable: the
 * kinds that take the box query). */
static void PreviewFitThumbDetour(uintptr_t manager, int32_t* request, uint64_t target, uint32_t layer)
{
    g_previewFitThumbItem = request && (uint32_t)request[0x19] <= 1 ? (uint32_t)request[7] : 0;
    PreviewFitRow fit;
    if (request && g_previewFitLogs < PREVIEW_FIT_LOGS)
    {
        g_previewFitLogs++;
        Note("preview fit: thumbnail item %08x%08x kind %u slot %u%s", (uint32_t)request[7], (uint32_t)request[6],
            (uint32_t)request[0x19], (uint32_t)request[0x1b], PreviewFitFind((uint32_t)request[7], &fit) ? ", has a fit" : "");
    }
    g_previewFitThumbOriginal(manager, request, target, layer);
    g_previewFitThumbItem = 0;
}

/* The box query's record: +0x30 the centre, +0x40 the half extents (the thumbnail frames both). */
static void PreviewFitThumbBox(void* box)
{
    PreviewFitRow fit;
    if (!box || !g_previewFitThumbItem || !PreviewFitFind(g_previewFitThumbItem, &fit)) return;
    float* f = (float*)box;
    if (g_previewFitLogs < PREVIEW_FIT_LOGS)
    {
        g_previewFitLogs++;
        Note("preview fit: thumbnail item %08x box centre (%.3f, %.3f, %.3f), half extents (%.3f, %.3f, %.3f) take its fit",
            g_previewFitThumbItem, (double)f[12], (double)f[13], (double)f[14], (double)f[16], (double)f[17], (double)f[18]);
    }
    for (int k = 0; k < 3; k++) { f[12 + k] -= fit.offset[k] + fit.thumbOffset[k]; f[16 + k] /= fit.thumb; }
}

static void InstallPreviewFit(void)
{
    if (g_previewFitState) return;
    uintptr_t game = ApiModuleBase("game.dll", NULL);
    if (strcmp(g_build, "25480438") || !game || !PinMapped(SDK_PIN_PreviewUpdate) || !PinMapped(SDK_PIN_PreviewBlend) ||
        !PinMapped(SDK_PIN_PreviewZeroRefit) || !PinMapped(SDK_PIN_PreviewPickItem))
    {
        g_previewFitState = -1;
        Note("preview fit: off; the Armory preview does not match the reviewed build");
        return;
    }
    g_previewFitState = LoaderHook("armory preview fit", game + PREVIEW_FIT_UPDATE, (void*)PreviewFitDetour,
        (void**)&g_previewFitOriginal) ? -1 : 1;
    if (g_previewFitState != 1) { Note("preview fit: could not hook the Armory preview's update"); return; }
    if (!PinMapped(SDK_PIN_ThumbCamera) || !PinMapped(SDK_PIN_ThumbBoxQuery) ||
        LoaderHook("armory thumbnail fit", game + PREVIEW_FIT_THUMB, (void*)PreviewFitThumbDetour, (void**)&g_previewFitThumbOriginal))
        Note("preview fit: grid thumbnails keep the game's fit (their camera does not match the reviewed build)");
}

static int PreviewFitNear(const float* v)
{
    for (int k = 0; k < 3; k++)
        if (!(v[k] >= -5 && v[k] <= 5)) return 0;
    return 1;
}

static const char* PreviewFitInvalid(uint32_t weapon, const HfPreviewFit* fit)
{
    if (!weapon) return "no weapon";
    if (!fit) return NULL;
    if (fit->size < offsetof(HfPreviewFit, thumb_scale)) return "an HfPreviewFit without its size";
    if (fit->size >= offsetof(HfPreviewFit, thumb_offset) && fit->thumb_scale != 0 && !(fit->thumb_scale >= 0.05f && fit->thumb_scale <= 20))
        return "a thumb_scale of 0 or 0.05 .. 20";
    if (fit->scale != 0 && !(fit->scale >= 0.05f && fit->scale <= 20)) return "a scale of 0 or 0.05 .. 20";
    const float zero[3] = {0, 0, 0};
    if (!PreviewFitNear(fit->offset) || !PreviewFitNear(fit->size >= sizeof(HfPreviewFit) ? fit->thumb_offset : zero))
        return "offsets of -5 .. 5 m";
    return NULL;
}

/* Under the lock: the rows of `mod` (NULL: any) for weapon (0: every item) go. */
static void PreviewFitDrop(const HfMod* mod, uint32_t weapon)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < g_previewFitCount; i++)
        if ((mod && g_previewFits[i].mod != mod) || (weapon && g_previewFits[i].item != weapon)) g_previewFits[kept++] = g_previewFits[i];
    g_previewFitCount = kept;
}

/* Under the lock: the mod's row for weapon set, over other mods', or all cleared with a NULL fit. 0 done, 1 the table is
 * full. */
static int PreviewFitStore(const HfMod* mod, uint32_t weapon, const HfPreviewFit* fit)
{
    PreviewFitDrop(fit ? mod : NULL, weapon);
    if (!fit) return 0;
    const int updating = g_liveSetup != NULL && g_liveSetup == mod;
    if (g_previewFitCount >= (updating ? 2 * PREVIEW_FIT_MAX : PREVIEW_FIT_MAX)) return 1;
    const float thumb = fit->size >= offsetof(HfPreviewFit, thumb_offset) && fit->thumb_scale > 0 ? fit->thumb_scale : fit->scale;
    const int moved = fit->size >= sizeof(HfPreviewFit);
    PreviewFitRow row = {mod, weapon, fit->scale, {fit->offset[0], fit->offset[1], fit->offset[2]}, thumb, {0, 0, 0}};
    for (int k = 0; moved && k < 3; k++) row.thumbOffset[k] = fit->thumb_offset[k];
    g_previewFits[g_previewFitCount++] = row;
    return 0;
}

/* SDK 46, set_preview_fit: weapon is a loadout id (add_weapon's, or a vanilla one); fit NULL or scale 0 clears it. */
static int ApiSetPreviewFit(HfMod* mod, uint32_t weapon, const HfPreviewFit* fit)
{
    const char* why = PreviewFitInvalid(weapon, fit);
    if (why) { ApiLog(mod, "set_preview_fit: refused: %s", why); return 1; }
    AcquireSRWLockExclusive(&g_previewFitLock);
    int full = PreviewFitStore(mod, weapon, fit && fit->scale > 0 ? fit : NULL);
    ReleaseSRWLockExclusive(&g_previewFitLock);
    for (uint32_t i = 0; i < g_previewFitSeenCount; i++)
        if (g_previewFitSeen[i].item == weapon) g_previewFitSeen[i].size = 0; /* its last boxes had the old fit */
    g_previewFitRefits = PREVIEW_FIT_REFITS; /* the shown item takes it now */
    if (full) ApiLog(mod, "set_preview_fit: refused: %u fits already", PREVIEW_FIT_MAX);
    return full;
}

/* A mod taken out live, on the game thread: its fits go, and the shown item is fitted anew. */
static void PreviewFitForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_previewFitLock);
    for (uint32_t i = 0; i < g_previewFitCount; i++)
        for (uint32_t k = 0; k < g_previewFitSeenCount && g_previewFits[i].mod == mod; k++)
            if (g_previewFitSeen[k].item == g_previewFits[i].item) g_previewFitSeen[k].size = 0;
    const uint32_t before = g_previewFitCount;
    PreviewFitDrop(mod, 0);
    if (g_previewFitCount != before) g_previewFitRefits = PREVIEW_FIT_REFITS;
    ReleaseSRWLockExclusive(&g_previewFitLock);
}
#define PF_API ApiSetPreviewFit
