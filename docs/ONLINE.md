# Online Mode design (draft)

Model: a shared-world RPG in the style of PokeMMO. Everyone plays their own
copy of the game; the server only shares presence and social features.

## What the player sees
- Main menu gains **ONLINE MODE** next to the normal single-player start.
- In the overworld you see other online players walking around the same area,
  drawn as their own lead character with a name tag.
- **Emotes**: a radial or quick menu of reactions shown as speech-bubble icons
  above your character.
- **Chat**: quick-chat phrases (works with any controller) plus free text using
  the Wii U on-screen keyboard. Local (same map), party and global channels.
- **Parties**: invite nearby players. Party members appear on the map screen,
  get a shared-loot roll when any member wins a battle, and face scaled-up
  enemies while partied.
- Everyone keeps their own party (Ness, Paula, Jeff, Poo) and their own story
  progress. **No one controls another player's characters.**

## What stays the same
- Battles, story, events and saves are the original single-player game.
- Offline play never needs a server or an account.

## Architecture
- Client sends at ~10 Hz: map id, position, facing, sprite id, emote state.
- Server keeps players bucketed by map sector and only forwards nearby players
  (interest management), so it scales and saves Wii U bandwidth.
- Transport: plain TCP with length-prefixed binary messages first; UDP later if
  movement looks jittery. TLS via mbedTLS once the protocol settles.
- Server: small standalone program (Linux/Windows), runnable on a home PC or a
  cheap VPS. Needs one forwarded port.
- Saves stay on the console in v1. Server-side characters (anti-cheat) only if
  this ever becomes a public community server.

## Risks and open questions
- **Moderation**: free-text chat needs a word filter, mute/block, report, and
  rate limits. Quick-chat-only can be a server setting.
- **Cheating**: with local saves, levels and loot can be edited. Fine for
  friends; a public server would need server-side validation.
- **Visibility**: a public server for a Nintendo game raises takedown risk
  well above a private one. Recommend invite-only to start.
- Shared loot and scaled enemies change gameplay, so they only apply in
  Online Mode and never touch the offline game.

## Milestones
1. Presence: see other players move (M5a)
2. Emotes + quick chat (M5b)
3. Free text chat, parties (M5c)
4. Party loot/scaling (M5d)
