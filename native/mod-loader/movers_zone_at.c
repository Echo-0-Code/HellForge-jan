/* Which damage zone a hit lands in (ZnAt). Included by movers_kit.c before ZnCount. */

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

/* The first zone of the unit a hit at p lands in, a broken one only where no whole one is behind it, or NULL. half: which
 * half of a leg (HF_LEG_UPPER, _LOWER), else 0. */
static const KitZone* ZnAt(const MvUnit* m, const float p[3], const float local[3], uint32_t* half)
{
    const uint64_t resource = g_mvDefs[m->def - 1].def.entity;
    const KitZone* broken = NULL;
    uint32_t at = 0, brokenHalf = 0;
    for (LONG i = 0; i < g_kitZoneCount; i++, at = 0)
    {
        const KitZone* z = &g_kitZones[i];
        if (z->def.entity != resource || z->orphan || !ZnTakes(m, z, p, local, &at)) continue;
        if (m->znHealth[z->slot] > 0) { *half = at; return z; }
        if (broken == NULL) { broken = z; brokenHalf = at; }
    }
    *half = brokenHalf;
    return broken;
}
