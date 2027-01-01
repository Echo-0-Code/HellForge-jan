/* HellForge mod SDK: typed event listeners (docs/modding/runtime.md). Included by hellforge_mod.h, after its events and
 * API. */
#ifndef HELLFORGE_LISTEN_H
#define HELLFORGE_LISTEN_H

/* hf_on_<event>(mod, listener, user, priority) listens to one kind of game event (subscribe) with a listener that takes
 * the kind's own struct: nothing to cast, the compiler checks the listener's type, and typing hf_on_ lists every event.
 * 0 when listening, 1 refused (the mod's log says why), as hook, on and HF_HOOK answer. The load events are under the
 * same prefix (hf_on_game_loaded and the rest, through on). subscribe and on work as before.
 *
 *     static void Spawned(HfMod* mod, const HfSpawnEvent* spawn, void* user)
 *     {
 *         if (spawn->resource == mySentry) HF_API(mod)->log(mod, "sentry %u is down", spawn->entity);
 *     }
 *     hf_on_spawn(mod, Spawned, NULL, 0); */
typedef void (*HfStateListener)(HfMod* mod, const HfStateEvent* event, void* user);
typedef void (*HfPlayerListener)(HfMod* mod, const HfPlayerEvent* event, void* user);
typedef void (*HfDamageListener)(HfMod* mod, const HfDamageEvent* event, void* user);
typedef void (*HfDamagePreListener)(HfMod* mod, HfDamagePreEvent* event, void* user); /* may change amount or cancel */
typedef void (*HfStratagemListener)(HfMod* mod, const HfStratagemEvent* event, void* user);
typedef void (*HfKillListener)(HfMod* mod, const HfKillEvent* event, void* user);
typedef void (*HfSpawnListener)(HfMod* mod, const HfSpawnEvent* event, void* user);
typedef void (*HfHealListener)(HfMod* mod, const HfHealEvent* event, void* user);
typedef void (*HfStatListener)(HfMod* mod, const HfStatEvent* event, void* user);
typedef void (*HfWeaponListener)(HfMod* mod, const HfWeaponEvent* event, void* user);
typedef void (*HfExplosionListener)(HfMod* mod, const HfExplosionEvent* event, void* user);
typedef void (*HfBugholeListener)(HfMod* mod, const HfBugholeEvent* event, void* user);
typedef void (*HfOrderListener)(HfMod* mod, const HfOrderEvent* event, void* user);

/* The listener goes to subscribe as an HfListener: its event argument points at the event's HfEventInfo, which is the
 * struct's first member (checked below), so both take the same pointer, and on Windows x64, HellForge's only target, the
 * same arguments in the same registers. Through void (*)(void), so -Wcast-function-type stays quiet. */
HF_ASSERT_OFFSET(HfStateEvent, info, 0);
HF_ASSERT_OFFSET(HfPlayerEvent, info, 0);
HF_ASSERT_OFFSET(HfDamageEvent, info, 0);
HF_ASSERT_OFFSET(HfDamagePreEvent, damage, 0);
HF_ASSERT_OFFSET(HfStratagemEvent, info, 0);
HF_ASSERT_OFFSET(HfKillEvent, info, 0);
HF_ASSERT_OFFSET(HfSpawnEvent, info, 0);
HF_ASSERT_OFFSET(HfHealEvent, info, 0);
HF_ASSERT_OFFSET(HfStatEvent, info, 0);
HF_ASSERT_OFFSET(HfWeaponEvent, info, 0);
HF_ASSERT_OFFSET(HfExplosionEvent, info, 0);
HF_ASSERT_OFFSET(HfBugholeEvent, info, 0);
HF_ASSERT_OFFSET(HfOrderEvent, info, 0);
static inline int hf_subscribe_(HfMod* mod, uint32_t kind, void (*listener)(void), void* user, int32_t priority)
{
    const HfApi* hf = HF_API(mod);
    if (listener == NULL || hf->size < offsetof(HfApi, subscribe) + sizeof(void*)) return 1;
    return hf->subscribe(mod, kind, (HfListener)listener, user, priority) ? 0 : 1;
}
#define HF_LISTENER_(listener) ((void (*)(void))(listener))

/* HF_ON_STATE: the game's state changed (HfStateEvent.from, to: HF_STATE_...). */
static inline int hf_on_state(HfMod* mod, HfStateListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_STATE, HF_LISTENER_(listener), user, priority); }
/* HF_ON_MISSION_START: the game entered HF_STATE_MISSION. */
static inline int hf_on_mission_start(HfMod* mod, HfStateListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_MISSION_START, HF_LISTENER_(listener), user, priority); }
/* HF_ON_MISSION_END: the game left HF_STATE_MISSION (to: where it went). */
static inline int hf_on_mission_end(HfMod* mod, HfStateListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_MISSION_END, HF_LISTENER_(listener), user, priority); }
/* HF_ON_PLAYER_SPAWN: a player is on the ground (dropped in, or reinforced). */
static inline int hf_on_player_spawn(HfMod* mod, HfPlayerListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_PLAYER_SPAWN, HF_LISTENER_(listener), user, priority); }
/* HF_ON_PLAYER_DOWN: a player died and waits to be reinforced. */
static inline int hf_on_player_down(HfMod* mod, HfPlayerListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_PLAYER_DOWN, HF_LISTENER_(listener), user, priority); }
/* HF_ON_DAMAGE: damage this machine's game applies: what the armour it hit let through, before the target's multipliers. */
static inline int hf_on_damage(HfMod* mod, HfDamageListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_DAMAGE, HF_LISTENER_(listener), user, priority); }
/* HF_ON_DAMAGE_PRE (SDK 11): damage about to apply; the listener may change event->damage.amount or set cancel. */
static inline int hf_on_damage_pre(HfMod* mod, HfDamagePreListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_DAMAGE_PRE, HF_LISTENER_(listener), user, priority); }
/* HF_ON_STRATAGEM: a stratagem's beacon activates (on the thrower's machine). */
static inline int hf_on_stratagem(HfMod* mod, HfStratagemListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_STRATAGEM, HF_LISTENER_(listener), user, priority); }
/* HF_ON_KILL: something was killed (on the victim's owner). */
static inline int hf_on_kill(HfMod* mod, HfKillListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_KILL, HF_LISTENER_(listener), user, priority); }
/* HF_ON_SPAWN: an entity was spawned in this machine's world (remote spawns too). */
static inline int hf_on_spawn(HfMod* mod, HfSpawnListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_SPAWN, HF_LISTENER_(listener), user, priority); }
/* HF_ON_HEAL (SDK 11): a Helldiver's health went up. */
static inline int hf_on_heal(HfMod* mod, HfHealListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_HEAL, HF_LISTENER_(listener), user, priority); }
/* HF_ON_STAT (SDK 11): the local player's mission stats grew (HF_STAT_...). */
static inline int hf_on_stat(HfMod* mod, HfStatListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_STAT, HF_LISTENER_(listener), user, priority); }
/* HF_ON_WEAPON (SDK 11): what the local player's Helldiver holds changed. */
static inline int hf_on_weapon(HfMod* mod, HfWeaponListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_WEAPON, HF_LISTENER_(listener), user, priority); }
/* HF_ON_EXPLOSION (SDK 11): an explosion was requested in this machine's world. */
static inline int hf_on_explosion(HfMod* mod, HfExplosionListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_EXPLOSION, HF_LISTENER_(listener), user, priority); }
/* HF_ON_BUGHOLE (SDK 11): a bug hole was closed, on every machine. */
static inline int hf_on_bughole(HfMod* mod, HfBugholeListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_BUGHOLE, HF_LISTENER_(listener), user, priority); }
/* HF_ON_ORDER (SDK 31): a player gave Follow me or Hold position on the comms wheel, on every machine. */
static inline int hf_on_order(HfMod* mod, HfOrderListener listener, void* user, int32_t priority) { return hf_subscribe_(mod, HF_ON_ORDER, HF_LISTENER_(listener), user, priority); }

#endif
