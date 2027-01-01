# Decks (SDK 107)

<!-- diataxis: reference -->

`deck_set` makes the flat top of a moving vehicle a place where other vehicles stand. Planes, helicopters and hover vehicles
of [`add_mover`](movers.md) stay on it while it drives, turns, leans and climbs. They take off from it and land on it.
Without it a craft slides off, because its brakes hold it still in the world and its wheels pass the carrier's body.

People need no deck: the carrier's solid shapes carry them. Vehicles on the game's own wheels need solid shapes too, see
[Wheeled vehicles](#wheeled-vehicles).

## Give a carrier a deck

```c
HfDeck deck = {sizeof deck};
deck.index = 0;                       /* 0 to 15 */
deck.joint = hf_node_id("boss");      /* 0: the root */
deck.on = 1;
deck.centre[2] = 16.0f;               /* the middle of its top, in the joint's axes */
deck.half[0] = 22.0f; deck.half[1] = 77.5f;
hf->deck_set(mod, carrier, &deck);    /* carrier: its HfSpawnEvent.entity */
```

- Call it on every machine, on the game thread, once the carrier has spawned.
- 8 carriers can have decks at once, 16 each. They go when the carrier goes.
- A joint that leans gives a deck that leans, up to 60 degrees.
- Decks may lie above each other. A craft takes the highest one that is no more than 1 m over its root.
- For a lift, call it each update with the height it has then. HellForge takes the platform's speed from the change. Let it
  start and stop over about half a second.

## Put a craft on it

Spawn the craft with `entity_spawn` at the spot's place in the world, then call `deck_place` in the same update:

```c
hf->deck_place(mod, craft, carrier, 0, 14.0f, 60.0f, 0.0f); /* x, y, yaw in the joint's axes */
```

It gets the carrier's speed at once, needs no `start_delay`, and is drawn to the spot. It keeps that spot until someone
drives it.

## What happens on it

| The craft | What HellForge does |
|---|---|
| Stands empty | It is lashed down: it keeps its place and heading, whatever the carrier does |
| Has a pilot, its throttle closed | Its brakes hold it to its spot. A jolt stronger than its brake moves it, then it holds again |
| Rolls or hovers along | Speed, drag, brake and turn count against the deck |
| Is a plane at take-off | Its wings feel the wind over the deck, so a carrier under way shortens the run |
| Is a helicopter or a vertical jet in the air | Up to 2 m over its gear it goes with the deck. From there to 8 m that fades to nothing |

A plane or helicopter stands `gear_height` over the deck, a hover at its hover or rest height. A hard landing counts for
[crash damage](mover-damage.md). A launch sled is not used on a deck.

`mover_state` gives `speed`, `turning` and `vertical_speed` against the deck there.

## Where it stands

`deck_state(mod, craft, &state)` returns 1 while the craft stands on a deck, on every machine. Set `state.size` first.

| `HfDeckState` | What it is |
|---|---|
| `carrier`, `index` | The deck |
| `x`, `y`, `yaw` | Its place and heading in the joint's axes |
| `height` | Its root over the deck |
| `speed` | m/s over the deck |
| `held` | 1 while HellForge holds it to its spot. Only on the machine that moves the craft |

## Catapult (SDK 128)

`deck_launch` hooks a plane that stands on a deck to a catapult. Call it on the machine that moves the plane:

```c
HfDeckLaunch l = {.size = sizeof l, .carrier = carrier, .index = 0, .stroke = 30.0f};
l.at[0] = -12.0f; l.at[1] = 44.0f; /* the track's start, in the deck joint's axes; yaw: its heading there */
hf->deck_launch(mod, plane, &l);   /* NULL lets it go */
```

1. HellForge draws the plane to the start and holds it there. It must stand within 6 m and 30 degrees of it.
2. The pilot closes the throttle once, then opens it past half. That fires the catapult.
3. The plane runs along `stroke` metres (5 to 200) and leaves at `speed` against the deck. 0 is 1.5 times its stall speed.
4. For 2.5 s it climbs at 8 degrees on full power, unless its pilot pulls up more or brakes.

- The push is at most 35 m/s². A short stroke then gives a lower speed, which the mod's log tells.
- Opening the throttle backwards lets the plane go again. So does leaving the seat, or something that blocks the track.
- `mover_get` with `HF_MOVER_CATAPULT` gives `HF_LAUNCH_RAIL` while it is held, `HF_LAUNCH_BURN` on the track and
  `HF_LAUNCH_DONE` after. Only on the machine that moves it. `deck_state` gives its place on every machine.

## Wheeled vehicles

A deck does not carry an `HF_MOVE_WHEELS`, `HF_MOVE_DRIVE` or `HF_MOVE_TRACKS` vehicle. Its wheels need a solid shape
under them that the game's wheel rays meet.
