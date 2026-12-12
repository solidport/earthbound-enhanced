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
 |   |- Live games      (server browser, Among Us style - see below)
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
  other players see the result in sync. Boss rematches (0.9.12) are open to
  everyone online, each player against the bosses of their own save.
- **Inventory overflow**: if host key items don't fit beside your items, the
  extras go to a temporary online storage box and come back when you leave.

## Online Settings (set before hosting)
| Setting | Default | Notes |
|---|---|---|
| Game name / password | - | password optional |
| Max players | 16 | 2-16 |
| Visibility | LAN + direct connect | add "Internet list" if enabled |
| Free-text chat | on | quick-chat and emotes always available |
| Profile mode matching | Same mode | Same mode / Same mode and seed / Any mode (see RANDOMIZER.md) |

## In the world
- Everyone in the game is visible on the map with name tags; each player
  controls their own Ness/Paula/Jeff/Poo party.
- **Host**: the host can kick (and ban for the session) from the game.
- **Trading**: two players can trade money and items. Both see the offer
  and both confirm before anything changes hands. Key items can't be
  traded.
- **Bosses**: a beaten boss waits at its old spot again a day after it was
  last beaten, as a rematch **without replaying its story event**, so
  cutscenes and flags are never re-run (0.9.12, below).
- **Puzzles and map blocks** (e.g. the Pencil and Eraser obstacles, road
  blocks, doors) follow the host's flags for everyone, in sync.
- Chat (game/whisper), emotes, player list with ping.
- Chat text entry: Wii U uses the system keyboard on the GamePad touchscreen (wiiu-sdl2 supports it through SDL text input) plus an on-screen keyboard in the game's own style for TV-only, Pro Controller and Wii Remote players; PC uses the physical keyboard; Android uses its own keyboard. Quick-chat phrases are always available.

## Networking
- **Host-authoritative**: the host's game is the source of truth for world
  flags and boss timers. Clients send movement, trades and battle results;
  the host validates and broadcasts.
- **Transport**: UDP with a small reliable-message layer (ENet-style).
  Default port 52525, configurable.
- **LAN**: hosts announce themselves by UDP broadcast; the LAN list fills
  automatically. No internet needed.
- **Direct connect**: hostname/DNS or IP. The host needs the port forwarded,
  or UPnP on their router (tried automatically).
- **Cross-platform**: Wii U, Windows, Linux and Android use the same protocol
  and can play together, as long as all are on the same game version.
- **Live server browser (Among Us style)**: when you host you choose
  Public, Friends (room code) or Private. Public games appear in a live list
  on everyone's Join screen: host name, game name, players 2/16, ping, mode
  (Original / randomizer + seed lock), version, and
  whether it is joinable now. The list refreshes by itself; pick one and join.
  A 6-letter room code joins Friends games directly.
  Behind it is a tiny listing service: hosts send a heartbeat every few
  seconds and disappear from the list when they stop. It stores no game data
  and plays no part in the game itself, so it is not a game server; it can
  run on a free serverless tier (e.g. Cloudflare Workers + KV) with nothing
  to maintain. It also helps two players behind home routers find each other
  (UDP hole punching), so most hosts will not need to open ports. If it is
  ever offline, LAN and direct connect still work.

### Ports
- LAN: no router changes. On PC, allow the game when Windows Firewall asks.
- Internet, hosting: forward UDP 52525 on your router to the host (UPnP and
  hole punching are planned, so most hosts won't need to).
- Internet, joining: nothing to open.
- Some connections (many mobile networks) cannot host over the internet
  (they can join).

## Professional finish
- Version check on connect, with a clear "host is running vX" message.
- Graceful disconnects: a dropped joiner's character is saved; if the host
  leaves, everyone gets a "host closed the previous game" screen and keeps their
  character progress up to that moment.
- Connection-quality indicator, timeouts and retry with clear messages.
- Profanity filter, mute, and session ban for hosts.

## Risks
- **Boss rematches**: many EarthBound bosses are tied to scripted events.
  Rematches run their battle only, and only bosses that stand on the map
  until beaten (their own flag set by their own fight) are included; the
  rest are left out rather than risking a broken save.
- **Cheating**: characters are saved locally, so they can be edited. Fine for
  friends; there is no anti-cheat.
- **NAT**: some connections (many mobile networks) cannot accept incoming
  connections. Those players can join but not host over the internet.
- **Online changes gameplay** (boss rematches, trading): it only applies
  while online, but EXP, money and items earned online stay with the
  character.
- **Save splitting** relies on ebsrc's map of the save data; every field will
  be classified and tested before M7 ships.

## Milestones
- M7a (0.8.0, preview): LAN host/join, see each other move, chat
- M7b (0.9.0, preview): internet game list, game names, up to 16 players,
  chat window and private lines, trading (money and items, not key items),
  rare-find news
- M7c: direct connect by address, UPnP / hole punching, kick
- M7d: host-synced world flags, puzzles, map blocks
- M7e: boss rematches (0.9.12), polish

## What 0.8.0 does (M7a)
- **Menu**: Enhanced Options > Online (preview): Host a game, Join a game
  (the games on the network, found by broadcast), the players with their
  ping, Chat, Leave the game. Hosting and joining need a save being
  played; going back to the title screen leaves the game.
- **Each player plays their own save.** Nothing is shared but where each
  party leader is (its spot on the map, sprite, direction and step, and the
  sprite priority the game gave it) and chat lines. The host relays both to
  the others.
- **Other players on the map** (native/runtime/remote.c): drawn by the
  engine, never added to the game's memory. Their picture comes from the
  player's own ROM: the sprite group's frame for that direction and step,
  placed by the group's sprite template the way CREATE_ENTITY does. In 2D
  they are extra sprites after the game's own, so the game's sprites stay
  in front and roofs and tree tops cover them as they cover the party; in
  the 3D views they are extra characters with their own picture, turned to
  the camera. Shown only while the overworld is on screen. Movement is
  smoothed between the 20 updates a second.
- **Name tags** over each other player (the hero's name from their save),
  in 2D and 3D. **Chat**: an on-screen keyboard in the game's style and
  ready-made phrases (any controller), or a PC keyboard (T, Enter, Esc).
- **Network** (common/udp.c, common/netplay.c): UDP port 52525; a
  handshake with the version (a different version is refused, with the
  host's version shown); chat and players joining or leaving are resent
  until acknowledged and arrive in order; positions are latest-wins; pings
  every second; 8 seconds of silence ends a connection. On Wii U the
  engine reaches the system's network library through the launcher's
  dynamic linker (launcher 5 and later).
- Up to 4 players (the protocol allows 8).
- Not yet: party members following each leader, the system keyboard on the
  GamePad, direct connect by address, and everything from M7b on.

## What 0.9.0 does (M7b)
- **Internet game list** (tools/lobby: a Cloudflare Worker). A host sends
  its game's name, its hero's name, the version, the port, the player count
  and its address on its network every 60 seconds; a game not heard from
  for 150 seconds drops off. The list is kept in the Durable Object's
  storage (Cloudflare puts idle objects to sleep), and a game's random id,
  not its address, lets its host update or remove it (some connections go
  out through a different address each time). The reply tells the host its public address,
  shown on the Online page beside its network address. The Join page asks
  for the list every 8 seconds while open (games of the same version only)
  and shows it after the network games, leaving out any found both ways;
  players behind the same public address as a host get its network address
  and connect to that. The list only finds games: play goes straight
  between players, as before. Requests go through the launcher's network
  thread (common/net.c; POST needs launcher 4 or later) and never while
  the updater is using it. Not in the PC game yet (no network library
  there): it lists network games. Text in and out: common/lobby.c.
- **Game names**: Host a game opens the chat box with "Name's game" (the
  hero's name) to send as it is or change; the name goes out with the
  handshake and the network announcements.
- **16 players**: the host relays positions, chat and the rest to up to 15
  others (protocol 3).
- **Chat window**: the last 24 lines (chat white, game news grey, private
  lines pink, finds gold), the newest 5 in the screen's bottom-left corner
  in the game's small font (8x8, from the ROM) on half see-through deep
  blue; 10 above the keyboard while typing. Over the GPU's 3D view the
  panel is a colour of its own (V3_GLASS) that the overlay texture turns
  into half-transparent blue, so the graphics chip blends it. Online >
  Chat window: Shown (in battles only 8 seconds after a new line, as the
  game's windows sit low there), New lines (8 seconds after each), Hidden
  (only while typing).
- **The menu while online**: Enhanced Options opens over the running game
  (the game's frames go on with no buttons pressed, and the online page's
  lines are refreshed every frame), so being in the menu never stops the
  game or the session. Offline it still pauses the game, as before.
- **Private lines**: the Online page's player lines open the chat box
  addressed to that player; the host passes the line to them only. Both
  sides see it in pink.
- **Trading** (frontend/online.c, common/eb_items.c): offers, accepts,
  "done" and "off" messages go through the reliable channel between two
  players. The one who offered checks again and does their side first,
  then the other does theirs; while either is in a battle it waits. Goods
  are found in the party's inventories (unequipped ones only) and moved the
  way the game's own routines do (later goods move up, equipment slot
  numbers follow); money stays within the game's $99,999. Never traded:
  items the game won't let you give, key and story items (letters, keys,
  tickets, story goods), and items that change over time (eggs, chicks).
- **Rare-find news**: every frame the party's goods are counted (all four
  characters, Escargo Express storage and deliveries, so moving things
  about isn't a find). When the count of a tradeable item that no shop
  sells (the shop table, so a randomizer's shops count) goes past the most
  there has been lately, everyone gets a line about it. Pizza deliveries
  and junk are left out; a whole new inventory at once (loading a save) is
  not news.
- **Trading** (0.9.11): a session between two players on the screen
  together (presence within 192 x 112 pixels). Each side's offer (one
  item, money) is numbered and sent whenever it changes; "ready" names the
  two numbers it agrees to, so any change makes it stale. When both are
  ready on the same numbers, the lower player id checks its side and sends
  a go-ahead; the other checks its side, swaps and says done; then the
  first swaps (after a battle, if one started). Messages go through
  np_trade_send (16 bytes). A first offer is a question for the other
  player (the Trade? page, Yes / No; 30 seconds without an answer is no):
  Yes answers with their own offer, and both go to the Trade page; No
  closes it ("they said no"). Either calling it off closes the Trade page
  on both sides. Finished trades are cheered by the lower id
  when both have Trade announcements on.
- **Knockout news** (0.9.11): in a battle, CURRENT_ATTACKER and
  CURRENT_TARGET (battler addresses) tell which enemy last went after each
  of the four; its name comes from the enemy table (with "the" when the
  game uses it) and the move's from the PSI table when it is a PSI move.
- **Party news** (0.9.10): the party list (game_state.party_members: the
  four and the members who travel with them, 5-17) is watched like the
  goods; someone new in it gets a line of their own (common/eb_items.c,
  ei_join_line), naming the party's leader (Jeff in his own chapter) and
  the dog by the name the player gave him. Several changes at once (a
  load) aren't news.

## What 0.9.9 changes
- **The PC game is on the internet game list too.** It has no network
  library, so common/net_plain.c talks plain HTTP itself (the list is
  plain HTTP): one request at a time on a thread, answers in memory,
  sized or chunked; https:// and downloads are refused. PC hosts are
  listed and PC players see the list, like on Wii U.
- **Every version's games are listed.** The Join page asks for the whole
  list (`/list` without a version) and shows games of your version first;
  others read "Name (internet, needs 0.9.8)" and joining one gets the host's own
  "The host is running version ..." answer. Older versions still ask with
  `?version=` and see what they saw before.
- **Join by address** (Join a game page): the host's address typed in the
  chat box, a dotted address or a name, with `:port` if not 52525. Names
  are looked up with the system's resolver (nsysnet's gethostbyname on
  Wii U, getaddrinfo on PC; it blocks for the moment it takes). The last
  address is kept in settings.ini (`join_address`) and offered next time.
  The Online page opens to show how the join goes; "Disconnected. Host or
  join a game to start" when the host can't be reached over the internet
  (the log says it didn't answer).
- (0.9.9 also warned a host whose internet address changed; 0.9.10 took
  that out, as it could be wrong.)

## What 0.9.12 changes
- **Boss rematches** (common/rematch.c, frontend/rematch.c). The bosses
  are the characters (npc_config) that stand on the map until their fight
  sets their own event flag, with a battle from the boss range (448 on):
  the eight Your Sanctuary guardians, Master Belch, the five Guardian
  Diggers, the Clumsy Robot, Master Barf, Mini Barf, Starman Deluxe, the
  Guardian General and the three Krakens. Their spot is the character's
  place in the sprite placement table (areas of 256 x 256 pixels, 32
  across); how they look is the character's sprite. All read from the
  player's ROM.
- While online, a boss whose flag is set and that was beaten at least a
  day ago (or before times were kept) is drawn at its spot like another
  player (native/runtime/remote.c), with a "Rematch!" tag.
- Three hooks (native/translator/hooks.h): where TALK_TO returns what was
  found to talk to (nothing: the frontend may give the rematch text), and
  CC_1F_23's call of INIT_BATTLE_SCRIPTED, before (the battle) and after
  (won or lost). Checked against the USA ROM's bytes, like the others.
- The rematch text is written in the game's own text codes (a question,
  Yes/No, close the windows, 1F 23 the boss's battle, 1B 03 to the end if
  lost, a line when won) into the unused space at the end of bank EF
  (EFF600, after a 4-byte marker) of the copy of the ROM image the game
  reads (main_native.c makes one if the game was reading the original).
- For the battle, its enemies' HP, PP, offense and defense are doubled,
  and their EXP and money, in that copy (capped as New Game+ caps them),
  and put back as soon as the battle is over.
- A boss's time is kept when its battle is won: a rematch, or the story's
  own fight (the nearest boss with that battle). The times go with each
  save, written when the game saves (saves/rematch-page<P>-slot<S>.bin,
  "EBR1", then a time for each boss), copied and erased with it on the
  file screen (inventory.c tells: inv_save_news).

## What 0.9.13 changes
- **UPnP** (common/upnp.c): when hosting (and Online > Open router port is
  on), an SSDP M-SEARCH to UPnP's standard multicast IP address and port
  (InternetGatewayDevice:1 and :2, WANIPConnection:1, three times a second
  apart), also sent straight to the usual router IP addresses on the
  console's network (ending in 1 and in 254), finds the router;
  its description (plain HTTP on the home network) gives the control URL of
  its WANIPConnection (or WANPPPConnection) service; AddPortMapping asks it
  to send UDP 52525 to this device, for an hour, renewed every half hour
  while hosting (routers that only keep mappings for good, error 725, get
  one with no end). A mapping already there (error 718) is checked with
  GetSpecificPortMappingEntry: if it comes to this device and has the
  game's own description (one left behind when the app closed while
  hosting), it is removed and made again, once, so it is renewed and
  removed as usual; one set up by hand for this device is left as it is
  (and not removed later). GetExternalIPAddress is asked for the log. When
  hosting stops, DeletePortMapping removes the one the game made, and the
  log says whether the router confirmed it. Everything is polled once a frame over non-blocking sockets
  (common/udp.c now has TCP too: nsysnet's connect, send, recv and select
  on Wii U); nothing blocks. The chat says how it went.
- **Key item news** (common/eb_items.c, ei_key_line): a key item new in the
  party's goods (as the rare finds are watched) gets a line for everyone,
  a few with lines of their own; once each while online, and nothing when
  a whole inventory appears at once (a load).

## What 0.9.14 changes
- **The relay** (tools/relay, common/relay.c): a Cloudflare Worker with one
  Durable Object per room, using WebSocket hibernation. `GET /host`
  (WebSocket) opens a room and names it (six letters and digits, no I, O,
  0 or 1); `GET /join/CODE` joins it (404 no such room, 409 full). Over
  plain HTTP on port 80, like the game list: the console then needs no
  TLS for it. Messages: from a player, one or more packets (2-byte length,
  then the packet); to the host, the player's number (1..15) and those
  packets; from the host, packets for players (number, length, packet);
  text to the host, "join N" and "left N"; "ping" is answered "pong"
  without waking the room. Nothing is stored; a room ends with its host.
  The game's client is a small WebSocket client over common/udp.c's TCP,
  gathering packets and sending them about 20 times a second (the relay's
  work, and the free plan's daily allowance, scale with messages, not
  bytes). `.github/workflows/relay.yml` deploys it and plays a short game
  through it with the game's own code (tests/test_relay.c).
- **netplay**: a relay player has a stand-in IP address of its own, made
  from its number in the room (the host's is number 0, for a player), on
  port 1, so the
  rest of the session code is unchanged. np_tick drives the relay; a
  player leaving the room leaves the game at once; a player whose relay
  fails (no such room, the host left) fails with its reason.
- **Hosting**: a room is opened when Online > Relay is on (on at first) and
  listed with the game (`relay` in the game list, with `open` when UPnP
  opened the router). **Joining** an internet game: through the room first,
  or straight to the host when `open`, and the other way after 3 seconds
  without an answer (or when the relay fails). Join by address takes a
  code as well.
- **UPnP** is "UPnP (less secure)", off at first (its setting has a new
  name, `upnp_on`, so it is off for everyone until switched on).
- **News**: a boss beaten (a battle a script started, with an enemy marked
  as a boss), sent as `M_NOTE_NG` with the New Game+ round for its colour;
  PSI Teleport (PSI_TELEPORT_STATE going to 1 there, 2 crashed, for the
  party's own styles); joining with the device (`platform` in CONNECT and
  JOINED); a private line when another player comes within trading range.

## What 0.9.15 changes
- **Picking a player on the map**: a click (the mouse, on the TV picture)
  or a tap (the GamePad, when it shows the TV's picture) near another
  player's name tag opens the Online page with that player picked
  (`online_player_tap`: the nearest tag within about a figure's width,
  from the tag down to the feet). Only where the tags are drawn: not on
  the GamePad's town map or its plain 2D picture, and not while a menu or
  the chat box is open. Boss rematch figures are left out.

## What 0.9.16 changes
- **Host Network Options**: Relay and UPnP are chosen just before hosting
  (a page between Host a game and the game's name), not on the Online page.
- **The relay, tried again**: a host's room that doesn't open is tried
  again after 2, 4, 8, 15 and 30 seconds, then every minute (and at once a
  room that closes). The relay's name has several addresses: they are all
  looked up (`eb_udp_resolve_all`) and tried in turn, and looked up again
  every second failed try. A connection's outcome comes from the socket's
  own error (`SO_ERROR`) after `select`, and every failure is logged with
  its reason (`no connection to the relay (connection failed (7))`). A
  player joining by code alone tries the relay twice more (after 2 and 5
  seconds) when it wasn't reached; "no such room" and "full" are final.
- **Join by relay code**: its own entry in Join a game.
- **Talking to a player**: A pressed while facing another player within
  one step (the rematch bosses' facing test, closer) opens the Online page
  on them; the A never reaches the game. Talk to (or L) that finds no one
  in the game itself does the same through the TALK_TO hook, with an empty
  text so the game says nothing.
- **The chat window's own layer** (frontend/chatlayer.c): drawn at the
  screen's resolution into an RGBA texture the GPU blends over the
  picture (TV, and GamePad when it shows the TV's picture), only redrawn
  when it changes. Its letters are four public-domain X11 "Misc Fixed"
  fonts (5x8, 6x9, 7x14, 8x13; common/misc_fonts.h, made by
  tools/fonts/make_misc_fonts.py), the one and the scale picked so a line
  is about 1.9%, 2.6% or 3.4% of the picture's height. 100 lines are kept,
  each with its time; scrolling counts lines from the newest.
