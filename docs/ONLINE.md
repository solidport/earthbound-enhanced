# Online Mode design

Model: classic Diablo II "Open / TCP-IP" play. A player hosts a game on their
own console or PC, friends join it, and everyone shares one world. There is no
dedicated server to run 24/7.

## Main menu flow
```
ONLINE MODE
 |- Host Game      -> Online Settings -> pick a character -> world loads
 |- Join Game
 |   |- LAN games       (found automatically on your network)
 |   |- Internet games  (optional public list, see "Game browser")
 |   '- Connect to...   (hostname/DNS or IP:port, recent hosts remembered)
```

## Characters and progress (Diablo II / PSO style)
One character works in both Offline and Online modes. Internally each save is
split into two parts:

| Character (travels with you) | World (stays with the save that owns it) |
|---|---|
| Levels, EXP, HP/PP, stats, PSI | Story/event flags, defeated bosses |
| Equipment, normal items, money, ATM balance | Key items (e.g. Pencil Eraser, Sound Stone) |
| Name, appearance | Which party members have joined, phone/teleport unlocks, location |

- **Offline**: character + your own world = exactly the original game.
- **Hosting**: you play your own character in your own world; your friends join it.
- **Joining**: your character enters the host's world. While online, story
  progress, key items and available party members all come from the host.
  Party members not yet recruited in the host's world sit out (their stats are kept).
- **Back offline**: you keep everything the character earned (levels, EXP,
  items, money). Your offline world is untouched: no story flags or key items
  carry over, so nothing can skip or repeat an event.
- **Story triggers** (cutscenes, event bosses, puzzles) are run by the host;
  other players see the result in sync. Repeatable boss fights after the
  respawn timer are open to everyone.
- **Inventory overflow**: if host key items don't fit beside your items, the
  extras go to a temporary online storage box and come back when you leave.

## Online Settings (set before hosting)
| Setting | Default | Notes |
|---|---|---|
| Game name / password | - | password optional |
| Max players | 4 | 2-8 |
| Visibility | LAN + direct connect | add "Internet list" if enabled |
| Boss respawn interval | 30 min | off, 10-120 min |
| EXP sharing | whole party | or "nearby only" |
| Loot | shared roll | each party member gets their own drop roll |
| Enemy scaling | +35% HP / +15% damage per extra party member | adjustable |
| Free-text chat | on | quick-chat and emotes always available |
| Profile mode matching | Same mode | Same mode / Same mode and seed / Any mode (see RANDOMIZER.md) |

## In the world
- Everyone in the game is visible on the map with name tags; each player
  controls their own Ness/Paula/Jeff/Poo party.
- **Parties**: invite players; the party leader can kick from the party, and
  the host can kick (and ban for the session) from the game.
- **Battles**: any party member's battle awards EXP to every party member
  (or nearby members, per setting) and a loot roll to each.
- **Bosses**: when a party beats a boss, the host records it. After the
  respawn interval the boss appears again as a repeatable fight **without
  replaying its story event**, so cutscenes and flags are never re-run.
- **Puzzles and map blocks** (e.g. the Pencil and Eraser obstacles, road
  blocks, doors) follow the host's flags for everyone, in sync.
- Chat (game/party/whisper), emotes, player list with ping, party HUD.
- Chat text entry: Wii U uses the system keyboard on the GamePad touchscreen (wiiu-sdl2 supports it through SDL text input) plus an on-screen keyboard in the game's own style for TV-only, Pro Controller and Wii Remote players; PC uses the physical keyboard; Android uses its own keyboard. Quick-chat phrases are always available.

## Networking
- **Host-authoritative**: the host's game is the source of truth for world
  flags, boss timers, party membership and loot rolls. Clients send movement
  and battle results; the host validates and broadcasts.
- **Transport**: UDP with a small reliable-message layer (ENet-style).
  Default port 52525, configurable.
- **LAN**: hosts announce themselves by UDP broadcast; the LAN list fills
  automatically. No internet needed.
- **Direct connect**: hostname/DNS or IP. The host needs the port forwarded,
  or UPnP on their router (tried automatically).
- **Cross-platform**: Wii U, Windows, Linux and Android use the same protocol
  and can play together, as long as all are on the same game version.
- **Game browser (optional)**: a tiny listing service where hosts register
  and clients fetch the list. It only stores names and addresses, so it can
  run on a free serverless tier (e.g. Cloudflare Workers) with nothing to
  maintain. Without it, LAN + direct connect still work fully.

## Professional finish
- Version check on connect, with a clear "host is running vX" message.
- Graceful disconnects: a dropped joiner's character is saved; if the host
  leaves, everyone gets a "host closed the game" screen and keeps their
  character progress up to that moment.
- Connection-quality indicator, timeouts and retry with clear messages.
- Profanity filter, mute, and session ban for hosts.

## Risks
- **Boss respawns**: many EarthBound bosses are tied to scripted events. Respawned
  bosses run their battle only; if any boss proves unsafe to repeat, it is
  excluded rather than risking a broken save.
- **Cheating**: characters are saved locally, so they can be edited. Fine for
  friends; there is no anti-cheat.
- **NAT**: some routers (many mobile networks) cannot accept incoming
  connections. Those players can join but not host over the internet.
- **Online changes gameplay** (shared EXP, scaling, respawns): it only applies
  while online, but EXP and items earned online stay with the character.
- **Save splitting** relies on ebsrc's map of the save data; every field will
  be classified and tested before M5 ships.

## Milestones
- M5a: LAN host/join, see each other move, chat
- M5b: direct connect + UPnP, parties, invite/kick
- M5c: host-synced world flags, puzzles, map blocks
- M5d: shared EXP/loot, enemy scaling, boss respawn timers
- M5e: optional internet game list, polish
