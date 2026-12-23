/* When a root-writing mover may start on a unit the game delivers (docs/modding/movers.md "start_delay"). Included by
 * movers.c before MvUnitTick. */

/* 1 when a record of the TransportComponent manager (mappings/globals.json, TransportManager) has the entity as its cargo.
 * The game's detach (0x6DAB90) puts its "no entity" there as it lets go. */
static int MvCargoOf(uintptr_t manager, uint32_t entity)
{
    uint32_t count = 0;
    uintptr_t records = 0;
    if (!manager || SafeRead(manager + 8, &count, 4) || SafeRead(manager + 0x40, &records, 8) || !records) return 0;
    for (uint32_t i = 0; i < count && i < 1024; i++)
    {
        uint32_t cargo = 0;
        if (SafeRead(records + (uintptr_t)i * 0x40 + 8, &cargo, 4)) return 0;
        if (cargo == entity) return 1;
    }
    return 0;
}

static int MvCarried(uint32_t entity)
{
    const uintptr_t global = ApiGlobal(&g_mvMod, "TransportManager");
    uintptr_t manager = 0;
    return global && !SafeRead(global, &manager, 8) && MvCargoOf(manager, entity);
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
 * ground. A root-writing mover starts only once no transport holds it and its root holds still between two samples: under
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
