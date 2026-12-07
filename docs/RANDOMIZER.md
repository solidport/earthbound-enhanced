# Item Randomizer (Enhanced Mode)

## Player experience
- **New Game** (Offline or Online character) -> **Enhanced Options** ->
  **Item Randomizer**: Off / Shuffle / Balanced / Chaos, plus toggles for
  Gift boxes, Shops and Enemy drops, and a seed.
- Seeds show as a shareable code like `3FBV-FQFQ`; leave blank for a random one.
  The last character is a checksum, so typos are caught.
- Once the profile is created, the setting is **locked** for that profile in
  both Offline and Online modes. Enhanced Options shows it greyed out with a
  lock icon and the seed code.

## Modes
| Mode | What happens |
|---|---|
| Shuffle | The game's own items, moved to new places. Overall item economy unchanged. |
| Balanced (default) | Each item swapped for one of similar value (6 price tiers). Early game stays fair. |
| Chaos | Anything from the safe pool, anywhere. |

## Safety rules (why it can't break the game)
- **Key items are never moved or placed**: item types 0, 56, 58, 59 (badge,
  quest items, area items like the Zombie Paper and Hawk Eye, letters, keys).
- Only three kinds of slot change: gift box contents, shop stock and enemy
  drops. Items given by people or events are untouched.
- Any slot that originally holds a key item stays exactly as it was, so a
  shop or box that the story relies on still works.
- Shops only receive items with a price, never duplicates within one shop.
- Drop *rates* are unchanged; only the item dropped changes.
- A small deny list (e.g. Monkey's Love) keeps quest rewards in place. This
  list grows from playtesting rather than loosening the rules.

## How it works
- Applied to an in-memory copy of the verified ROM whenever the profile
  loads. The ROM on the SD card is never modified.
- The profile stores only `{mode, toggles, seed}`; the same seed produces
  the same game on Wii U, PC, Linux and Android.
- Verified against the real ROM by `tests/test_common.c` (all modes, seed
  determinism, no change outside the allowed slots).

## Online
- The world, including gift boxes, shops and drops, belongs to the host. A
  randomized host means a randomized world for everyone in that game.
- Hosts can choose whether randomized characters may join (Online Settings).
  A character's own items always stay theirs.

## Not yet
- The menu UI arrives with the game menus (M1/M2). The data layer is done
  and tested now.
- Possible later options: randomize starting items, PSI order, enemy stats.
