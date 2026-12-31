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
} HfLevelShape;

#endif
