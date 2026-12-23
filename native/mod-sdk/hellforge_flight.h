/* HellForge mod SDK: leaving a craft in the air, and flying past the mission border (SDK 88, docs/modding/jets.md).
 * hellforge_move.h includes it. Set size first; a field left 0 takes its default. */
#ifndef HELLFORGE_FLIGHT_H
#define HELLFORGE_FLIGHT_H

/* mover_eject: this machine's Helldiver leaves the craft with its speed, and comes down on a parachute. */
typedef struct HfMoverEject
{
    uint32_t size;        /* sizeof(HfMoverEject) */
    float up_speed;       /* m/s the seat adds along the craft's up, 3 .. 40 (default 15); never downward */
    float fall_speed;     /* m/s down under the open parachute, 3 .. 9 (default 6); a landing hurts from 10 */
    float chute_delay;    /* seconds until the parachute opens, 0.2 .. 10 (default 1); at once when already falling */
} HfMoverEject;

/* HfEjectState.phase */
#define HF_EJECT_NONE 0u   /* not ejected, or down again */
#define HF_EJECT_RISING 1u /* clear of the craft, the parachute still packed */
#define HF_EJECT_CHUTE 2u  /* the parachute is out: draw it */

/* eject_state: this machine's Helldiver between the seat and the ground. */
typedef struct HfEjectState
{
    uint32_t size;        /* sizeof(HfEjectState) */
    uint32_t phase;       /* HF_EJECT_... */
    float time;           /* seconds since the ejection */
    float open;           /* how far the parachute has filled, 0 .. 1 */
    float velocity[3];    /* m/s, world axes (z up) */
} HfEjectState;

/* mover_border: whoever rides this mover may cross the mission border for a while. */
typedef struct HfMoverBorder
{
    uint32_t size;        /* sizeof(HfMoverBorder) */
    float time;           /* seconds past the border before the game's own 10 s warning, 1 .. 600 (default 30) */
    float edge_margin;    /* m from the edge of the map where that time ends at once, 1 .. 500 (default 24) */
} HfMoverBorder;

/* HfBorderState.status */
#define HF_BORDER_INSIDE 0u   /* inside, or no mission */
#define HF_BORDER_OUTSIDE 1u  /* past the border: seconds_left runs */
#define HF_BORDER_DESERTER 2u /* the time ran out: the Destroyer fires at this Helldiver */

/* border_state: where this machine's Helldiver is from the mission border. */
typedef struct HfBorderState
{
    uint32_t size;        /* sizeof(HfBorderState) */
    uint32_t status;      /* HF_BORDER_... */
    float seconds_left;   /* to get back inside, the game's own last 10 included; 0 inside */
    float distance;       /* m to the border, negative past it */
    float edge_distance;  /* m to the edge of the map */
    float radius;         /* m from the middle of the map to the border; 0 while unknown */
} HfBorderState;

#endif
