/* HellForge mod SDK: the players' Helldivers and what they wear (SDK 98, docs/modding/worn.md): find_players, the bones
 * by name, and add_worn, a backpack whose parts follow the bones. Included by hellforge_mod.h. */
#ifndef HELLFORGE_WORN_H
#define HELLFORGE_WORN_H

#include <stdint.h>

/* The Helldiver's bones, as joint_pose and HfWornPart.bone take them (node ids; any other node's hf_node_id works too).
 * A bone's origin is the joint it is named after, and its +X points down the limb. */
#define HF_BONE_HIPS 0x668F6A68u
#define HF_BONE_SPINE 0x5A4BBAA2u /* the abdomen (spine2) */
#define HF_BONE_CHEST 0x37EF0820u
#define HF_BONE_NECK 0xE9ECCA21u
#define HF_BONE_HEAD 0x8C5570C9u
#define HF_BONE_L_SHOULDER 0x03752C98u /* the upper arm */
#define HF_BONE_L_ELBOW 0x1CA2CD66u    /* the forearm */
#define HF_BONE_L_HAND 0x5C0C68D3u
#define HF_BONE_L_FINGER 0x7A19E054u
#define HF_BONE_R_SHOULDER 0x1620B2CEu
#define HF_BONE_R_ELBOW 0x31E34DACu
#define HF_BONE_R_HAND 0x248004F5u
#define HF_BONE_R_FINGER 0xAEABDE5Fu
#define HF_BONE_L_THIGH 0x8E1C9DE6u
#define HF_BONE_L_KNEE 0x8FD2DFECu /* the shin */
#define HF_BONE_L_FOOT 0x8EB19D6Au
#define HF_BONE_L_BALL 0xECD5BB39u
#define HF_BONE_L_TOE 0x2439F45Fu
#define HF_BONE_R_THIGH 0x748F4281u
#define HF_BONE_R_KNEE 0x3AC8154Au
#define HF_BONE_R_FOOT 0x46DDAD11u
#define HF_BONE_R_BALL 0x68BBEB52u
#define HF_BONE_R_TOE 0xA7EEF23Fu
#define HF_BONE_BACKPACK 0x7778AF66u /* where a backpack hangs; animated apart from the spine, so only its rest place helps */

/* HfPlayer.flags */
#define HF_PLAYER_LOCAL 0x1u        /* a player of this machine */
#define HF_PLAYER_DOWNED 0x2u       /* down, and can still be helped up */
#define HF_PLAYER_DEAD 0x4u
#define HF_PLAYER_FIRST_PERSON 0x8u /* this machine shows its first-person arms (aiming down a sight) and hides its body and gear */

/* A player and their Helldiver now (find_players). */
typedef struct HfPlayer
{
    uint64_t peer;              /* who it is, as HfPlayerEvent.peer */
    uint32_t flags;             /* HF_PLAYER_... */
    uint32_t entity;            /* the Helldiver, or 0: none now (waiting for a reinforcement) */
    uint32_t unit;              /* its unit, for joint_pose with an HF_BONE_... */
    uint32_t vehicle;           /* the vehicle it sits in, or 0 */
    uint32_t backpack;          /* the backpack it wears, or 0 */
    uint32_t backpack_unit;     /* that backpack's unit */
    uint64_t backpack_resource; /* its entity resource: the id register_entity took */
} HfPlayer;

/* HfWornPart.mode */
#define HF_PART_FOLLOW 0u /* sits on its bone as the model has it at rest */
#define HF_PART_HELMET 1u /* SDK 127: the same, and folded away on its wearer's own screen while the view is at the bone */

/* One part of a worn item: a joint of the item's own model, and the bone it goes with. */
typedef struct HfWornPart
{
    const char* joint; /* the joint's name in the item's model, up to 47 characters, or "#" and its 8-digit id */
    uint32_t bone;     /* HF_BONE_..., or another node's hf_node_id */
    uint32_t mode;     /* HF_PART_... */
    float offset[3];   /* SDK 124: m from where the model has it, along the model's axes, up to 10 each */
    float spin;        /* SDK 127: degrees a second about the joint's own +z axis, up to 3600 either way; 0 still */
} HfWornPart;
#define HF_WORN_MAX_PARTS 64u

/* HfWornDef.hide */
#define HF_HIDE_HELMET 0x1u /* the wearer's own helmet is hidden while they wear the item */

/* HfWornDef.off: the parts once the item is no longer worn */
#define HF_WORN_OFF_REST 0u /* as the model has them */
#define HF_WORN_OFF_FOLD 1u /* gone, so only what follows no bone is left of the item */

/* A backpack with parts on the wearer's body (add_worn). */
typedef struct HfWornDef
{
    uint32_t size;           /* sizeof(HfWornDef) */
    uint32_t part_size;      /* sizeof(HfWornPart) */
    uint64_t item;           /* the backpack's entity resource, as register_entity took it */
    const HfWornPart* parts; /* copied by the call */
    uint32_t part_count;     /* 1 .. HF_WORN_MAX_PARTS */
    uint32_t hide;           /* HF_HIDE_... flags, or 0 */
    uint32_t off;            /* HF_WORN_OFF_... */
} HfWornDef;

#endif
