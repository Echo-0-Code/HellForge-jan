/* HellForge mod SDK 72: supply racks (supply_rack). Included by hellforge_mod.h. */
#ifndef HELLFORGE_SUPPLY_H
#define HELLFORGE_SUPPLY_H

#include <stdint.h>

/* What one box from a supply rack of an entity gives (Press E on its supply zone), as shares of a resupply pod box:
 * 1 a full box, 0.5 half. The support share also fills an ammo backpack. Stims and grenades stay the game's. */
typedef struct HfSupplyRack
{
    uint32_t size; /* sizeof(HfSupplyRack) */
    float primary, secondary, support; /* 0 .. 4 */
} HfSupplyRack;

/* damage_penetration (SDK 76): a hit made on another machine, or before any mod listened for damage. */
#define HF_PENETRATION_UNKNOWN 0xFFFFFFFFu

/* SDK 124, damage_hit: the hit behind the damage a callback is told about, for armour or shields of a mod's own. */
typedef struct HfHitInfo
{
    uint32_t size;        /* sizeof(HfHitInfo), set before the call */
    uint32_t penetration; /* as damage_penetration */
    float damage;         /* before armour, its loss over distance counted in */
    float through;        /* the share the armour it hit let through, 0 to 1 */
    uint32_t bullet;      /* 1: a round; 0: an explosion, melee, or another kind */
} HfHitInfo;

#endif
