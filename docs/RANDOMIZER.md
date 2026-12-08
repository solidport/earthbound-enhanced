# Item Randomizer (Enhanced Mode)

## Player experience (0.4.24)
- Start a new game: after text speed, sound and window flavour, the game asks
  **Item Randomizer**: **Original game** / Shuffle / Balanced / Chaos. Gift
  boxes, shops and enemy drops are all randomized, with a fresh seed.
- The choice is locked to that save slot (`saves/slots.ini`, by save page
  and slot) and used every time the slot is continued. Enhanced Options >
  Game Session shows it.
- Save pages: L or R on the file screen flips between 8 pages of 3 slots.
- 0.4.23 profiles were moved to save pages (their slots keep the profile's
  randomizer).
- New Game+ slots can be randomized too; enemies are also tougher there.

## Modes
| Mode | What happens |
|---|---|
| **Original** (default) | The unmodified game: every item exactly where it always was. |
| Shuffle | The game's own items, moved to new places. Overall item economy unchanged. |
| Balanced | Each item swapped for one of similar value (6 price tiers). Early game stays fair. |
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

## Online: does my mode have to match the host?
The world (gift boxes, shops, drops) always belongs to the host, so everyone
in a game plays the host's item layout. Whether a joiner's own profile mode
must match is a host setting, chosen in Online Settings:

| Host setting | Who can join |
|---|---|
| **Same mode** (default) | Only profiles with the same randomizer mode as the host (Original with Original, Balanced with Balanced...). Seeds may differ. |
| **Same mode and seed** | Exact match only: for races and shared-seed challenges. |
| **Any mode** | Everyone; the host's layout applies while online. |

- The game browser shows each game's mode (and seed when relevant), and greys
  out games your profile can't join with the reason, e.g. "Host: Original only".
- Joining never changes your profile's own locked mode: back offline you play
  your own layout again, keeping the items and levels you earned.
- Other locked profile options (New Game+ cycle) follow the same rule set.

## Not yet
- Possible later options: randomize starting items, PSI order, enemy stats.
