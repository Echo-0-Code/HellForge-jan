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

#endif
