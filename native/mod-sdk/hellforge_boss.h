/* HellForge mod SDK 117: boss missions (add_boss_mission, boss_mission_target, boss_mission_take;
 * docs/modding/boss-missions.md). Included by hellforge_mod.h. */
#pragma once
#include <stdint.h>

/* SDK 117: a boss mission (add_boss_mission). size is sizeof(HfBossMission). */
typedef struct HfBossMission
{
    uint32_t size;
    const char* name;        /* the mission's and its objective's line */
    const char* briefing;    /* NULL keeps the Bile Titan mission's */
    uint32_t lowest, highest;/* difficulties 1 to 10; 10 includes a mod's level 11 */
    float weight;            /* how often the operations offer it; the game's own missions are about 1 */
    float enemies;           /* the difficulty's enemy budgets and patrols, 0 to 1; 0 or 1 leaves them */
    uint32_t side_objectives;/* at most this many kinds of side objective, one of each */
} HfBossMission;
