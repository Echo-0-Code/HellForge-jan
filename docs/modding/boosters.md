# Boosters

<!-- diataxis: how-to -->

This page is for code mod authors who want a booster of their own in the loadout.

`add_booster` (SDK 84) adds a booster: a row of its own in the game's booster table, with its own name, description and
icon. Players own it and pick it in the loadout like a vanilla booster. It returns the booster's value (22 to 31), or 0.

Upstream HellForge has boosters as SDK 21. A mod built for that loads here from its sources, not from its DLL
([prebuilt mods](tools.md#prebuilt-mods)).

`examples/mods/booster-example` adds two:

```c
HfBooster surgeon = {sizeof surgeon};
surgeon.base = HF_BOOSTER_VITALITY_ENHANCEMENT;
surgeon.name = "field_surgeon";
surgeon.title = "Field Surgeon";
surgeon.description = "Every 20 seconds, one injured limb of each Helldiver is mended.";
surgeon.icon = 0xE91AC7A0F72AC1FDull; /* the B-1 Supply Pack's sprite */
uint32_t booster = hf->add_booster(mod, &surgeon);
```

Call it from `hellforge_mod_init`. `name` is the booster's identity: its catalogue item, which saved loadouts keep, is
the name's 32-bit id.

## Its effect

A booster has one of two effects:

- **Your code.** Ask `booster_active(mod, booster)` on the game thread, for example every few seconds in
  `on_game_thread`. It answers 1 while the mission has the booster, on every player's machine.
- **Its base's.** With `flags = HF_BOOSTER_BASE_EFFECT`, the game treats the base as active while your booster is. The
  numbers are the base's, and the base's granted stratagem and package come with it.

Without the flag, the booster does nothing of the game's: no stratagem, no package.

A booster is the squad's, as the game's are. One player brings it, and every player has it. Your code runs on each
machine, so act on that machine's own Helldiver. Two players cannot bring the same booster, but one can bring your copy
and another its base; the base's effect then applies once.

## Text and icon

`title` and `description` are optional (`NULL`: the base's). A description of your own shows no number; the base's
shows the base's.

`icon` is a sprite of the game's texture atlases (0: the base's). [mappings/hud-icons.json](../../mappings/hud-icons.json)
lists the boosters', stratagems' and weapons' sprites. A picture of your own is not possible yet.

## Owning it

The local backend gives the booster to the player for the session, as a copy of its base's catalogue item. A player
who may not hold the base does not get the copy. Nothing is saved to the profile. A saved loadout naming a removed
booster gets the default.

## Limits and co-op

- All mods share 10 boosters: the game sends a player's booster to the others in 5 bits.
- Every player needs the same mods (the modlist code checks), since a booster travels as its value. A host without
  them refuses the pick.
- `find(HF_KIND_BOOSTER, name)` finds a mod's booster by its identity, and `content` lists it (`HF_KIND_BOOSTER`).
- The booster's row is `BoosterSettings` (`get_live`, `set_live`), by its value.
