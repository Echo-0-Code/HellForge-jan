/* When a root-writing mover may start on a unit the game delivers (docs/modding/movers.md "start_delay"). Included by
 * movers.c before MvUnitTick. */

/* 1 when a Pelican has the entity as its cargo: a record of the TransportComponent manager (mappings/globals.json,
 * TransportManager) names it, and the record's owner is in `shuttles`, the VehicleShuttle manager (DropAnchors), which has
 * every Pelican and nothing else. The game's detach (0x6DAB90) puts its "no entity" in a Pelican's record as it lets go.
 * Hellpods are transports too, but keep what they brought as their cargo for good, long after they are down. */
static int MvCargoOf(uintptr_t manager, uintptr_t shuttles, uint32_t entity)
{
    uint32_t count = 0;
    uintptr_t records = 0, owners = 0;
    if (!manager || !shuttles || SafeRead(manager + 8, &count, 4) || SafeRead(manager + 0x40, &records, 8) || !records ||
        SafeRead(manager + 0x38, &owners, 8) || !owners) return 0;
    for (uint32_t i = 0; i < count && i < 1024; i++)
    {
        uint32_t cargo = 0, carrier = 0, row = 0;
        uintptr_t owner = 0;
        if (SafeRead(records + (uintptr_t)i * 0x40 + 8, &cargo, 4)) return 0;
        if (cargo != entity || SafeRead(owners + (uintptr_t)i * 8, &owner, 8) || !owner || SafeRead(owner + 8, &carrier, 4)) continue;
        if (GameMapFind(shuttles + 0x30, carrier, 8, 4, &row)) return 1;
    }
    return 0;
}

static int MvCarried(uint32_t entity)
{
    const uintptr_t global = ApiGlobal(&g_mvMod, "TransportManager"), anchors = ApiGlobal(&g_mvMod, "DropAnchors");
    uintptr_t manager = 0, shuttles = 0;
    return global && anchors && !SafeRead(global, &manager, 8) && !SafeRead(anchors, &shuttles, 8) && MvCargoOf(manager, shuttles, entity);
}

static const MvSet* g_mvSetting; /* inside entity_set_down: how the unit is set down */
static uint32_t g_mvPlacing; /* 1 inside a mod's entity_spawn (entity_spawn.c): the spawn event comes before it returns */

/* A unit a mod set down with entity_spawn has no fall to wait out, and one on wheels that roll freely never comes to rest
 * on uneven ground: the Ark slid 51 m in 22 s before MvLanded took it (run 119f). It starts as soon as its body is there,
 * and through it, so no root is written; one without a body starts after a landing sample's time. */
static int MvPlaced(MvUnit* m, float dt)
{
    if (MvCarried(m->entity)) { m->placed = 0; return 0; } /* a transport took it: it lands as others do */
    m->landWait += dt;
    if (HvReady() && HvChassis(m)) { m->sinceSolid = MV_SOLID_S; return 1; } /* MvSolidCheck takes the body this update */
    return m->landWait >= MV_LAND_S;
}

/* A drop pod or Pelican still carries a unit after start_delay: roots written then fight its fall, and it falls through the
 * ground. A root-writing mover starts only once no Pelican holds it and its root holds still between two samples: under
 * a hovering Pelican the root holds still too. A sentry stays its pod's child for good, so its parent says nothing. */
static int MvLanded(MvUnit* m, const MvDef* def, float dt)
{
    m->landWait += dt;
    if (m->landWait <= MV_LAND_MAX_S && MvCarried(m->entity))
    {
        m->landOk = 0; /* let go of, it falls: its samples start again */
        if (!m->landTold++) ApiLog(def->mod, "mover: unit %u waits: a Pelican still carries it (at %.1f %.1f %.1f)", m->entity, (double)m->pos[0], (double)m->pos[1], (double)m->pos[2]);
        return 0;
    }
    if (!m->landOk) { memcpy(m->landAt, m->pos, 12); m->landOk = 1; m->landAge = 0; return 0; }
    if ((m->landAge += dt) < MV_LAND_S) return 0;
    const float d[3] = {m->pos[0] - m->landAt[0], m->pos[1] - m->landAt[1], m->pos[2] - m->landAt[2]};
    const float moved = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    memcpy(m->landAt, m->pos, 12);
    m->landAge = 0;
    if (moved < MV_LAND_M) return 1;
    if (m->landWait > MV_LAND_MAX_S)
    {
        ApiLog(def->mod, "mover: unit %u still moves %.1f m in %.1f s after %.0f s; HellForge moves it anyway", m->entity, (double)moved, (double)MV_LAND_S, (double)m->landWait);
        return 1;
    }
    if (!m->landTold++) ApiLog(def->mod, "mover: unit %u waits: the game still moves it (%.1f m in %.1f s, at %.1f %.1f %.1f)", m->entity, (double)moved, (double)MV_LAND_S, (double)m->pos[0], (double)m->pos[1], (double)m->pos[2]);
    return 0;
}
