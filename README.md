<p align="center">
  <img src="wiiu/art/tv.png" alt="EarthBound Enhanced: a native Wii U port" width="760">
</p>

# EarthBound Enhanced ✨

**EarthBound Enhanced is a native Wii U port of EarthBound**, the SNES classic
about a kid from Onett, a baseball bat, and one very strange meteorite. No
emulator here: the game's own code is turned into real Wii U code, straight
from your ROM, so it runs at a smooth 60 fps right on your console. It plays
just like the original... until you open **Enhanced Options**, and then,
well. Fuzzy pickles! 📸

> **Not a ROM hack.** EarthBound Enhanced is a native port: it doesn't
> patch or change your ROM, and it's its own independent project, not to be
> confused with ROM hacks, mods or other fan projects with similar names.
> The project's name may change in the future.

## You feel the power of Enhanced Mode! 🌟
- 🧊 **EarthBound in 3D.** Step into Eagleland like never before. Walk the
  streets of Onett in **third person**, or see it through Ness's own eyes in
  **first person**. Houses and trees stand tall, characters turn to face
  you, the camera swings around with the right stick, and story scenes play
  out in 3D too. Same game, a whole new dimension. Boing!
- 🌐 **Online with your friends (preview).** A little MMO-sized EarthBound:
  up to **16 players** wandering the same world, over your home network or
  the internet. Name tags over every head, a chat window with an on-screen
  keyboard (tap it on the GamePad, or type on a USB keyboard), **trading**
  goods and money face to face, and a chat that cheers when someone finds
  something rare, reaches a big level, gets a new friend in the party
  (Paula, King, a Flying Man...), makes a trade, lands a SMAAAAASH!!, or
  gets bonked by a Spiteful Crow.
  The world keeps going while you fiddle with your menus.
- 🌟 **New Game+.** Beat Giygas, then do it all again with your party's
  levels, stats, gear and money. Enemies get
  tougher every round, up to **x32**, and your party keeps growing **past
  level 99, all the way to 255**.
- 🎲 **Item Randomizer.** Gift boxes, shops and enemy drops get a good
  shake: Shuffle, Balanced or Chaos. Key items stay put, so the story always
  works, and every run is a brand new trip.
- ⚡ **Hardware-powered.** The game runs as native PowerPC code, the Wii U's
  **graphics chip** draws the 3D world at 60 fps, and its **sound chip**
  plays the SNES's voices, echo and all. Your Wii U does a real day's work
  (and it's happy to help).
- 🖼️ **Picture perfect.** 1080p, **true 16:9 widescreen** (more of the world
  on screen, in battles too), pixel filters, scanlines, an ambient side glow,
  colour styles from Warm TV to Game Boy, and **day and night** that follows
  your real clock. Groovy!
- 📱 **The GamePad, your way.** Show the same as the TV (or play on the
  GamePad alone), keep the original 2D view on it while the TV goes 3D, or
  carry a live **town map** with Ness's marker in your hands.
- 🕹️ **Any controller you like.** GamePad, Pro Controller, Wii Remote with a
  Nunchuk or a Classic Controller. Remap every button, walk with the stick,
  and feel every **SMAAAAASH!!** with rumble.
- 🎒 **Room for all your stuff.** 24 save slots, and a second page of goods
  for everyone, even when you sell, store or hand things over. Goods hop back
  to page 1 by themselves when there's room.
- 💤 **Comfy extras.** Instant text, quick battle text, save when closing,
  updates straight from the menu (with every version's **release notes**),
  and a log that tells the story when something goes strange.

Prefer the classic? Keep the Camera on Original and the extras switched
off, and it's the adventure you remember, at a smooth 60 fps.

Prefer to play on a computer? **Windows and Linux builds come with every
release**, with the same updates and the same goodies. Just know that
**EarthBound Enhanced is a Wii U native port first**: it's made and tested
on the Wii U. **PC and any other platform are highly experimental** and may
not work as designed.

> 🍔 **Bring your own ROM backup!** This project contains no game data or
> game code, only the tools to bring your own copy of EarthBound (USA) to
> life. You'll need a ROM backup made from an EarthBound cartridge you own;
> we can't provide one and won't link to any. It's a fan project made for
> fun, learning and the community: not affiliated with or endorsed by
> Nintendo, APE or HAL Laboratory, and never for sale.

## No emulator, just your Wii U doing its thing 🔬
Most ways to play EarthBound today run an emulator: a program pretending,
instruction by instruction, to be a Super Nintendo. Not here. Nothing
interprets SNES instructions while you play. Each part of the Wii U does a
real job:

- 🧠 **The CPU (IBM "Espresso", three PowerPC cores)** runs EarthBound
  itself. Every one of the game's routines, from Ness's walk to the last
  battle, is translated from the SNES's 65816 into **native PowerPC code**,
  on your console, from your ROM. The SNES's picture and sound chips don't
  exist on a Wii U, so their jobs are done by native code written for this
  console: a picture renderer that draws each frame the way the SNES did
  (that's where widescreen, the 3D view and the filters plug in), and a
  sound mixer with the SNES sound chip's 8 voices, echo and all. The game's
  music driver is translated into PowerPC code too.
- 🎨 **The GPU (AMD "Latte")** puts each finished frame on screen: scaled
  to 1080p on the TV, sent to the GamePad, with smoothing, scanlines and the
  ambient side glow. In the third- and first-person cameras it draws the
  whole 3D world itself, at 60 fps: depth, textures, fog, shadows, and the
  game's own colour effects (battle swirls, dark caves) blended on top.
- 🔊 **The audio hardware** plays the result through the Wii U's own sound
  system, on your TV and your GamePad speaker, kept in step with the
  picture at 60 frames a second. With **Sound: Played by: DSP**
  (the default on Wii U) the Wii U's sound chip plays each of the SNES's voices
  itself, with the echo, instead of the CPU mixing them.

The result? The same game you remember, every note of "Onett" in place,
running on the console in your hands. SMAAAAASH!!

## Getting started on Wii U 🎒
All you need is a Wii U with [Aroma](https://aroma.foryour.cafe/), an SD card
and a ROM backup of your own EarthBound (USA) cartridge.

1. Download **`EarthBound-Enhanced-<version>-WiiU.zip`** from
   [Releases](https://github.com/solidport/earthbound-enhanced/releases/latest).
2. Unzip it onto the **root of your SD card** (it creates
   `wiiu/apps/earthbound-enhanced/`).
3. Copy your EarthBound (USA) ROM backup to
   `wiiu/apps/earthbound-enhanced/rom/earthbound.sfc`
   (with or without a copier header; SHA-1 without header
   `d67a8ef36ef616bc39306aa1b486e1bd3047815a`).
4. Put the SD card in the Wii U and open **EarthBound Enhanced** from the
   Wii U Menu. Look for this little fellow:

   <img src="wiiu/art/icon.png" alt="The EarthBound Enhanced icon on the Wii U Menu" width="96">

The very first time (and after an update), you'll see **"Preparing
EarthBound..."** for a couple of seconds while the game builds itself from
your ROM. It keeps the result on the SD card, so after that it's straight to
the fun.

## Playing on Windows or Linux 💻
> 🧪 **Highly experimental.** This is a Wii U native port; the PC builds are
> a bonus and may not work as designed. If something's off, the Wii U
> version is the one to play.

**Windows x64** and **Linux x64**:

1. Download **`EarthBound-Enhanced-<version>-Windows-x64.zip`** (or
   `-Linux-x64.zip`) from Releases and unzip it into a folder.
2. Copy your EarthBound (USA) ROM backup into its **`rom`** folder (any name ending
   in `.sfc`).
3. Start **EarthBound Enhanced** (`EarthBound Enhanced.exe`, or
   `./earthbound-enhanced` on Linux; Linux needs SDL2, e.g.
   `sudo apt install libsdl2-2.0-0`).

That's it! The game builds itself from your ROM every time it starts (about a
tenth of a second on a PC, faster than a Mr. Saturn can say hello). Saves, settings and logs stay in that
folder. If the ROM is missing or not EarthBound (USA), the game says so.

**Windows x86 and ARM64** ZIPs hold the handy tools for now (`ebpatch`
checks your ROM and copies it to a Wii U SD card); the game itself is on its
way for those PCs, and Android is on the list too.

## Controls 🎮
The GamePad, a Pro Controller, a Wii Remote with a Classic Controller or a
Nunchuk, or (on PC) any game controller or the keyboard. The game's own
buttons are the SNES ones, and every one of them can be changed in
Enhanced Options > **Controls**, along with the buttons for Enhanced
Options, Online (preview) and switching the camera. Pick a button that's
already in use and the two swap; those three always keep a button. **-**
and **+** together always open Enhanced Options too.

**Playing**

| What | Wii U | PC keyboard |
|---|---|---|
| Walk | D-pad or left stick | Arrow keys |
| A (the menu, OK) | A | X |
| B (cancel) | B | Z |
| X (the map, once you have a Town map) | X | S |
| Y (no use in the game) | (none at first: Y opens Online) | A |
| L (talk to, check) | L or ZL | Q |
| R (the bicycle's bell) | R or ZR | W |
| Start | + | Enter |
| Select | - | Right Shift |
| **Enhanced Options** (open, close) | **Left stick button**, or - and + together | Esc or F1 |
| **Online (preview)** (open, close; in a game) | **Y** | Tab |
| **Switch camera** (Original, First person, Third person) | **Right stick button** | |
| Look around in the 3D views | Right stick | , and . to turn, Page Up and Page Down to tilt |
| Back through the chat window (Original view) | Right stick up and down | Mouse wheel over it |
| Flip through the save pages (file screen) | L and R | Q and W |
| Full screen, or back to a window | | F11 (or Display > Display mode) |

**Online**

| What | Wii U | PC keyboard and mouse |
|---|---|---|
| Open the chat box | Online > Chat, or tap the chat window | Enter or T, or click the chat window |
| Type | D-pad and A on the letters (or tap them) | Type |
| Delete a letter (the one before the typing cursor) | B (on an empty line: close) | Backspace |
| Move the typing cursor along the line | L and R (R at the end of the line: a space) | |
| Send | + (or Send) | Enter (with the cursor on the letters or Send) |
| Press the button the cursor is on (Space, Delete, Phrases, Emoji) | A | Enter |
| Close without sending | B on an empty line | Esc |
| Ready-made phrases: turn the page | L and R | Mouse wheel |
| Ready-made phrases: send the one picked, or go back | A, or B | Enter, or Esc |
| Emoji (put one in the line, then go on typing) | X, or Emoji beside Phrases | Click Emoji |
| Emoji: put the one picked in the line, or go back | A, or B | Enter, or Esc |
| Back through the chat, and on | ZL and ZR, or the right stick | Page Up and Page Down, or the mouse wheel over the chat |
| "@" and a name's first letters: put the name in (again: the next) | Y | Tab, or Enter (the list up) |
| "@": pick a name, or hide the list | Tap it | Click it, or Esc |
| Pick another player (whisper, their profile, trade) | Walk up to them and press A (or L), or tap them | Click them |

**Enhanced Options**

| What | Wii U | PC keyboard and mouse |
|---|---|---|
| Move | D-pad or left stick | Arrow keys, or point with the mouse |
| Choose | A (or tap) | X or Enter, or click |
| Back | B | Z, Backspace or Esc, or right-click |
| Close | +, or the left stick button (B or Esc on the first page) | F1 (Esc on the first page) |
| Change a value | Left and right, then A | Left and right, then X or Enter |
| Release notes: scroll | Up and down, or the right stick | Arrow keys, or the mouse wheel |
| Release notes: the version before or after | L and R | Q and W |

A **USB keyboard** plugged into the Wii U works as on PC (Enter, Esc, Tab,
F1, Page Up and Page Down, and typing in the chat; a key that stays held
on its own for 3 seconds is let be until it's let go). A **USB mouse** works
too: its pointer shows only while one is plugged in.

## Staying up to date 📬
- The game checks for a new version when it starts (you can turn this off)
  and gives you a friendly nudge when one is ready.
- Open **Enhanced Options > Updates**: it checks straight away. Choose
  **Download and install**; when it is done, a window asks whether to
  **Restart now** (save your game first: unsaved progress is lost). Choose
  **Not now** to keep playing; **Restart and update** in the menu does it
  later (or **Exit and update**, then open the game again).
- Your saves and settings are kept.
- **View release notes** (also under Updates) shows what changed in every
  version, newest first.
- New launchers (`earthbound-enhanced.wuhb`) install themselves too: they are
  put in place when the game closes (from 0.4.22 with launcher 5 or later).
  Older setups: copy the launcher from the latest Wii U ZIP once.

## Playing online over the internet 🌐
Friends on the same Wi-Fi or network as you need nothing at all: host, and
your game shows up for them under **Join a game**. Friends somewhere else
need nothing either: 🛰️

**The relay does it for you.** When you host, your game opens a room on
the EarthBound Enhanced relay, a little helper on the internet that passes
your game's messages along. The chat says "Friends anywhere can join you
through the relay (code K7Q2PX)", your game shows up for everyone under
**Join a game**, and they're in. No router settings, no ports. Friends can
also type the six-letter **code** in **Join a game** > **Join by relay
code** (it's shown as the **Game join code** on the Online page and in
Game Session while you host).
**Host a game** first shows **Host Network Options**, where **Relay** is On
to start with. If the relay can't be reached at that moment, the game
quietly tries again a few seconds later, then every minute, and tells you
when the room is open. Nothing about your game is kept on the relay: the
room is gone when you stop hosting.

**UPnP (less secure)**: if you'd rather your friends reached you directly,
the game can ask your router to open its door by itself (UPnP). It's Off to
start with, as it opens a port on your router while you host; switch it on
in Host Network Options, under Relay. The chat tells you how it went: "Your router opened
the door" means friends connect straight to you (the relay stays as a
fallback). Prefer to open the door by hand? Here's how, once:

**Hosting by hand (the one whose router lets everyone in)**
1. Load your save, open Enhanced Options > **Online (preview)** (or press the
   **Y** while you play) and choose **Host a game**. Name it,
   or keep "Ness's game".
2. While you host, the top of the Online page shows two addresses: your
   console's IP address **on your network** and your IP address **on the
   internet**. Note the first one.
3. Give the console that address for good, so the next step keeps working:
   in your router's settings, look for **DHCP reservation**, **static lease**
   or **address reservation** and reserve the address for your Wii U (or PC).
4. Forward the game's port to it. In your router's settings (open the
   router's IP address in a web browser; it and the password are often on
   a sticker on the router), find **Port forwarding** (also
   called **Virtual server**, **NAT** or **Applications**) and add a rule:

   | Setting | Value |
   |---|---|
   | Protocol | **UDP** |
   | External (public) port | **52525** |
   | Internal (private) port | **52525** |
   | Internal IP / device | your console's IP address from step 2 |

   Save, and that's it. Hosting on PC? Also allow EarthBound Enhanced
   through the firewall when Windows asks (tick both private and public
   networks), or on Linux open UDP 52525 (for example
   `sudo ufw allow 52525/udp`).
5. Host again. Your game is listed on the internet by itself while you
   host (on Wii U and PC), so friends see it under **Join a game**, marked
   "(internet)".

**Joining** needs no setup at all: Online (preview) > **Join a game**, pick
the game, and off you go (through the relay, or straight to the host when
their door is open; if one way doesn't answer, the game tries the other). Everyone needs the same version of EarthBound
Enhanced (Updates gets you the newest); a game on another version shows
"(needs 0.9.8)" or "(internet, needs 0.9.8)".

**Join by relay code**: on the same page, type the host's six-letter
code (like `K7Q2PX`: the **Game join code** on their Online page or in
their Game Session). If the relay doesn't answer
straight away, the game tries twice more by itself.

**Join by address**: on the same page, choose **Join by address** and type
the host's IP address on the internet (the second one on their Online
page) or a name that points to it (like a free dynamic DNS name). Add
`:port` if they host on a port other than 52525. The game remembers the
last address you typed.

**Nobody can join?**
- Check the rule says **UDP** (not only TCP) and port **52525** both ways,
  and points at the address the Online page shows.
- "Disconnected. Host or join a game to start" right after "Connecting..."
  when joining over the internet: the host didn't answer, so their router
  isn't letting the game in yet (see the steps above). If it still won't
  work, another friend can host instead.
- Restarting the router after adding the rule helps on some models.

## What's inside 🎁
- The original adventure, 1:1, at 60 fps with native sound and saves.
- **Enhanced Options** (left stick button, or **-** and **+** together; a frame at the bottom explains whatever the cursor is on; Camera and Online show while you're in a game). While you play a save, the game goes on behind it, as it does online: your party just stands and waits:
  - Back to the game
  - **Online (preview)**, right under it (more below)
  - Display: **Camera (experimental)** at the top (its own page, below),
    then (on PC) **Display mode**, a window or full screen, then native TV
    resolution (1080p), 4:3, pixel perfect, square pixels,
    16:9 stretch and **true 16:9 widescreen** (more of the world on the
    overworld and in battles), smoothing (off / sharp / soft), **pixel
    filters** (Smooth edges, Extra smooth), scanlines, ambient side
    borders, **colours** (Original, Warm TV, Vivid, Pastel, Sepia,
    Greyscale, Game Boy), **day and night** (outdoors follows your real
    clock), **picture width and height** (down to 80% each, for a TV
    that hides the picture's edges), on Wii U the **GamePad screen**
    (below), and **Show FPS**
  - Display > Camera: Original (the game as it was), or walk around in **third person** or in
    **first person** (the **Renderer** setting picks the Wii U's **graphics chip** (GPU) or the CPU; Original is always the game's own 2D picture, scaled to the screen by the GPU), looking around freely with the right stick (up and
    down too); buildings and trees stand up (solid from every side: the
    third person camera keeps out of them, and starts at a right angle with
    room after a door), characters turn to show the side they face you, and you see far across the world, with smooth
    distant ground and soft shadows. Story scenes stay in the 3D view too
    (the camera looks where the game's does, even when it follows someone
    else); battles stay as they are.
  - Display > **GamePad screen** (Wii U): the same as the TV, the original
    2D view, a live **town map** (the game's own map, labels and Ness's
    marker, once you have a Town map), and while you play online **Online
    players** ("Online players 3/16": everyone in the game, you first,
    with a green dot and "Online", or a yellow dot and "Away" after 15
    minutes without a button; tap someone to whisper, see their profile or
    trade) or **Chat** (all the chat above the chat keyboard: tap a letter
    to start typing)
  - Sound: volume, and on Wii U what plays it: the Wii U's **DSP** sound chip (the default) or the CPU
  - Controls: remap every game button, left stick on/off, and **rumble**
    on SMAAAAASH!! hits (off at first; GamePad, Pro Controller, Wii Remote
    with or without a Nunchuk or Classic Controller, any rumbling
    controller on PC; switching it on gives a short shake)
  - **Gameplay**: **instant text**, **quick battle text** (in battles,
    messages appear at once and move on by themselves), and **save when
    closing** (Exit, Restart or closing the app keeps your progress:
    levels, goods, money and the story; you start again where you last
    saved with Dad). Off at first offline; always on once you've played
    online, until you restart the game, so nothing done online can be
    undone by not saving. A game over that you don't continue from keeps
    your progress the same way, and so does closing the game in the
    middle of a battle you haven't won: it counts as a knockout.
  - Game Session: the save page and slot you're playing, play time (as
    of your last save), game mode (Original or New Game+), randomizer
    mode and seed, and while you're online the game's name, the host's
    address and the Game join code (the Online page shows them too)
  - **Player Profile**: your record in the save you're playing: the
    party's levels, the **device** it's played on (Wii U, Windows, Windows
    ARM, Linux), play time, battles won, enemies beaten, game overs,
    battles you ran from, how far you've walked, online games and trades,
    and **Bosses beaten**, pages of every boss you've beaten and how
    often, in story order and then again for each New Game+ cycle, which
    has its own lines ("Master Belch (NG+2): 3"); **L** and **R** turn
    the pages. Bosses beaten in a save from before the profile count
    too, once each, and New Game+ takes every boss line so far with it
    into the new playthrough. Kept with each save, saved when the game saves
  - Updates: checks for a new version as soon as you open it; Download
    and install, then choose **Restart now** in the window that asks
    (and see your launcher version); **View release notes** for every
    version's changes
  - Advanced: save logs to the SD card (kept under 4 MB), **tests of the
    Wii U's graphics chip and sound chip**, and About
  - Restart game and Exit game (each asks "Are you sure?")
- **Item Randomizer** 🎲: when you start a new game, right after picking your
  window flavour, choose Original, Shuffle, Balanced or Chaos. Gift boxes,
  shops and enemy drops get shaken up; key items never move, so the story
  always works. The choice sticks to that save.
- **24 save slots** 💾: press **L** or **R** (or left and right on the
  D-pad or left stick) on the file screen to flip through 8 pages of 3. A little window under the list shows the slot
  you're on: Original game or New Game+, when it was last saved, and its
  randomizer mode.
- **New Game+** 🌟: finish the game and keep your party's levels and
  stats, gear and money for another adventure.
  - After the credits, pick a slot for it. Starting that slot is a fresh
    game: text speed, stereo or mono, window flavour, the Item Randomizer,
    and names (call everyone something new if you like: the party is
    matched by who they are, not their names). Your gear and money always
    come along.
  - Enemies get tougher every time around: x1.5 on the first New Game+,
    then half as strong again each time, up to **x32** (from NG+62; the
    count itself goes on forever). Their experience and money grow just as
    much. The game shares a battle's experience between everyone still
    standing, as it always has.
  - Your party keeps levelling **past 99, up to 255**; stats stop at 255
    and HP and PP at 999, as the game shows them.
  - First playthroughs are exactly the original.
- **Twice the goods** 🎒: everyone gets a second page of goods, a bag for
  what doesn't fit. Page 1 fills up first; when it's full, new goods still
  come in and something else moves to page 2 to make room. Whoever finds
  something keeps it while either of their pages has room, before it goes
  to the next one in the party. In the menu's
  Goods, once you're in someone's goods (after **A**), press **L** or **R**
  to look in page 2 of their goods (moving on to someone else's starts at
  their page 1): you can use,
  give or drop goods from there (what you give goes to page 1 when there's
  room there).
  Using one brings it to page 1 first, so to equip
  something from page 2, use it, then equip it. **L** and **R** work too
  wherever someone asks for one of your goods (selling in a shop, Escargo
  Express, giving something to someone): what you pick from page 2 moves to
  page 1 first. When page 1 has room again, goods come back up from page 2
  by themselves. What's equipped, key items and teddy bears always stay on
  page 1, and nothing is ever on both pages. Page 2 is kept with your save.
- **Online (preview)** 🌐: play alongside friends, on your network or over
  the internet.
  - Enhanced Options > **Online (preview)** (or **Y**,
    or **Tab** on a keyboard, while you play) > **Host a game**: choose how
    friends reach you (**Host Network Options**: Relay, UPnP), then give it
    a name (or keep "Ness's game"), and your friends pick it under **Join a
    game**: games on your network and on the internet show up by themselves,
    or type the host's code with **Join by relay code** (or their address
    with **Join by address**).
    Friends anywhere can join through the relay, with nothing to set up.
  - Everyone plays their own save. You see each other walking around the
    map, in the original view and the 3D views, with a name tag over each
    head (the name you gave your hero).
  - **Chat**: Online > Chat opens an on-screen keyboard in the game's style
    (D-pad and A to type, B to delete, + to send, or tap the letters on the
    GamePad) with four pages of ready-made phrases too (hello, meeting up,
    trading, out adventuring: L and R turn the page), and **emoji** (40 of
    them, on two pages: L and R turn the page): press **X** (or choose
    Emoji beside Phrases) and A puts one in your line without sending it,
    so you can go on typing. Typed faces turn into emoji too: `:)` `:D`
    `;)` `:(` `>:(` `:O` `<3` `XD` `:P` `:|` `:/` `T_T` and the like, or
    any emoji's name between colons (`:pizza:`, `:thumbsup:`); the emoji
    page shows what to type for the one picked. Each needs a space before
    it (or to start the line), so a web address stays as it is. With a keyboard (on PC, or a USB
    keyboard plugged into the Wii U), press **Enter**, type, and **Enter**
    again to send (**Esc** closes it); with the cursor on a button along
    the bottom (Space, Delete, Phrases, Emoji), Enter presses that button
    instead, every time. A small see-through chat window in the
    bottom-left corner keeps the last lines, each with the time it came
    (Online > Chat window to show it only for new lines, or hide it; **Chat
    size** makes it Small, Medium or Large). Its letters are drawn sharp at
    your screen's own resolution. Tap or click it to start typing. To look
    back through the chat, push the **right stick** up and down (in the 3D
    views, where the right stick is the camera, open the chat box first), or
    use **ZL** and **ZR** while the chat box is open (or the mouse wheel over
    the chat window, **Page Up** and **Page Down** on a keyboard, or tap its
    little arrows); the last 100 lines are kept.
    Type **@** and the players in the game are listed over the chat box,
    narrowed down by the first letters you type; **Tab** (or **Y**) puts
    the first one in, and again the next, **Enter** the one picked (or tap
    one); "@Name" at the start of a line whispers to them. Your IP address
    is said to you once, as you start hosting or join; after that, type
    **/showip** to see it again, or **/showjoin** for the game's join code
    (only you see the answer: nothing is sent).
    Online > **Online players** ("Online players 3/16": how many are in
    the game, of the 16 it can take) lists everyone, you first, each with
    a green dot and "Online" (a yellow dot and "Away" after 15 minutes
    idle) and, on the right, "you", "host", "in a battle" or how quick
    their connection is. Pick a
    player there with the D-pad or stick and **A** (or click or tap them on
    the map, or walk up to them and press **A**) to **Whisper** to them
    only, **View profile** (their Player Profile from the save they're
    playing: levels, the device they play on, play time, battles, bosses
    beaten) or **Trade** (greyed out until you're on the screen together).
    Pick yourself to **Whisper** a note to yourself (only you see it; it's
    never sent) or see your own profile. While you're online, neither Enhanced Options nor
    the game's own menu stops the world: everyone else on the map keeps
    going. In a battle you stay on the map for everyone else, with
    "(battle!)" on your name tag. On New Game+, your name has that New
    Game+'s own colour (green, blue, purple, orange, teal, pink, red, lime,
    then gold from New Game+ 9) in the chat, on your name tag and in
    Online players.
  - **Trade**: stand near a friend (both on the screen together), then
    pick them (Online > Online players, or walk up to them and press **A**,
    or click or tap them) and choose **Trade** (or click or tap **Trade**
    in the chat's "Psst!" note). You wait for their answer ("Waiting for
    Paula to answer...", up to a minute; **Cancel** or **B** calls it off)
    while they're asked "<you> would like to trade with you." with
    **Accept** and **Reject**. Accept, and you're both on the Trade page,
    with each other (the page says who): pick
    what you put up (goods, money, or nothing; "Cash" on the page is the
    money you carry), and see what they put up.
    If either of you calls it off (**B**, or closing the menu, does too),
    the Trade page closes for both (one request every 30 seconds). When you
    both say **Ready**, the swap happens and an "It's a deal!" window says
    what you gave and got (**A** or **B** closes it);
    change anything and you both say ready again. Key items and what you
    have on stay put. Finished trades are cheered in the chat (Online >
    Trade announcements turns that off for yours).
  - **The chat cheers you on**: find something rare (sold nowhere, or worth
    $1000 and more) and everyone hears about it! The chat also tells
    everyone about knockouts (and which enemy did it, with which PSI move
    when it was one), a game over, a level ending in 0, and everyone who
    joins a party (Paula, Jeff and Poo, and those who tag along: Pokey,
    Picky, King, Tony, Bubble Monkey, Dungeon Man, the Flying Men, Buzz
    Buzz, even a Teddy bear), each with a line of their own. It cheers every **boss
    fight** as it begins ("Uh-oh! Ness is squaring off against Frank! Go
    get 'em!") and every boss beaten (with the New Game+ round, "(NG+2)",
    in its own colour), every
    **SMAAAAASH!!** in a battle, in green when your party lands one ("SMAAAAASH!!
    Ness walloped the Spiteful Crow! Whoa!") and in red when an enemy does,
    every **PSI Teleport** ("Whoosh! Ness teleported to Onett!"), and everyone who
    joins the game, with what they play on ("Paula joined from Wii U!
    Welcome to Eagleland!"). When someone comes close enough to trade, you
    get a little "Psst!" of your own ("You're close to Paula. You can
    Trade now."), with **Trade** in it to click or tap.
  - **Key items** 🗝️: get the Franklin badge, the Sound Stone, the Pencil
    eraser or any other key item, and the chat tells everyone, each in
    EarthBound style.
  - **The GamePad's touch screen** works in Enhanced Options (tap an option;
    tap the arrows to change a value), on the chat keyboard, and on the
    chat window and other players when the GamePad shows the game.
  - **A mouse** 🖱️ works too, on PC and plugged into the Wii U (its pointer
    shows only while one is plugged in): point at an option, click to
    choose it, right-click to go back, and the wheel scrolls (or turns the
    phrases' pages).
  - **Boss rematches** 👊: while you're online, a boss you've beaten is
    back at its old spot a day after you last beat it (a "Rematch!" tag
    floats over it). Talk to it for another round: twice as tough, twice
    the EXP and money, and no story scene again. The eight Your Sanctuary
    guardians, Master Belch, the Guardian Diggers, the Clumsy Robot, Master
    Barf, Mini Barf, Starman Deluxe, the Guardian General and the Krakens
    are all up for it; each keeps its own clock, saved with your game.
  - Up to 16 players. Everyone needs the same version. On your network
    nothing needs setting up (on PC, allow the game through the firewall
    when asked). Over the internet the relay takes care of it; UPnP (less
    secure, off at first) or a port forward by hand let friends connect
    straight to you instead (step by step:
    [Playing online over the internet](#playing-online-over-the-internet-)
    below); joining needs nothing.
- If something ever goes wrong, the game shows where instead of freezing.
- Releases: one ZIP per platform (Wii U, Windows x64 / x86 / ARM64, Linux
  x64), each with a `rom` folder for your ROM. Windows x64 and Linux x64
  include the PC game; every PC ZIP has the tools (`ebpatch`, `ebtranslate`).

Being built now (M7): online co-op. 0.9.0 brings internet games, a chat
window, private lines, trading and rare-find news, and 0.9.12 boss
rematches; shared world progress comes next. Peek at [docs/ROADMAP.md](docs/ROADMAP.md) for the full
adventure map.

## On the SD card
```
SD:/wiiu/apps/earthbound-enhanced/
  earthbound-enhanced.wuhb   the app (launcher)
  modules/engine.elf         engine: menus, graphics, sound (the updater replaces it)
  cacert.pem                 certificates for secure downloads
  rom/earthbound.sfc         your ROM
  cache/game-code.bin        game code made from your ROM (made again when needed)
  saves/earthbound.srm       save page 1 (pages 2-8: earthbound-page<n>.srm)
  saves/slots.ini            randomizer / New Game+ chosen for each slot
  saves/ngplus-page<p>-slot<s>.bin   the party carried into a New Game+
  logs/  settings.ini
```

## Something feel strange? 🐛
- `logs/latest.log` (and the earlier `logs/session-*.log`) tell the story of
  what happened.
- If the game stops with an error screen, a photo of it is super helpful.
- Open an issue on GitHub with the log attached, and we'll take a look!

## Where we're at 🗺️
| Milestone | |
|---|---|
| M0 Repo, CI, patcher, logging, controller test | done |
| M1 Native game, sound, saves on Wii U | done |
| M2 Enhanced Options, widescreen, remapping, updater, New Game+ | done (New Game+ in 0.4.24) |
| M2B Self-building engine: supply your .sfc, the game does the rest | done on Wii U (0.4.20) ([docs/SELF_BUILD.md](docs/SELF_BUILD.md)) |
| M2C Automatic launcher updates (built in, no plugin) | done (0.4.22) |
| M3 Item Randomizer, chosen per save slot in the new-game setup ([docs/RANDOMIZER.md](docs/RANDOMIZER.md)) | done (0.4.24) |
| M4 3D view, first pass (CPU) | 0.5.0 to 0.5.11: 3D views (Camera, experimental), GamePad 2D, free-look third and first person, turned characters |
| M5 Wii U hardware engine: a real 3D engine on the graphics chip, sound on the sound chip, with a Hardware / CPU choice | done (0.6.0 to 0.6.8) |
| M6 3D camera rebuilt on the hardware engine | done (0.7.0 to 0.7.4): GPU 3D at 60 fps, story scenes and battle swirls in 3D; New Game+ to x32 and levels to 255 in 0.7.4 |
| M7 Online co-op | in progress: 0.9.0 internet games, up to 16 players, chat, trading (preview) ([docs/ONLINE.md](docs/ONLINE.md)) |
| M8 PC version (Windows, Linux) | done: Windows x64 and Linux x64 playable, with online play |
| M9 Android | planned |
| M10 Raised ground in 3D (bonus): cliff tops and hills at their own height, ramps and stairs between | planned |

Changes per version: [CHANGELOG.md](CHANGELOG.md).

## Building (developers)
- **Wii U**: devkitPro with `wiiu-dev`, `wiiu-sdl2`, `wiiu-cmake`.
  - Launcher + engine (what Releases ship):
    `cmake -S . -B build-wiiu -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake && cmake --build build-wiiu`
  - Optional: a `game.elf` compiled on a PC (`ebtranslate` + `-DEB_NATIVE_GEN=<dir>`,
    see [docs/NATIVE.md](docs/NATIVE.md)); players don't need it.
  - Machine-code check: `tools/native/check_machine_code.sh <rom>`.
  - Replay a player's session from their `logs/` (exact, frame by frame):
    `tools/native/replay.py <rom> logs/latest.log logs/replay-start.srm out/ --from N --to M`.
- **Host tools and tests**: `cmake -S . -B build && cmake --build build && ctest --test-dir build`
- **Versions**: each milestone starts the next minor version (M4: 0.5.0, M5:
  0.6.0); fixes and refinements after it are patch releases (0.5.1, 0.5.2, ...).
- **Releases**: bump `common/version.h`, add a `CHANGELOG.md` section, then run
  the `release` workflow (Actions tab) or push a tag `vX.Y.Z`. It publishes one
  ZIP and one version file (`EarthBound-Enhanced-<Platform>.json`) per platform.

## Layout
```
frontend/        engine front end: video, audio, input, Enhanced Options
native/runtime/  native hardware layer: CPU helpers, picture, sound chip, widescreen, 3D view,
                 and the hooks the translator puts into the game (levels past 99)
wiiu/launcher/   Wii U launcher and module loader
native/translator/ ebtranslate: the game's code -> C from your ROM + data/codemap.bin
tools/native/    developer tools (Python translators, code map export)
data/            codemap.bin (instruction addresses and lengths; no game bytes)
tools/patcher/   ebpatch: verify a ROM and prepare an SD card
common/          shared code (SHA-1, ROM identification, randomizer, New Game+, levels, version)
docs/            roadmap, native port, online design, testing guide
```

## Thank you! 💛
- **EarthBound** (MOTHER 2) was created by Shigesato Itoi and made by APE Inc.
  and HAL Laboratory, published by Nintendo (© 1994, 1995). All rights to the
  game, its characters, music and artwork belong to them. Thank you for the
  most wonderful adventure. Please support the official releases, such as
  EarthBound on Nintendo Switch Online.
- ebsrc disassembly by Herringway and contributors
- wut / devkitPro, Aroma by Maschell, SDL2 Wii U port
- And everyone who tests, reports bugs and keeps the EarthBound spirit alive.
- 🤖 This is an AI assisted project.

EarthBound, MOTHER, Nintendo and Wii U are trademarks of their respective
owners, used here only to say what this project works with.
