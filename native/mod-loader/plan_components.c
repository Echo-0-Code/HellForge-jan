/* The plan's component lines (Mods.cs writes one for each table of entity-profile.json, by name): what mods may name.
 * The plan is read before modloader.log opens, so what is left out is counted here and logged by PlanReport.
 * Included by hellforge_modloader.c before PlanData. */
static int g_componentsLeftOut;
static char g_componentLeftOut[64]; /* the first one's name */

static void PlanComponent(char** f)
{
    if (g_componentCount == MAX_COMPONENTS)
    {
        if (g_componentsLeftOut++ == 0) snprintf(g_componentLeftOut, sizeof g_componentLeftOut, "%s", f[1]);
        return;
    }
    Component* c = &g_components[g_componentCount];
    snprintf(c->name, sizeof c->name, "%s", f[1]);
    c->offset = strtoull(f[2], NULL, 10);
    c->index = (uint32_t)strtoul(f[4], NULL, 10);
    c->indices = (uint32_t)strtoul(f[5], NULL, 10);
    c->records = (uint32_t)strtoul(f[6], NULL, 10);
    c->recordOffset = (uint32_t)strtoul(f[7], NULL, 10);
    c->stride = (uint32_t)strtoul(f[8], NULL, 10);
    if (ParseHex(f[3], c->header, 28) == 28 && c->offset >= 4) g_componentCount++;
}

/* What the plan had and the session does without, once the log is open. */
static void PlanReport(void)
{
    if (g_statsProbesSkipped) Note("stats: %d observation(s) in the plan could not be read and are not shown", g_statsProbesSkipped);
    if (g_componentsLeftOut)
        Note("plan: %d component(s) left out, %s first: the loader keeps %d (MAX_COMPONENTS); mods can't name them",
            g_componentsLeftOut, g_componentLeftOut, MAX_COMPONENTS);
}
