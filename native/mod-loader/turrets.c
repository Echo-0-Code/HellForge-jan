/* SDK 37, 39 and 41: turrets (docs/modding/turrets.md, hellforge_turret.h). add_turret is a set of deferred field edits on
 * the game's own records, so the game's turret AI keeps doing the aiming and firing: HellForge never aims a turret
 * itself. The edits go through set_field and mount, so a vanilla entity's shared record is refused there, as for any
 * mod. Included by world_calls.c after movers.c (AiIn). */

#define TR_DEFS 64

typedef struct TrDef { HfMod* mod; HfTurretDef def; int gunDone, gone; struct TrDef* next; } TrDef; /* gone: its mod was taken out; next: live_slots.c */
static TrDef g_trDefs[TR_DEFS];
static volatile LONG g_trDefCount;
static void TrLiveStart(void); /* turrets_live.c */
static void TsStart(const HfTurretDef* d); /* turrets_seat.c */
static int TrGone(const TrDef* t) { return t->gone || ModGone(t->mod); }

/* One field edit by the mappings' names: 0 queued, 1 refused (set_field logs why). */
static int TrSet(HfMod* mod, uint64_t entity, const char* component, const char* name, uint16_t element, uint32_t type, double value)
{
    const SdkComponent* c = SdkComponentNamed(component);
    const SdkField* f = SdkFieldNamed(c, name);
    if (f == NULL) { ApiLog(mod, "add_turret: HellForge has no mappings for %s.%s", component, name); return 1; }
    const uint16_t size = (uint16_t)TypeSize(type);
    const HfField field = {c->component, c->layout, (uint16_t)(f->offset + element * size), size, type, 0};
    const HfValue v = {type, value, 0};
    return ApiSetField(mod, entity, &field, &v);
}

static int TrF(HfMod* mod, uint64_t entity, const char* component, const char* name, float value)
{
    return value != 0 ? TrSet(mod, entity, component, name, 0, HF_TYPE_F32, value) : 0;
}

/* A limit pair: both 0 keep the game's; else within -bound .. bound, min below max. */
static int TrLimit(float lo, float hi, float bound)
{
    return (lo == 0 && hi == 0) || (AiIn(lo, -bound, bound) && AiIn(hi, -bound, bound) && lo < hi);
}

static int TrSpans(const HfTurretDef* d)
{
    const struct { float v, lo, hi; } spans[] = {
        {d->yaw_speed, 0, 1440}, {d->pitch_speed, 0, 1440}, {d->body_turn_speed, 0, 1440}, {d->pitch_coupling, 0, 10},
        {d->body_turn_accel, 0, 10000}, {d->body_turn_decel, 0, 10000},
        {d->range, 0, 1000}, {d->side_range, 0, 1000}, {d->rear_range, 0, 1000}, {d->aim_spring, 0, 1000},
        {d->aim_damping, 0, 1000}, {d->fire_rate, 0, 6000}};
    for (size_t i = 0; i < sizeof spans / sizeof spans[0]; i++) if (!AiIn(spans[i].v, spans[i].lo, spans[i].hi)) return 0;
    return 1;
}

/* SDK 63: a trigger needs a host and the slot the game fires on that button (gunner: left slot 0, right slot 1). */
static int TrTriggerFits(const HfTurretDef* d)
{
    if (d->trigger == 0) return 1;
    return d->host && ((d->trigger == HF_TRIGGER_FIRE && d->mount_slot == 0) || (d->trigger == HF_TRIGGER_ALT && d->mount_slot == 1));
}

static int TrHostFits(const HfTurretDef* d)
{
    if (d->face > HF_FACE_AWAY || !TrTriggerFits(d)) return 0;
    if (d->host == 0) return !d->mount_slot && !d->attach_node && !d->seat;
    return d->mount_slot <= 4 && d->host != d->entity && d->face == HF_FACE_GAME;
}

/* A seat for PLAYER and BOTH, none for AI and CUSTOM; side and rear sight only shorter than range. */
static int TrAimerFits(const HfTurretDef* d)
{
    const int seated = d->aimer == HF_AIM_PLAYER || d->aimer == HF_AIM_BOTH;
    if (d->aimer > HF_AIM_CUSTOM || (seated != (d->seat != 0))) return 0;
    if (!seated && d->aimer != HF_AIM_AI) return !d->range && !d->side_range && !d->rear_range;
    return d->range ? d->side_range <= d->range && d->rear_range <= d->range : !d->side_range && !d->rear_range;
}

static const char* TrRefusal(const HfTurretDef* in, HfTurretDef* d)
{
    if (in == NULL || in->size < offsetof(HfTurretDef, face) || in->entity == 0)
        return "no HfTurretDef, its entity, or an SDK 37 one (rebuild the mod with SDK 39 or later)";
    memset(d, 0, sizeof *d);
    memcpy(d, in, in->size < sizeof *d ? in->size : sizeof *d);
    if (!TrHostFits(d)) return "mount_slot 0 .. 4 on a host that is not the turret; mount_slot, attach_node, seat and trigger need a host; face GAME or AWAY, "
                                "AWAY without a host; trigger FIRE on mount_slot 0, ALT on mount_slot 1";
    if (!TrAimerFits(d))
        return "aimer AI, PLAYER, BOTH or CUSTOM; a seat with PLAYER and BOTH only; ranges only for AI and BOTH, side and rear no longer than range";
    if (!AiIn(d->face_yaw, -180, 180) || (d->face_yaw != 0 && d->face != HF_FACE_AWAY)) return "face_yaw -180 .. 180, with HF_FACE_AWAY";
    if (d->hold_seats && (d->aimer != HF_AIM_BOTH || !d->host)) return "hold_seats with HF_AIM_BOTH and a host";
    if (!TrSpans(d) || d->rounds > 2047)
        return "turn speeds 0 .. 1440 deg/s, pitch_coupling 0 .. 10, ranges 0 .. 1000 m, aim 0 .. 1000, fire_rate 0 .. 6000, rounds 0 .. 2047";
    if (!TrLimit(d->yaw_min, d->yaw_max, 180) || !TrLimit(d->pitch_min, d->pitch_max, 90))
        return "yaw limits -180 .. 180, pitch limits -90 .. 90, each min below its max (both 0 keep the game's)";
    return NULL;
}

/* The host's mount slot, node and (SDK 63) side. MountInfo is 0x18 bytes: +0x08 the node, +0x0C the side (0 none,
 * 1 right, 2 left), so the side is the u32 after slotN_attach_node. The game reads the side only to count the host's
 * marked slots (seat_count_sided_mounts a82d20, game-code/VEHICLE-GUNNER-TRIGGERS.md): two marked, a gunner's left
 * button fires wield slot 0 and the right one slot 1. The values follow the Maelstrom's (slot 0 left, slot 1 right). */
static int TrMount(HfMod* mod, const HfTurretDef* d)
{
    char node[32];
    if (!d->host) return 0;
    snprintf(node, sizeof node, "slot%u_attach_node", d->mount_slot);
    const int side = d->trigger ? TrSet(mod, d->host, "Mount", node, 1, HF_TYPE_U32, d->trigger == HF_TRIGGER_FIRE ? 2 : 1) : 0;
    return ApiMount(mod, d->host, d->mount_slot, d->entity) | side |
        (d->attach_node ? TrSet(mod, d->host, "Mount", node, 0, HF_TYPE_U32, d->attach_node) : 0);
}

/* Turning, limits and aim, on the entity that aims. */
static int TrAim(HfMod* mod, const HfTurretDef* d)
{
    const uint64_t e = d->entity;
    int failed = TrF(mod, e, "Turret", "yaw_speed", d->yaw_speed) | TrF(mod, e, "Turret", "pitch_speed", d->pitch_speed) |
        TrF(mod, e, "Turret", "pitch_yaw_coupling", d->pitch_coupling) | TrF(mod, e, "Rotation", "rotation_turn_speed", d->body_turn_speed) |
        TrF(mod, e, "Rotation", "rotation_acceleration", d->body_turn_accel) | TrF(mod, e, "Rotation", "rotation_deceleration", d->body_turn_decel) |
        TrF(mod, e, "Targeting", "aim_spring", d->aim_spring) | TrF(mod, e, "Targeting", "aim_damping", d->aim_damping);
    if (d->yaw_min != 0 || d->yaw_max != 0)
        failed |= TrSet(mod, e, "Turret", "yaw_min", 0, HF_TYPE_F32, d->yaw_min) | TrSet(mod, e, "Turret", "yaw_max", 0, HF_TYPE_F32, d->yaw_max);
    if (d->pitch_min != 0 || d->pitch_max != 0)
        failed |= TrSet(mod, e, "Turret", "pitch_min", 0, HF_TYPE_F32, d->pitch_min) | TrSet(mod, e, "Turret", "pitch_max", 0, HF_TYPE_F32, d->pitch_max);
    return failed;
}

/* The range the sensor had before a PLAYER or CUSTOM definition of this mod shut it: the mod's own last one, else the game's.
 * 0: the mod never set it. */
static float TrRangeBefore(const HfMod* mod, uint64_t entity, const char* name)
{
    const SdkComponent* c = SdkComponentNamed("SensorEye");
    const SdkField* f = SdkFieldNamed(c, name);
    float range = 0;
    AcquireSRWLockExclusive(&g_fieldsLock);
    for (int i = g_editCount - 1; f != NULL && i >= 0 && !(range > 0); i--)
    {
        const FieldEdit* e = &g_edits[i];
        if (e->mod != mod || e->live || e->kind != EDIT_SET || e->entity != entity || e->component != c || e->field->offset != f->offset) continue;
        memcpy(&range, e->value, sizeof range);
        if (!(range > 0) && e->hasBefore) memcpy(&range, e->before, sizeof range);
    }
    ReleaseSRWLockExclusive(&g_fieldsLock);
    return range > 0 ? range : 0;
}

/* Its sight: one range all round unless side or rear is shorter. PLAYER and CUSTOM shut the sight rather than the
 * behaviour: the behaviour also deploys, animates and feeds the gun, which a seat or a mod still needs. */
static int TrSight(HfMod* mod, const HfTurretDef* d)
{
    const uint64_t e = d->entity;
    const int blind = d->aimer == HF_AIM_PLAYER || d->aimer == HF_AIM_CUSTOM;
    if (blind)
        return TrSet(mod, e, "SensorEye", "range", 0, HF_TYPE_F32, 0) | TrSet(mod, e, "SensorEye", "side_range", 0, HF_TYPE_F32, 0) |
            TrSet(mod, e, "SensorEye", "rear_range", 0, HF_TYPE_F32, 0);
    if (!d->range)
        return TrF(mod, e, "SensorEye", "range", TrRangeBefore(mod, e, "range")) | TrF(mod, e, "SensorEye", "side_range", TrRangeBefore(mod, e, "side_range")) |
            TrF(mod, e, "SensorEye", "rear_range", TrRangeBefore(mod, e, "rear_range"));
    return TrF(mod, e, "SensorEye", "range", d->range) | TrF(mod, e, "SensorEye", "side_range", d->side_range ? d->side_range : d->range) |
        TrF(mod, e, "SensorEye", "rear_range", d->rear_range ? d->rear_range : d->range);
}

/* The magazine, from add_turret. Fire rate and projectile wait for the data (TrGunReady): which weapon record the gun
 * has, a beam's or a projectile's, says where they go. */
static int TrGun(HfMod* mod, const HfTurretDef* d)
{
    const uint64_t gun = d->gun ? d->gun : d->entity;
    return d->rounds ? TrSet(mod, gun, "WeaponMagazine", "capacity", 0, HF_TYPE_U32, d->rounds) : 0;
}

/* What the gun lacks for its settings, or NULL. */
static const char* TrGunLacks(const HfTurretDef* d, int beam, int shots)
{
    if (d->projectile && !shots) return "projectile weapon";
    return d->fire_rate && !beam && !shots ? "weapon" : NULL;
}

static void TrGunEdits(TrDef* t)
{
    const HfTurretDef* d = &t->def;
    const uint64_t gun = d->gun ? d->gun : d->entity;
    uint32_t stride = 0;
    const int beam = ComponentRecordOf("BeamWeaponComponentData", gun, &stride, 1) != 0;
    const int shots = ComponentRecordOf("ProjectileWeaponComponentData", gun, &stride, 1) != 0;
    const char* lacks = TrGunLacks(d, beam, shots);
    t->gunDone = 1;
    if (d->fire_rate && beam) TrSet(t->mod, gun, "BeamWeapon", "fire_rate", 0, HF_TYPE_I32, (double)(int32_t)(d->fire_rate + 0.5f));
    else if (d->fire_rate && shots) TrSet(t->mod, gun, "ProjectileWeapon", "fire_rate", 1, HF_TYPE_F32, d->fire_rate);
    if (d->projectile && shots) TrSet(t->mod, gun, "ProjectileWeapon", "projectile", 0, HF_TYPE_U32, d->projectile);
    if (lacks) ApiLog(t->mod, "add_turret(%016llx): its gun %016llx has no %s record, so some settings were not set", (unsigned long long)d->entity, (unsigned long long)gun, lacks);
}

/* hellforge_modloader.c's Fire, when the entity data is in: each turret's gun edits, once. */
static void TrGunReady(void)
{
    for (LONG i = 0; i < g_trDefCount && i < TR_DEFS; i++)
        if (g_trDefs[i].def.entity && !g_trDefs[i].gunDone && !TrGone(&g_trDefs[i])) TrGunEdits(&g_trDefs[i]);
}

/* SDK 54: add_turret again for an entity the mod made a turret, on the game thread: the definition replaced in its slot
 * and its aim, sight and gun edits made again. Its mount stays (host, slot and node). Under the add lock: NULL, or why. */
static const char* TrRedefine(HfMod* mod, LONG slot, const HfTurretDef* d)
{
    TrDef* t = &g_trDefs[slot];
    if (t->mod != mod) return "it is a turret already (another mod's)";
    if (g_gameThread == 0 || GetCurrentThreadId() != g_gameThread) return "it is a turret already (redefine it on the game thread)";
    if (t->def.host != d->host || t->def.mount_slot != d->mount_slot || t->def.attach_node != d->attach_node || t->def.trigger != d->trigger)
        return "a redefinition keeps host, mount_slot, attach_node and trigger";
    t->def = *d;
    t->gunDone = 0;
    return NULL;
}

/* A redefinition's edits made again (after the add lock: they log and queue), or its refusal. 0 done, 1 refused. */
static int TrRedone(HfMod* mod, LONG slot, const HfTurretDef* d, const char* why)
{
    if (why) { ApiLog(mod, "add_turret(%016llx): refused: %s", (unsigned long long)d->entity, why); return 1; }
    TsStart(d);
    if (g_fired[HF_EVENT_ENTITIES_READY]) TrGunEdits(&g_trDefs[slot]);
    const int failed = TrAim(mod, d) | TrSight(mod, d) | TrGun(mod, d);
    ApiLog(mod, "add_turret(%016llx): redefined: turns %.0f / %.0f deg/s, sees %.0f m, %.0f a minute, %u rounds%s", (unsigned long long)d->entity,
        (double)d->yaw_speed, (double)d->pitch_speed, (double)d->range, (double)d->fire_rate, d->rounds, failed ? "; some settings were refused (lines above)" : "");
    return 0;
}

/* The turret of a mod taken out, or of the version before the one being set up, taken by `fresh`'s mod: at once, or once
 * that version is out. The old edits go with their mod, so all of them are made anew. NULL, or why not. */
static const char* TrTake(LONG slot, const TrDef* fresh)
{
    TrDef* t = &g_trDefs[slot];
    if (TrGone(t)) return SlotPut(fresh->mod, t, fresh, sizeof *t, NULL);
    TrDef* next = (TrDef*)SlotKeep(t->next, fresh, sizeof *fresh);
    if (next == NULL) return "out of memory";
    t->next = next;
    return NULL;
}

/* A mod taken out live, on the game thread: a new version's waiting definition moves in, else its units turn no more. */
static void TrForget(const HfMod* mod)
{
    for (LONG i = 0; i < g_trDefCount && i < TR_DEFS; i++)
    {
        TrDef* t = &g_trDefs[i];
        TrDef* next = t->next;
        if (next != NULL && next->mod == mod) { free(next); t->next = next = NULL; }
        if (t->mod != mod || t->gone) continue;
        t->gone = 1;
        if (next != NULL) { *t = *next; free(next); }
    }
}

/* `fresh` in its entity's slot: a new one, one TrTake takes over, or the mod's own redefined (*redone its place, else
 * -1). NULL, or why not. */
static const char* TrPut(const TrDef* fresh, LONG* redone)
{
    /* Readers walk g_trDefs up to the count without a lock, so a slot is written whole before the count covers it. */
    static SRWLOCK addLock = SRWLOCK_INIT;
    AcquireSRWLockExclusive(&addLock);
    const LONG count = g_trDefCount;
    LONG at = 0;
    while (at < count && g_trDefs[at].def.entity != fresh->def.entity) at++;
    const int mine = at < count && !TrGone(&g_trDefs[at]) && !SlotWaits(g_trDefs[at].mod, fresh->mod);
    const char* why = mine ? TrRedefine(fresh->mod, at, &fresh->def) : at >= TR_DEFS ? "mods have every turret there is room for" : NULL;
    if (at == count && !why)
    {
        g_trDefs[at] = *fresh;
        InterlockedExchange(&g_trDefCount, at + 1);
    }
    ReleaseSRWLockExclusive(&addLock);
    *redone = mine ? at : -1;
    return at < count && !mine ? TrTake(at, fresh) : why;
}

/* SDK 37 and 39, add_turret: the turret's settings, as deferred edits of its records (hellforge_turret.h). From
 * hellforge_mod_init, so a mod's own entity gets records of its own to edit. SDK 54: again on the game thread, it
 * replaces them (a 0 keeps the value set before). 0 done, 1 refused (the log says why). */
static int ApiAddTurret(HfMod* mod, const HfTurretDef* in)
{
    HfTurretDef d;
    const char* why = TrRefusal(in, &d);
    if (why) { ApiLog(mod, "add_turret: refused: %s", why); return 1; }
    TrDef fresh = {mod, d, g_fired[HF_EVENT_ENTITIES_READY] != 0, 0, NULL};
    LONG redone;
    why = TrPut(&fresh, &redone);
    if (why || redone >= 0) return TrRedone(mod, redone, &d, why);
    TrLiveStart(), TsStart(&d);
    if (g_fired[HF_EVENT_ENTITIES_READY]) TrGunEdits(&fresh);
    const int failed = TrMount(mod, &d) | TrAim(mod, &d) | TrSight(mod, &d) | TrGun(mod, &d);
    static const char* aimers[] = {"the game's AI", "the seated player", "the seated player, else the AI", "the mod's code"};
    ApiLog(mod, "add_turret(%016llx): aimed by %s, turns %.0f / %.0f deg/s, sees %.0f m (0 = the game's), %.0f a minute%s%s",
        (unsigned long long)d.entity, aimers[d.aimer], (double)d.yaw_speed, (double)d.pitch_speed, (double)d.range, (double)d.fire_rate,
        d.host ? ", on a host's mount slot" : d.face == HF_FACE_AWAY ? ", facing away from its caller" : "", failed ? "; some settings were refused (lines above)" : "");
    if (d.seat && d.aimer != HF_AIM_BOTH) ApiLog(mod, "add_turret(%016llx): seat %u kept; seats aim turrets from a later SDK", (unsigned long long)d.entity, d.seat);
    return 0;
}

/* The table's entries from SDK 37 on (ApiInit). */
#define TR_API ApiAddTurret
static int ApiTurretHold(HfMod* mod, uint32_t entity, uint32_t hold); /* turrets_seat.c */
