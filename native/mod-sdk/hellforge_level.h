/* HellForge mod SDK: the shape of the ground (level_shape and boss_mission_shape in hellforge_mod.h;
 * docs/modding/level-shape.md). Included by hellforge_mod.h. */
#ifndef HELLFORGE_LEVEL_H
#define HELLFORGE_LEVEL_H

#include <stdint.h>

/* HfLevelShape.flags: what the generator leaves out of the whole map while the shape is on. */
#define HF_LEVEL_NO_ROCKS 1u    /* structures and rock groups placed by the subregions and along routes, and the rock
                                   formations on slopes */
#define HF_LEVEL_NO_OUTPOSTS 2u /* enemy outposts */
#define HF_LEVEL_NO_POIS 4u     /* points of interest and their satellites */
#define HF_LEVEL_THIN_TREES 8u  /* SDK 120: only `trees` of the tall scattered trees are kept (bushes and grass stay) */
#define HF_LEVEL_NO_SLOPE_ROCKS 16u /* SDK 121: only the rock formations on slopes (HF_LEVEL_NO_ROCKS has them too) */
#define HF_LEVEL_PLAN 32u           /* SDK 121: `plan` is set */
#define HF_LEVEL_KEEP 64u           /* SDK 122: `keep` is set; goes with HF_LEVEL_PLAN */

/* SDK 121. A place the generator has set aside by the time the ground is shaped: an objective, the extraction, an
 * outpost, a point of interest. */
#define HF_LEVEL_SITE_OBJECTIVE 1u /* of the mission: the main one and the side ones */
#define HF_LEVEL_SITE_TARGET 2u    /* where a boss mission's target stands */
typedef struct HfLevelSite { float x, y; uint32_t kind; } HfLevelSite; /* kind: HF_LEVEL_SITE_, 0 any other */

/* SDK 121. The map about to be shaped, same axes as the height function's. Valid during `plan` only. */
typedef struct HfLevelMap
{
    uint32_t size, count;     /* sizeof(HfLevelMap); the sites */
    const HfLevelSite* sites;
    float extent;             /* the map is this many metres across, the mission's border well inside it */
    /* The mean of the game's own ground heights within `radius` of a spot; the nearest height when none is so close. */
    float (*ground)(const struct HfLevelMap* map, float x, float y, float radius);
    float border; /* SDK 122: m from the map's middle to the mission's border; 0 when it does not read */
    /* SDK 124 (check size): what the map is for. */
    uint32_t difficulty;      /* 1 to 10, 11 a mod's own; 0 when it does not read */
    uint32_t mission;         /* this mod's boss mission (add_boss_mission's handle); 0 any other mission */
} HfLevelMap;

/* SDK 121. A circle kept free: no structures, rock groups or scattered trees stand in it. Objectives, the extraction
 * and other sites that reach into it stay. Grass and small plants stay. */
typedef struct HfLevelClear { float x, y, radius; } HfLevelClear;

/* SDK 122. What `keep` is asked about. */
#define HF_LEVEL_TREE 0u      /* a scattered tree, of any height */
#define HF_LEVEL_STRUCTURE 1u /* a structure or rock group, by its middle: it may reach 30 m and more */

typedef struct HfLevelShape
{
    uint32_t size, flags; /* sizeof(HfLevelShape); HF_LEVEL_ */
    /* The ground at (x, y) metres from the map's middle, on the game's world axes. *height comes in as the game's own
     * height there; write the wanted one and answer how much of it to use: 0 keeps the game's ground, 1 replaces it,
     * values between blend. NULL: heights stay the game's (flags only). Called on the game thread while a map
     * generates, some tens of thousands of times: keep it cheap. Heights in metres; the map's water is at 0 or a little
     * below it in most places. */
    float (*height)(float x, float y, float* height, void* user);
    void* user;
    float trees; /* SDK 120, with HF_LEVEL_THIN_TREES: the share of tall trees kept, 0 (none) to 1 (all) */
    /* SDK 121, with HF_LEVEL_PLAN: called before a map's first `height` call, to pick a spot by what is on the map.
     * *clear comes in as zeros; a radius over 0 (to 500 m; before SDK 122 400 m) keeps that circle
     * free. Called again for the same map (the minimap is made apart), and on every player's machine: the same map has
     * to give the same answer, so no random. */
    void (*plan)(const HfLevelMap* map, HfLevelClear* clear, void* user);
    /* SDK 122, with HF_LEVEL_KEEP: asked for each structure and tree in the circle, after `plan`; 1 lets it stand.
     * Trees are asked about from the game's worker threads, several at once and all through the mission: only read what
     * `plan` wrote. Same axes, and the same answer on every machine. */
    int (*keep)(float x, float y, uint32_t what, void* user);
} HfLevelShape;

#endif
