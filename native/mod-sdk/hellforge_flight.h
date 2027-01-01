/* HellForge mod SDK: leaving a craft in the air, flying past the mission border and a seat's firing arc (SDK 88,
 * docs/modding/jets.md, mover-damage.md).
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

/* mover_seat_arc: a passenger's own weapon fires only while the camera looks inside this arc. Angles are the craft's. */
typedef struct HfSeatArc
{
    uint32_t size;        /* sizeof(HfSeatArc) */
    uint32_t seat;        /* 0 .. 21, 0 the driver's, as mover_closed_seats counts them */
    float center;         /* degrees right of the nose the arc centres on, -180 .. 180: a left door's -90 */
    float yaw;            /* degrees either side of it, 2 .. 180 (180: all round); 0 takes the seat's arc away */
    float pitch_min;      /* degrees, -90 .. 90: -90 no limit below */
    float pitch_max;      /* 90 no limit above */
    uint32_t flags;       /* SDK 124: HF_ARC_BLOCKED, or 0 */
} HfSeatArc;
/* The weapon is stopped inside this arc instead: the craft's own tail or rotor mast. A seat may have several, one for each
 * center, beside its allowed arc. yaw 0 with it takes them all away. */
#define HF_ARC_BLOCKED 1u

/* seat_arc_state: this machine's Helldiver in a seat with an arc, for a HUD. */
typedef struct HfSeatArcState
{
    uint32_t size;        /* sizeof(HfSeatArcState) */
    uint32_t active;      /* 1 in such a seat; the rest is 0 otherwise */
    uint32_t seat;
    uint32_t outside;     /* 1: the weapon holds its fire */
    float yaw, pitch;     /* degrees the camera looks right of the nose, and up */
} HfSeatArcState;

/* SDK 90, add_fly_in: a helicopter (SDK 124: or a plane with plane.vtol) called in without a transport. Its stratagem's payload is {craft, 0}, and HellForge
 * flies it from a distance to the drop spot and lands it there (docs/modding/jets.md "Flying in"). */
typedef struct HfFlyInDef
{
    uint32_t size;        /* sizeof(HfFlyInDef) */
    uint32_t reserved;
    uint64_t entity;      /* the craft: this mod's own add_mover (see above), registered first */
    float from_distance;  /* metres from the spot it starts, 50 .. 800; 0 = 400 */
    float from_height;    /* metres over the spot it comes in at, 20 .. 300, higher over hills; 0 = 60 */
    float speed;          /* m/s it comes in at, up to its drive.speed; 0 = drive.speed */
    float land_rate;      /* m/s it touches down at, 0.5 .. 4; 0 = 1.5 */
} HfFlyInDef;

/* SDK 91, add_sling: a cargo hook. A helicopter (SDK 124: or a hover or boat, which tows) lifts what lies under it on a line and sets it down elsewhere
 * (docs/modding/jets.md "Carrying cargo"). */
#define HF_SLING_CARGO 64u    /* kinds a sling takes at most */

/* One kind of thing it lifts. */
typedef struct HfSlingCargo
{
    uint64_t entity;      /* its entity resource (HF_ENTITY_...) */
    float mass;           /* kg it weighs on the line */
    float body_mass;      /* kg of its physics body in the game, when that moves freely (an ammo box: 5); 0: it doesn't */
    float top;            /* metres over its root the line holds it */
    float drag_area;      /* m2 its shape catches the wind with (drag coefficient x area); 0 = none */
} HfSlingCargo;

typedef struct HfSlingDef
{
    uint32_t size;        /* sizeof(HfSlingDef) */
    uint32_t cargo_count; /* 1 .. HF_SLING_CARGO */
    uint64_t entity;      /* the craft: this mod's own add_mover (see above), registered first */
    const HfSlingCargo* cargo; /* copied */
    float hook[3];        /* metres from its root: right, forward, up */
    float line;           /* metres of line, 2 .. 40; 0 = 8 */
    float reach;          /* metres from the hook it can take a load up to, 2 .. 60; 0 = line + 2 */
    float max_mass;       /* kg it may lift */
    float climb_rate;     /* m/s it climbs at with max_mass, up to its heli.climb_rate; 0 = 1.3 */
    float reserved;
} HfSlingDef;

typedef struct HfSlingState
{
    uint32_t size;        /* sizeof(HfSlingState), set by the caller */
    uint32_t cargo;       /* the entity on the line; 0: none */
    uint32_t near_cargo;  /* with none: the nearest entity sling_attach would take; 0: none in reach */
    float mass;           /* kg of cargo, or of near_cargo */
    float pull;           /* newton the line pulls with (0 slack); only on the machine that flies the craft */
    float line;           /* metres of line out */
    float hook[3];        /* world: the line's upper end, */
    float load[3];        /* and where it holds the load (the hook with none) */
} HfSlingState;

#endif
