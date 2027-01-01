/* HellForge mod SDK 117: boss missions (add_boss_mission, boss_mission_target, boss_mission_take;
 * docs/modding/boss-missions.md). Included by hellforge_mod.h. */
#pragma once
#include <stdint.h>

/* HfBossMission.faction: whose mission it is, and so whose planets offer it and whose enemies are about. The game's own
 * mission it copies, with the targets the game places: a Bile Titan, Devastators, a Harvester. */
#define HF_BOSS_TERMINIDS 2u
#define HF_BOSS_AUTOMATONS 3u
#define HF_BOSS_ILLUMINATE 4u

/* SDK 117: a boss mission (add_boss_mission). size is sizeof(HfBossMission). */
typedef struct HfBossMission
{
    uint32_t size;
    const char* name;        /* the mission's and its objective's line */
    const char* briefing;    /* NULL keeps the copied mission's */
    uint32_t lowest, highest;/* difficulties 1 to 10; 10 includes a mod's level 11 */
    float weight;            /* how often the operations offer it; the game's own missions are about 1 */
    float enemies;           /* the difficulty's enemy budgets and patrols, 0 to 1; 0 or 1 leaves them */
    uint32_t side_objectives;/* at most this many kinds of side objective, one of each */
    uint32_t reserved;
    uint32_t faction;        /* SDK 124: an HF_BOSS_ value; 0 Terminids */
} HfBossMission;
