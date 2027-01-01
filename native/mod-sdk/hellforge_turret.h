/* HellForge mod SDK 37, 39 and 41: turrets on movers and objects (docs/modding/turrets.md). Included by hellforge_move.h.
 * add_turret sets up a turret entity once: how fast it turns, how far it may turn, how far it sees, what and how fast
 * it fires, and who aims it. It may also put the turret on another entity's mount slot, such as a mover's back.
 * HellForge writes the game's own records (Turret, Rotation, Targeting, SensorEye, the weapon's), so the game's turret
 * AI aims and fires it as it does a sentry. */
#ifndef HELLFORGE_TURRET_H
#define HELLFORGE_TURRET_H

#include <stdint.h>

/* HfTurretDef.aimer: who aims it */
#define HF_AIM_AI 0u     /* the game's turret AI picks targets, aims and fires (a sentry's) */
#define HF_AIM_PLAYER 1u /* only the player in `seat`; its own sight is shut */
#define HF_AIM_BOTH 2u   /* the AI while the host's `seat` is empty (SDK 87: it holds its fire while a player sits there,
                          * whose own gun there is an add_fixed_gun) */
#define HF_AIM_CUSTOM 3u /* only the mod's code; its own sight is shut */

/* HfTurretDef.face (SDK 41): which way it rests once it lands */
#define HF_FACE_GAME 0u /* as the game lands it: a thrown sentry rests facing the world's +Y, whoever threw it */
#define HF_FACE_AWAY 1u /* away from the Helldiver who called it in (the nearest one when it spawns); not with a host */

/* One turret entity (add_turret). Zero-initialize it and set size and entity; every other zero field keeps the game's
 * value. Angles are degrees from the turret's rest, as its TurretComponentData has them (yaw_min is its left limit). */
typedef struct HfTurretDef
{
    uint32_t size;          /* sizeof(HfTurretDef) */
    uint32_t aimer;         /* HF_AIM_AI, HF_AIM_PLAYER, HF_AIM_BOTH or HF_AIM_CUSTOM */
    uint64_t entity;        /* the entity that aims: a sentry, a walker, a turret a vehicle carries */
    uint64_t gun;           /* the entity whose weapon fires, when it is not `entity` (a walker's mounted gun), or 0 */
    uint64_t host;          /* an entity to carry it (a mover, a vehicle, an object), or 0 */
    uint32_t mount_slot;    /* host: the MountComponentData slot it goes in, 0 .. 4 */
    uint32_t attach_node;   /* host: the node it attaches to (a joint's name hash), or 0 for the slot's own */
    uint32_t seat;          /* HF_AIM_PLAYER and HF_AIM_BOTH: the host's seat, 1 the driver's (mover_closed_seats' bit + 1) */
    float yaw_speed;        /* its fastest sideways turn, degrees a second */
    float pitch_speed;      /* its fastest turn up and down, degrees a second */
    float pitch_coupling;   /* how much pitching slows while it turns sideways (an exponent) */
    float yaw_min, yaw_max;     /* traverse, -180 .. 180; both 0 keep the game's */
    float pitch_min, pitch_max; /* elevation, -90 .. 90; both 0 keep the game's */
    float body_turn_speed;  /* a walker's body turn onto its target (RotationComponentData), degrees a second */
    float body_turn_accel;  /* how fast that turn speeds up, degrees a second per second */
    float body_turn_decel;  /* how fast it slows down again */
    float range;            /* how far it sees, metres: ahead, to its sides and behind */
    float side_range;       /* a shorter sight to its sides, metres, or 0 for `range` */
    float rear_range;       /* a shorter sight behind it, metres, or 0 for `range` */
    float aim_spring;       /* how hard its aim pulls onto a target (TargetingComponentData; vanilla sentries 10) */
    float aim_damping;      /* how much its aim's swing is held back (vanilla 1; under-damped aim never settles to fire) */
    uint32_t projectile;    /* what its gun fires: a vanilla HF_PROJECTILE_ or add_projectile's type, or 0 for its own */
    float fire_rate;        /* rounds (or beam pulses) a minute */
    uint32_t rounds;        /* rounds a magazine, at most 2047 */
    uint32_t face;          /* SDK 41: HF_FACE_GAME or HF_FACE_AWAY; an SDK 39 HfTurretDef ends before it */
    /* SDK 63: with a host, which mouse button of the host's gunner seat fires it: HF_TRIGGER_FIRE (left, mount_slot 0)
     * or HF_TRIGGER_ALT (right, mount_slot 1); 0 keeps the slot as the game has it. The game splits the buttons only
     * while two of the host's slots are marked, so mark both (slot 0 FIRE, slot 1 ALT) and leave its other slots 0.
     * A pilot's seat (Exosuit) fires them the other way round. The entity must be a gun the host can wield (the
     * FRV's roof gun kind). docs/modding/turrets.md "Two guns, two buttons". An SDK 41 HfTurretDef ends before it. */
    uint32_t trigger;
    /* SDK 124 (a smaller HfTurretDef reads 0 for both) */
    float face_yaw;         /* HF_FACE_AWAY: degrees off that line, positive left, -180 .. 180 (180: it faces its caller) */
    uint32_t hold_seats;    /* HF_AIM_BOTH: more of the host's seats, a bit each (bit 0 the driver's), that hold its fire while
                             * someone sits there, such as a gunner in its line of fire */
} HfTurretDef;

#endif
