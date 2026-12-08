# Item Randomizer (Enhanced Mode)

## Player experience (0.4.23)
- **Enhanced Options -> Profiles and randomizer -> New randomizer profile**:
  Shuffle / Balanced / Chaos, toggles for Gift boxes, Shops and Enemy drops,
  and a seed (**New seed** rolls another). **Create and play** restarts the
  game in the new profile with empty save slots.
- **Profile** + **Play this profile** switches between profiles (the game
  restarts). "Original game" is always there and uses the usual
  `saves/earthbound.srm`, so existing saves are untouched.
- Each randomizer profile has its own save file, `saves/rando-<mode>-<seed>.srm`,
  and is listed in `profiles.ini`. Up to 7 randomizer profiles.
- Typing in a friend's seed is planned; for now copy their `randomizer=` line
  into `profiles.ini`.
- Seeds show as a shareable code like `3FBV-FQFQ`; leave blank for a random one.
  The last character is a checksum, so typos are caught.
- Once the profile is created, the setting is **locked** for that profile in
  both Offline and Online modes. Enhanced Options shows it greyed out with a
  lock icon and the seed code.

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
