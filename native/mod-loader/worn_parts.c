/* SDK 98 (hellforge_worn.h, docs/modding/worn.md): find_players, and add_worn, a backpack whose joints follow its wearer's
 * bones, posed by every machine for itself. How a part sits on its bone comes from the rest matrices in both units' resources.
 * All Helldivers are one unit; body types differ only in the units that hang on it. In first person the game hides the
 * backpack's unit itself (0x826450). Included by world_calls.c after movers.c (KitSeated). */

#define WN_DEFS 64
#define WN_WEARERS 16
#define WN_NAME 48
#define WN_SCAN 0.1f           /* s between two looks at who wears what */
#define WN_UNIT_RESOURCE 0x30u /* a unit's resource */
#define WN_GRAPH 0x34u         /* its header: where its scene graph is */
#define WN_GRAPH_START 16u     /* the scene graph's arrays, after its count */
#define WN_INVENTORY_ROW 0x30u
#define WN_INVENTORY_PACK 0xCu
#define WN_OFFSET_MAX 10.0f    /* m, a part from where its model has it */
#define WN_FOLDED 0.001f       /* the scale of a part folded away */
#define WN_SPIN_MAX 3600.0f    /* degrees a second */
#define WN_VIEW_AT_BONE 0.35f  /* m: a view this near the head bone is in the head */
#define WN_AVATARS 0xF8u       /* AvatarManager: entities to indexes */
#define WN_LOOKS 0x1B8u        /* AvatarManager: bytes a Helldiver of the block below */
#define WN_FIRST_PERSON (0x546A70u + 0x70u)
#define WN_HELMET 0x546B4Cu
#define WN_PIECE_TYPES 3
#define WN_PIECE_TYPE 0x28u

typedef struct WnPart { uint32_t joint, bone, mode; float offset[3], spin; char name[WN_NAME]; } WnPart;
typedef struct WnDef { HfMod* mod; uint64_t item; uint32_t count, hide, off, serial; WnPart* parts; } WnDef;
typedef struct WnWearer { uint32_t avatar, body, item, def, serial, local; } WnWearer; /* two units, the definition's index and
 * serial; local: this machine's player */
typedef struct WnRest { float axes[9], place[3]; } WnRest;
typedef struct WnFitPart { int32_t bone, joint, parent; uint32_t mode; float spin; WnRest on; /* on its bone */ HfJointPose rest; } WnFitPart;
/* How one item's parts sit on one Helldiver, from their rest poses. */
typedef struct WnFit { WnWearer worn; uint32_t count, off; int fits; WnFitPart part[HF_WORN_MAX_PARTS]; } WnFit;
typedef struct WnGraph { uintptr_t local, world, parents, names; uint32_t count; } WnGraph;

static SRWLOCK g_wnLock = SRWLOCK_INIT; /* the definitions and the wearers */
static WnDef g_wnDefs[WN_DEFS];
static uint32_t g_wnDefCount, g_wnSerial;
static WnWearer g_wnWearers[WN_WEARERS];
static uint32_t g_wnWearerCount;
static WnFit g_wnFits[WN_WEARERS]; /* the main thread's */
static uint32_t g_wnHidden[WN_WEARERS * WN_PIECE_TYPES], g_wnHiddenCount; /* the game thread's */
static float g_wnSince;
static volatile LONG g_wnTicking;

/* ---- the maths: rows are axes, and a point is a row in front of them ---------------------------------------------- */

static void WnTurn(const float a[9], const float b[9], float out[9])
{
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) out[3 * i + j] = a[3 * i] * b[j] + a[3 * i + 1] * b[3 + j] + a[3 * i + 2] * b[6 + j];
}

/* A 4x4 matrix's place and axes at unit length; 0 when they are not a pose. */
static int WnRestOf(const float m[16], WnRest* out)
{
    for (int i = 0; i < 3; i++)
    {
        const float* row = m + 4 * i;
        const float length = sqrtf(row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
        if (!isfinite(length) || length < 1e-4f || !isfinite(m[12 + i])) return 0;
        for (int k = 0; k < 3; k++) out->axes[3 * i + k] = row[k] / length;
        out->place[i] = m[12 + i];
    }
    return 1;
}

/* `inner`, which is in the frame `outer`, in the frame outer is in. */
static WnRest WnOut(const WnRest* inner, const WnRest* outer)
{
    WnRest r;
    WnTurn(inner->axes, outer->axes, r.axes);
    for (int k = 0; k < 3; k++)
        r.place[k] = outer->place[k] + inner->place[0] * outer->axes[k] + inner->place[1] * outer->axes[3 + k] + inner->place[2] * outer->axes[6 + k];
    return r;
}

static int WnNear(const WnRest* a, const WnRest* b)
{
    for (int i = 0; i < 9; i++) if (fabsf(a->axes[i] - b->axes[i]) > 1e-4f) return 0;
    for (int i = 0; i < 3; i++) if (fabsf(a->place[i] - b->place[i]) > 1e-4f) return 0;
    return 1;
}

/* A pose as the frame `of` sees it. */
static WnRest WnInto(const WnRest* pose, const WnRest* of)
{
    const float* f = of->axes;
    const float back[9] = {f[0], f[3], f[6], f[1], f[4], f[7], f[2], f[5], f[8]};
    const float d[3] = {pose->place[0] - of->place[0], pose->place[1] - of->place[1], pose->place[2] - of->place[2]};
    WnRest r;
    WnTurn(pose->axes, back, r.axes);
    for (int k = 0; k < 3; k++) r.place[k] = d[0] * f[3 * k] + d[1] * f[3 * k + 1] + d[2] * f[3 * k + 2];
    return r;
}

/* ---- the rest poses ------------------------------------------------------------------------------------------------ */

static int g_wnReviewed; /* 0 not checked, 1 as reviewed, -1 not */

static int WnReviewed(void)
{
    static const int pins[] = {SDK_PIN_UnitResourceLoad, SDK_PIN_UnitResourceGraph, SDK_PIN_UnitGraphArrays};
    if (g_wnReviewed == 0)
    {
        g_wnReviewed = 1;
        for (int i = 0; i < 3; i++)
            if (!PinMapped(pins[i]))
            {
                g_wnReviewed = -1;
                Note("worn parts: off; the engine's unit resources are not the reviewed ones (%s)", kSdkPins[pins[i]].name);
            }
    }
    return g_wnReviewed > 0;
}

/* The scene graph in a live unit's resource. WnRestNode holds each node against the live unit's names. */
static int WnGraphOf(uint32_t unit, WnGraph* g)
{
    const uintptr_t object = g_tcamUnit(unit);
    uintptr_t resource;
    if (!object || !EvpPtr(object + WN_UNIT_RESOURCE, &resource)) return 0;
    const uint32_t at = EvpU32(resource + WN_GRAPH, 0);
    g->count = at ? EvpU32(resource + at, 0) : 0;
    if (g->count == 0 || g->count > 4096) return 0;
    g->local = resource + at + WN_GRAPH_START;
    g->world = g->local + 64u * (uintptr_t)g->count;
    g->parents = g->world + 64u * (uintptr_t)g->count;
    g->names = g->parents + 4u * (uintptr_t)g->count;
    return 1;
}

/* A node's rest pose in its unit's own space; its index, or -1 when the live unit and its resource don't agree on it. */
static int32_t WnRestNode(uint32_t unit, const WnGraph* g, uint32_t name, WnRest* rest)
{
    const int32_t node = JpNodeOf(unit, name);
    float m[16];
    if (node < 0 || (uint32_t)node >= g->count || EvpU32(g->names + 4u * (uintptr_t)node, 0) != name) return -1;
    return SafeRead(g->world + 64u * (uintptr_t)node, m, sizeof m) || !WnRestOf(m, rest) ? -1 : node;
}

static int32_t WnParent(const WnGraph* g, int32_t node)
{
    const uint32_t parent = EvpU32(g->parents + 4u * (uintptr_t)node, 0xFFFFFFFFu) >> 16;
    return parent < g->count && (int32_t)parent != node ? (int32_t)parent : -1;
}

/* Whether the joint hangs, at any depth, on a joint that is a part too: that one would carry it along. */
static int WnOnAPart(const WnFit* fit, const WnGraph* g, int32_t joint)
{
    int32_t node = WnParent(g, joint);
    for (uint32_t depth = 0; node >= 0 && depth < g->count; depth++, node = WnParent(g, node))
        for (uint32_t i = 0; i < fit->count; i++) if (fit->part[i].joint == node) return 1;
    return 0;
}

/* A part's joint in the model, its rest place moved by the part's offset: NULL, or why it can't be posed. */
static const char* WnFitJoint(uint32_t item, const WnGraph* g, const WnPart* part, WnFitPart* out, WnRest* joint)
{
    out->joint = WnRestNode(item, g, part->joint, joint);
    if (out->joint < 0) return "the model has no such joint";
    out->parent = WnParent(g, out->joint);
    if (out->parent < 0) return "the joint is the model's root";
    for (int k = 0; k < 3; k++) joint->place[k] += part->offset[k];
    return SafeRead(g->local + 64u * (uintptr_t)out->joint, &out->rest, sizeof out->rest) ? "the model's rest pose does not read" : NULL;
}

/* Its place on its bone. `back` is the item's root on the Helldiver at rest. */
static const char* WnFitBone(uint32_t body, const WnGraph* g, uint32_t name, const WnRest* back, const WnRest* joint, WnFitPart* out)
{
    WnRest bone;
    out->bone = WnRestNode(body, g, name, &bone);
    if (out->bone < 0) return "the Helldiver has no such bone";
    const WnRest worn = WnOut(joint, back);
    out->on = WnInto(&worn, &bone);
    return NULL;
}

static const char* WnFitApart(const WnFit* fit, const WnGraph* g, uint32_t* bad)
{
    for (*bad = 0; *bad < fit->count; ++*bad)
        if (WnOnAPart(fit, g, fit->part[*bad].joint)) return "it hangs on another part's joint";
    *bad = 0;
    return NULL;
}

/* Every part of the item on this Helldiver: NULL, or why the first that has no place has none (*bad). The fit holds each
 * joint that can be posed, so an item that does not fit can be folded away whole. */
static const char* WnFitAll(WnFit* fit, const WnWearer* w, const WnDef* def, uint32_t* bad)
{
    WnGraph body, item;
    WnRest back, joint;
    if (!WnGraphOf(w->item, &item)) return "the model's rest pose does not read";
    const int worn = WnGraphOf(w->body, &body) && WnRestNode(w->body, &body, HF_BONE_BACKPACK, &back) >= 0;
    const char* first = worn ? NULL : "the Helldiver's rest pose does not read";
    for (uint32_t i = 0; i < def->count; i++)
    {
        WnFitPart part = {0};
        const char* why = WnFitJoint(w->item, &item, &def->parts[i], &part, &joint);
        part.mode = def->parts[i].mode;
        part.spin = def->parts[i].spin;
        if (!why) { if (worn) why = WnFitBone(w->body, &body, def->parts[i].bone, &back, &joint, &part); fit->part[fit->count++] = part; }
        if (why && !first) { first = why; *bad = i; }
    }
    return first ? first : WnFitApart(fit, &item, bad);
}

static void WnFitMake(WnFit* fit, const WnWearer* w, const WnDef* def)
{
    uint32_t bad = 0;
    memset(fit, 0, sizeof *fit);
    fit->worn = *w;
    fit->off = def->off;
    if (!WnReviewed()) return;
    const char* why = WnFitAll(fit, w, def, &bad);
    fit->fits = why == NULL;
    if (why) ApiLog(def->mod, "add_worn: %016llx on Helldiver unit %08x: part \"%s\": %s; its parts are folded away", (unsigned long long)def->item, w->body, def->parts[bad].name, why);
    else ApiLog(def->mod, "add_worn: %016llx on Helldiver unit %08x: %u part(s) follow its bones", (unsigned long long)def->item, w->body, fit->count);
}

/* ---- the frame ----------------------------------------------------------------------------------------------------- */

static int WnAlive(uint32_t unit) { return unit && unit != 0xFFFFFFFFu && (((JpAliveFn)(JpExe() + JP_ALIVE))(unit) & 1); }

static int WnWorld(uint32_t unit, int32_t node, WnRest* out)
{
    const float* m = ((JpPoseFn)(JpExe() + JP_WORLD_POSE))(unit, node);
    float copy[16];
    return m != NULL && !SafeRead((uintptr_t)m, copy, sizeof copy) && WnRestOf(copy, out);
}

/* The pose turned by `turn` radians about its own z axis. */
static void WnSpin(WnRest* pose, float turn)
{
    const float c = cosf(turn), s = sinf(turn);
    for (int k = 0; k < 3; k++)
    {
        const float x = pose->axes[k], y = pose->axes[3 + k];
        pose->axes[k] = c * x + s * y;
        pose->axes[3 + k] = c * y - s * x;
    }
}

/* This frame, for every wearer: where the view is (view[3] 0: not known) and the seconds the spinning parts turn by. */
typedef struct WnNow { float view[4]; double seconds; } WnNow;

static WnNow WnThisFrame(void)
{
    WnNow now = {{0}, 0};
    float pose[16];
    LARGE_INTEGER count, rate;
    if (TcamViewAnyThread(pose)) { memcpy(now.view, pose + 12, 3 * sizeof(float)); now.view[3] = 1; }
    if (QueryPerformanceFrequency(&rate) && rate.QuadPart && QueryPerformanceCounter(&count)) now.seconds = (double)count.QuadPart / (double)rate.QuadPart;
    return now;
}

static int WnViewAt(const WnNow* now, const WnRest* bone)
{
    const float d[3] = {now->view[0] - bone->place[0], now->view[1] - bone->place[1], now->view[2] - bone->place[2]};
    return now->view[3] != 0 && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < WN_VIEW_AT_BONE * WN_VIEW_AT_BONE;
}

/* The parts placed on the bones as they are now. */
static void WnPlace(const WnFit* fit, const WnNow* now, int local)
{
    for (uint32_t i = 0; i < fit->count; i++)
    {
        const WnFitPart* p = &fit->part[i];
        WnRest bone, parent;
        if (!WnWorld(fit->worn.body, p->bone, &bone) || !WnWorld(fit->worn.item, p->parent, &parent)) continue;
        WnRest at = WnOut(&p->on, &bone);
        if (p->spin != 0) WnSpin(&at, (float)fmod(now->seconds * p->spin, 360.0) * MV_DEG);
        at = WnInto(&at, &parent);
        const float scale = local && p->mode == HF_PART_HELMET && WnViewAt(now, &bone) ? WN_FOLDED : 1.0f;
        HfJointPose pose = {.scale = {scale, scale, scale}};
        memcpy(pose.axes, at.axes, sizeof pose.axes);
        memcpy(pose.position, at.place, sizeof pose.position);
        g_tcamSetPose(fit->worn.item, p->joint, (const float*)&pose);
    }
}

/* The parts as the model has them, or folded away. */
static void WnLeave(const WnFit* fit, int fold)
{
    for (uint32_t i = 0; i < fit->count; i++)
    {
        HfJointPose pose = fit->part[i].rest;
        for (int k = 0; k < 3 && fold; k++) pose.scale[k] = WN_FOLDED;
        g_tcamSetPose(fit->worn.item, fit->part[i].joint, (const float*)&pose);
    }
}

static int WnSame(const WnWearer* a, const WnWearer* b) { return a->body == b->body && a->item == b->item && a->serial == b->serial; }

/* The fit of a wearer, made the first time it is seen (an item that does not fit is folded away once, then left). */
static WnFit* WnFitFor(const WnWearer* w, uintptr_t world)
{
    WnFit* free = NULL;
    for (int i = 0; i < WN_WEARERS; i++)
    {
        if (g_wnFits[i].worn.item == 0) { if (!free) free = &g_wnFits[i]; }
        else if (WnSame(&g_wnFits[i].worn, w)) return &g_wnFits[i];
    }
    if (free == NULL) return NULL;
    WnFitMake(free, w, &g_wnDefs[w->def]);
    if (!free->fits) { WnLeave(free, 1); JpUpdateTree(world, w->item); }
    return free;
}

/* The items taken off since the last frame are left, and their fits' places are free. */
static void WnLeaveTakenOff(uintptr_t world)
{
    for (int i = 0; i < WN_WEARERS; i++)
    {
        WnFit* fit = &g_wnFits[i];
        int worn = fit->worn.item == 0;
        for (uint32_t w = 0; w < g_wnWearerCount; w++) worn |= WnSame(&fit->worn, &g_wnWearers[w]);
        if (worn) continue;
        if (WnAlive(fit->worn.item)) { WnLeave(fit, !fit->fits || fit->off == HF_WORN_OFF_FOLD); JpUpdateTree(world, fit->worn.item); }
        memset(fit, 0, sizeof *fit);
    }
}

/* The parts placed and the item updated. Its root may only now catch up with the bone it hangs on; the parts were placed
 * under the old one then, and are placed again. */
static void WnPlaceOn(const WnFit* fit, uintptr_t world, const WnNow* now, int local)
{
    WnRest before, after;
    for (int turn = 0; turn < 2; turn++)
    {
        const int read = WnWorld(fit->worn.item, fit->part[0].parent, &before);
        WnPlace(fit, now, local);
        JpUpdateTree(world, fit->worn.item);
        if (!read || !WnWorld(fit->worn.item, fit->part[0].parent, &after) || WnNear(&before, &after)) return;
    }
}

/* Every wearer's parts are placed (joint_poses.c calls it after the last stage that poses). */
static void WnFrame(void)
{
    if (g_wnDefCount == 0) return;
    const uintptr_t world = g_tcamWorld();
    if (!world || !JpCode()) return;
    AcquireSRWLockShared(&g_wnLock);
    WnLeaveTakenOff(world);
    const WnNow now = WnThisFrame();
    for (uint32_t w = 0; w < g_wnWearerCount; w++)
    {
        if (!WnAlive(g_wnWearers[w].body) || !WnAlive(g_wnWearers[w].item)) continue;
        const WnFit* fit = WnFitFor(&g_wnWearers[w], world);
        if (fit == NULL || !fit->fits) continue;
        WnPlaceOn(fit, world, &now, (int)g_wnWearers[w].local);
    }
    ReleaseSRWLockShared(&g_wnLock);
}

/* ---- who wears what ------------------------------------------------------------------------------------------------ */

static uint32_t WnUnitOf(uintptr_t game, uint32_t entity, uint64_t* resource)
{
    uint32_t unit = 0;
    const uint64_t r = EvpEntityResource(game, entity, &unit);
    if (resource) *resource = r;
    return r && unit != 0xFFFFFFFFu ? unit : 0;
}

/* The backpack in an inventory record, or 0. */
static uint32_t WnPackAt(uintptr_t records, uint32_t index)
{
    const uint32_t pack = index < 0x10000 ? EvpU32(records + (uintptr_t)index * WN_INVENTORY_ROW + WN_INVENTORY_PACK, 0) : 0;
    return pack && EvpAlive(pack) ? pack : 0;
}

/* The definition of an item's resource, as a wearer names it; 0 when no mod has one. */
static int WnDefined(uint64_t resource, WnWearer* w)
{
    for (w->def = 0; w->def < g_wnDefCount; w->def++)
        if (g_wnDefs[w->def].mod && g_wnDefs[w->def].item == resource) { w->serial = g_wnDefs[w->def].serial; return 1; }
    return 0;
}

/* Every inventory's owner, not only the player list's: a dead Helldiver leaves that list while its body still lies there. */
static uint32_t WnScan(uintptr_t game, WnWearer out[WN_WEARERS])
{
    uintptr_t inventory, records;
    GameMap map;
    uint32_t count = 0;
    if (!EvpPtr(game + EVP_INVENTORY, &inventory) || !GameMapHeader(inventory + 0x28, &map) || map.capacity > 4096 || !EvpPtr(inventory + 0x50, &records)) return 0;
    for (uint32_t i = 0; i < map.capacity && count < WN_WEARERS; i++)
    {
        uint32_t pair[2];
        uint64_t resource;
        if (SafeRead((uintptr_t)(map.buckets + (uint64_t)i * 8), pair, sizeof pair) || pair[0] == map.empty || pair[0] == 0) continue;
        const uint32_t pack = WnPackAt(records, pair[1]);
        WnWearer w = {.avatar = pair[0], .item = pack ? WnUnitOf(game, pack, &resource) : 0};
        if (w.item && WnDefined(resource, &w) && (w.body = WnUnitOf(game, pair[0], NULL)) != 0) out[count++] = w;
    }
    return count;
}

/* Marks the wearer who is this machine's player. */
static void WnLocal(uintptr_t game, WnWearer* wearers, uint32_t count)
{
    EvpPlayer players[EVT_MAX_PLAYERS];
    const int n = count ? EvpPlayers(game, players) : 0;
    for (int i = 0; i < n; i++)
        for (uint32_t w = 0; w < count && players[i].local; w++) wearers[w].local |= players[i].avatar == wearers[w].avatar;
}

/* A Helldiver's index in the AvatarManager, whose address goes in *avatars; -1 for none. */
static int32_t WnIndexOf(uintptr_t game, uint32_t avatar, uintptr_t* avatars)
{
    uint32_t index;
    return EvpPtr(game + SDK_GLOBAL_AvatarManager, avatars) && EvpHash(*avatars + WN_AVATARS, avatar, 8, 4, &index) && index < 64 ? (int32_t)index : -1;
}

/* The helmet units of a wearer; how many. */
static uint32_t WnHelmetOf(uintptr_t game, uint32_t avatar, uint32_t out[WN_PIECE_TYPES])
{
    uintptr_t avatars;
    uint32_t n = 0;
    const int32_t index = WnIndexOf(game, avatar, &avatars);
    for (uint32_t t = 0; t < WN_PIECE_TYPES && index >= 0; t++)
    {
        const uint32_t unit = EvpU32(avatars + WN_HELMET + WN_LOOKS * (uintptr_t)index + WN_PIECE_TYPE * t, 0);
        if (JpCode() && WnAlive(unit)) out[n++] = unit;
    }
    return n;
}

/* The helmets of those who wear an item that hides them, hidden each time: a new outfit makes new units. The others that
 * were hidden here show again. */
static void WnHelmets(uintptr_t game, const WnWearer* wearers, uint32_t count)
{
    typedef void (*Show)(uint32_t unit, uint8_t on, uint8_t all);
    uint32_t now[WN_WEARERS * WN_PIECE_TYPES], n = 0;
    for (uint32_t w = 0; w < count; w++)
        if (g_wnDefs[wearers[w].def].hide & HF_HIDE_HELMET) n += WnHelmetOf(game, wearers[w].avatar, now + n);
    if (n == 0 && g_wnHiddenCount == 0) return;
    const Show show = PinMapped(SDK_PIN_HelmetPieces) ? (Show)FnMapped(SDK_FN_UnitSetUnitVisibility) : NULL;
    if (show == NULL) return;
    for (uint32_t i = 0; i < n; i++) show(now[i], 0, 1);
    for (uint32_t k = 0; k < g_wnHiddenCount; k++)
    {
        int still = 0;
        for (uint32_t i = 0; i < n; i++) still |= now[i] == g_wnHidden[k];
        if (!still && WnAlive(g_wnHidden[k])) show(g_wnHidden[k], 1, 1);
    }
    memcpy(g_wnHidden, now, sizeof now[0] * n);
    g_wnHiddenCount = n;
}

static void WnTick(HfMod* mod, float dt, void* user)
{
    (void)mod; (void)user;
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    WnWearer now[WN_WEARERS];
    if ((g_wnSince += dt) < WN_SCAN || !game) return;
    g_wnSince = 0;
    AcquireSRWLockExclusive(&g_wnLock);
    const uint32_t count = WnScan(game, now);
    WnLocal(game, now, count);
    memcpy(g_wnWearers, now, sizeof now[0] * count);
    g_wnWearerCount = count;
    ReleaseSRWLockExclusive(&g_wnLock);
    WnHelmets(game, now, count);
}

/* ---- the calls ------------------------------------------------------------------------------------------------------ */

/* A part as this HellForge has it; what a mod built before a field leaves out is 0. */
static HfWornPart WnPartOf(const HfWornDef* def, uint32_t i)
{
    HfWornPart part = {0};
    memcpy(&part, (const uint8_t*)def->parts + (size_t)i * def->part_size, def->part_size < sizeof part ? def->part_size : sizeof part);
    return part;
}

static int WnOffsetFits(const float offset[3])
{
    for (int k = 0; k < 3; k++) if (!(fabsf(offset[k]) <= WN_OFFSET_MAX)) return 0; /* NaN too */
    return 1;
}

static const char* WnWhyNotPart(const HfWornPart* p)
{
    if (p->joint == NULL || p->joint[0] == 0 || strlen(p->joint) >= WN_NAME || p->bone == 0) return "a part has no joint or no bone, or too long a name";
    if (p->mode > HF_PART_HELMET) return "this HellForge does not know a part's mode";
    if (!WnOffsetFits(p->offset)) return "a part's offset is over 10 m";
    return fabsf(p->spin) <= WN_SPIN_MAX ? NULL : "a part's spin is over 3600 degrees a second"; /* NaN too */
}

/* Why a definition can't be taken, or NULL. */
static const char* WnWhyNot(const HfWornDef* def)
{
    if (def == NULL || def->size < sizeof *def || def->part_size < offsetof(HfWornPart, offset)) return "its size or part_size is not set";
    if (def->item == 0 || def->parts == NULL || def->part_count == 0 || def->part_count > HF_WORN_MAX_PARTS) return "it needs an item and 1 to 64 parts";
    if (def->hide & ~HF_HIDE_HELMET || def->off > HF_WORN_OFF_FOLD) return "this HellForge does not know its hide or off";
    for (uint32_t i = 0; i < def->part_count; i++)
    {
        const HfWornPart p = WnPartOf(def, i);
        const char* why = WnWhyNotPart(&p);
        if (why) return why;
    }
    if (g_jpState < 0) return "joint poses are off (modloader.log says why)";
    return NULL;
}

/* The definition kept; NULL or why not. A mod's new version takes a place of its own beside the old one's, which goes
 * with that version. Under the lock. */
static const char* WnKeep(HfMod* mod, const HfWornDef* def, uint32_t* id)
{
    uint32_t at = g_wnDefCount;
    for (uint32_t i = 0; i < g_wnDefCount; i++)
    {
        if (g_wnDefs[i].mod && g_wnDefs[i].item == def->item && !SlotWaits(g_wnDefs[i].mod, mod)) return "the item has its parts already";
        if (!g_wnDefs[i].mod && at == g_wnDefCount) at = i;
    }
    if (at >= WN_DEFS) return "all 64 places are taken";
    WnPart* parts = calloc(def->part_count, sizeof *parts);
    if (parts == NULL) return "out of memory";
    for (uint32_t i = 0; i < def->part_count; i++)
    {
        const HfWornPart p = WnPartOf(def, i);
        parts[i] = (WnPart){.joint = WcIdString32(p.joint), .bone = p.bone, .mode = p.mode, .spin = p.spin,
            .offset = {p.offset[0], p.offset[1], p.offset[2]}};
        memcpy(parts[i].name, p.joint, strlen(p.joint));
    }
    g_wnDefs[at] = (WnDef){mod, def->item, def->part_count, def->hide, def->off, ++g_wnSerial, parts};
    if (at == g_wnDefCount) g_wnDefCount++;
    *id = at + 1;
    return NULL;
}

static uint32_t ApiAddWorn(HfMod* mod, const HfWornDef* def)
{
    uint32_t id = 0;
    const char* why = ModGone(mod) ? "the mod is gone" : WnWhyNot(def);
    if (!why)
    {
        AcquireSRWLockExclusive(&g_wnLock);
        why = WnKeep(mod, def, &id);
        ReleaseSRWLockExclusive(&g_wnLock);
    }
    if (why) { ApiLog(mod, "add_worn: refused: %s", why); return 0; }
    InterlockedExchange(&g_jpWanted, 1);
    InterlockedExchange(&g_jpHandOverWanted, 1);
    if (InterlockedExchange(&g_wnTicking, 1) == 0) ApiOnGameThread(&g_wcMod, WnTick, NULL);
    return id;
}

/* A mod taken out live: its items' parts are left at the next frame (WnFrame). */
static void WnForget(const HfMod* mod)
{
    AcquireSRWLockExclusive(&g_wnLock);
    uint32_t kept = 0;
    for (uint32_t w = 0; w < g_wnWearerCount; w++)
        if (g_wnDefs[g_wnWearers[w].def].mod != mod) g_wnWearers[kept++] = g_wnWearers[w];
    g_wnWearerCount = kept;
    for (uint32_t i = 0; i < g_wnDefCount; i++)
        if (g_wnDefs[i].mod == mod) { free(g_wnDefs[i].parts); g_wnDefs[i] = (WnDef){0}; }
    ReleaseSRWLockExclusive(&g_wnLock);
}

static int g_wnFirstPersonReviewed; /* 0 not checked, 1 as reviewed, -1 not */

static int WnFirstPerson(uintptr_t game, uint32_t avatar)
{
    uintptr_t avatars;
    uint8_t on = 0;
    if (g_wnFirstPersonReviewed == 0) g_wnFirstPersonReviewed = PinMapped(SDK_PIN_FirstPersonBlock) && PinMapped(SDK_PIN_FirstPersonStore) ? 1 : -1;
    const int32_t index = g_wnFirstPersonReviewed > 0 ? WnIndexOf(game, avatar, &avatars) : -1;
    return index >= 0 && !SafeRead(avatars + WN_FIRST_PERSON + WN_LOOKS * (uintptr_t)index, &on, 1) && on == 1;
}

/* What of a player is its Helldiver's, on the game's records. */
static void WnTell(uintptr_t game, uint32_t avatar, HfPlayer* out)
{
    uintptr_t record, inventory, records;
    int32_t health, max;
    uint32_t life, index, node;
    out->unit = WnUnitOf(game, avatar, NULL);
    if (out->unit == 0) return;
    out->entity = avatar;
    if (EvpHealthOf(game, avatar, &record, &health, &life, &max)) out->flags |= life == 1 ? HF_PLAYER_DOWNED : life >= 2 ? HF_PLAYER_DEAD : 0;
    if (WnFirstPerson(game, avatar)) out->flags |= HF_PLAYER_FIRST_PERSON;
    out->vehicle = KitSeated(game, avatar, &node);
    if (!EvpPtr(game + EVP_INVENTORY, &inventory) || !EvpHash(inventory + 0x28, avatar, 8, 4, &index) || !EvpPtr(inventory + 0x50, &records)) return;
    const uint32_t pack = WnPackAt(records, index);
    if (pack && (out->backpack_unit = WnUnitOf(game, pack, &out->backpack_resource)) != 0) out->backpack = pack;
}

static uint32_t ApiFindPlayers(HfMod* mod, HfPlayer* out, uint32_t capacity, uint32_t size)
{
    (void)mod;
    EvpPlayer players[EVT_MAX_PLAYERS];
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    const int count = out && game && size >= sizeof *out ? EvpPlayers(game, players) : 0;
    uint32_t n = 0;
    for (int i = 0; i < count && n < capacity; i++)
    {
        HfPlayer p = {.peer = players[i].peer, .flags = players[i].local ? HF_PLAYER_LOCAL : 0};
        if (players[i].avatar) WnTell(game, players[i].avatar, &p);
        uint8_t* to = (uint8_t*)out + (size_t)n++ * size;
        memset(to, 0, size);
        memcpy(to, &p, sizeof p);
    }
    return n;
}
