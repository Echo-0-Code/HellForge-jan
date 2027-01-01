/* SDK 47: a flier's kit (docs/modding/movers.md "Fixed weapons" and "Damage zones"): fixed forward guns its driver
 * fires, and damage zones whose breaking costs it power or control. Included by movers.c after movers_hover.c
 * (HvLiftKeys's window check, the physics calls) and before the API table.
 *
 * The game has no seat flag we read, so this machine's Helldiver drives while its root is within KIT_SEAT_R of the
 * gun's `seat`, as the quad's rider fit tests. Zones run before HF_ON_DAMAGE_PRE's listeners (event_sources.c), so a
 * zone's scale is what the mods see; a broken engine or control zone sets m->znSink, which movers_fly.c obeys. */

#include "movers_seats.c" /* SDK 82: closed seats (g_mvDefs, MvSlotOf, ApiGlobal) */

#define KIT_GUNS (MV_DEFS * MV_KIT_SLOTS) /* all movers' guns */
#define KIT_ZONES (MV_DEFS * 16) /* all movers' zones (armour plates and rotors): one may have MV_ZONE_SLOTS, few have */
#define KIT_SEAT_R 1.2f   /* metres: a Helldiver's root this near the seat sits in it */
#define KIT_MAX_SHOTS 4   /* rounds one update may fire (a 60 fps update at 3,000 rpm fires about 1) */
#define ZN_RAYS 8         /* rays round a rotor's disc, hub to tip */
#define ZN_STRIKE_EVERY 0.1f /* seconds between a disc's ray sweeps */
#define ZN_STRIKE_AGAIN 1.0f /* seconds of lasting contact that count as another strike */
#define ZN_DISC_HALF 0.2f    /* metres: a rotor disc's half thickness for hits (blades and their flex) */
#define ZN_RIDER_R 4.0f      /* metres from the unit's root within which another Helldiver counts as riding it */

/* slot: its index on its mover. orphan: its mod was taken out live, so the next add for that mover takes its slot. */
typedef struct KitGun { HfMod* mod; HfFixedGunDef def; uint32_t slot; int orphan; struct KitGun* next; } KitGun; /* orphan: its mod was taken out; next: live_slots.c */
typedef struct KitZone { HfMod* mod; HfDamageZoneDef def; uint32_t slot; int orphan; struct KitZone* next; uint32_t node; } KitZone; /* node: def.joint's id */

static void SkGuide(HfMod* mod, uint32_t type, float turn, float arm, uint32_t target); /* seeking.c */

#define KIT_GUN_BIT(slot) (1u << (slot))
#define KIT_ZONE_BIT(slot) (1u << (MV_KIT_SLOTS + (slot)))
_Static_assert(MV_KIT_SLOTS + MV_ZONE_SLOTS <= 32, "MvUnit.kitInit has a bit for each");
static KitGun g_kitGuns[KIT_GUNS];
static volatile LONG g_kitGunCount;
static KitZone g_kitZones[KIT_ZONES];
static volatile LONG g_kitZoneCount;
static uint32_t g_kitRandom = 0x9E3779B9u;
/* add_fixed_gun and add_damage_zone: a mover's slot and the entry are taken together, and the entry is whole before the
 * count shows it to the updates and the damage hook, which read the tables with no lock. */
static SRWLOCK g_kitAddLock = SRWLOCK_INIT;
static volatile LONG g_znMissed; /* damage events not checked against the zones while g_mvLock was busy */

static float KitRandom(void) { g_kitRandom ^= g_kitRandom << 13; g_kitRandom ^= g_kitRandom >> 17; g_kitRandom ^= g_kitRandom << 5; return (g_kitRandom & 0xFFFFFF) / 16777216.0f; }

/* A frame vector (x right, y forward, z up) in the world, from its root pose w; with `at`, a point. */
static void KitToWorld(const float w[16], const float v[3], int at, float out[3])
{
    for (int k = 0; k < 3; k++) out[k] = w[k] * v[0] + w[4 + k] * v[1] + w[8 + k] * v[2] + (at ? w[12 + k] : 0);
}

/* A world point in the frame of the root pose w (its axis rows normalised: the pose may carry scale). */
static void KitToLocal(const float w[16], const float p[3], float out[3])
{
    const float d[3] = {p[0] - w[12], p[1] - w[13], p[2] - w[14]};
    for (int r = 0; r < 3; r++)
    {
        const float* a = w + 4 * r;
        const float l = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        out[r] = l > 1e-6f ? (a[0] * d[0] + a[1] * d[1] + a[2] * d[2]) / l : 0;
    }
}

static uint32_t KitDefOf(uint64_t entity)
{
    for (LONG d = 0; d < g_mvDefCount; d++) if (g_mvDefs[d].def.entity == entity) return (uint32_t)d + 1;
    return 0;
}

/* SDK 72: a VIEW gun's yaw held to its arc, aim_center +- aim_yaw, the shorter way round from the centre. */
static float KitArcYaw(const HfFixedGunDef* d, float yaw)
{
    float off = fmodf(yaw - d->aim_center, 360.0f);
    if (off > 180.0f) off -= 360.0f;
    else if (off < -180.0f) off += 360.0f;
    return d->aim_center + MvClamp(off, -d->aim_yaw, d->aim_yaw);
}

/* The first update of a unit with a kit: its guns full, VIEW guns at their arc's centre, and its zones whole. */
/* SDK 80: a sounds_of weapon's fire sounds, read once its ProjectileWeapon record is in (a mission), for the events the
 * mod left 0. */
static void KitSoundsOf(KitGun* g)
{
    HfFixedGunDef* d = &g->def;
    if (!d->sounds_of || (d->sound_start && d->sound_stop && d->sound_shot)) return;
    uint32_t stride = 0, ev[3];
    const uintptr_t r = ComponentRecordOf("ProjectileWeaponComponentData", d->sounds_of, &stride, 1);
    if (!r || stride < 0x108 || SafeRead(r + 0xFC, ev, sizeof ev)) { ApiLog(g->mod, "fixed gun %u: sounds_of %016llx has no ProjectileWeapon: no fire sounds", g->slot + 1, (unsigned long long)d->sounds_of); d->sounds_of = 0; return; }
    if (!d->sound_start) d->sound_start = ev[0];
    if (!d->sound_stop) d->sound_stop = ev[1];
    if (!d->sound_shot) d->sound_shot = ev[2];
    d->sounds_of = 0;
    ApiLog(g->mod, "fixed gun %u: fire sounds %08x (start), %08x (stop), %08x (each round)", g->slot + 1, d->sound_start, d->sound_stop, d->sound_shot);
}

/* A gun or zone added once the unit is out (a live update's too) starts full as well: kitInit has a bit for each. */
static void KitInit(MvUnit* m)
{
    const uint32_t count = (uint32_t)(g_kitGunCount + g_kitZoneCount) + 1;
    if (m->kitSeen == count) return;
    m->kitSeen = count;
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    for (LONG i = 0; i < g_kitGunCount; i++)
    {
        KitGun* g = &g_kitGuns[i];
        if (g->def.entity != resource || (m->kitInit & KIT_GUN_BIT(g->slot))) continue;
        m->kitInit |= KIT_GUN_BIT(g->slot);
        m->gunRounds[g->slot] = g->def.rounds;
        m->gunMag[g->slot] = g->def.magazine < g->def.rounds ? g->def.magazine : g->def.rounds;
        KitSoundsOf(g);
        if (g->def.aim == HF_GUN_AIM_VIEW) m->gunYaw[g->slot] = g->def.aim_center;
    }
    for (LONG i = 0; i < g_kitZoneCount; i++)
    {
        const KitZone* z = &g_kitZones[i];
        if (z->def.entity != resource || (m->kitInit & KIT_ZONE_BIT(z->slot))) continue;
        m->kitInit |= KIT_ZONE_BIT(z->slot);
        m->znHealth[z->slot] = z->def.health; m->znHalf[z->slot] = 0;
    }
}

/* The trigger's button, held while the game's window has the keyboard (HvLiftKeys's check) and no modal screen (a
 * mod's map, the search box) has the mouse: a click there is the screen's, not a burst. */
static int KitTrigger(uint32_t trigger)
{
    if (g_overlayModalOpen > 0) return 0;
    DWORD process = 0;
    const HWND w = GetForegroundWindow();
    if (w == NULL || !GetWindowThreadProcessId(w, &process) || process != GetCurrentProcessId()) return 0;
    return (GetAsyncKeyState(trigger == HF_TRIGGER_ALT ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0;
}

/* This machine's Helldiver's root, or 0. */
static int KitLocalRoot(float out[3])
{
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    ActHealth h;
    const char* why;
    if (!game || !ActLocalAvatar(game, 0, &h, &why)) return 0;
    return EvpUnitPosition(h.unit, out);
}

/* SDK 64: the game's seater records (game.dll 25480438, game-code/VEHICLE-GUNNER-TRIGGERS.md): the Seater manager
 * [game + 0x3326D78] maps an entity at +0x20 to its record in +0x48 (0x40 bytes: +0x00 the seat collection's entity,
 * +0x14 the node it is at, +0x18 the node it moves to, -1 once there). seater_step (0x639B40) reads +0x14 as the node
 * and Seater__goto_node (0x63A670) writes +0x18; both are checked in the code before use. */
#define KIT_SEATERS 0x3326D78u
#define KIT_SEATER_ADD (kSdkPins[SDK_PIN_SeaterAddLoad].rva - 10) /* seater_add: mov rbx, [rip -> KIT_SEATERS] at +10 */
static int g_kitSeaters; /* 0 not checked, 1 read, -1 the code is not the reviewed one */

static int KitSeatersReviewed(uintptr_t game)
{
    if (g_kitSeaters) return g_kitSeaters > 0;
    int32_t disp = 0;
    const int ok = PinMapped(SDK_PIN_SeaterAddLoad) && !SafeRead(game + KIT_SEATER_ADD + 13, &disp, 4) &&
        game + KIT_SEATER_ADD + 17 + disp == game + KIT_SEATERS && PinMapped(SDK_PIN_SeaterGotoNode) && PinMapped(SDK_PIN_SeaterStepNode);
    g_kitSeaters = ok ? 1 : -1;
    Note(ok ? "fixed guns: game seats read from the seater records" : "fixed guns: game seats off; the seater code is not the reviewed one");
    return ok;
}

/* The vehicle a Helldiver sits in, and its seat map node; 0 for none. A rider still moving (to the seat or out of it)
 * has none, unless `settling`: the game puts a rider on the seat's joint (+0x14 = +0x18) and then plays the action that
 * sits them down, 0.5 s for a switch of seats, 1 s for getting on. */
static uint32_t KitSeatAt(uintptr_t game, uint32_t avatar, int settling, uint32_t* node)
{
    uintptr_t manager, records;
    uint32_t index, at[7];
    if (!KitSeatersReviewed(game) || !EvpPtr(game + KIT_SEATERS, &manager) || !EvpHash(manager + 0x20, avatar, 8, 4, &index) || !EvpPtr(manager + 0x48, &records) ||
        SafeRead(records + (uintptr_t)index * 0x40, at, sizeof at))
        return 0;
    *node = at[5];
    return at[6] == 0xFFFFFFFFu || (settling && at[6] == at[5]) ? at[0] : 0;
}

/* Seated for good, so a gun fires only once its gunner has sat down. */
static uint32_t KitSeated(uintptr_t game, uint32_t avatar, uint32_t* node) { return KitSeatAt(game, avatar, 0, node); }

/* The seat map node + 1 this machine's Helldiver is at on the unit's vehicle (settling: KitSeatAt), or 0. */
static uint32_t KitLocalNode(const MvUnit* m, int settling)
{
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    ActHealth h;
    const char* why;
    uint32_t node = 0;
    const uint32_t avatar = game ? ActLocalAvatar(game, 0, &h, &why) : 0;
    return avatar && KitSeatAt(game, avatar, settling, &node) == m->entity && node < 64 ? node + 1 : 0;
}

/* SDK 64: the seat map node + 1 this machine's Helldiver sits at on the unit's vehicle, or 0. */
static uint32_t KitGameNode(const MvUnit* m) { return KitLocalNode(m, 0); }

/* Whether being near a seat counts as sitting in it. The game's own record decides (node: KitLocalNode's): someone who
 * stands on the vehicle or beside it is in no seat. Only where the records are not the reviewed ones is near enough. */
static int KitNearCounts(int reviewed, uint32_t node) { return reviewed <= 0 || node != 0; }

/* The seat of a gun nearest to a place in the world, within KIT_SEAT_R: 1 its `seat`, 2 .. its fallback_seats, 0 none. */
static uint32_t KitNearestSeat(const HfFixedGunDef* d, const float w[16], const float root[3])
{
    uint32_t best = 0;
    float bestD = KIT_SEAT_R * KIT_SEAT_R;
    for (uint32_t i = 0; i <= d->fallback_count; i++)
    {
        float seat[3];
        KitToWorld(w, i == 0 ? d->seat : d->fallback_seats[i - 1], 1, seat);
        const float dx = root[0] - seat[0], dy = root[1] - seat[1], dz = root[2] - seat[2], dd = dx * dx + dy * dy + dz * dz;
        if (dd < bestD) { bestD = dd; best = i + 1; }
    }
    return best;
}

/* The gun's seat this machine's Helldiver sits in: 1 its `seat` (SDK 64: or its game_seat), 2 .. its fallback_seats
 * (SDK 53), 0 none. */
static uint32_t KitSeatOf(const MvUnit* m, const HfFixedGunDef* d, const float w[16])
{
    float root[3];
    const uint32_t node = KitGameNode(m); /* first: it also reviews the records (g_kitSeaters) */
    if (d->game_seat) return node == d->game_seat ? 1 : 0;
    if (!KitNearCounts(g_kitSeaters, node) || !KitLocalRoot(root)) return 0;
    return KitNearestSeat(d, w, root);
}

/* SDK 56: a turret's frame vector v turned by its aim: yaw degrees to the right about z, then pitch degrees up. */
static void KitTurn(float yaw, float pitch, const float v[3], float out[3])
{
    const float cy = cosf(yaw * MV_DEG), sy = sinf(yaw * MV_DEG), cp = cosf(pitch * MV_DEG), sp = sinf(pitch * MV_DEG);
    const float x = v[0], y = v[1] * cp - v[2] * sp, z = v[1] * sp + v[2] * cp; /* pitch: about x, nose up */
    out[0] = x * cy + y * sy; out[1] = -x * sy + y * cy; out[2] = z;               /* yaw: about z, to the right */
}

/* Its projectile and shot sound, or what fixed_gun_set put in their place. */
static uint32_t KitRound(const MvUnit* m, const KitGun* g) { return m->gunRound[g->slot] ? m->gunRound[g->slot] : g->def.projectile; }
static uint32_t KitShotSound(const MvUnit* m, const KitGun* g) { return m->gunShotSound[g->slot] ? m->gunShotSound[g->slot] : g->def.sound_shot; }

/* One round along the nose (or, SDK 56, the turret's aim from its pivot), scattered and converged; 0 when
 * spawn_projectile refused it (its log says why). */
static int KitShot(MvUnit* m, const KitGun* g, const float w[16], float period)
{
    const HfFixedGunDef* d = &g->def;
    const int view = d->aim == HF_GUN_AIM_VIEW;
    float dir[3] = {d->converge > 0 && !view ? -d->muzzle[0] / d->converge : 0, 1, 0}, at[3], wd[3], muzzle[3];
    const float spread = m->gunSpread[g->slot] > 0 ? m->gunSpread[g->slot] - 1.0f : d->spread; /* SDK 86 fixed_gun_spread */
    if (spread > 0)
    {
        const float r = tanf(spread * 0.5f * MV_DEG) * sqrtf(KitRandom()), a = MV_TAU * KitRandom();
        dir[0] += r * cosf(a); dir[2] += r * sinf(a);
    }
    memcpy(muzzle, d->muzzle, sizeof muzzle);
    if (view)
    {
        const uint32_t s = g->slot;
        const float arm[3] = {d->muzzle[0] - d->pivot[0], d->muzzle[1] - d->pivot[1], d->muzzle[2] - d->pivot[2]};
        float turned[3], aimed[3];
        KitTurn(m->gunYaw[s], m->gunPitch[s], arm, turned);
        for (int k = 0; k < 3; k++) muzzle[k] = d->pivot[k] + turned[k];
        KitTurn(m->gunYaw[s], m->gunPitch[s], dir, aimed);
        memcpy(dir, aimed, sizeof dir);
    }
    KitToWorld(w, muzzle, 1, at);
    KitToWorld(w, dir, 0, wd);
    g_ownShotSlot = OWN_NO_SLOT;
    const uint32_t round = KitRound(m, g);
    if (ActSpawnProjectile(g->mod, round, at, wd, m->unit) == 0) return 0; /* past its own vehicle, as vanilla's guns */
    const uint32_t locked = m->gunLockOn[g->slot].on;
    if (locked && d->lock.turn_rate > 0) SkGuide(g->mod, round, d->lock.turn_rate, d->lock.arm_distance, locked);
    if ((d->recoil > 0 || d->recoil_impulse > 0) && m->body && !m->remote) /* a copy's body is set from its sender's pose: no push here */
    {
        float back[3];
        const float kick = d->recoil * period + d->recoil_impulse; /* newton seconds, against the bore */
        const float l = fmaxf(sqrtf(wd[0] * wd[0] + wd[1] * wd[1] + wd[2] * wd[2]), 1e-3f);
        for (int k = 0; k < 3; k++) back[k] = -kick * wd[k] / l;
        HvPush(m, back, at);
    }
    return 1;
}

/* Co-op: only the host may spawn projectiles, so a joiner's Helldiver in one of a gun's seats tells the host under
 * "@hellforge.guns" (the unit's network id, the gun's slot, the seat, held): on a change and every KIT_ASK_S while it
 * sits there. The host keeps each seat taken for KIT_ASK_HOLD unless told again, and the highest-priority taken seat
 * (its own player's or a joiner's) fires the gun. Fliers are physics bodies the engine replicates, so both machines
 * have the unit and its seats in the same place. */
#define KIT_CHANNEL "@hellforge.guns"
#define KIT_ASK_VERSION 4u /* 4 (SDK 87): with the seat's wanted turret aim and its locked target */
#define KIT_ASK_S 0.2f
#define KIT_ASK_AIM_S 0.1f   /* a VIEW gun's aim moved more than KIT_ASK_AIM_DEG: told again this soon */
#define KIT_ASK_AIM_DEG 0.5f
#define KIT_ASK_HOLD 0.5f
#define KIT_INBOX 64
typedef struct KitAsk { uint8_t version, slot, seat, held; uint32_t network; int16_t yaw, pitch; uint32_t target; } KitAsk; /* seat 1 .., 0 left; aim centidegrees; target a network id */
typedef struct KitInbox { uint64_t from; KitAsk ask; } KitInbox;
static KitInbox g_kitInbox[KIT_INBOX];
static uint32_t g_kitInboxCount;
static SRWLOCK g_kitInboxLock = SRWLOCK_INIT;

/* A joiner: this machine's seat, trigger, wanted turret aim and locked target (0: none) on the gun, to the host. */
static void KitAskHost(MvUnit* m, uint32_t slot, uint32_t seat, int held, const float aim[2], uint32_t lock, float dt)
{
    const int same = seat == m->gunSentSeat[slot] && lock == m->gunSentLock[slot] && (held != 0) == m->gunSentHeld[slot];
    const int moved = seat && (fabsf(aim[0] - m->gunSentYaw[slot]) > KIT_ASK_AIM_DEG || fabsf(aim[1] - m->gunSentPitch[slot]) > KIT_ASK_AIM_DEG);
    m->gunSent[slot] -= dt;
    if (same && (!seat || m->gunSent[slot] > 0) && !(moved && m->gunSent[slot] <= KIT_ASK_S - KIT_ASK_AIM_S)) return;
    uint32_t unit = 0, network = WC_NO_NETWORK;
    if (!WcEntity(m->entity, &unit, &network) || network == WC_NO_NETWORK) return; /* no network id yet: asked again next update */
    uint32_t lockUnit = 0, lockNetwork = WC_NO_NETWORK;
    if (lock && !WcEntity(lock, &lockUnit, &lockNetwork)) lockNetwork = WC_NO_NETWORK;
    /* wrapped, not clamped: a tail gun's yaw runs past 180, and the host's KitArcYaw turns it back into the arc */
    const KitAsk ask = {KIT_ASK_VERSION, (uint8_t)slot, (uint8_t)seat, (uint8_t)(held != 0), network,
        (int16_t)lroundf(remainderf(aim[0], 360.0f) * 100), (int16_t)lroundf(MvClamp(aim[1], -90, 90) * 100), lockNetwork};
    char hex[sizeof ask * 2 + 1], line[64 + sizeof hex];
    ChannelHex((const uint8_t*)&ask, sizeof ask, hex);
    snprintf(line, sizeof line, "send\t%s\thost\t%s", KIT_CHANNEL, hex);
    LiveQueue(line);
    m->gunSentSeat[slot] = (uint8_t)seat;
    m->gunSentHeld[slot] = (uint8_t)(held != 0);
    m->gunSentLock[slot] = lock;
    m->gunSentYaw[slot] = aim[0]; m->gunSentPitch[slot] = aim[1];
    m->gunSent[slot] = KIT_ASK_S;
}

/* The live pipe's thread: a joiner's seat, kept for the host's next update. */
static void KitReceive(uint64_t from, const uint8_t* data, uint32_t bytes)
{
    KitAsk ask;
    if (bytes != sizeof ask) return;
    memcpy(&ask, data, sizeof ask);
    if (ask.version != KIT_ASK_VERSION || ask.slot >= MV_KIT_SLOTS || ask.seat > MV_GUN_SEATS) return;
    AcquireSRWLockExclusive(&g_kitInboxLock);
    if (g_kitInboxCount < KIT_INBOX) g_kitInbox[g_kitInboxCount++] = (KitInbox){from, ask};
    ReleaseSRWLockExclusive(&g_kitInboxLock);
}

/* The host's update, g_mvLock held: the joiners' seats onto their units. A joiner who moved seats or left frees the
 * seat they had once its KIT_ASK_HOLD runs out. */
static void KitTake(void)
{
    if (g_kitGunCount == 0) return;
    KitInbox in[KIT_INBOX];
    AcquireSRWLockExclusive(&g_kitInboxLock);
    const uint32_t n = g_kitInboxCount;
    memcpy(in, g_kitInbox, sizeof in[0] * n);
    g_kitInboxCount = 0;
    ReleaseSRWLockExclusive(&g_kitInboxLock);
    for (uint32_t k = 0; k < n; k++)
    {
        const KitAsk* a = &in[k].ask;
        MvUnit* m = MvUnitOf(ApiEntityOfNetwork(NULL, a->network));
        if (m == NULL || a->seat == 0) continue;
        if (!PeerSeated(in[k].from, m->entity)) { PeerRefused("guns", in[k].from, m->entity); continue; } /* a player who just left the seat too */
        m->gunRemote[a->slot][a->seat - 1] = KIT_ASK_HOLD;
        m->gunRemoteHeld[a->slot][a->seat - 1] = a->held;
        m->gunRemoteYaw[a->slot][a->seat - 1] = a->yaw / 100.0f;
        m->gunRemotePitch[a->slot][a->seat - 1] = a->pitch / 100.0f;
        m->gunRemoteLock[a->slot][a->seat - 1] = a->target == WC_NO_NETWORK ? 0 : ApiEntityOfNetwork(NULL, a->target);
    }
}

/* SDK 56: where this machine's camera looks, as a VIEW gun's yaw and pitch from its pivot (degrees, its arc's
 * clamp): the first thing the camera's ray hits within KIT_VIEW_REACH, so the rounds cross the view's line there
 * rather than run parallel to it a camera's offset away. 0: no camera this frame. */
#define KIT_VIEW_PAST 1.5f /* m: a VIEW gun's aim ray starts this far past its pivot's distance from the camera */
#define KIT_VIEW_REACH 600.0f
static int KitViewAim(const MvUnit* m, const HfFixedGunDef* d, const float w[16], float aim[2])
{
    float v[16], to[3], pivot[3], dir[3], local[3];
    if (!TcamView(v)) return 0;
    const float* f = v + 4;
    /* The ray starts past the gun: a camera behind a seat looks through the gun's own model and its gunner, which
     * are other units, and a hit on them puts the aimed point at the pivot. */
    KitToWorld(w, d->pivot, 1, pivot);
    const float gap[3] = {pivot[0] - v[12], pivot[1] - v[13], pivot[2] - v[14]};
    const float past = sqrtf(gap[0] * gap[0] + gap[1] * gap[1] + gap[2] * gap[2]) + KIT_VIEW_PAST;
    float from[3];
    for (int k = 0; k < 3; k++) { from[k] = v[12 + k] + f[k] * past; to[k] = v[12 + k] + f[k] * KIT_VIEW_REACH; }
    HfSight how = {sizeof how, {m->unit, 0, 0, 0}, 0.5f, 0};
    HfSightHit hit = {0};
    if (ApiLineOfSight(&g_mvMod, from, to, &how, &hit) == HF_SIGHT_BLOCKED) memcpy(to, hit.position, sizeof to);
    for (int k = 0; k < 3; k++) dir[k] = to[k] - pivot[k] + w[12 + k]; /* a direction, as a point off the root */
    KitToLocal(w, dir, local);
    const float h = sqrtf(local[0] * local[0] + local[1] * local[1]);
    if (h < 1e-4f && fabsf(local[2]) < 1e-4f) return 0;
    aim[0] = KitArcYaw(d, atan2f(local[0], local[1]) * MV_RAD);
    aim[1] = MvClamp(atan2f(local[2], h) * MV_RAD, d->aim_pitch_min, d->aim_pitch_max);
    return 1;
}

#include "movers_lock.c" /* SDK 87 */

/* What one seat does with a gun: its number (0: nobody), its locked target, its trigger and its wanted aim. */
typedef struct KitSeat { uint32_t seat, lock; int held; float aim[2]; } KitSeat;

/* Whether the gun's trigger is held this update, by whoever sits in its highest-priority taken seat (m->gunSeat), and
 * (SDK 56) that seat's wanted aim for a VIEW gun. A joiner only knows its own seat; the host also has the joiners'
 * (KitTake). */
static int KitHeld(MvUnit* m, const KitGun* g, const float w[16], float dt, int joiner, float want[2])
{
    const uint32_t s = g->slot, mine = KitSeatOf(m, &g->def, w);
    const int pressed = mine && KitTrigger(g->def.trigger);
    float myAim[2] = {m->gunYaw[s], m->gunPitch[s]};
    if (g->def.aim == HF_GUN_AIM_VIEW && mine) KitViewAim(m, &g->def, w, myAim);
    const uint32_t myLock = LkTick(m, g, w, dt, mine != 0);
    if (joiner) KitAskHost(m, s, mine, pressed, myAim, myLock, dt);
    const KitSeat me = {mine, myLock, pressed, {myAim[0], myAim[1]}};
    KitSeat top = {0, 0, 0, {m->gunYaw[s], m->gunPitch[s]}};
    for (uint32_t i = MV_GUN_SEATS; i-- > 0;)
    {
        const int theirs = !joiner && m->gunRemote[s][i] > 0;
        if (theirs) m->gunRemote[s][i] -= dt;
        if (mine == i + 1) top = me;
        else if (theirs) top = (KitSeat){i + 1, m->gunRemoteLock[s][i], m->gunRemoteHeld[s][i], {m->gunRemoteYaw[s][i], m->gunRemotePitch[s][i]}};
    }
    memcpy(want, top.aim, sizeof top.aim);
    m->gunSeat[s] = (uint8_t)top.seat;
    m->gunSeated[s] = top.seat != 0;
    m->gunLockOn[s].on = top.lock && EvpAlive(top.lock) ? top.lock : 0;
    return top.held && (!g->def.lock.required || m->gunLockOn[s].on);
}

/* SDK 80: a round is loaded: rounds left, and with magazines, in the magazine and no change running. */
static int KitLoaded(const MvUnit* m, const HfFixedGunDef* d, uint32_t s)
{
    return m->gunRounds[s] > 0 && (!d->magazine || (m->gunMag[s] > 0 && m->gunReload[s] <= 0));
}

static float KitReloadTime(const HfFixedGunDef* d) { return d->reload > 0 ? d->reload : 5.0f; }

/* SDK 80: the magazine change runs while the gun is empty and rounds are left (also after a refill); its end loads the
 * next magazine. */
static void KitReload(MvUnit* m, const KitGun* g, float dt)
{
    const HfFixedGunDef* d = &g->def;
    const uint32_t s = g->slot;
    if (!d->magazine) { m->gunMag[s] = m->gunRounds[s]; return; }
    if (m->gunMag[s] > m->gunRounds[s]) m->gunMag[s] = m->gunRounds[s];
    if (m->gunMag[s] > 0 || m->gunRounds[s] == 0) { m->gunReload[s] = 0; return; }
    if (m->gunReload[s] <= 0) m->gunReload[s] = KitReloadTime(d);
    m->gunReload[s] -= dt;
    if (m->gunReload[s] > 0) return;
    m->gunReload[s] = 0;
    m->gunMag[s] = d->magazine < m->gunRounds[s] ? d->magazine : m->gunRounds[s];
}

/* SDK 56: a VIEW gun slews toward the wanted aim at aim_speed (it stays where it is with nobody in its seats), and the
 * barrels spin up over spool seconds while the trigger is held and down as fast when it isn't. */
static void KitSlew(MvUnit* m, const HfFixedGunDef* d, uint32_t s, const float want[2], int held, float dt)
{
    if (d->aim == HF_GUN_AIM_VIEW)
    {
        const float step = (d->aim_speed > 0 ? d->aim_speed : 120.0f) * dt;
        const float yaw = KitArcYaw(d, want[0]);
        if (d->aim_yaw < 180) m->gunYaw[s] = MvToward(m->gunYaw[s], yaw, step);
        else m->gunYaw[s] = KitArcYaw(d, m->gunYaw[s] + MvClamp(remainderf(yaw - m->gunYaw[s], 360.0f), -step, step)); /* no stop astern: the short way */
        m->gunPitch[s] = MvToward(m->gunPitch[s], MvClamp(want[1], d->aim_pitch_min, d->aim_pitch_max), step);
    }
    const int turning = held && m->gunBurst[s] > 0 && KitLoaded(m, d, s);
    if (d->spool <= 0) m->gunSpin[s] = turning ? 1.0f : 0.0f;
    else m->gunSpin[s] = MvClamp(m->gunSpin[s] + (turning ? dt : -dt) / d->spool, 0, 1);
}

#define KIT_SPIN_FIRES 0.05f /* the barrels' share of full speed from which a spooling gun fires */

/* The shots due this tick (rate: SDK 66 fixed_gun_rate, else the gun's own). */
static void KitShots(MvUnit* m, const KitGun* g, const float w[16], int joiner)
{
    const uint32_t s = g->slot;
    const float rate = m->gunRate[s] > 0 ? m->gunRate[s] : g->def.fire_rate;
    const float period = 60.0f / (rate * fmaxf(m->gunSpin[s], KIT_SPIN_FIRES));
    for (int shots = 0; m->gunFiring[s] && shots < KIT_MAX_SHOTS && m->gunWait[s] <= 0 && KitLoaded(m, &g->def, s) && m->gunBurst[s] > 0; shots++)
    {
        if (!joiner && !KitShot(m, g, w, period)) { m->gunWait[s] = 1.0f; return; }
        m->gunRounds[s]--;
        if (g->def.magazine && m->gunMag[s] > 0 && --m->gunMag[s] == 0 && m->gunRounds[s] > 0) m->gunReload[s] = KitReloadTime(&g->def);
        MvSoundCycling(m->entity, KitShotSound(m, g), period);
        if (m->gunBurst[s] != 0xFFFFFFFFu) m->gunBurst[s]--;
        m->gunWait[s] += period;
        if (m->gunRounds[s] == 0) ApiLog(g->mod, "fixed gun %u on unit %u: empty", s + 1, m->entity);
    }
}

static void KitFire(MvUnit* m, const KitGun* g, const float w[16], float dt, int joiner)
{
    const HfFixedGunDef* d = &g->def;
    const uint32_t s = g->slot;
    float want[2];
    m->gunWait[s] = fmaxf(m->gunWait[s] - dt, -dt);
    const int held = KitHeld(m, g, w, dt, joiner, want) && !m->gunLock[s] && !(m->znGunsOut >> s & 1); /* fixed_gun_lock, a broken HF_ZONE_GUN_OUT */
    if (held && !m->gunHeld[s]) m->gunBurst[s] = d->burst ? d->burst : 0xFFFFFFFFu; /* a new press */
    m->gunHeld[s] = (uint8_t)held;
    KitReload(m, g, dt);
    KitSlew(m, d, s, want, held, dt);
    m->gunFiring[s] = held && m->gunBurst[s] > 0 && KitLoaded(m, d, s) && m->gunSpin[s] >= KIT_SPIN_FIRES;
    KitShots(m, g, w, joiner);
    if (m->gunFiring[s] != m->gunSounding[s])
    {
        m->gunSounding[s] = (uint8_t)m->gunFiring[s];
        MvSound(m->entity, m->gunFiring[s] ? d->sound_start : d->sound_stop);
    }
}

static void ZnBreak(MvUnit* m, const struct KitZone* z);

/* Two unit vectors across the disc whose axis is n. */
static void ZnAcross(const float n[3], float u[3], float v[3])
{
    const float a[3] = {fabsf(n[2]) < 0.9f ? 0.0f : 1.0f, 0, fabsf(n[2]) < 0.9f ? 1.0f : 0.0f};
    u[0] = a[1] * n[2] - a[2] * n[1]; u[1] = a[2] * n[0] - a[0] * n[2]; u[2] = a[0] * n[1] - a[1] * n[0];
    const float l = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    for (int k = 0; k < 3; k++) u[k] /= l;
    v[0] = n[1] * u[2] - n[2] * u[1]; v[1] = n[2] * u[0] - n[0] * u[2]; v[2] = n[0] * u[1] - n[1] * u[0];
}

/* The first thing solid but the unit and its riders in the zone's disc: rays from the hub to the tips. */
static int ZnTouching(const MvUnit* m, const KitZone* z, const float w[16], const uint32_t riders[3], float hub[3], HfSightHit* hit)
{
    float n[3], u[3], v[3];
    const float* d = z->def.disc;
    const float axis[3] = {d[0], d[1], d[0] == 0 && d[1] == 0 && d[2] == 0 ? 1.0f : d[2]};
    KitToWorld(w, axis, 0, n);
    const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    for (int k = 0; k < 3; k++) n[k] /= l;
    ZnAcross(n, u, v);
    KitToWorld(w, z->def.center, 1, hub);
    HfSight how = {sizeof how, {m->unit, riders[0], riders[1], riders[2]}, 0.3f, 0};
    for (int r = 0; r < ZN_RAYS; r++)
    {
        const float a = MV_TAU * (float)r / ZN_RAYS, c = cosf(a) * z->def.radius, s = sinf(a) * z->def.radius;
        const float tip[3] = {hub[0] + c * u[0] + s * v[0], hub[1] + c * u[1] + s * v[1], hub[2] + c * u[2] + s * v[2]};
        if (ApiLineOfSight(&g_mvMod, hub, tip, &how, hit) == HF_SIGHT_BLOCKED) return 1;
    }
    return 0;
}

/* A slow bump into a unit: the body's speed toward it is taken away, plus 1 m/s back. 0: too fast, it breaks. */
static int ZnBump(MvUnit* m, const KitZone* z, const float hub[3], const HfSightHit* hit)
{
    float v[3] = {0}, om[3] = {0}, d[3] = {hit->position[0] - hub[0], hit->position[1] - hub[1], hit->position[2] - hub[2]};
    const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!m->body || l < 1e-3f) return 1;
    g_hvVelocity(m->body, v, om);
    const float r[3] = {hit->position[0] - m->pos[0], hit->position[1] - m->pos[1], hit->position[2] - m->pos[2]};
    const float at[3] = {v[0] + om[1] * r[2] - om[2] * r[1], v[1] + om[2] * r[0] - om[0] * r[2], v[2] + om[0] * r[1] - om[1] * r[0]};
    const float toward = (at[0] * d[0] + at[1] * d[1] + at[2] * d[2]) / l; /* the disc's own speed there, turning included */
    if (toward > z->def.strike_speed) return 0;
    const float dv = fmaxf(toward, 0) + 1.0f, mass = g_mvDefs[m->def - 1].def.hover.mass;
    const float j[3] = {-d[0] / l * dv * mass, -d[1] / l * dv * mass, -d[2] / l * dv * mass};
    HvPush(m, j, NULL);
    return 1;
}

/* The strikes' explosions of one update, spawned once MvTick has let go of g_mvLock (ZnBlasts). Game thread. */
#define ZN_BLASTS 32
static struct { HfMod* mod; uint32_t type; float at[3]; } g_znBlasts[ZN_BLASTS];
static uint32_t g_znBlastCount;

static void ZnBlast(const KitZone* z, const float at[3])
{
    if (!z->def.strike_explosion || g_znBlastCount >= ZN_BLASTS) return;
    g_znBlasts[g_znBlastCount].mod = z->mod;
    g_znBlasts[g_znBlastCount].type = z->def.strike_explosion;
    memcpy(g_znBlasts[g_znBlastCount++].at, at, 12);
}

static void ZnBlasts(void)
{
    for (uint32_t i = 0; i < g_znBlastCount; i++) ApiSpawnExplosion(g_znBlasts[i].mod, g_znBlasts[i].type, g_znBlasts[i].at);
    g_znBlastCount = 0;
}

/* One zone's sweep: a strike takes `strike` of its health; a unit touched with strike_speed set is bumped instead. */
static void ZnSweep(MvUnit* m, const KitZone* z, const float w[16], const uint32_t riders[3], float swept)
{
    const uint32_t s = z->slot;
    float hub[3];
    HfSightHit hit = {0};
    if (!ZnTouching(m, z, w, riders, hub, &hit)) { m->znContact[s] = 0; return; }
    const int fresh = m->znContact[s] == 0 || m->znContact[s] >= ZN_STRIKE_AGAIN;
    m->znContact[s] = fresh ? swept : m->znContact[s] + swept;
    int32_t take = (int32_t)lroundf(z->def.strike_damage * (float)z->def.health);
    if (hit.unit && z->def.strike_speed > 0)
    {
        if (ZnBump(m, z, hub, &hit)) { m->znContact[s] = 0; return; }
        take = m->znHealth[s];
        ZnBlast(z, hit.position);
    }
    else if (!fresh) return;
    m->znHealth[s] = m->znHealth[s] > take ? m->znHealth[s] - take : 0;
    ApiLog(z->mod, "damage zone %u on unit %u struck %s %u (%d health left)", s + 1, m->entity, hit.unit ? "unit" : "the ground or a static object", hit.unit, m->znHealth[s]);
    if (m->znHealth[s] == 0) ZnBreak(m, z);
}

/* Who rides the unit: this machine's Helldiver and up to two more whose roots are within ZN_RIDER_R of the unit's,
 * so co-op passengers are not struck by its own rotors. */
static void ZnRiders(const float w[16], uint32_t riders[3])
{
    riders[0] = riders[1] = riders[2] = 0;
    const uintptr_t game = (uintptr_t)GetModuleHandleW(L"game.dll");
    if (!game) return;
    ActHealth h;
    const char* why;
    if (ActLocalAvatar(game, 1, &h, &why)) riders[0] = h.unit;
    EvpPlayer players[EVT_MAX_PLAYERS];
    const int n = EvpPlayers(game, players);
    for (int i = 0, k = 1; i < n && k < 3; i++)
    {
        uint32_t unit = 0, network;
        float p[16];
        if (players[i].local || !players[i].avatar || !WcEntity(players[i].avatar, &unit, &network) || !unit ||
            !ApiJointPose(&g_mvMod, unit, 0, HF_POSE_WORLD, p))
            continue;
        const float dx = p[12] - w[12], dy = p[13] - w[13], dz = p[14] - w[14];
        if (dx * dx + dy * dy + dz * dz < ZN_RIDER_R * ZN_RIDER_R) riders[k++] = unit;
    }
}

#define ZN_RELEASE_QUIET 4.0f /* s: release to stage-8 removal is 0.6 s; the Pelican climbs ~6 m/s out of the discs */
#define ZN_SPOOLED 0.9f       /* a helicopter's blade pitch (flPitch) from which its rotors strike */
/* 0 while a flier is carried or flown in, ZN_RELEASE_QUIET after its release, and while a helicopter's rotors spool up: a craft
 * perched on a ledge starts with its discs over the ground (run 66), and they only cut at speed. */
static int ZnArmed(MvUnit* m, float dt)
{
    const uint32_t mode = g_mvDefs[m->def - 1].def.mode;
    if (MvFlier(mode) && (!m->engaged || m->arrive.phase)) { m->znQuiet = ZN_RELEASE_QUIET; return 0; }
    if (mode == HF_MOVE_HELI && m->flPitch < ZN_SPOOLED) return 0;
    if (m->znQuiet > 0) { m->znQuiet -= dt; return 0; }
    return 1;
}

/* Open rotors' strikes, every ZN_STRIKE_EVERY: a new contact, and each ZN_STRIKE_AGAIN it lasts. */
static void ZnStrikes(MvUnit* m, const float w[16], float dt)
{
    if ((m->znSweep += dt) < ZN_STRIKE_EVERY) return;
    const float swept = m->znSweep;
    m->znSweep = 0;
    uint32_t riders[3];
    ZnRiders(w, riders);
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    for (LONG i = 0; i < g_kitZoneCount; i++)
    {
        const KitZone* z = &g_kitZones[i];
        if (z->def.entity == resource && !z->orphan && z->def.strike_damage > 0 && m->znHealth[z->slot] > 0) ZnSweep(m, z, w, riders, swept);
    }
}

/* Each update, under g_mvLock: the unit's zones where it is moved, its guns on every machine (KitFire: a joiner asks). */
static void LgCarry(const MvUnit* m, float w[16]); /* movers_legs.c */
static void KitTick(MvUnit* m, float dt)
{
    SeatsClose(m);
    if (!m->unit || (g_kitGunCount == 0 && g_kitZoneCount == 0)) return;
    KitInit(m);
    float w[16];
    if (!ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w) || !isfinite(w[12])) return;
    LgCarry(m, w);
    /* A flier still hanging under the craft that brings it has that craft inside its rotors' reach: no strikes until
     * it first stands over ground, and ZN_RELEASE_QUIET after, while a low release's Pelican is still overhead. */
    if (g_kitZoneCount > 0 && ZnArmed(m, dt) && !m->remote && ApiIsAuthority(&g_mvMod, m->entity) != 0) ZnStrikes(m, w, dt);
    if (g_kitGunCount == 0) return;
    const int joiner = MvRole() == HF_SESSION_JOINER;
    /* A host's copy of a walker a joiner moves fires too: only the host spawns rounds, and the seats come from its own
     * player and the joiners' asks (KitTake), as on a unit the host moves. The joiner's machine counts and asks only. */
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    for (LONG i = 0; i < g_kitGunCount; i++) if (g_kitGuns[i].def.entity == resource && !g_kitGuns[i].orphan) KitFire(m, &g_kitGuns[i], w, dt, joiner);
}

/* Whether the gun follows the pilot's own camera. One another game seat fires (game_seat) follows that seat's. */
static int KitPilotViewGun(const HfFixedGunDef* d) { return d->aim == HF_GUN_AIM_VIEW && d->game_seat <= 1; } /* the driver is node 0 */

/* SDK 56: whether the mover carries a gun aimed by its pilot's camera (HF_GUN_AIM_VIEW): mouse_steer then leaves the
 * view's pitch to the gun, and a helicopter's collective to Space and Control (movers_view.c). */
static int KitViewGun(uint64_t resource)
{
    for (LONG i = 0; i < g_kitGunCount; i++) if (g_kitGuns[i].def.entity == resource && !g_kitGuns[i].orphan && KitPilotViewGun(&g_kitGuns[i].def)) return 1;
    return 0;
}

/* A zone broke: its effect on the unit (the slowest sink of all broken zones, their spins added). */
static void ZnBreak(MvUnit* m, const struct KitZone* z)
{
    const uint32_t guns = z->def.guns ? z->def.guns : ~0u;
    if (z->def.effect == HF_ZONE_ENGINE || z->def.effect == HF_ZONE_CONTROL) m->znSink = m->znSink > 0 ? fminf(m->znSink, z->def.sink) : z->def.sink;
    if (z->def.effect == HF_ZONE_CONTROL) m->znSpin += z->def.spin * MV_DEG;
    if (z->def.effect == HF_ZONE_SLOW) m->znSlow = 1 - (1 - m->znSlow) * (1 - z->def.slow);
    if (z->def.effect == HF_ZONE_FIRE) m->znBurn += z->def.burn;
    if (z->def.effect == HF_ZONE_GUN_OUT) m->znGunsOut |= guns;
}

/* Whether a hit at `local` lands in the zone. A rotor (strike_damage) is a thin disc, not a sphere, so a 3.6 m main
 * rotor doesn't swallow the hits on the cabin under it. */
static int ZnInside(const HfDamageZoneDef* z, const float local[3])
{
    const float d[3] = {local[0] - z->center[0], local[1] - z->center[1], local[2] - z->center[2]};
    const float all = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (z->strike_damage <= 0) return all <= z->radius * z->radius;
    float n[3] = {z->disc[0], z->disc[1], z->disc[2]};
    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-6f) { n[0] = 0; n[1] = 0; n[2] = 1; l = 1; }
    const float along = (d[0] * n[0] + d[1] * n[1] + d[2] * n[2]) / l;
    return fabsf(along) <= ZN_DISC_HALF && all - along * along <= z->radius * z->radius;
}

static int LgHits(const MvUnit* m, uint32_t leg, const float p[3], float within, uint32_t* half); /* movers_legs.c */
static int LgOffHit(const MvUnit* m, const float p[3]);

/* Whether a hit at p (world; `local` in the mover's frame) lands in the zone where the unit's parts stand now. A leg or
 * joint that doesn't read takes no hits. */
static int ZnTakes(const MvUnit* m, const KitZone* z, const float p[3], const float local[3], uint32_t* half)
{
    float w[16], at[3];
    if (z->def.leg) return LgHits(m, z->def.leg, p, z->def.radius, half);
    if (!z->node) return ZnInside(&z->def, local);
    if (!ApiJointPose(&g_mvMod, m->unit, z->node, HF_POSE_WORLD, w)) return 0;
    KitToLocal(w, p, at);
    return ZnInside(&z->def, at);
}

/* The first zone of the unit a hit at p lands in, or NULL. half: which half of a leg (HF_LEG_UPPER, _LOWER), else 0. */
static const KitZone* ZnAt(const MvUnit* m, const float p[3], const float local[3], uint32_t* half)
{
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    *half = 0;
    for (LONG i = 0; i < g_kitZoneCount; i++)
        if (g_kitZones[i].def.entity == resource && !g_kitZones[i].orphan && ZnTakes(m, &g_kitZones[i], p, local, half)) return &g_kitZones[i];
    return NULL;
}

/* A hit off a zone's health. The game consumes a hit on the machine that computed it, whoever simulates the target,
 * and a break only acts where the unit is moved: a machine that does not simulate it keeps no count. */
static void ZnCount(MvUnit* m, const KitZone* z, int32_t amount, uint32_t half)
{
    if (ApiIsAuthority(&g_mvMod, m->entity) == 0) return;
    int32_t* hp = &m->znHealth[z->slot];
    const int32_t took = amount < *hp ? amount : *hp; /* a shot's overkill doesn't outvote the shots before it */
    if (half) m->znHalf[z->slot] += half == HF_LEG_LOWER ? took : -took;
    if (*hp > 0 && *hp <= amount)
    {
        ZnBreak(m, z);
        static const char* const kEffect[] = {"", ": it comes down", ": it spins and comes down", ": it is slower", ": it burns", ": its guns are out"};
        ApiLog(z->mod, "damage zone %u on unit %u broke%s", z->slot + 1, m->entity, kEffect[z->def.effect]);
    }
    *hp = *hp > amount ? *hp - amount : 0;
}

static int32_t DapAgainst(const uint8_t* event, uint32_t armor); /* damage_ap.c */

/* Before the mods' damage listeners (ConsumeDamageDetour), on the game thread: hits landing in a zone. The amount is what
 * the vehicle's armour let through, 0 for a round it stops: a zone with its own `armor` counts the round against that. */
static void ZnDamage(uint8_t* event)
{
    if (g_kitZoneCount == 0) return;
    if (!TryAcquireSRWLockExclusive(&g_mvLock)) { InterlockedIncrement(&g_znMissed); return; } /* counted; a later hit reports the total */
    static ULONGLONG told;
    static LONG toldMissed;
    if (g_znMissed != toldMissed && GetTickCount64() - told > 10000)
    {
        told = GetTickCount64();
        toldMissed = g_znMissed;
        Note("movers: %ld damage event(s) not checked against damage zones so far (the movers' lock was busy)", (long)g_znMissed);
    }
    uint32_t target;
    int32_t amount;
    float p[3], w[16], local[3];
    memcpy(&target, event, 4); memcpy(&amount, event + 0x2C, 4); memcpy(p, event + 0x50, 12);
    MvUnit* m = MvUnitOf(target);
    const KitZone* z = NULL;
    uint32_t half = 0;
    if (m != NULL && m->unit && amount >= 0 && ApiJointPose(&g_mvMod, m->unit, 0, HF_POSE_WORLD, w))
    {
        KitInit(m);
        LgCarry(m, w);
        KitToLocal(w, p, local);
        z = ZnAt(m, p, local, &half);
        if (z == NULL && LgOffHit(m, p)) { amount = 0; memcpy(event + 0x2C, &amount, 4); } /* a leg lying on the ground */
    }
    if (z != NULL)
    {
        ZnCount(m, z, z->def.armor ? DapAgainst(event, z->def.armor) : amount, half);
        const int32_t scaled = z->def.scale < 0 ? 0 : (int32_t)lroundf((float)amount * z->def.scale);
        memcpy(event + 0x2C, &scaled, 4);
    }
    ReleaseSRWLockExclusive(&g_mvLock);
}

static int ZnWantsDamage(void) { return g_kitZoneCount > 0; }

/* 1 for a gun or zone `mod` may take: its mod was taken out, or it is the version before's and nothing waits for it. */
static int KitFree(const HfMod* owner, int orphan, const void* next, const HfMod* mod) { return orphan || (next == NULL && SlotWaits(owner, mod)); }

/* The first such gun or zone on that mover, or -1: a mod set up again takes its slots back in order. */
static LONG KitOrphan(const HfMod* mod, uint64_t entity, int zones)
{
    const LONG count = zones ? g_kitZoneCount : g_kitGunCount;
    for (LONG i = 0; i < count; i++)
    {
        const KitGun* g = &g_kitGuns[zones ? 0 : i];
        const KitZone* z = &g_kitZones[zones ? i : 0];
        if (zones ? z->def.entity == entity && KitFree(z->mod, z->orphan, z->next, mod) : g->def.entity == entity && KitFree(g->mod, g->orphan, g->next, mod)) return i;
    }
    return -1;
}

/* Its slot on its mover (an orphan's, else one past the last), or its cap (MV_KIT_SLOTS, MV_ZONE_SLOTS) when that mover is full. */
static uint32_t KitSlot(const HfMod* mod, uint64_t entity, int zones)
{
    uint32_t slot = 0;
    const LONG count = zones ? g_kitZoneCount : g_kitGunCount, orphan = KitOrphan(mod, entity, zones);
    const uint32_t cap = zones ? MV_ZONE_SLOTS : MV_KIT_SLOTS;
    if (orphan >= 0) return zones ? g_kitZones[orphan].slot : g_kitGuns[orphan].slot;
    for (LONG i = 0; i < count; i++) if ((zones ? g_kitZones[i].def.entity : g_kitGuns[i].def.entity) == entity) slot++;
    return slot < cap ? slot : cap;
}

/* Its muzzle and seats within 50 m of its root, and at most HF_GUN_FALLBACK_SEATS fallbacks: NULL, or why not. */
static const char* KitPointsRefusal(const HfFixedGunDef* d)
{
    if (d->fallback_count > HF_GUN_FALLBACK_SEATS) return "fallback_count 0 .. 3";
    for (int k = 0; k < 3; k++)
        if (!AiIn(d->muzzle[k], -50, 50) || !AiIn(d->seat[k], -50, 50)) return "muzzle and seat within 50 m of its root";
    for (uint32_t i = 0; i < d->fallback_count * 3; i++)
        if (!AiIn(d->fallback_seats[i / 3][i % 3], -50, 50)) return "fallback seats within 50 m of its root";
    return NULL;
}

/* SDK 56: its spool and turret arc in range: NULL, or why not. */
static const char* KitAimRefusal(const HfFixedGunDef* d)
{
    if (!AiIn(d->spool, 0, 30) || d->aim > HF_GUN_AIM_VIEW || !AiIn(d->aim_speed, 0, 1000))
        return "spool 0 .. 30 s, aim NOSE or VIEW, aim_speed 0 .. 1000";
    if (d->aim != HF_GUN_AIM_VIEW) return NULL;
    if (!AiIn(d->aim_yaw, 0, 180) || !AiIn(d->aim_pitch_min, -90, 90) || !AiIn(d->aim_pitch_max, -90, 90) || d->aim_pitch_min > d->aim_pitch_max)
        return "aim VIEW: aim_yaw 0 .. 180, aim_pitch_min <= aim_pitch_max within -90 .. 90";
    if (!AiIn(d->aim_center, -180, 180)) return "aim VIEW: aim_center -180 .. 180";
    for (int k = 0; k < 3; k++) if (!AiIn(d->pivot[k], -50, 50)) return "aim VIEW: pivot within 50 m of its root";
    return NULL;
}

/* SDK 64 game_seat and SDK 80 magazines. */
static const char* KitSeatRefusal(const HfFixedGunDef* d)
{
    if (d->game_seat > 22 || (d->game_seat && d->fallback_count)) return "game_seat 0 .. 22 (node + 1), and no fallback_seats with it";
    if (d->magazine > d->rounds || !AiIn(d->reload, 0, 60)) return "magazine up to rounds, reload 0 .. 60 s";
    return NULL;
}

static const char* KitGunRefusal(const HfMod* mod, const HfFixedGunDef* in, HfFixedGunDef* d)
{
    if (in == NULL || in->size < offsetof(HfFixedGunDef, fallback_seats) || in->entity == 0) return "no HfFixedGunDef, its size or its entity";
    memset(d, 0, sizeof *d);
    memcpy(d, in, in->size < sizeof *d ? in->size : sizeof *d); /* an SDK 47 mod's has no fallback seats, an SDK 53 one's no spool or aim, an SDK 56 one's no game_seat */
    d->size = sizeof *d;
    if (!d->trigger) d->trigger = HF_TRIGGER_FIRE;
    if (!d->rounds) d->rounds = 100;
    if (d->fire_rate == 0) d->fire_rate = 600;
    if (!KitDefOf(d->entity)) return "add_mover it first";
    if (d->trigger > HF_TRIGGER_ALT || d->projectile == 0 || !AiIn(d->fire_rate, 1, 6000) || d->rounds > 100000 || !AiIn(d->spread, 0, 30) ||
        !AiIn(d->converge, 0, 2000) || !AiIn(d->recoil, 0, 1e6f) || !AiIn(d->recoil_impulse, 0, 1e6f))
        return "trigger FIRE or ALT, a projectile, fire_rate 1 .. 6000, rounds up to 100000, spread 0 .. 30, converge 0 .. 2000, recoil and recoil_impulse 0 .. 1e6";
    const char* where = KitSeatRefusal(d);
    if (where) return where;
    where = KitAimRefusal(d);
    if (where) return where;
    where = LkRefusal(&d->lock);
    if (where) return where;
    where = KitPointsRefusal(d);
    if (where) return where;
    return KitSlot(mod, d->entity, 0) >= MV_KIT_SLOTS ? "8 guns on that mover already" : NULL;
}

/* The gun in its mover's next slot, or in the slot a mod taken out left. Readers walk the guns up to the count with no
 * lock, so a new entry is whole before the count covers it; one replaced is written under the movers' lock. */
static uint32_t KitGunPut(HfMod* mod, const HfFixedGunDef* d, int* full, int* taken)
{
    AcquireSRWLockExclusive(&g_kitAddLock);
    const uint32_t slot = KitSlot(mod, d->entity, 0);
    const LONG at = g_kitGunCount, orphan = KitOrphan(mod, d->entity, 0);
    *full = orphan < 0 && at >= KIT_GUNS;
    *taken = slot >= MV_KIT_SLOTS;
    if (orphan >= 0)
    {
        const KitGun gun = {mod, *d, slot, 0, NULL};
        AcquireSRWLockExclusive(&g_mvLock);
        if (g_kitGuns[orphan].orphan) g_kitGuns[orphan] = gun;
        else *full = (g_kitGuns[orphan].next = (KitGun*)SlotKeep(NULL, &gun, sizeof gun)) == NULL;
        ReleaseSRWLockExclusive(&g_mvLock);
    }
    else if (!*full && !*taken)
    {
        g_kitGuns[at] = (KitGun){mod, *d, slot};
        MemoryBarrier();
        InterlockedExchange(&g_kitGunCount, at + 1);
    }
    ReleaseSRWLockExclusive(&g_kitAddLock);
    return slot;
}

/* SDK 47, add_fixed_gun: the gun's id (1 and up), or 0 refused (the log says why). */
static uint32_t ApiAddFixedGun(HfMod* mod, const HfFixedGunDef* in)
{
    HfFixedGunDef d;
    const char* why = KitGunRefusal(mod, in, &d);
    if (why) { ApiLog(mod, "add_fixed_gun: refused: %s", why); return 0; }
    if (MvInDrive(mod, "add_fixed_gun")) return 0;
    int full, taken;
    const uint32_t slot = KitGunPut(mod, &d, &full, &taken);
    if (full) { ApiLog(mod, "add_fixed_gun: refused: %d guns already", KIT_GUNS); return 0; }
    if (taken) { ApiLog(mod, "add_fixed_gun: refused: that mover has all its guns already"); return 0; }
    ApiLog(mod, "add_fixed_gun(%016llx): gun %u, projectile %u, %.0f rpm, %u rounds, %s, at %.2f %.2f %.2f", (unsigned long long)d.entity, slot + 1,
        d.projectile, (double)d.fire_rate, d.rounds, d.trigger == HF_TRIGGER_ALT ? "aim button" : "fire button", (double)d.muzzle[0], (double)d.muzzle[1], (double)d.muzzle[2]);
    if (d.game_seat) ApiLog(mod, "add_fixed_gun(%016llx): gun %u fires for the game seat at node %u", (unsigned long long)d.entity, slot + 1, d.game_seat - 1);
    if (d.magazine) ApiLog(mod, "add_fixed_gun(%016llx): gun %u loads %u-round magazines, %.1f s to change", (unsigned long long)d.entity, slot + 1,
        d.magazine, (double)KitReloadTime(&d));
    if (d.lock.range > 0)
        ApiLog(mod, "add_fixed_gun(%016llx): gun %u locks on within %.0f m and %.0f deg in %.1f s; its rounds steer %.0f deg/s", (unsigned long long)d.entity,
            slot + 1, (double)d.lock.range, (double)d.lock.cone, (double)d.lock.time, (double)d.lock.turn_rate);
    if (d.spool > 0 || d.aim == HF_GUN_AIM_VIEW)
        ApiLog(mod, "add_fixed_gun(%016llx): gun %u spools up in %.1f s; aim %s", (unsigned long long)d.entity, slot + 1, (double)d.spool,
            d.aim == HF_GUN_AIM_VIEW ? "the camera's, within its arc" : "the nose");
    if (d.aim == HF_GUN_AIM_VIEW)
        ApiLog(mod, "add_fixed_gun(%016llx): gun %u turns %.0f deg either side, %.0f .. %.0f deg up, %.0f deg/s, pivot %.2f %.2f %.2f",
            (unsigned long long)d.entity, slot + 1, (double)d.aim_yaw, (double)d.aim_pitch_min, (double)d.aim_pitch_max,
            (double)(d.aim_speed > 0 ? d.aim_speed : 120.0f), (double)d.pivot[0], (double)d.pivot[1], (double)d.pivot[2]);
    return slot + 1;
}

static HfFixedGunState KitStateOf(const MvUnit* m, const HfFixedGunDef* d, uint32_t s)
{
    const uint32_t loaded = d->magazine && d->magazine < d->rounds ? d->magazine : d->rounds;
    const MvGunLock* lock = &m->gunLockOn[s];
    const HfFixedGunState state = {sizeof state, m->kitInit & KIT_GUN_BIT(s) ? m->gunRounds[s] : d->rounds, d->rounds, m->gunFiring[s], m->gunSeated[s],
        m->gunSeat[s], m->gunSpin[s], m->gunYaw[s], m->gunPitch[s], m->kitInit & KIT_GUN_BIT(s) ? m->gunMag[s] : loaded, m->gunReload[s],
        lock->on ? lock->on : lock->target, lock->on ? 1.0f : lock->target ? MvClamp(lock->held / d->lock.time, 0, 1) : 0};
    return state;
}

static uint32_t ApiFixedGunState(HfMod* mod, uint32_t entity, uint32_t gun, HfFixedGunState* out)
{
    if (out == NULL || out->size < offsetof(HfFixedGunState, seat) || gun == 0 || gun > MV_KIT_SLOTS) return 0; /* SDK 47's has no seat, SDK 53's no spin or aim */
    const uint32_t size = out->size < sizeof *out ? out->size : (uint32_t)sizeof *out;
    uint32_t found = 0;
    if (MvInDrive(mod, "fixed_gun_state")) return 0;
    AcquireSRWLockShared(&g_mvLock);
    const MvUnit* m = MvUnitOf(entity);
    if (m != NULL)
        for (LONG i = 0; i < g_kitGunCount; i++)
            if (g_kitGuns[i].def.entity == g_mvDefs[m->def - 1].def.entity && g_kitGuns[i].slot == gun - 1)
            {
                HfFixedGunState state = KitStateOf(m, &g_kitGuns[i].def, gun - 1);
                state.size = size;
                memcpy(out, &state, size);
                found = 1;
            }
    ReleaseSRWLockShared(&g_mvLock);
    return found;
}

/* `set` on the unit's gun, or with gun 0 on each of them (also for a walker a joiner moves: the host fires it). 0 done. */
typedef void (*KitGunFn)(MvUnit* m, const KitGun* g, const HfFixedGunSet* set);
static int KitEachGun(HfMod* mod, const char* call, uint32_t entity, uint32_t gun, const HfFixedGunSet* set, KitGunFn fn)
{
    int done = 1;
    if (MvInDrive(mod, call)) return 1;
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = MvUnitOf(entity);
    if (m != NULL) KitInit(m);
    for (LONG i = 0; m != NULL && i < g_kitGunCount; i++)
    {
        const KitGun* g = &g_kitGuns[i];
        if (g->def.entity != g_mvDefs[m->def - 1].def.entity || (gun && g->slot != gun - 1)) continue;
        fn(m, g, set);
        done = 0;
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    if (done) ApiLog(mod, "%s: unit %u has no such gun", call, entity);
    return done;
}

static void KitRefill(MvUnit* m, const KitGun* g, const HfFixedGunSet* set)
{
    const uint32_t room = g->def.rounds - m->gunRounds[g->slot];
    m->gunRounds[g->slot] += set->rounds == 0 || set->rounds > room ? room : set->rounds;
}

static int ApiFixedGunRefill(HfMod* mod, uint32_t entity, uint32_t gun, uint32_t rounds)
{
    return KitEachGun(mod, "fixed_gun_refill", entity, gun, &(HfFixedGunSet){.rounds = rounds}, KitRefill);
}

static void KitGunSet(MvUnit* m, const KitGun* g, const HfFixedGunSet* set)
{
    const uint32_t s = g->slot;
    if (set->what & HF_GUN_SET_ROUNDS) m->gunRounds[s] = set->rounds < g->def.rounds ? set->rounds : g->def.rounds;
    if (set->what & HF_GUN_SET_LOCKED) m->gunLock[s] = set->locked != 0;
    if (set->what & HF_GUN_SET_RATE) m->gunRate[s] = set->rate;
    if (set->what & HF_GUN_SET_SPREAD) m->gunSpread[s] = set->spread < 0 ? 0 : set->spread + 1.0f;
    if (set->what & HF_GUN_SET_PROJECTILE) m->gunRound[s] = set->projectile;
    if (set->what & HF_GUN_SET_SOUND) m->gunShotSound[s] = set->sound_shot;
}

/* SDK 124, fixed_gun_set, and the calls for one value each that came before it. */
static int KitGunSetAs(HfMod* mod, const char* call, uint32_t entity, uint32_t gun, const HfFixedGunSet* set)
{
    const char* why = (set->what & HF_GUN_SET_RATE) && !(set->rate == 0 || AiIn(set->rate, 1, 6000)) ? "rounds a minute 1 .. 6000, or 0 for the gun's own"
        : (set->what & HF_GUN_SET_SPREAD) && !AiIn(set->spread, -1e6f, 30) ? "degrees 0 .. 30, or negative for the gun's own"
        : !set->what || (set->what & ~(HF_GUN_SET_SOUND * 2 - 1)) ? "what: HF_GUN_SET_ bits" : NULL;
    if (why) { ApiLog(mod, "%s: refused: %s", call, why); return 1; }
    return KitEachGun(mod, call, entity, gun, set, KitGunSet);
}

static int ApiFixedGunSet(HfMod* mod, uint32_t entity, uint32_t gun, const HfFixedGunSet* set)
{
    if (set == NULL || set->size < sizeof *set) { ApiLog(mod, "fixed_gun_set: refused: no HfFixedGunSet or its size"); return 1; }
    return KitGunSetAs(mod, "fixed_gun_set", entity, gun, set);
}

/* SDK 93, fixed_gun_sound: one shot's sound on this machine, for a round the mod fires itself. 0 done. */
static int ApiFixedGunSound(HfMod* mod, uint32_t entity, uint32_t gun)
{
    if (!WcGameThread(mod, "fixed_gun_sound") || MvInDrive(mod, "fixed_gun_sound")) return 1;
    uint32_t shot = 0;
    float rate = 0;
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = MvUnitOf(entity);
    if (m != NULL) KitInit(m); /* its sounds_of weapon's events are read here */
    for (LONG i = 0; m != NULL && i < g_kitGunCount; i++)
    {
        const KitGun* g = &g_kitGuns[i];
        if (g->orphan || g->def.entity != g_mvDefs[m->def - 1].def.entity || g->slot != gun - 1) continue;
        shot = KitShotSound(m, g);
        rate = m->gunRate[g->slot] > 0 ? m->gunRate[g->slot] : g->def.fire_rate;
    }
    ReleaseSRWLockExclusive(&g_mvLock);
    if (shot == 0) { ApiLog(mod, "fixed_gun_sound: unit %u has no gun %u, or it has no shot sound", entity, gun); return 1; }
    MvSoundCycling(entity, shot, rate > 0 ? 60.0f / rate : 0);
    return 0;
}

static int ApiFixedGunLock(HfMod* mod, uint32_t entity, uint32_t gun, uint32_t locked)
{
    return KitGunSetAs(mod, "fixed_gun_lock", entity, gun, &(HfFixedGunSet){.what = HF_GUN_SET_LOCKED, .locked = locked});
}

static int ApiFixedGunRate(HfMod* mod, uint32_t entity, uint32_t gun, float rate)
{
    return KitGunSetAs(mod, "fixed_gun_rate", entity, gun, &(HfFixedGunSet){.what = HF_GUN_SET_RATE, .rate = rate});
}

/* SDK 86, fixed_gun_spread: the cone its rounds scatter in from now on; negative back to the gun's own. */
static int ApiFixedGunSpread(HfMod* mod, uint32_t entity, uint32_t gun, float degrees)
{
    return KitGunSetAs(mod, "fixed_gun_spread", entity, gun, &(HfFixedGunSet){.what = HF_GUN_SET_SPREAD, .spread = degrees});
}

#define MV_HOLD_API ApiFixedGunLock, ApiFixedGunRate, ApiMoverHold /* SDK 66, at the end of the table */

/* SDK 67: the mod's store (a battery, a magazine of its own) sets what is left; firing still counts it down. */
static int ApiFixedGunSetRounds(HfMod* mod, uint32_t entity, uint32_t gun, uint32_t rounds)
{
    return KitGunSetAs(mod, "fixed_gun_set_rounds", entity, gun, &(HfFixedGunSet){.what = HF_GUN_SET_ROUNDS, .rounds = rounds});
}

/* Why a zone can't follow the part it names (SDK 97), or NULL. */
static const char* ZnPartRefusal(const HfDamageZoneDef* d)
{
    const int joint = d->joint && d->joint[0];
    if (!d->leg && !joint) return NULL;
    if (d->strike_damage != 0) return "a rotor (strike_damage) can't follow a joint or a leg";
    if (d->leg && joint) return "a joint and a leg: name one";
    return d->leg > HF_LEGS_MAX ? "leg 1 .. HF_LEGS_MAX, add_legs' legs[] counted from 1" : NULL;
}

static const char* ZnRefusal(const HfMod* mod, const HfDamageZoneDef* in, HfDamageZoneDef* d)
{
    if (in == NULL || in->size < HF_DAMAGE_ZONE_DEF_SIZE_86 || in->entity == 0) return "no HfDamageZoneDef, its size or its entity";
    memset(d, 0, sizeof *d);
    memcpy(d, in, in->size < sizeof *d ? in->size : sizeof *d);
    d->size = sizeof *d;
    if (d->radius == 0) d->radius = 0.5f;
    if (d->health == 0) d->health = 500;
    if (d->scale == 0) d->scale = 1;
    if (d->sink == 0) d->sink = 5;
    if (d->spin == 0) d->spin = 60;
    if (d->slow == 0) d->slow = 0.4f;
    if (d->burn == 0) d->burn = 50;
    if (!KitDefOf(d->entity)) return "add_mover it first";
    const char* part = ZnPartRefusal(d);
    if (part) return part;
    if (d->effect > HF_ZONE_GUN_OUT || !AiIn(d->slow, 0, 1) || !AiIn(d->burn, 1, 100000) || !AiIn(d->radius, 0.05f, 20) || d->health < 1 || d->health > 1000000 || !AiIn(d->scale, -1, 10) ||
        !AiIn(d->sink, 0.5f, 30) || !AiIn(d->spin, -720, 720) || !AiIn(d->strike_damage, 0, 1) || !AiIn(d->strike_speed, 0, 50) || d->armor > 10)
        return "effect PLAIN .. GUN_OUT, slow 0 .. 1, burn 1 .. 100000, radius 0.05 .. 20, health 1 .. 1000000, scale -1 .. 10, sink 0.5 .. 30, spin -720 .. 720, strike_damage 0 .. 1, strike_speed 0 .. 50, armor 0 .. 10";
    return KitSlot(mod, d->entity, 1) >= MV_ZONE_SLOTS ? "24 zones on that mover already" : NULL;
}

/* SDK 47, add_damage_zone: the zone's id (1 and up), or 0 refused (the log says why). */
static uint32_t ApiAddDamageZone(HfMod* mod, const HfDamageZoneDef* in)
{
    HfDamageZoneDef d;
    const char* why = ZnRefusal(mod, in, &d);
    if (why) { ApiLog(mod, "add_damage_zone: refused: %s", why); return 0; }
    if (MvInDrive(mod, "add_damage_zone")) return 0;
    const uint32_t node = d.joint && d.joint[0] ? WcIdString32(d.joint) : 0;
    d.joint = NULL; /* the mod's string may go with it */
    AcquireSRWLockExclusive(&g_kitAddLock);
    const uint32_t slot = KitSlot(mod, d.entity, 1);
    const LONG at = g_kitZoneCount, orphan = KitOrphan(mod, d.entity, 1);
    int full = orphan < 0 && at >= KIT_ZONES;
    const int taken = slot >= (1 ? MV_ZONE_SLOTS : MV_KIT_SLOTS);
    if (orphan >= 0)
    {
        const KitZone zone = {mod, d, slot, 0, NULL, node};
        AcquireSRWLockExclusive(&g_mvLock);
        if (g_kitZones[orphan].orphan) g_kitZones[orphan] = zone;
        else full = (g_kitZones[orphan].next = (KitZone*)SlotKeep(NULL, &zone, sizeof zone)) == NULL;
        ReleaseSRWLockExclusive(&g_mvLock);
    }
    else if (!full && !taken)
    {
        g_kitZones[at] = (KitZone){mod, d, slot, 0, NULL, node};
        MemoryBarrier();
        InterlockedExchange(&g_kitZoneCount, at + 1);
    }
    ReleaseSRWLockExclusive(&g_kitAddLock);
    if (full) { ApiLog(mod, "add_damage_zone: refused: %d zones already", KIT_ZONES); return 0; }
    if (taken) { ApiLog(mod, "add_damage_zone: refused: that mover has all its zones already"); return 0; }
    static const char* const kEffect[] = {"plain", "engine", "control", "slow", "fire", "gun out"};
    ApiLog(mod, "add_damage_zone(%016llx): zone %u, %s, %.2f m at %.2f %.2f %.2f, %d health, x%.2f to the vehicle", (unsigned long long)d.entity, slot + 1,
        kEffect[d.effect], (double)d.radius, (double)d.center[0], (double)d.center[1], (double)d.center[2], d.health, (double)(d.scale < 0 ? 0 : d.scale));
    return slot + 1;
}

/* The unit's kit zone in a slot, or NULL. */
static const KitZone* ZnOfSlot(const MvUnit* m, uint32_t slot)
{
    for (LONG i = 0; i < g_kitZoneCount; i++)
        if (g_kitZones[i].def.entity == g_mvDefs[m->def - 1].def.entity && g_kitZones[i].slot == slot) return &g_kitZones[i];
    return NULL;
}

/* The half of a leg zone that took more damage. */
static uint32_t ZnHalfOf(const MvUnit* m, uint32_t slot)
{
    const int32_t lower = m->kitInit & KIT_ZONE_BIT(slot) ? m->znHalf[slot] : 0;
    if (lower == 0) return 0;
    return lower > 0 ? HF_LEG_LOWER : HF_LEG_UPPER;
}

static uint32_t ApiZoneState(HfMod* mod, uint32_t entity, uint32_t zone, HfZoneState* out)
{
    if (out == NULL || out->size < HF_ZONE_STATE_SIZE_47 || zone == 0 || zone > MV_ZONE_SLOTS) return 0;
    if (MvInDrive(mod, "zone_state")) return 0;
    AcquireSRWLockShared(&g_mvLock);
    const MvUnit* m = MvUnitOf(entity);
    const KitZone* z = m != NULL ? ZnOfSlot(m, zone - 1) : NULL;
    if (z != NULL)
    {
        const int32_t hp = m->kitInit & KIT_ZONE_BIT(zone - 1) ? m->znHealth[zone - 1] : z->def.health;
        const HfZoneState now = {out->size, hp, z->def.health, hp == 0, ZnHalfOf(m, zone - 1)};
        memcpy(out, &now, out->size < sizeof now ? HF_ZONE_STATE_SIZE_47 : sizeof now);
    }
    ReleaseSRWLockShared(&g_mvLock);
    return z != NULL;
}

/* Makes the unit's zone (0: all) whole; the effects of zones still broken stay. 1 when it had one. */
static int ZnRepair(MvUnit* m, uint32_t zone)
{
    int found = 0;
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    KitInit(m);
    for (LONG i = 0; i < g_kitZoneCount; i++)
        if (g_kitZones[i].def.entity == resource && (!zone || g_kitZones[i].slot == zone - 1)) { m->znHealth[g_kitZones[i].slot] = g_kitZones[i].def.health; m->znHalf[g_kitZones[i].slot] = 0; found = 1; }
    m->znSink = m->znSpin = m->znSlow = m->znBurn = 0;
    m->znGunsOut = 0;
    for (LONG i = 0; i < g_kitZoneCount; i++)
        if (g_kitZones[i].def.entity == resource && m->znHealth[g_kitZones[i].slot] == 0) ZnBreak(m, &g_kitZones[i]);
    return found;
}

static int ApiRepairZones(HfMod* mod, uint32_t entity, uint32_t zone)
{
    if (MvInDrive(mod, "repair_zones")) return 1;
    AcquireSRWLockExclusive(&g_mvLock);
    MvUnit* m = MvUnitOf(entity);
    const int found = m != NULL && ZnRepair(m, zone);
    ReleaseSRWLockExclusive(&g_mvLock);
    if (!found) ApiLog(mod, "repair_zones: unit %u has no such zone", entity);
    return !found;
}

static void ZnForget(const HfMod* mod)
{
    for (LONG i = 0; i < g_kitZoneCount; i++)
    {
        KitZone* z = &g_kitZones[i];
        KitZone* next = z->next;
        if (next != NULL && next->mod == mod) { free(next); z->next = next = NULL; }
        if (z->mod != mod || z->orphan) continue;
        z->orphan = 1;
        if (next != NULL) { *z = *next; free(next); }
    }
}

/* MvForget's part for the guns and zones: a waiting definition moves in; else they stop, and keep their slots for the
 * mod set up again. Under g_mvLock. */
static void KitForget(const HfMod* mod)
{
    for (LONG i = 0; i < g_kitGunCount; i++)
    {
        KitGun* g = &g_kitGuns[i];
        KitGun* next = g->next;
        if (next != NULL && next->mod == mod) { free(next); g->next = next = NULL; }
        if (g->mod != mod || g->orphan) continue;
        g->orphan = 1;
        if (next != NULL) { *g = *next; free(next); }
    }
    ZnForget(mod);
}

#define MV_KIT_API ApiAddFixedGun, ApiFixedGunState, ApiFixedGunRefill, ApiAddDamageZone, ApiZoneState, ApiRepairZones
