# Changelog

All notable changes to EarthBound Enhanced. Until 1.0.0 every build bumps
the last number; milestones move the middle one (0.5.0: 3D view). Each release's notes on GitHub are taken from its
section here.

## [0.9.22] - 2026-12-13
### Added
- **New Game+ colours for names**: each New Game+ has its own colour, from
  New Game+ 1 to 9 and on (green, blue, purple, orange, teal, pink, red,
  lime, then gold). A player's name shows in theirs in the chat, over their
  head on the map, and in Online players, so everyone can see how far
  they've come. Names from the original game keep their usual colour. News
  from New Game+ 5 and later has its own colour too.
- **"It's a deal!" window** when a trade goes through: who it was with,
  what you gave and what you got. A or B closes it.
- **Game mode in Player Profile**: Original, New Game+, New Game+ 2 and
  so on, in that New Game+ colour; yours and other players'.
- **Getting ready for the new name, EagleBound Online**: updates are looked
  for under the new name as well as this one, so the next version reaches
  you either way.

### Changed
- **Closing the Trade window calls the trade off** for both of you, with B
  or by closing the menu (before, B only went back to Online and the trade
  stayed open). Once you're both ready and the swap is going through, it
  finishes.
- **Picture width and Picture height go 1% at a time both ways**: Left
  makes the picture smaller and Right bigger (Up and Down don't change
  them), and they stop at 100% and 80% (Left from 100% used to jump
  straight to 80%).

## [0.9.21] - 2026-12-13
### Added
- **Online players** on the Online page, as "Online players 3/16" (how
  many are in the game, of the 16 it can take): everyone in the game, you
  first, in a list you go through with the D-pad, the stick or the arrow
  keys, A or Enter to pick, B or Esc to go back. Each line looks like the
  GamePad's: a green dot and a small "Online", or a yellow dot and "Away"
  after 15 minutes idle (green again as soon as they play), and on the
  right "you", "host", "in a battle" or their connection speed. Pick someone to
  **Whisper**, **View profile** or **Trade**; pick yourself to Whisper a
  note to yourself (only you see it; it's never sent) or see your own
  profile. Games with more than four players list everyone.
- **Trade on a player's page**, however you get there: Online players,
  walking up to them and pressing A, or clicking or tapping them. It's
  greyed out until you're on the screen together.
- **Trade requests, as in an online game**: asking someone to trade shows
  "Waiting for Paula to answer..." with the seconds left (a minute) and
  Cancel (B too); they get "Ness would like to trade with you." with
  **Accept** and **Reject** (B too). Accept, and you're both on the Trade
  page, with each other: the page says who ("With: Paula") and it can't be
  changed there. No answer in a minute: it's off.
- **Trading talks like EarthBound**: what the chat tells you about a trade
  has more of the game's spirit ("Knock knock! Ness would like to trade
  with you!", "Paula said yes! Let's make a deal!", "It's a deal! You gave
  a Cookie to Paula and got $20. Fuzzy pickles!").
- **"Trade" in the chat's "Psst!" note** is a link: click it with the mouse
  or tap it on the GamePad to ask them to trade.
- **Device in Player Profile**: what the save is played on (Wii U,
  Windows, Windows ARM, Linux), yours and other players'.

### Changed
- **Goods, Who?: L and R as in the game itself**: L picks, as A does, and
  R does nothing (0.9.20 had both do nothing there). In someone's goods
  they turn the page, as before.
- The Online page no longer lists the players or Trade itself: both are in
  Online players. The chat's "close by" note now reads "Psst! You're close
  to Paula. You can Trade now. How about it?", and comes only as someone
  comes into range after being out of it for 2 minutes or more: not again
  while you stay close, nor when you meet again soon after.
- The GamePad screen **Players** is now **Online players**, with
  "Online players 3/16" at the top and you first.
- **Display > GamePad screen** (Wii U) moved out of Camera, just above
  Show FPS.

## [0.9.20] - 2026-12-12
### Added
- **Two more GamePad screens for online play** (Display > Camera >
  GamePad screen, alongside Same as TV, Original 2D and Town map):
  - **Players**: everyone in the game, each with a dot by their name:
    green and "Online" while they play, yellow and "Away" once they've
    gone 15 minutes without a button, key or tap. Beside it: you and the
    host, "in a battle", or how quick their connection is. Tap someone to
    whisper or see their profile.
  - **Chat**: the chat on the GamePad, the lines above and the chat
    keyboard below, as when typing. Tap a letter to start typing (the game
    waits while you type, as before); tap the little arrows to look back.
  - Not in an online game, each says how to get there; in Enhanced Options
    and at the title screen the GamePad shows the TV as usual.
- **Chat commands /showip and /showjoin**: typed as a line of their own,
  /showip tells you your IP address and /showjoin the game's join code
  (how friends anywhere join). Only you see the answer; nothing is sent.
- **"away" on the Online page** in place of a player's connection speed,
  once they've been away 15 minutes. Everyone needs this version to see it.

### Changed
- **Goods: no page turn on the Who? choice.** L and R turn the page once
  you're in someone's goods (after A), as before; on the Who? choice they
  now do nothing (they used to take the choice back to Ness while turning
  the page), and the page tag there leaves out "L/R".
- **Player Profile > Bosses beaten** explains the tag at the bottom: "(NG+n)
  means beaten in New Game+ n. L and R turn the pages."

### Fixed
- **DSP fix: the deep bass is back** (Sound: Played by: DSP). Low bass
  notes could start up to a quarter of a second late, and short ones not at
  all, so tunes such as Pokey's theme lost much of their bass. Every note,
  in all the music and sound effects, now starts on time whatever its
  pitch, as with CPU.
- **A USB keyboard and mouse plugged into the Wii U no longer lock up the
  buttons.** Some keyboard receivers report a key held that nobody is
  pressing. From start-up it counted as Start held (and A in Enhanced
  Options), so the left stick button opened Enhanced Options and it
  closed again at once, and once open (with Esc) it answered no button,
  key, click or tap. A key now counts only once it has been seen let go,
  and on the Wii U a key held for 3 seconds without a break is taken as
  stuck until it's let go (not the arrows and the camera keys). A
  controller button already held when the controller connects counts
  once it's let go too.
- **Enhanced Options and the chat box: a button still held when they
  open** does nothing until it's let go, as before, but no longer stops
  every other button working meanwhile.

## [0.9.19] - 2026-12-12
### Added
- **Twenty more emoji** (40 in all, on two pages: **L** and **R** turn the
  page): laugh, love, tongue, meh, confused, cry, skull, ghost, thumbs
  down, check, cross, pizza, cookie, cap, UFO, mushroom, phone, sun, moon
  and sparkle.
- **Typed faces turn into emoji** in the chat: `:)` `:D` `;)` `:(` `>:(`
  `:O` `<3` `XD` `:P` `:|` `:/` `T_T` and the like, and any emoji's name
  between colons (`:pizza:`, `:thumbsup:`). A face needs a space before it
  (or to start the line); ones that end in a letter or a digit turn once
  you type a space after them or send. The emoji page shows what to type
  for the one picked. Not in a game's name, an address or a relay code.
- **See other players' profiles.** Picking a player on the Online page
  (or on the map: click or tap them, or walk up to them and press A)
  opens their page: **Whisper** to talk to them only, or **View
  profile** to see their Player Profile from the save they're playing
  (their party's levels, play time, battles won and so on, and every
  boss they've beaten). Your own line shows yours. Everyone in the game
  needs this version.
- **"@" in the chat lists the players.** Type `@` (it's on the chat
  keyboard now, after `=`) and a list of the other players in the game
  comes up over the chat box; the first letters of a name narrow it
  down (`@p`: Paula and Poo). **Tab** (or **Y**) puts the first one in
  ("@Paula "), and again puts in the next; **Enter** puts in the one
  picked; tap a name to pick it; **Esc** hides the list. "@Name" at the
  start of a line still whispers to them.
- **Your cash on the Trade page**: a line under Money ("Cash: $1,234")
  shows the money you carry (not what's in the bank), so you know what
  you can put up.
- **New Game+ keeps your bosses beaten.** Starting a New Game+ takes the
  Player Profile's boss lines with it into the new save, so the earlier
  playthroughs' bosses ("Master Belch: 2", "Master Belch (NG+1): 1") are
  still listed and the new one's are added after them. The other counts
  (battles won and so on) start again with the new playthrough. Bosses
  from playthroughs finished before this version weren't kept anywhere,
  so they can't be brought back.

### Changed
- **Player Profile: bosses you beat before the profile was kept count
  too.** Opening the profile (or saving) reads the save's own progress
  and adds every boss it shows you've beaten in this playthrough, once
  each, so a save from an older version shows the bosses you've already
  beaten. Bosses beaten again from now on count up from there.
- **Player Profile: the bosses in story order.** Bosses beaten lists
  them in the order the story meets them (Starman Junior, Frank,
  Frankystein Mark II, Titanic Ant, ...), then the same again for each
  New Game+, tagged "(NG+1)", "(NG+2)" and so on ("Master Belch (NG+2):
  3"). A rematch comes right after the same boss ("Frank (rematch): 2").
  **L** and **R** turn the pages; Next page and Previous page still work.
  Names are shown without "the" in front, and Ness's Nightmare carries
  the name you gave Ness. Nine bosses to a page, so a page never has to
  scroll.
- **Goods pages stay with whose goods you're looking at.** Turning to
  page 2 (or back) with **L**/**R** keeps you on the same person's goods
  instead of going back to the first in the party; moving on to someone
  else's goods while page 2 is shown opens theirs at page 1.

### Fixed
- **Sound played by the sound chip (Wii U): short notes are heard in
  full.** A note let go within a frame or two (a bass line's, drums) lost
  its last frame, one keyed and let go in the same frame wasn't played at
  all, and each note began from silence instead of its strike, so the bass
  was barely there next to CPU. Notes now start at their
  attack's peak and get their last frame; a sample that runs out plays to
  its end.
- **The Enhanced Options button works during the solidport splash**: it
  ends the splash and opens the menu at once (it did nothing for the two
  or three seconds the splash was up).
- **"Update available" shows once at start-up.** The check now waits until
  the logos and the splash are over; a notice that came up before them
  showed again after them.
- Chat with a keyboard: **Enter** on a button along the bottom (Space,
  Delete, Phrases, Emoji) now always presses that button, as A does; on
  the letters or Send it sends the line. Before, it pressed the button
  only right after the cursor moved there: after an emoji went in (or
  after typing) the next **Enter** sent the line instead of opening the
  emoji again.
- Chat: the emoji and phrases pages now say the keyboard's keys too ("A or
  Enter: add it", "B, X or Esc: letters").
- Player Profile's explanation in Enhanced Options was cut off at the end
  of its second line; it's shorter now and fits.

## [0.9.18] - 2026-12-12
### Added
- **A typing cursor in the chat box**: **L** and **R** move it along the
  line, so you can fix a letter in the middle; letters go in where it is,
  and Delete (or B) takes away the one before it. **R** at the end of the
  line adds a space. The same goes for a game's name, an address and a
  relay code.
- **Display mode** (PC): Display > Display mode, **Window** or **Full
  screen**. **F11** switches it too, and the game remembers which you
  chose.
- **Who joined, and how, said to you alone**: as you start hosting, the chat
  tells you your IP address (on your network, and on the internet once
  it's known). When someone joins your game you're told which device
  they play on and the IP address they came from, or that they came
  through your relay room and its code. When you join a game you're told
  whose game it is and how you got in: the host's IP address, the relay
  code, or both, whichever there were. Nobody else sees these lines.
- **Asked before a trade**: picking someone on the Trade page asks them
  first: "<you> wants to trade with you." with **Yes** and **No** (no
  answer in 30 seconds is a no). Yes takes you both to the Trade page;
  if either of you calls it off, the Trade page closes for both of you.
  One request every 30 seconds: asking again sooner says how long to
  wait, and someone who just asked you can't ask again for 30 seconds.
- **Player Profile** (Enhanced Options, while you play): your record in
  this save. The party's levels, play time, battles won, enemies beaten,
  game overs, battles you ran from, how far you've walked, online games
  hosted and joined, and trades. **Bosses beaten** opens pages of every
  boss you've beaten and how often, each New Game+ cycle and rematch on
  its own line ("Master Belch NG+2: 3"). Kept with each save and saved
  when the game saves (or when you close it with Save when closing on).
- **Buzz Buzz in the chat**: online, everyone hears when he joins your
  party ("Buzz Buzz joined Ness's party! A warrior from the future!
  Bzzz!"). The game doesn't count him as a party member, so the chat
  didn't notice him before.

### Changed
- **Save when closing keeps your progress, and you start where you last
  saved with Dad.** Exit, Restart or closing the app saves your levels,
  goods, money and the story as they are, but loading puts you back at
  your last call to Dad (where a game over would bring you too), not
  where you stood. Closed in a scene, the story is kept as of the last
  moment you were walking around, so nothing is left half done.
- **Closing the game in a battle counts as a knockout**, kept as a game
  over would be (see below), unless the battle is already won: then its
  EXP, goods used and the party's HP and PP are kept as they are.
- **A game over counts too.** Closing the game at "Continue?", or
  answering No, keeps it just as continuing would: half the money you
  carry, the leader back on their feet, everyone else still knocked out,
  back where you last saved with Dad.
- **Loading such a save is the same as the game's own continue**, so the
  story can't shut you out of anywhere: what the game forgets at a
  continue (a show ticket just handed in, an answer just given) it
  forgets here too. Every item the story takes from you is either traded
  for something or opens the way for good; a show ticket can always be
  bought again.
- **Save when closing is always on once you've played online** (hosting
  or joining), greyed out, until you restart the game: nothing done online
  (a trade, say) can be undone by closing without saving. Offline it's
  still off at first and yours to switch on. Going back to the title after
  a game over (not continuing) saves your progress the same way.
- **The keyboard in the chat's Emoji and Phrases** (PC, and a USB keyboard
  on the Wii U): **Enter** puts the emoji picked in your line, or sends
  the phrase picked; **Esc** goes back to the letters (Esc again closes
  the chat).
- **SMAAAAASH!! is spelled as the game spells it**, with five A's, in the
  chat and everywhere else.
- **"The host closed the previous game."** on the Online page, after the
  game you were in was closed (it said "The host closed the game.").
- **Join by address explains itself more simply** ("Type the host's
  address or name to join their game."), without an example address or
  a port number.

### Fixed
- **Save when closing keeps the second page of goods too.** Closing the
  game saved your progress but not what was in the bag (or when each boss
  was last beaten for rematches), so goods put there since your last call
  to Dad could go missing, or come back twice, after loading.
- **Paula no longer floats across the Runaway Five's stage.** At the
  show (and in other scenes where the camera moves away from the party),
  whoever walked behind the leader stayed fixed on the screen, so they
  seemed to float along as the camera moved instead of staying where
  they stood.

## [0.9.17] - 2026-12-12
### Added
- **Switch camera** with the **right stick button**: Original, First
  person, Third person, in turn, with a little notice saying which.
- **Emoji in the chat** 😀: twenty little pictures of our own (smiles, a
  heart, a star, a burger, a present...). Press **X** in the chat box, or
  choose **Emoji** beside Phrases, and A puts one in your line without
  sending it, so you can go on typing. Everyone sees them in the chat.
- **Boss fights in the chat**: online, everyone hears when your party
  squares off against a boss ("Uh-oh! Ness is squaring off against Frank!
  Go get 'em!"), as well as when you beat it: the Sanctuary guardians,
  Evil Mani-Mani, the Krakens, Starman Junior, Starman Deluxe and every
  other boss of the story.
- **Starmen and Krakens in the chat**: a fight with a Starman (Super,
  Ghost of, Final) or a Bionic Kraken gets a line too ("Look out! Ness ran
  into the Starman Super!"), at most once every two minutes, and so does
  beating it ("Ness beat the Starman Super! Out of this world!").
- **SMAAAAASH!! in the chat**: online, everyone hears about it when one of
  your party lands a SMAAAAASH!! on an enemy, in green ("SMAAAAASH!! Ness
  walloped the Spiteful Crow! Whoa!"), and when an enemy lands one on your
  party, in red ("SMAAAAASH!! The Skate Punk gave Paula a nasty whack!").
- **Picture width and Picture height** in Display (100% down to 80%,
  each on its own): shrink the picture to fit a TV that hides its edges.
- **The menu buttons in Controls.** Enhanced Options, Online (preview) and
  Switch camera have their own lines there, so you can give them any
  button. Pick one that's already in use and the two swap; these three
  always keep a button. - and + together still open Enhanced Options.

### Changed
- **A Gameplay page in Enhanced Options**, under Controls: Instant text,
  Quick battle text and Save when closing are there now. The FPS counter
  moved to Display as **Show FPS**, and Advanced keeps the logs, the chip
  tests and About (the Interface page is gone).
- **Graphics is now Display, with Camera (experimental) inside it** (at
  the top, while you play a save). B or Esc on the Camera page goes back
  to Display.
- **Y opens Online (preview)**, as in Phantasy Star Online (the game itself
  has no use for Y). The left stick button still opens Enhanced Options.
  Pressing a menu's button again closes it.
- **Enhanced Options doesn't stop the game any more** while you play a
  save: the world goes on behind it, as it does online, and your party
  just stands and waits. (On the title and file screens it still waits.)
- **While you're joining a game, the Online page keeps it simple**: just
  where it's up to and Leave the game. Chat, Chat window, Chat size and
  Trade announcements appear once you're in.
- **The host's address and the Game join code have lines of their own**,
  in Game Session and on the Online page alike. Joined through the relay,
  you see the **Game join code** (the code friends type in Join by relay
  code); joined straight to the host, its address (or the name you typed);
  both when both are known. Hosting, Online shows your address and your
  Game join code the same way.
- **New Game+ always brings your gear and money along**, with your levels
  and stats. There's no question about it any more when the new game
  starts.
- **No emoji in a game's name, an address or a relay code**: X does
  nothing there and the Emoji button is greyed out. They're for chatting.
- **Goods given from page 2 go straight to page 1** when the one you give
  them to has room there (giving to yourself too). Before, they landed on
  their page 2 and only came up to page 1 after the menu closed.
- **"Paula from Ness's party"** in the chat's knockout, SMAAAAASH!! and
  level lines, so it's clear the player's own hero is fine ("Bonk! Paula
  from Ness's party got knocked out by Frank! Ouch!"). It said "Paula
  (with Ness)".

### Fixed
- **New goods stay with the one who found them while their page 2 has
  room.** A present opened with Ness's page 1 full went to Paula even with
  room on Ness's page 2. Now each one's two pages fill before the next one
  in the party gets it: Ness's page 1, then his page 2 (his last good that
  can go moves there and the new one comes in, with a note), then Paula's
  page 1, her page 2, and so on.
- **Free look in the third and first person views**: the view stays where
  the right stick leaves it, and pushing it diagonally turns and tilts at
  once. Before, letting go swung the view back to one of eight headings.
- **The chat window sits a little further in from the TV's edges**, so
  the first digit of the time isn't cut off on TVs that hide the edges.
- **Quick battle text does something on its own now**: in a battle the
  messages appear at once (as with Instant text) and move on after a
  quarter of a second. Before, it only shortened the wait a little, which
  was hard to notice unless Instant text was on too. (On the "Slow" text
  speed, messages still wait for a button.)
- **Esc in Enhanced Options goes back one page**, as B does, instead of
  closing everything; on the first page it closes the menu. Picking a new
  button in Controls, Esc calls it off. F1 still closes the menu from
  anywhere.
- **Back from Trade goes to the Online page** (it went to the first page).
- **Beating Mondo Mole and the other bosses is cheered in the chat every
  time**: the boss now comes from the battle itself, not from what's on
  the screen (beating Mondo Mole could go unannounced).
- **"Disconnected. Host or join a game to start"** on the Online page when
  a host over the internet doesn't answer (it said "No answer: is their
  port 52525 open?").
- **UPnP's explanation** (Host Network Options) now says what it opens:
  "Automatic UDP 52525 port forwarding if your router supports it."
- **The chat window stays in battles** (Chat window: Shown), in its usual
  corner (it's see-through).

## [0.9.16] - 2026-12-12
### Added
- **Host Network Options.** Host a game now first asks how friends reach
  you: **Relay** (On to start with) and **UPnP (less secure)**, then the
  game's name. The two settings moved there from the Online page.
- **Join by relay code** in Join a game: type the host's six-letter code.
  If the relay doesn't answer straight away, the game tries twice more.
- **Walk up to another player and press A**: the Online page opens with
  them picked, to whisper or trade. Talk to works on them too.
- **Look back through the chat**: ZL and ZR while the chat box is open (or
  the mouse wheel over the chat window, Page Up and Page Down, or its
  little arrows). The last 100 lines are kept.
- **Times in the chat**: each line shows when it came (like "21:40"),
  dimmed, before the name.
- **The right stick scrolls**: up and down through the chat window (in
  the Original view, or anywhere while the chat box is open; in the 3D
  views it stays the camera's), and through the Release Notes.
- **A Controls section in the README** with every button, on Wii U and PC.

### Changed
- **The stick buttons swap jobs.** The **left stick button** now opens
  Enhanced Options (as - and + together still do), and the **right stick
  button** opens Online (preview) in a game. Pressing the same button again
  closes the menu.
- **A smaller, sharper chat window.** It's drawn at your TV's (and the
  GamePad's) own resolution, so every size is smaller than before and
  the letters stay crisp.

### Fixed
- **The relay is tried again soon** when it can't be reached: after 2, 4,
  8, 15 and 30 seconds, then every minute, using each of its addresses in
  turn. The chat only says it can't be reached after half a minute of
  tries, and the log now gives the exact reason.
- **L and R turn the chat phrases' pages** on the controllers again.

## [0.9.15] - 2026-12-12
### Added
- **Online: pick a player on the map.** Click (or tap on the GamePad)
  another player and the Online page opens with them picked: A to say
  something to them alone, or on to Trade. It works wherever their name tag
  shows (on the GamePad, with GamePad screen on Same as TV).

### Fixed
- **Save when closing is back** (Advanced, off to start with). It wrote the
  game's story progress a few bytes out of place, so a slot saved that way
  could load with things mixed up (Buzz Buzz back in the party). It now
  saves exactly as the game does, and **a slot saved the old way is put
  right by itself** when the game loads it. It also never saves while the
  title screen's demo plays.
- Restart and Exit on the title and file screens no longer warn that
  progress will be lost.

## [0.9.14] - 2026-12-12
### Added
- **Online: the relay** 🛰️. Hosting opens a room on the EarthBound
  Enhanced relay, a little helper on the internet that passes the game's
  messages along, so friends anywhere can join with no router settings at
  all. The game list shows it by itself; friends can also type the room's
  six-letter code in Join by address (Game Session shows it while you
  host). Online > **Relay** is On to start with. Joining tries the relay
  first, or the host directly when their door is open, and the other way
  if the first doesn't answer.
- **Online: more news in the chat.** Bosses beaten ("SMAAAAASH!! Ness's
  party beat Frank!"), with the New Game+ round, "(NG+2)", in its own
  colour; PSI Teleport ("Whoosh! Ness teleported to Onett!", or the crash
  when it goes wrong); and everyone who joins, with what they play on
  ("Paula joined from Wii U! Welcome to Eagleland!"). When someone comes
  close enough to trade, you get a "Psst!" of your own.
- **Online: Chat size** (Small, Medium, Large): the chat window and its
  letters grow together. Tap or click the chat window to start typing.
- **Chat phrases**: four pages (hello, meeting up, trading, out
  adventuring); L and R turn the page.
- **The mouse**, on PC and plugged into the Wii U: point at an option,
  click to choose, right-click to go back, the wheel scrolls. On the Wii U
  its pointer shows only while a mouse is plugged in.
- **Game Session** shows the online game, its address and its relay code
  while you're online.
- The GitHub page has the Wii U artwork.

### Changed
- **UPnP is now "UPnP (less secure)"**, under Relay, and Off to start with
  (for everyone, also if it was on): it opens a port on your router while
  you host, and the relay does the job without one.
- "Trade news" is now **Trade announcements**.
- **New Game+** never starts with PSI Teleport (or Starstorm): the story
  teaches them again.
- Online: Leave the game sits just above Back.

### Fixed
- **Save when closing is off for now** and gone from the menu: a save made
  that way could bring back a party member who had left (like Buzz Buzz)
  when the slot was loaded. Saving at phones works as always.

## [0.9.13] - 2026-12-12
### Added
- **Online: hosting opens your router's door by itself.** When you host,
  the game asks your router to let friends on the internet in (UPnP), and
  closes it again when you stop. The chat says how it went: "Your router
  opened the door" means friends can join, no router settings needed. If
  UPnP is off on your router, set the port up by hand as before (the
  README shows how). **Open router port**, just under Host a game, is On
  to start with; switch it off or on while hosting and the door shuts or
  opens right away.
- **Online: key items make the news.** Get the Franklin badge ("Lightning,
  you're grounded!"), the Sound Stone, the Pencil eraser or any other key
  item, and the chat tells everyone, each in EarthBound style.

### Changed
- **Online: Leave the game is now near the bottom of the page**, just
  above Back, so it's harder to choose by mistake.

## [0.9.12] - 2026-12-12
### Added
- **Online: boss rematches!** While you're in an online game, a boss your
  party has beaten waits at its old spot again, a day (24 hours) after you
  last beat it; each boss keeps its own clock. Talk to it and say Yes: it's
  twice as tough as before (on top of New Game+), and worth twice the EXP
  and money. Its story scene never plays again. Back for more: the eight
  Your Sanctuary guardians, Master Belch, the Guardian Diggers, the Clumsy
  Robot, Master Barf, Mini Barf, Starman Deluxe, the Guardian General and
  the Krakens. When you last beat each one is kept with your save (bosses
  beaten before this version are ready for a rematch right away).

### Changed
- **Online: once you've joined a game, the menu closes by itself** and
  you're straight back in, playing.

### Fixed
- **Chat with a keyboard: only Esc closes the chat box.** Enter on an
  empty line no longer closes it. Move onto Space, Delete, Phrases or Send
  with the arrow keys and Enter does that one (Enter on a phrase sends
  it); on the letters, or once you've typed, Enter sends as before.

## [0.9.11] - 2026-12-12
### Changed
- **Online: trading is a proper swap now.** Stand near a friend (on the
  screen together), open Online > Trade and pick them: you each put up
  goods and/or money and see what the other puts up. When you both say
  Ready, the swap happens; change anything and you both say ready again.
- **Online: knockouts are cheered (well, groaned) in the chat for
  everyone**, naming the enemy that did it, and the PSI move when it was
  one: "Bonk! Paula (with Ness) got knocked out by the Starman's PSI
  Fire!" The game over line names the enemy too.

### Added
- **Online: trade news.** Finished trades get a line in the chat for
  everyone ("Ding! Ness and Buzz made a deal..."). Online > Trade news
  turns it off for yours (both players need it on).
- **Keyboards: the same keys on PC and Wii U.** Enter opens the chat (while
  online), type, and Enter sends; Tab opens the Online page (Tab again
  closes the menu); Esc or F1 opens Enhanced Options. On the Wii U, plug a
  USB keyboard into the console.
- **The GamePad's touch screen.** Tap an option in Enhanced Options (tap
  the arrows to change a value, outside the menu to go back), and tap the
  letters, Space, Delete, Phrases or Send on the chat keyboard.

## [0.9.10] - 2026-12-12
### Fixed
- **3D view: the blue cultists in Happy Happy Village's hall no longer
  stand as tall towers.** That crowd is drawn into the room itself rather
  than as characters; each cultist now stands as its own flat figure where
  it kneels, with the floor showing around and under it (no dark patches
  near the front of the crowd).

### Added
- **Online: the chat cheers for everyone who joins a party.** Paula, Jeff
  and Poo, and everyone who tags along (Pokey, Picky, King by whatever name
  you gave him, Tony, Bubble Monkey, Dungeon Man, each Flying Man, the
  Teddy bears) get a line of their own, in proper EarthBound spirit.

### Removed
- The warning when your internet address changes while you host, added in
  0.9.9. It could be wrong (with dynamic DNS or a forwarded port, players
  can still reach you), and it hid your address: the Online page shows
  your internet address again.

## [0.9.9] - 2026-12-11
### Fixed
- **Internet games now show up in Join a game on PC.** The PC game had no
  way to reach the online game list, so PC hosts weren't listed on the
  internet and PC players only saw games on their own network. Both work
  now, as on Wii U.
- **Internet games of other versions are listed too**, marked like network
  games ("Ness's game (internet, needs 0.9.8)"), instead of not showing
  at all.
  Your own version's games come first.

### Added
- **Join by address** (Online > Join a game): type the host's IP address,
  or a name that points to it, and `:port` if it isn't 52525. The last
  address is remembered for next time, and the Online page shows how the
  join goes.
- Hosting: if your internet address keeps changing while you host, the
  game tells you players outside your network can't reach you, and the
  Online page shows "(changing)" where your internet address was.
- No answer from a host over the internet: "is their port 52525 open?" on
  the Online page, a reminder to check the host's port forwarding.

## [0.9.8] - 2026-12-11
### Fixed
- **Junk tiles filling the screen in story fades** (when Mum sends Ness to
  bed, before "Later that night...", and other fades like it), on Wii U and
  PC. The fade now goes slowly to black as in the original. The game's own
  palette fade writes two palettes past the end of the colours; here that
  could wipe the frame's pending copies to the screen, so it now stops at
  the last palette there is.
- **Online, moving the cursor in the game's menu no longer walks your
  character.** The world still goes on around you while the menu is open.
- **Online, conversations no longer get stuck partway** (like talking to a
  blue cultist in Happy Happy Village, which stopped at "...go meet the
  great Mr. Carpainter as soon as possible." and the buttons did nothing).
  The world goes on only under your own menu; once anyone speaks, the game
  decides who moves, as in the original.

### Changed
- README: how to host a game for friends over the internet, with the port
  to forward (UDP 52525) step by step.

## [0.9.7] - 2026-12-11
### Added
- **Page 2 of goods in shops and trades.** Wherever someone asks for one of
  your goods (selling in a shop, Escargo Express, giving something to
  someone), **L** or **R** turns to page 2. A good chosen from page 2 moves
  to page 1 first, and the shop or person takes it from there.
- **Goods come back from page 2 by themselves.** When page 1 has room again
  (you used, sold, stored or gave something away), goods move back up from
  page 2.
- **The left stick button opens Online (preview) straight away** while
  you're playing (unless you gave it a game button in Controls).
- **More news in the chat (Online).** Everyone hears when you get a game
  over, when someone reaches a level ending in 0 (and 99), and when a friend
  joins your party. When someone in your party is knocked out, the chat
  whispers it to you alone. Rare finds now also cover goods worth $1000 or
  more, like the Big League Bat (unless you just bought them).
- **Release notes in Enhanced Options.** Updates > View release notes
  shows every version's changes and fixes, newest first, with a heading
  for each version. The D-pad scrolls; L and R jump a version at a time.

### Changed
- **Online, the game's own menus don't stop the world.** With the menu (or
  the HP and money display) open, everyone else on the map keeps going, as
  under Enhanced Options. Conversations still wait, as in the original.
- **Online, you stay on the map during a battle.** Everyone else sees you
  standing where the battle began, with "(battle!)" on your name tag,
  instead of you vanishing until it's over.
- **Rumble on every controller.** The controllers' motors are switched on
  for the game, so Pro Controllers and Wii Remotes (also with a Nunchuk or
  Classic Controller) shake on SMAAAAASH!! hits, as the GamePad does.
  Switching Rumble on in Controls gives a short shake to show it works.
- **Camera (experimental)** and **Online (preview)** appear in Enhanced
  Options only while you're in a game, and Online (preview) is now second,
  right under Back to the game.
- **3D view drawn by the GPU: faster.** The 2D picture's map layers, which
  the 3D view covers, are no longer drawn when nothing shows them (the
  GamePad on the town map, or on the frames it doesn't show).

### Fixed
- **Rivers standing up as purple towers in 3D**, with the water below the
  ground (on the way to Peaceful Rest Valley, for one). The 3D view now
  knows a river by all of its shades, including the ones a shimmering
  river cycles through, looks further around for it, and keeps what it
  found while you stay on the map, so a battle starting or a fade no
  longer stands the river up again.
- The Updates page's "Can't reach GitHub" line fits its window.

## [0.9.6] - 2026-12-11
### Fixed
- **An empty page 2 of goods.** Turning to someone's page 2 with nothing
  on it closed Goods and played the menu sound over and over. It now shows
  in the same Goods window, empty; L or R turns back, B leaves.
- **3D third person: trees, signs and people no longer vanish as you walk
  past them or turn the camera.** Only what would cover Ness on the screen
  is left out; whatever is beside him stays, and so do low fences and
  hedges in front of him. With the camera turned, a tree right behind Ness
  no longer hides him, and nor does the wall of a building he stands
  right against.

### Changed
- The game now also runs in the Cemu emulator (the engine's own stack is
  set up in a way Cemu has too). Launcher 11: code copied into place is
  checked before it is copied another way, so in Cemu the game runs at
  full speed; the console works as before with either launcher.
- The log says when the 3D view finds another map or other water, and when
  the third-person camera comes in for a wall or is in one.

## [0.9.5] - 2026-12-11
### Changed
- **Page 2 of goods is now a bag.** Page 1 is what everyone carries:
  everything equipped, key items and teddy bears are only ever there, and
  no good is on both pages any more.
  - **Page 1 fills first.** When someone's page 1 is full and they get
    something new (a present, a shop, a reward), the last good of theirs
    that can go moves to page 2 and the new one comes in; a note says what
    moved. When both pages are full, it's "no room" as before.
  - **Looking in page 2:** in Goods, L or R. You can use, give and drop
    goods from page 2. Using one brings it to page 1 first (swapping places
    with something if page 1 is full), so to equip something from page 2,
    use it, then equip it.
  - **Page 2 only shows inside Goods.** Leave Goods and page 1 is back, so
    battles, shops and the story always see page 1.
  - Saves from 0.9.3 and 0.9.4 change over by themselves when loaded.

## [0.9.4] - 2026-12-11
### Fixed
- **Turning a goods page with several in the party.** Pressing L or R in
  someone's goods list now comes straight back to that list on the new
  page; before, it could stop at the "Who?" choice. Turning the page at
  the "Who?" choice brings that choice back.
- **3D: people standing behind a menu.** With a window open (the menu,
  Goods), someone who was behind it on the flat screen showed the
  window's letters on their body in the 3D view. They now look like
  themselves.

## [0.9.3] - 2026-12-11
### Added
- **Twice the goods.** Every character now has a second page of goods.
  Open the menu's Goods and press L or R to turn the page (on the menu's
  commands too); a tag on the goods window says which page you're on.
  - What's equipped, key and story items, teddy bears, and goods that
    change by themselves (an egg) stay on both pages, listed first. So
    the story always finds what it looks for, and equipping, using,
    giving and shops work as ever on the page you're on: to equip
    something from page 2, turn to page 2 and equip it.
  - The second page is kept with each save: it is written when you save
    (calling Dad), copied and erased with the slot on the file screen,
    and a game you load always comes back exactly as you saved it.
  - If someone's goods won't all fit beside what stays put, the page
    doesn't turn and the tag says whose.

## [0.9.2] - 2026-12-11
### Fixed
- **3D: the darkness around rooms stays dark.** In some interiors (the
  Twoson department store), walking up to a counter turned the darkness
  around the room into sky blue, with stripes. It now stays dark until you
  leave through a door.
- **Smoother menu and chat while online.** Behind Enhanced Options the
  game's picture is drawn every other frame (the game itself still runs
  every frame), and the chat keyboard is drawn once and reused until
  something in it changes.
- **Online: no stutter when the game is listed on the internet.** The
  game list is reached without a secure connection now (it holds nothing
  private), which cost the console a fifth of a second each minute.

### Changed
- The log says which core and priority the game runs at, and how long
  starting a request to the game list took if it was slow.

## [0.9.1] - 2026-12-11
### Fixed
- **3D: buildings are solid.** Parts of a building's front that happened to
  share the pavement's colour (brick mortar, window frames) were see-through,
  so buildings looked broken up, with whatever was behind showing through.
  Buildings, cliffs and signs are now solid; fences and the gaps around
  tree tops stay see-through.
- **3D: the camera stays inside rooms.** Indoors (the Twoson department
  store, say) the camera could drift outside the room's walls and show it
  from behind; it now stops at the room's edge, as it stops at buildings
  outdoors.
- **Online: the menu no longer pauses your game.** While you're in an
  online game, Enhanced Options opens over the running game: the world
  goes on (your party just stands still), as in other online games.
- **Online: the internet game list keeps games listed.** A game could
  vanish from the list between its host's check-ins; it now stays listed
  while the host plays.

### Changed
- **Chat window:** smaller and see-through, in the game's small font, in
  the very bottom-left corner of the screen. Online > **Chat window**:
  Shown, New lines (only for a moment when something comes in) or Hidden.
- **Chat box:** a proper blinking cursor, and `*` on the keyboard in place
  of a sign the game's font doesn't have.
- The host checks in with the internet game list every minute instead of
  every 30 seconds.

## [0.9.0] - 2026-12-11
### Added
- **Internet games.** Join a game now lists games on the internet as well
  as on your network; pick one and join. Hosting lists your game on the
  internet by itself (on Wii U and the launcher you have; the PC game lists
  network games for now). To host for players outside your home, forward
  UDP port 52525 on your router to your console or PC; joining needs
  nothing.
- **Name your game.** Host a game asks for a name first, "Ness's game" to
  start with; change it or just send it. The Online page shows it, with
  your address on your network and on the internet.
- **Up to 16 players** in a game.
- **Chat window.** While in a game, a small see-through window at the
  bottom left keeps the last lines of chat, who joined and left, and more.
  It shows more while you type. In battles it only shows for a few seconds
  after something new.
- **Talk to one player.** Pick a player on the Online page to say something
  to them only; private lines are pink. (On a PC keyboard, "@Name" at the
  start of a line does the same.)
- **Trading.** Online > Trade: pick a player, goods and/or money, and send
  the offer. They see it in the chat window and on their Trade page, and
  can accept (giving back what they pick, or nothing) or say no. Nothing
  changes hands until they accept, and nothing during a battle. Key items
  and what you have on can't be traded, and nobody can end up carrying
  more than the game allows.
- **Rare finds.** Find something no shop sells (a rare drop, a great
  piece of equipment...) and everyone in the game hears about it in the
  chat window. Fuzzy pickles!

### Changed
- The Join list moves to the first game as soon as one turns up.

## [0.8.9] - 2026-12-11
### Fixed
- **3D: rivers lie flat.** Rivers and lakes you can't cross (Peaceful Rest
  Valley's, Twoson's) stood up like tall buildings. They now stay on the
  ground, ripples along the banks included, while cliffs and buildings
  beside them still stand.

## [0.8.8] - 2026-12-11
### Fixed
- **Faster boss battles and other 4:3 screens.** Some boss fights (Burglin
  Park's, for one) use a battle background that stays 4:3 in widescreen.
  The whole widescreen width was still drawn and then blacked out at the
  sides; now only the middle is drawn, about a quarter less work on those
  screens (also the title, the intro and story scenes).

## [0.8.7] - 2026-12-11
### Fixed
- **3D: smoother doors indoors too.** Going into or out of a big building
  (the Twoson mall, say), the new place's ground, palette and walls were
  still built in one go. They're now built over the first frames of the
  fade, nearest first, outdoors and indoors.
- **Right stick camera.** The camera now moves smoothly from the moment you
  push: the stick's whole travel past its dead zone is used, a sideways push
  turns without tilting the view, and a full push turns faster.

### Changed
- The log's `perf:` lines now also give the sound chip's time and the
  slowest frame of each 10 seconds, to find slowdowns in battles.

## [0.8.6] - 2026-12-11
### Fixed
- **3D: no more flashes of the 2D picture.** Going through doors and in a
  few other moments, the game redraws its characters another way for a
  frame or two; those frames showed the characters flat, as in Original,
  over the 3D view. They are now left out for that moment.
- **3D indoors: people in other rooms.** Rooms sit side by side on the map;
  people standing in a neighbouring room were drawn floating over the
  walls. Only the people in your room are drawn now.
- **3D: rivers and creeks lie flat.** Water that hides a wader's legs was
  stood up as blocks along the banks. It now stays on the ground.
- **3D on Wii U: smoother doors.** After a door, the new map's ground and
  distant walls are now built over the first few frames of the fade in,
  nearest first, instead of all in one frame (which showed as the frame
  rate dropping at every door).

## [0.8.5] - 2026-12-11
### Fixed
- **PC: the game runs at normal speed on any monitor.** On a 120, 144 or
  165 Hz display (or where the graphics driver ignores vsync) the game,
  its music and its sound ran as fast as the screen refreshed. The game
  now keeps the SNES's 60.1 frames a second by itself there; on a 60 Hz
  display vsync paces it as before. Below 59 Hz vsync is turned off so the
  game doesn't slow down.
- **3D: people stand on their feet.** In third and first person every
  character stood 8 pixels into the floor, so people looked short and
  disappeared behind shop counters. They now stand where their feet are in
  the original, with their shadow under them.
- **3D: counters.** Shop and hotel counters (and other low things the
  original draws over people's legs) are now only as tall as their front:
  whoever stands behind shows from the waist up, as in the original.
- **First person: eye level.** The view is now at Ness's eye height, from
  just behind his head: grown-ups are a little taller than you, and
  whoever you walk up to and talk to stays in view.
- **3D on Wii U: smoother walking.** The walls at the far edge of the map
  around Ness are now rebuilt a few at a time as he walks, instead of all
  of them every time he crosses a tile, which cost a dropped frame every
  few steps.

### Changed
- README: EarthBound Enhanced is a Wii U native port first; the PC builds
  are highly experimental.

## [0.8.4] - 2026-12-10
### Added
- **solidport splash.** After the Nintendo, APE and HALKEN logos at start-up
  comes "solidport" in white pixel letters on the same dark background,
  with the version in the bottom right corner. It fades in and out like the
  logos before it and stays two seconds; a button skips it and goes
  straight to the title screen, as a button does during the logos (and if
  you skipped the logos, it is skipped too). In 16:9 it fills the screen.

## [0.8.3] - 2026-12-10
### Fixed
- **Third person: the camera stays out of buildings.** A building, cliff
  or row of trees behind Ness brings the camera in front of it (it eases
  back out once there is room), so you never see the inside of a building.
  Buildings are no longer cut open near the camera: they look solid from
  every side. Small things between the camera and Ness (a sign, a post, a
  lone tree) are still left out so he is never hidden.
- **Doors, battles and loads: the camera starts at a right angle with
  room.** After going through a door (and after a battle or loading a
  save), third and first person face north, east, south or west: Ness's
  own way if the camera fits there, else a quarter turn. Leaving a shop no
  longer puts the camera inside it. Holding the stick through a door keeps
  Ness walking the same way until you let go.
- **First person:** the view keeps a step back from a wall right in front.
- **Winning without a battle:** the red, blue and green flash and the
  black moment after it show as plain colours, as in the original; walls
  and ground are no longer left striped or with black patches for a moment
  afterwards.
- **Fades at doors** darken the 3D view evenly, without darker bands.

## [0.8.2] - 2026-12-10
### Changed
- **Third and first person: only the right stick moves the camera.** The
  left stick and the D-pad never change the view, not even when you start
  walking. Letting go of the right stick eases the view to the nearest of
  the game's eight walking directions (at most 22.5 degrees), so pushing
  forward always walks straight ahead.

## [0.8.1] - 2026-12-10
### Fixed
- **Third and first person: steady walking.** The left stick no longer
  turns the camera. Pushing forward and a little to one side walks straight
  ahead; Ness no longer weaves or drifts the other way, and his picture no
  longer flicks from side to side. A push near the edge between two of the
  game's eight walking directions keeps the one it had until it is clearly
  past. When you start walking with the view left between two directions
  (after turning it with the right stick), it eases to the nearest one,
  once (at most 22.5 degrees). Standing still, the right stick still looks
  anywhere.

## [0.8.0] - 2026-12-10
### Added
- **Online (preview)**, the first part of milestone M7 (Enhanced Options >
  Online): host a game on your network, or pick one under Join a game
  (found by itself). Each player plays their own save. Everyone in the game
  sees the others' party leader on the map, in the original view and the 3D
  views, drawn from your own ROM exactly as the game draws its characters
  (behind roofs and tree tops too), with their name over their head. A
  short log at the bottom left says who joined and left.
- **Chat**: Online > Chat opens a box with an on-screen keyboard in the
  game's style (D-pad and A type, B deletes, + sends) and ready-made
  phrases. On PC, T opens it and the keyboard types.
- Up to 4 players on the same network (UDP port 52525). A different
  version can't join and is told which one the host runs. If the host
  closes the game or the connection drops, everyone is told.
- Works on Wii U with launcher 5 or later (no new launcher needed), and on
  Windows and Linux; a Wii U and a PC can play together.
### Changed
- docs/ONLINE.md: what 0.8.0 does; the next steps are M7b to M7e.
- Tests: online sessions over localhost (packet loss, refusals, time-outs,
  the network list, junk packets) and the chat box's keys.

## [0.7.7] - 2026-12-10
### Changed
- **New Game+ experience as in 0.7.4**: it grows with the enemies'
  strength and nothing else (x1.5 in the first New Game+, +0.5 a cycle, up
  to x32). The extra doubling from 0.7.5 and 0.7.6 is removed. Levels to
  255, the README's New Game+ notes and the replay tool fix stay.

## [0.7.6] - 2026-12-10
### Changed
- **New Game+ experience is no longer a setting**: the choice added to
  Enhanced Options > Game Session in 0.7.5 is removed. New Game+ has the
  bonus built in:
  twice the battle experience, on top of what tougher enemies give (x3 in a
  first New Game+). A `ngplus_exp` line left in settings.ini is ignored.

## [0.7.5] - 2026-12-10
### Added
- **New Game+ experience** (Enhanced Options > Game Session): x1, x2, x3 or
  x5 the battle experience in New Game+, on top of what tougher enemies
  already give. x2 at first, so a first New Game+ gives x3 the experience
  of the original (x1.5 for the enemies' strength, x2 from the setting).
  The game shares a battle's experience between everyone still standing,
  so with a full party each member gets a quarter. A change in the menu
  counts from the next battle; first playthroughs are untouched.
### Changed
- README: what starting a New Game+ asks again (text speed, stereo or mono,
  window flavour, Item Randomizer, gear, names; new names are fine), how
  experience grows and is shared, and the new setting.
- The replay tool builds with the files 0.7.4 added.

## [0.7.4] - 2026-12-10
This release completes milestone M6 (the 3D camera on the hardware engine).
Next: M7, online co-op.
### Added
- **New Game+ keeps getting tougher**: enemies were x1.5 on the first New
  Game+ and stopped at x3 from the fourth. They now keep rising by half the
  original strength every time around, up to x32 from NG+62 (the count
  itself goes on with no end). Enemy stats stop where the game's battle
  numbers would run out (HP at 32,767, attack at 6,500), so nothing wraps
  round, and a hit that strong already knocks out anyone.
- **Levels past 99 in New Game+, up to 255**: the experience needed carries
  on the game's own curve (each level takes 2% more than the one before), so
  level 255 takes between 339 and 430 million points depending on the
  character. Stats keep growing by the game's own formula and stop at 255;
  max HP and PP stop at 999, the most the game can show. The level-up
  messages show what was really added, and once a stat is at its top the
  game simply doesn't announce it. The status window shows the level and
  how much experience is needed for the next one; the total experience line
  shows 9,999,999 once it passes that, as it has room for seven digits.
  First playthroughs are exactly the original (checked: a replay ends with
  the same memory, byte for byte, as before this change). The New Game+
  offer after the credits now says so.
### Changed
- The game reads a 4 MiB image of your ROM: the cartridge, then the longer
  experience table in the bank past its end. The few instructions of the
  game's code involved are changed when the game builds itself, each one
  checked against what your ROM has there first (if anything differs,
  levels stop at 99 as in the original). Your console rebuilds the game
  code once after this update, as after any update.
- READMEs brought up to date: what the GPU and the DSP do now, New Game+,
  the save files, milestone M6 done and M7 next.

## [0.7.3] - 2026-12-10
### Fixed
- **Story scenes dropped to the Original camera** (third and first person):
  when someone leads you somewhere, as the officer does through the Onett
  police station, the game's camera follows that person instead of Ness,
  and the 3D view took that for a scene it could not show and switched to
  the flat 2D map until it ended. Scenes like this come up all through the
  game. The 3D view now stays on through them, looking where the game's
  camera looks, and picks up again as you were when the scene ends. The
  stick does not steer Ness during these scenes (the game is moving the
  party then), and you can still look around.
- **Every battle swirl in 3D, not only some**: the swirl's colour depends on
  who strikes first (green when you do, red when the enemy does, a dark one
  otherwise) and bosses have their own, at half strength. Over the 3D world
  the colour was an approximation that came out washed out for the green
  and red ones. The 3D view now applies exactly what the game does (it
  takes away or adds its colour, and halves it for the boss swirls), with
  the graphics chip's own blending, so each one looks as it does in 2D. The
  same goes for the game's other fades and tints.
- **Dark caves only partly dark in 3D**: where the game darkens a cave, the
  3D view darkened only the spots where the 2D picture visibly changed, so
  the far floor stayed bright and light seams showed along the walls. The
  whole 3D view is now darkened as the game does it.

## [0.7.2] - 2026-12-10
### Faster
- **Caves, buildings and boss rooms (3D)**: indoors every wall of the 3D
  view was built again every frame (the walls depend on which room Ness is
  in), which cost the Wii U 6 to 13 ms a frame: your log showed 35 to 45 fps
  in the cave and the police station. Walls are now built again only where
  the room actually changed (and when the map changes), and the world's
  picture is no longer gone over in full every frame indoors. Replaying your
  session: the same pictures, frame for frame, at a third to a fifth of the
  cost.
### Fixed
- **The battle swirl in 3D** looked wrong: as an encounter began the view
  flipped to the flat 2D map for a moment (the game's short "encounter"
  camera pause was taken for a scripted scene), and the swirl's green came
  out black over the 3D world. The view now stays 3D through the pause, and
  colour effects are carried over as the colour they really are (the green
  swirl is green). The effect is also worked out once per pair of colours
  instead of for every pixel, so the swirl no longer slows the game.
### Changed
- **Sound: Played by** is now **DSP** by default on the Wii U: no crackle
  when a frame runs long (your log showed the CPU sound running dry during
  the boss fights), and the processor's time goes to the game. CPU is still
  there in the menu.

## [0.7.1] - 2026-12-10
### Fixed
- **Ness zigzagging and the camera swaying while walking** (third and
  first person): to walk at an angle between the game's eight directions,
  he switched between the two nearest every few frames, and the camera
  followed each switch. He now walks the nearest of the eight, and while
  the right stick is left alone the view turns gently (up to 22 degrees)
  until that direction is straight ahead, so he walks straight and the
  camera stays steady.
- **The back of vans and cars a black square** (GPU): the end was made
  from the picture's outermost column, often its dark outline. It now uses
  the lightest well-filled column near each end.
- **Menu explanations cut off**: "Played by: DSP" now reads "the Wii U's
  digital signal processor"; the Renderer, GamePad screen and CPU sound
  explanations were also too long for their frame and are shorter.
### Testing
- New menu test: every explanation in the Enhanced Options fits its frame,
  the Wii U-only options included (it found the four above).
- New whole-game tour (tools/native/tour.py): the party is put at each of
  the game's 233 door and warp destinations in turn (every chapter's
  towns, interiors and dungeons), the save is loaded there and the party
  walks around and talks. Run in Original, 3D (CPU), 3D (as the GPU draws
  it), first person and with the DSP sound model: all 233 stops in every
  mode ran without an error or a hang, and the memory checker found
  nothing on every other stop.

## [0.7.0] - 2026-12-09
Milestone 6 (the 3D camera on the hardware engine) starts here; the last
hardware-engine fixes are in this release too.
### Added
- **The battle swirl plays in the 3D view**: the swirl (and other colour
  effects, such as flashes) is carried over the 3D picture instead of
  switching to the flat 2D map for it. The effect is worked out from the
  game's own picture for every pixel (how much darker or which colour) and
  laid over the 3D view.
### Changed
- **Sound: Played by: CPU / DSP** (was "Sound chip").
- **Ground under standing scenery** (stop signs, post boxes, hedges, GPU):
  now in shadow, a darkened copy of the ground in front, so it reads as
  the object's own shade.
### Fixed
- **Vans and cars flickering or missing faces** (first and third person,
  GPU): the box now always uses the vehicle's whole sprite (not what of it
  shows in 2D, which changes when it is at the screen's edge or passes
  someone), keeps its last picture for a moment when a new one cannot be
  made, and its sides are cut at the camera properly when one passes
  close by.
### Faster
- The 2D picture's map layers are drawn 8 pixels at a time (the same
  pixels as before: checked against the previous version).
- While the TV shows the 3D view, the GamePad's 2D picture is updated 30
  times a second instead of 60 (about 1.5 ms a frame back for the game).
- (0.6.8's tiled colour buffer is confirmed working on the console: the
  log's check found no difference, and the GPU no longer holds frames up.)

## [0.6.8] - 2026-12-09
Milestone 5 (the Wii U hardware engine) is complete with this release.
### Fixed
- **Camera stayed in Original after a battle won without fighting** (the
  swirl, then "YOU WON!" on the map): the game leaves its colour effect
  set up but switched off everywhere, and the 3D view took that as an
  effect still showing. It now only steps back to 2D for effects that
  change what is seen, so the 3D view comes back as soon as the swirl
  ends. Found by replaying your session's log.
- **Ground under stop signs, post boxes and hedges (GPU)**: the tile in
  front of an object is often a kerb or a dark edge, which was copied
  under it (the black stripes and black squares). The ground under it now
  continues the first plain, open ground in front of or beside it.
- **Frame rate in thick woods (GPU)**: the graphics chip was falling
  behind (the log showed the flip waiting 9 to 10 ms), so the frame rate
  halved to 30. Three changes:
  - the 3D picture is drawn into a buffer in the graphics chip's own
    (tiled) layout and then copied out, instead of straight into a plain
    one, which the chip writes slowly (checked once against the plain one
    at start; if they differ, the old way is kept, and the log says so);
  - walls are drawn nearest first, so the chip skips more hidden ones;
  - where it still falls behind, the 3D picture is drawn a little smaller
    for a while (3x or 2x the game's size instead of 4x) and goes back to
    full size when it catches up. The log notes each change.

## [0.6.7] - 2026-12-09
### Added
- **Sound: Played by: CPU / Sound chip** (Wii U, experimental, CPU by
  default). With Sound chip, the Wii U's sound chip plays the game's
  music and sound effects: each SNES voice is an AX voice playing its
  sample (decoded once from the SNES format and kept), at its pitch and
  volume, and the echo is played by extra voices replaying each voice a
  little later. The CPU still follows the SNES sound chip's state so the
  game's music driver behaves exactly the same; it no longer mixes the
  sound. It sounds very close to CPU but not identical (a little
  brighter; the echo's tone is simpler). If the sound chip cannot be used
  the CPU plays the sound, and the log says why.
### Fixed
- **White or black rectangles on the ground under stop signs, post boxes
  and other standing scenery (GPU)**: the ground under art that now stands
  up was filled with the tile's most common colour. It now continues the
  ground in front of it (its own texture), like the street signs.
### Testing
- A software model of the sound chip's voices plays replayed sessions on
  a PC; its loudness follows the CPU's mix closely (no clipping, same
  balance), and it runs clean under the address and undefined-behaviour
  checkers.

## [0.6.6] - 2026-12-09
### Fixed
- **Ground disappearing (GPU)**: indoors the floor near the camera went
  black. The ground's corners behind the camera were clamped in a way the
  graphics chip's far-plane cut then took away the near ground; the
  ground is now cut to what lies in front of the camera first.
- **Washed-out, pale blue ground (GPU)**: the haze was worked out at the
  corners of the (very big) ground square and blended across it, so all
  of it looked far away. It is now worked out for every pixel.
- **GPU frames waiting on the graphics chip**: SDL's Wii U renderer waits
  for the GPU to finish with a texture before it can be written again, so
  the text layer and the GamePad picture stalled every frame. Each now
  uses three textures in turn, and rows with nothing on them are not
  rewritten. This also helps the Original view.
### Changed
- **Vans and cars (GPU)**: the box's ends and roof are now made from the
  vehicle's own picture (its front and back edges and the roof line),
  instead of a flat colour.
- **Camera menu**: Renderer, Smooth distance and Shadows are hidden while
  View is Original (they only apply to the 3D views).
- The log's perf line now also reports the time for the 2D picture.
### Testing
- The software model of the GPU path now cuts at the far plane like the
  chip does: it shows the old indoor bug and that it is fixed.

## [0.6.5] - 2026-12-09
### Fixed
- **Colours all wrong with Renderer: GPU**: the world's picture was handed
  to the graphics chip in a 16-bit layout it reads differently, so grass,
  roads and walls came out in the wrong colours. It is now a 32-bit
  picture (the same layout the people and the self-test already use).
- **Vans and cars driving sideways (GPU)**: they only have a side picture
  in the game, so a flat picture showed their side whichever way they
  drove. With the GPU they are now solid boxes heading the way they
  drive: their picture on both long sides, the ends and roof in the
  vehicle's own colour.
### Changed
- **Renderer** is greyed out while View is Original: Original is the
  game's own 2D picture (drawn by the CPU, as on the SNES, and scaled to
  the screen by the GPU), so the setting only applies to the 3D views.
- Faster GPU frames: the layer of text and windows over the 3D picture is
  converted with a look-up table.
- The log's perf line now also splits a GPU frame into drawing, overlay,
  GamePad and flip, to find what still keeps it under 60 fps.

## [0.6.4] - 2026-12-09
### Fixed
- **Renderer: GPU fell back to the CPU**: the GPU's picture texture was
  asked of SDL without the renderer (the log said "Parameter 'renderer'
  is invalid"), so after three tries the CPU took over and the frame rate
  stayed at about 42. The renderer is now passed in, so the GPU really
  draws the 3D world.
- **Vans and cars swinging from side to side**: a vehicle's two steps use
  one picture and count 0 and 1 (walkers count 0 and 2), so every other
  step was not recognised and the van fell back to its picture as seen
  from the north. Found by replaying your session's log. They keep their
  side now.
- **Street signs lying flat on the ground** under the standing sign (GPU):
  the ground under art that now stands up (a sign's face, a tree's crown)
  is the plain ground colour.
- **Updates**: Check now is greyed out while an update downloads and once
  it is installed.

## [0.6.3] - 2026-12-09
### Fixed
- **GPU 3D view showed only a dark blue screen**: the graphics chip's
  picture was never drawn, so the layer of text and windows (see-through
  everywhere else) was shown on its own. The picture texture is now made
  64 texels wide at a time (so the texture and the GPU's colour buffer lay
  it out the same) and every step that could fail says why in the log. If
  the GPU cannot draw a frame, the game shows the 2D picture instead of a
  blank one, and after three tries the CPU draws the 3D view for the rest
  of the session.
### Changed
- Camera: **Drawn by** is now **Renderer**, with **CPU** and **GPU**.

## [0.6.2] - 2026-12-09
### Added
- **The Wii U's graphics chip draws the 3D world** (third and first
  person). Enhanced Options > Camera > **Renderer: GPU** (the new
  default) or **CPU** (as in 0.5). With the graphics chip:
  - the map around you lives on the GPU as a texture (one texel per map
    pixel, only changed tiles are sent again), with mipmaps, so distant
    ground and buildings are smooth instead of shimmering "blinds";
  - buildings, trees and walls are real 3D boxes built once per piece of
    the map, with a depth buffer: people hide behind walls exactly, and
    the view reaches further (haze from about 380 pixels, gone by 490);
  - people stand as billboards from a sprite atlas filled each frame,
    with soft shadows blended on the ground;
  - the picture is drawn at four times the game's resolution, then text,
    windows and menus go on top as before;
  - fades dim the whole picture instead of redrawing it.
  On a PC the CPU draws it as before. The GamePad shows the 2D game while
  the graphics chip draws the TV's 3D view.
### Fixed
- **Smooth distance** and **Shadows** in Camera now take effect (they
  were always on).

## [0.6.1] - 2026-12-09
### Fixed
- **Smoothing sometimes did not change** (for example Soft to Off, or Off
  to Sharp after going round once): on the Wii U, SDL keeps the picture's
  texture bound from one frame to the next and does not apply a new
  smoothing mode to it. The picture now has a sharp and a smooth texture,
  each set once, and the one for the chosen mode is drawn; the GamePad's
  picture too. The ambient side glow is always smooth now, whatever the
  picture's smoothing.
### Changed
- **Display is now Graphics** in Enhanced Options.
- **Side borders** is left out of Graphics while the picture fills the
  width (16:9 stretch and widescreen): there are no sides then.

## [0.6.0] - 2026-12-09
Milestone M5 begins: the **Wii U hardware engine**, where the console's
own graphics chip draws the picture and its sound chip plays the music
(see docs/HARDWARE.md). The 3D camera returns, rebuilt on it, in 0.7.0.
### Added
- **Enhanced Options > Advanced > Test the graphics chip**: draws a small
  3D scene on the Wii U's Latte GPU with the game's own shader (depth,
  textures, see-through pixels, fog), reads the result back and says
  whether every part came out right. The details go in the log.
- **Advanced > Test the sound chip**: plays a short chime on a voice of
  its own on the Wii U's audio DSP, next to the game's sound.
- Both reach the chips the way rumble does (found at run time, no plugin),
  and the game itself does not change: these are the first steps, to
  check on a real console before the 3D view and the music move over.
- `wiiu/shaders/`: the GPU shaders in Latte assembly, and how to assemble
  them (decaf-emu's latte-assembler).

## [0.5.11] - 2026-12-09
### Fixed
- **Cars and vans swinging from side to side** while driving straight in
  3D. Vehicles have pictures for four sides only; the side shown is now
  worked out from the camera's real angle, and near the middle between
  two sides a character keeps the one it had instead of flicking.
- **"Update available" notice while the app restarts for an update**:
  the notice now goes as soon as the update is downloading, installed,
  or the app is closing.
### Changed
- **Camera (experimental)**: the 3D views are marked experimental in
  Enhanced Options while they are reworked. The next milestone (0.6.0)
  moves drawing to the Wii U's graphics chip and sound to its sound
  chip; the 3D camera returns, rebuilt on that, in 0.7.0.

## [0.5.10] - 2026-12-09
### Fixed
- **Ness looked in different directions while walking** in third person.
  Two causes, both fixed:
  - Walking at an angle to the map, the game switches between two of its
    eight directions every few steps, and Ness's picture switched with
    it. He now faces where you push the stick, as seen from the camera:
    push up and you see his back, all the way.
  - Near fences, hedges and roof edges the game draws characters
    partly behind the scenery. Those frames were not recognised, so the
    character fell back to the way it faces on the map. They are now
    checked only where the character shows, and a character recognised
    a moment ago keeps turning while the game catches up a frame after
    each step or turn (the moment it would flick back).
- **Giant people in first person**: party members and others who walk
  up close (a pixel or two from where their sprite was a frame before)
  were not recognised as followers. They are now, and anyone right in
  your face (closer than a couple of steps) is left out of first person.
### Changed
- **Faster 3D view** (third and first person), aimed at the 40 fps seen
  on a Wii U: the map's tiles and walls are remembered from frame to
  frame instead of looked up again every frame, the wall and roof
  drawing uses whole numbers instead of floating point for each pixel
  (slow on the Wii U's CPU), darkened and hazy colours are mixed two to
  three times faster, and Smooth distance takes two samples a pixel
  instead of four. About a third less work per frame on a PC; the
  picture looks the same.
- **Enhanced Options**: **Camera** (was Display > 3D view) is now on the
  main page. **Advanced** holds Interface (text speed, FPS counter),
  logs and About, so the main page stays short.
- **Save pages**: left and right on the D-pad or left stick flip the
  file screen's pages too, as well as L and R.
### Added
- The log's perf line says where a frame's time goes: the 3D view and
  the picture going to the screens. Handy for tuning on a real Wii U.

## [0.5.9] - 2026-12-09
### Fixed
- **First person with a full party**: the party members following Ness
  walk right behind the camera, so looking back filled the view with a
  giant Paula, Jeff or Poo. They are left out in first person (people
  you meet are still shown, also right in front of you to talk to).
### Tested
- A full party of four (Ness, Paula, Jeff, Poo, one of them knocked out)
  in third and first person, at eight camera angles: in third person
  every party member turns to the camera correctly and walks behind
  Ness; long walks while turning and tilting, with memory and
  undefined-behaviour checks on.
- Long runs (20,000 frames) of third and first person in Twoson, Onett,
  indoors and the cave with the same checks: no errors.

## [0.5.8] - 2026-12-09
### Changed
- **Tilted is gone**: 3D view is now Original, Third person or First
  person. (The setting is stored under a new name, so it starts at
  Original once.)
- **Third person looks around freely**, like first person: the right
  stick turns the camera around Ness at any angle and tilts it up and
  down, and walking follows the view (the left stick at any angle, the
  D-pad's eight ways). Tested: Ness walks within a couple of degrees of
  the aim.
### Added
- **Characters turn to the camera.** When the camera looks another way
  than north, people, animals and the party show the side they turn to
  it: walking away from the camera, Ness shows his back; someone walking
  towards you faces you. The pictures are the game's own, from the ROM,
  laid out exactly as the game lays them out; each frame a character is
  first drawn facing its real direction and compared with what the game
  drew, and only turned if they match, so posed characters, water, tall
  grass and effects stay exactly as the game shows them. This also turns
  the people you meet in first person.
- Third person leaves out people between the camera and Ness, as it does
  walls, so he is never hidden.
### Tested
- With the camera facing north, the turned pictures are identical to the
  game's own (the check compares every visible pixel).
- Long third-person walks while turning and tilting in Onett, Twoson,
  indoors and a cave, with memory and undefined-behaviour checks on.

## [0.5.7] - 2026-12-09
### Changed
- **First person looks around freely.** The right stick now turns the
  view smoothly at any angle (no more eighths), faster the further you
  push it, and tilts it up and down (about 15 degrees up, 45 down). On a
  keyboard: `,` `.` to turn, PgUp PgDn to look up and down. The view
  starts facing Ness's way, level.
- **Walking follows the view at any angle.** The left stick walks in the
  exact direction you push it, relative to where you look; the D-pad
  walks its eight ways relative to the view. The game itself only walks
  in eight directions, so a direction between two of them is walked by
  mixing those two in short runs, in the right proportion: tested at
  10, 22, 44, 72 and 94 degrees, Ness goes within a couple of degrees of
  the aim.
### Fixed
- The 3D view's sprite drawing shifted a negative number for characters
  just off the left edge (harmless on Wii U, but undefined in C).
### Tested
- Long first-person walks, turning and looking up and down in Onett,
  Twoson and indoors, with memory and undefined-behaviour checks on.

## [0.5.6] - 2026-12-09
### Added
- **An explanation frame under the Enhanced Options menu.** Whatever the
  cursor is on, a frame at the bottom of the screen says what it does in
  a sentence or two, with the buttons to use underneath. For options
  with several values (picture size, smoothing, pixel filter, scanlines,
  side borders, colours, 3D view, GamePad screen) a second line explains
  the value it has, and follows along as you change it. Every option has
  a fuller description than before, and Back says where it goes.
### Tested
- Every explanation in every page, and every value's line, is checked to
  fit its frame.
- The menus driven through every page with memory and undefined-behaviour
  checks on, in game.

## [0.5.5] - 2026-12-09
### Changed
- **Saving is the game's own again.** Save here and Save and exit are
  gone from Game Session: phones (and the end-of-game save for New
  Game+) are how you save, as in the original.
- **Save when closing** (Game Session, off at first) takes their place:
  when it is on, Exit, Restart and closing the app (HOME, or the window
  on PC) save the game where you stand, if you are walking around freely
  (not in a battle, a menu or a story scene). The Exit and Restart
  questions say whether it will save.
- **Rumble is off at first.** Turn it on in Controls; it then works on
  every connected controller that can rumble, and off means none do.
- Instant text and Quick battle text no longer touch the game's text
  settings at all while both are off (before, the game's own values were
  written back every frame).
### Tested
- With the new options off, the picture and the sound are identical to
  0.5.0, frame for frame and sample for sample, through a cave walk and a
  battle.

## [0.5.4] - 2026-12-09
### Added
- **GamePad screen: Town map** (Display > 3D view > GamePad screen, Wii
  U). The GamePad shows the map of the town you are in, live, as the X
  button shows it: the game's own map picture, place labels and icons
  (those that depend on the story appear when the game would show them)
  and Ness's blinking marker, with the edge arrows when he is just
  outside. It needs the Town map item, as the X button does; until then,
  and in places without a map, the GamePad says so. Battles show the TV
  picture.
- **Rumble on every controller**: SMAAAAASH!! hits now also shake the Wii
  U Pro Controller and Wii Remotes (with or without a Nunchuk or Classic
  Controller), not only the GamePad. The motors are switched off again
  after 0.3 s, also if the menu opens or the game closes meanwhile.
### Changed
- The Smooth edges filter is about 20% faster (the plain areas, most of
  the picture, are written two pixels at a time).
### Tested
- Memory and undefined-behaviour checks (AddressSanitizer and UBSan) on
  the whole game with the new options in several combinations, and the
  town map for every sector of the world.

## [0.5.3] - 2026-12-09
### Added
- **Colours** (Display): Original, Warm TV, Vivid, Pastel, Sepia,
  Greyscale and Game Boy. They are built into the game's own colour
  tables, so they cost nothing per frame and the menus keep their look.
- **Day and night** (Display, off at first): outdoors, the world follows
  your real clock: pink at dawn, orange at sunset, purple at dusk, blue
  at night. Indoors and battles are unchanged.
- **Pixel filter** (Display): Smooth edges (Scale2x) and Extra smooth
  (Scale3x) round off jagged pixel edges and leave flat areas sharp.
- **3D view: Smooth distance** (on at first): far ground is drawn with
  four samples a pixel, so it no longer shimmers as you walk. Off is a
  little faster.
- **3D view: Shadows** (on at first): soft shadows under people and
  cars, hidden by walls in front of them.
- **Instant text** (Interface): each window's text appears at once. The
  game still waits at each prompt and keeps every pause it needs.
- **Quick battle text** (Interface): battle messages move on after a
  quarter of a second (the "Slow" text speed, which waits for a button,
  is left alone).
- **Save here / Save and exit** (Game Session): saves the game exactly
  where you are, the way a phone save does, while walking around freely
  (not in battles, menus or story scenes). Continue it from the file
  screen as usual.
- **Rumble** (Controls, on at first): SMAAAAASH!! hits shake the GamePad
  (and controllers that rumble on PC).
### Changed
- The Display page has the new picture options; the Interface page has
  the text options.

## [0.5.2] - 2026-12-09
### Added
- **Play time.** The file screen's slot window and the in-game menu both
  show the slot's play time, as of its last save (the game's own frame
  counter, stored in the save).
- **Updates checks by itself.** Opening Enhanced Options > Updates looks
  for a new version straight away (Check now is still there).
- **Restart prompt after installing.** When Download and install
  finishes, a window asks "Restart now to start using it?" with **Not
  now** / **Restart now** (on a console that cannot reopen the app:
  **Exit now**), and a reminder below that unsaved progress will be lost.
### Changed
- **A tidier Enhanced Options menu.** 3D view now lives inside Display
  (B from 3D view goes back to Display).
- **"This game" is now "Game Session"**: save page and slot, play time,
  game mode, randomizer mode and seed.
### Fixed
- After **Restart and update** (or Exit and update), the "update
  available" notice no longer flashes at the bottom of the screen just
  before the app closes. Notices that came up while the menu was open are
  not shown after it closes either: the menu has already said it.

## [0.5.1] - 2026-12-09
### Added
- **Buildings stand up in first person.** The game's collision map says
  where nothing can walk (buildings, trees, cliffs, room walls). In first
  person each of those places is now a solid block over exactly that
  ground, as tall as the art drawn there, with the art standing up on its
  faces: what the original draws above a building's front line is the
  building seen from the front. Walls sit where the game's walls are, so
  Ness walks right up to them, and people and cars behind a building are
  hidden by it. The plain ground colour around things (the grass around
  a tree's crown) is left out, so trees keep their shape.
### Changed
- **Third person is now a real camera behind Ness**, low and close, with
  buildings and trees standing up as in first person. It still looks
  north, so the D-pad works as in the original and every sprite faces
  the right way. Walls between the camera and Ness are left out, so he
  is never hidden. Tilted stays the flat, high view.
### Fixed
- **First-person controls.** The right stick (or `,` and `.` on a
  keyboard) turns the view again, an eighth at a time, and walking
  follows the view: Up walks the way you look, Left and Right step
  sideways, diagonals too. 0.5.0 had dropped the turning and left the
  D-pad facing north.
- **GamePad screen "Original 2D"** now works at once, without restarting
  the app. The GamePad always gets its own picture on Wii U: the same as
  the TV, or the flat original view while the TV shows 3D.
- The left stick now reads in eight even directions, so a stick pushed a
  little off straight walks straight instead of diagonally.

## [0.5.0] - 2026-12-09
The 3D view milestone (M4).
### Changed
- **Seeing far.** The 3D view now reads the world map from the game itself,
  so it reaches about 60 tiles in every direction (it used to stop at the
  few blocks the game keeps loaded). The ground fades into a pale haze
  that meets a sky in a straight horizon, instead of the dark arc at the
  top of the screen. In dark places the haze is black.
- **Third person looks north.** EarthBound's sprites face the world's
  directions, so a turning camera made Ness face the wrong way on screen
  (Left walked him "up", and so on). The third-person camera now stays
  behind Ness facing north, and the D-pad works as in the original.
  Turning with the right stick is gone.
- **First person** now looks the way Ness faces and turns smoothly when
  he does.
- **Battles and story scenes stay as they are.** The tilted battle floor
  is removed. The 3D view is used only while walking around a save, not
  in the title demo or while the game is moving the camera itself.
- The menu page is simpler: **Enhanced Options > 3D view > View**
  (Original, Tilted, Third person, First person), plus **GamePad screen**
  on Wii U.
- **Faster:** building the 3D picture takes about a third less work than in 0.4.39.
  Map rows are drawn in one sweep when the camera faces north, the
  palette is converted once per frame, and sprites are boxed from their
  sprite data instead of by scanning the picture.
### Checked
- With the 3D view off, the picture is identical to before, frame by frame
  (intro, Onett, a house, Giant's Step and a battle).
- Ran the 3D views with address and undefined-behaviour checks over towns,
  caves, houses and battles: no faults in the new code.

## [0.4.39] - 2026-12-09
### Added
- **3D view (milestone M4, first release).** A new **Enhanced Options > 3D
  view** page. The game itself is unchanged; this only draws it from
  another angle.
  - **Walking around: Tilted.** The map becomes a ground plane seen from
    above at an angle, and characters stand up on it. Distant ground fades
    into a haze. Indoors, only the room you're in is shown.
  - **Third person and First person.** The camera sits behind Ness or at
    his eyes. The **right stick** (or `,` and `.` on a keyboard) turns it an
    eighth at a time. While walking, the D-pad turns with the camera, so Up
    always walks forward. The camera starts behind Ness again after loading,
    doors and battles.
  - **Battles: Tilted.** The battle background is laid out as a floor
    stretching into the distance. Enemies and windows stay where they are.
  - **GamePad screen (Wii U): Original 2D.** The TV shows the 3D view and
    the GamePad keeps the classic picture. It takes effect from the next
    time the app starts.
  - Text boxes and menus always stay flat on top. The battle swirl and a
    few other effects play in 2D.
- EarthBound's world is painted at an angle with no heights, so buildings,
  cliffs and trees lie flat on the ground. Tilted looks closest to the
  original. See docs/VIEW3D.md.
### Changed
- The sprite hook now runs for every sprite tile, so the 3D view knows
  which character each sprite belongs to. The 2D picture is unchanged
  (checked frame by frame).

## [0.4.38] - 2026-12-09
### Fixed
- **0.4.37 crashed on Wii U right after starting** ("bad code address",
  thread "log writer"). The new background log writer was started by SDL,
  which may put a thread on any CPU core, but the game's code may only run
  on the app's own core. The writer is now created pinned to that core.
  If it can't be created, logging simply goes back to writing directly.

## [0.4.37] - 2026-12-09
### Fixed
- **Battle transitions no longer slow the music down.** The swirl into a
  battle (especially indoors) could take longer than a frame to draw on Wii
  U. When frames are missed, the sound is stretched to cover the gap, so the
  battle music came out flat and slow. Three changes stop that:
  - The swirl draws about 40% faster: the screen's window and colour
    effects are now worked out per span instead of per pixel, with
    identical pictures.
  - The indoor widescreen edge check is about 7 times cheaper, and is
    skipped entirely when there's nothing to trim.
  - Log lines are now written to the SD card by a background thread, so a
    slow card write can no longer stall a frame. Battles start with several
    log lines, which used to make the screen hang briefly on the black frame.
- If the game ever does fall behind, the sound now bends by at most 1.5%
  (half what it was) while it catches up, so it's much harder to hear.
### Changed
- **Enhanced Options > This game** only appears while you're playing a
  save. It no longer shows on the title or file screens, where there's no
  game loaded yet to describe.
- The main menu's last item, **Exit game**, had dropped off the list
  (since 0.4.25). It's back.

## [0.4.36] - 2026-12-09
### Changed
- **Slot window:** a new **Date** line shows when the slot was last saved,
  e.g. "Date: 09/Dec/2026, 21:40". Saves from before this version show
  the save file's time until they're next saved. The randomizer line now
  reads "Randomizer: Chaos Mode" (or "Randomizer: Off"), and the seed has
  moved to Enhanced Options > This game.
- **Enhanced Options > This game** now lists the save (page and slot), the
  game mode (Original (first play), New Game+, NG+2, ...), the randomizer
  mode and the randomizer seed. The extra hint lines are gone.
### Fixed
- **No more flicker when backing out of a slot.** After A on a slot and B
  to return, the game rebuilds the list and briefly shows the row still
  highlighted, without its cursor. The list now stays exactly as you left
  it, slot window included, until the rebuilt list is ready. Opening a
  slot's menu no longer blinks the slot window off a few frames early
  either.

## [0.4.35] - 2026-12-09
### Fixed
- **Scratchy sound.** Some instruments and sound effects had a harsh,
  scraping edge, for example outside Ness's house in the morning and on
  certain notes of the Onett music. A sound chip decoding bug was feeding
  the wrong earlier sample into the decoder's filters. That is fixed, and
  the smoothing between samples now matches the real chip more closely.
  Music is now much closer to the original console.
- **Black boxes at cave entrances (widescreen).** Inside caves, a cave
  entrance near the screen edge could blank out everything beyond it on that
  side. The widescreen sides now only stop at the large dark areas between
  rooms, so a cave entrance or dark doorway no longer hides the room
  around it.

## [0.4.34] - 2026-12-08
### Fixed
- **File screen polish.** The slot window no longer shows up before the save
  list. It now appears on the same frame as the list.
- After backing out of a slot (A, then B), the slot window used to flicker
  through other slots (often "Slot 3") while the game reprinted the list.
  It now stays hidden until the list is ready, then shows the slot under the
  cursor.
- **Seamless page flips.** L/R used to show the game briefly opening a slot
  menu and reprinting the list over itself. The old list now stays on screen
  while the new page loads behind it, and then switches over cleanly. The
  page line updates as soon as you press L or R.

## [0.4.33] - 2026-12-08
### Changed
- Enhanced Options > Updates: **Download and install** is greyed out and
  skipped by the cursor unless a new version has been found. Check now
  first; once an update is available it lights up.

## [0.4.32] - 2026-12-08
### Fixed
- The slot window and the page line appeared before the file list (over
  the title fading out); they now wait until the list is on screen.
- The slot window called an empty slot "Original game" when its save data
  wasn't completely blank; it now goes by the game's own list, so it says
  "empty" whenever the game shows "Start New Game".
- **The file cursor stays put.** After opening a slot (A) and backing out
  (B), or after flipping pages, the cursor used to jump back to slot 1 (the
  original game rebuilds the list from the top). It now returns to the slot
  you were on, using the game's own menu-backup feature.

## [0.4.31] - 2026-12-08
### Added
- **Slot details on the file screen.** A window under the save list shows
  the slot under the cursor: Original game or New Game+ (and which cycle),
  and its Item Randomizer mode with the seed code, e.g.
  "Slot 1: New Game+ 2" / "Randomizer: Chaos   3FNT-DBHJ". Empty slots say
  so, and a slot set up for New Game+ says it is ready.

## [0.4.30] - 2026-12-08
### Changed
- **File screen back to the original pace.** The 0.4.28 speed-up ran the
  game's flavour reload in a burst, which made the frame rate jump and threw
  off the music. The cursor moves at the game's own speed again.
- Boot images: just "a native Wii U port" under the title (launcher 10).

## [0.4.29] - 2026-12-08
### Fixed
- **Widescreen indoors: one side stayed black** (e.g. downstairs in Ness's
  house) until you walked towards it. 0.4.25 limited the sides to the
  room's map sector, but rooms can cross sectors. Now each line is followed
  outward from the screen edge and only cut off once it has crossed the
  darkness around the room (a full tile of black), so the whole room shows
  and the next room over still doesn't.

## [0.4.28] - 2026-12-08
### Changed
- **Snappier file screen.** Each time the cursor moves to another save, the
  game reloads its window graphics in that save's flavour, which took about
  13 frames (a fifth of a second) before the cursor showed up on the new
  slot. Those frames now run straight through without being shown, so the
  cursor answers at once. Flipping save pages with L/R is instant too. The
  game itself does exactly what it did; it just isn't made to wait.

## [0.4.27] - 2026-12-08
### Added
- **Home Menu art:** an icon and TV / GamePad boot images for the Wii U
  (launcher 9). Original artwork drawn for this project (a night sky, a
  little hill town and a falling meteorite), no game graphics. Made by
  `tools/art/make_art.py`. Updating in the game installs the new launcher
  (Updates: "A new launcher is available").
### Fixed
- **B in the Item Randomizer question** now closes it and you are straight
  back on "Which style of windows do you prefer?", with no flash of the
  naming screen. The question now opens over the flavour menu when you pick
  a flavour; answering it confirms the flavour and naming starts.
  B on "Please name him" still brings the question back.

## [0.4.26] - 2026-12-08
### Fixed
- New-game setup with the randomizer question now goes both ways cleanly:
  - **B on "Please name him"** (empty name) brings back the **Item
    Randomizer** question, as the step before naming.
  - **B in the question** goes back to the window flavour.
  - B on the window flavour goes back to the sound setting without the
    question popping up by mistake (it did in 0.4.25, and buttons could then
    stop answering for a few seconds).

## [0.4.25] - 2026-12-08
### Fixed
- **Junk tiles filling the screen in story transitions on the Wii U** (e.g.
  when Mum sends Ness to bed, before "Later that night..."). Played back
  from your log, the game itself does the right thing there (a slow fade to
  black), so the Wii U was showing memory that had been overwritten: in
  scripted scenes the game's code nests very deeply, deeper than the app
  thread's stack, and ran past it. The engine now runs on its own 4 MB stack
  (any launcher from 5 on; no launcher update needed). The log says which
  stack is in use and records how deep it goes.
- **Widescreen indoors:** the extra columns could show the next room over
  (EarthBound packs rooms side by side in its world map), e.g. a brown
  strip at the right edge while Ness sleeps. Inside buildings, caves and
  cut-scene areas the sides now only show the room you are in; towns and
  fields are widened as before.
### Changed
- In the new-game randomizer question, **B goes back** to the window
  flavour choice (the game's own way back), and the question comes again
  once a flavour is picked.

## [0.4.24] - 2026-12-08
### Added
- **Item Randomizer in the game's own new-game setup.** After text speed,
  sound and window flavour, a new game now asks: Original game, Shuffle,
  Balanced or Chaos. The choice is locked to that save slot (with a fresh
  seed), and the slot plays with its own layout every time you continue it.
- **More save slots: 8 pages of 3.** On the file screen, press **L** or **R**
  to flip pages ("Page 2 of 8" at the bottom). Page 1 is your usual save
  file; the others are `saves/earthbound-page<n>.srm`.
- **New Game+.** When the credits roll, your party is remembered. A few
  seconds after they end, pick a slot for New Game+ (it is cleared, then the
  game restarts). Start a new game there: choose a randomizer, then whether
  to **keep your gear and money** too. Levels and stats always come with you;
  key items never do. Enemies get tougher each cycle (x1.5 HP, PP, offense,
  defense, EXP and money, then x2, x2.5, up to x3).
- Enhanced Options > Updates shows the **launcher version**.
- Enhanced Options > **This game**: the save page, slot, randomizer and New
  Game+ cycle being played.
- The log records each button change with its frame number (plus save page
  flips and the slot's randomizer), and `logs/replay-start.srm` keeps the save
  as the game started. With them, `tools/native/replay.py` plays a session
  back exactly on a PC, so a glitch you saw can be looked at frame by frame.
### Changed
- The "Profiles and randomizer" page is gone: the randomizer is chosen per
  slot in the new-game setup instead. Randomizer profiles from 0.4.23 become
  save pages (a Chaos profile's saves are now on page 2, still Chaos).
- README rewritten to be friendlier.
### Known
- Copying a file with the game's Copy keeps the save but not its randomizer
  setting (the copy plays the original layout).

## [0.4.23] - 2026-12-08
### Added
- **Item Randomizer (M3).** Enhanced Options has a new page, **Profiles and
  randomizer**. Create a randomizer profile (Shuffle, Balanced or Chaos;
  gift boxes, shops and enemy drops; a seed shown as a code like
  `3FBV-FQFQ`) and the game restarts in it with its own empty save slots.
  Its settings are locked once created. Key items, items given by people
  and any slot the story relies on are never changed. Switch back to
  "Original game" at any time: your existing saves are untouched.
- The layout is applied to a copy of the ROM in memory each time the
  profile starts. Your ROM file and the game code made from it stay the
  same, so nothing is rebuilt.
- Profiles are kept in `profiles.ini`; each randomizer profile saves to
  `saves/rando-<mode>-<seed>.srm`. The log lists what each profile changed.

## [0.4.22] - 2026-12-08
### Added
- **Automatic launcher updates (M2C), built in, no plugin.** Tested on a real
  Wii U: once the game asks Aroma's homebrew loader to unmount it, it can
  replace its own `.wuhb`. When an update brings a newer launcher, the
  updater keeps it in `update/` and puts it in place as the game closes
  (Exit, HOME, or **Restart and update**, which then opens the new version
  by itself). Works from launcher 5; an interrupted swap is repaired at the
  next start. The Updates page also offers launcher-only updates.
- Launcher 8: the error screen answers HOME on Wii Remotes and the Pro
  Controller too; clearer error texts. (The first launcher the game can
  install by itself: update to 0.4.22 in the game, then check again.)
### Fixed
- Saving the game code made from your ROM took about 5 s on the Wii U (many
  small writes); now one write. Reading it back is timed in the log.
- No "audio: buffer ran dry" right after closing the menu (longer grace).
### Changed
- The Wii U is the primary platform; Windows, Linux and Android versions
  follow (milestone M7). Releases keep one ZIP per platform.
- README rewritten for players: install in four steps (unzip, add your ROM,
  open), PC tools, updating, what is on the SD card, what to do about
  problems.
- Every ZIP (Wii U and PC) has a `rom` folder for your ROM. `ebpatch` and
  `ebtranslate` find the ROM there by themselves (run them with no
  arguments).
### Added
- **PC game (Windows x64, Linux x64):** start `EarthBound Enhanced` with your
  ROM in its `rom` folder and it plays: the self-building engine makes the
  game code from the ROM at every start (about a tenth of a second), no
  separate tool needed. Saves, settings and logs stay next to the program. A
  message explains a missing or wrong ROM. Falls back to software drawing
  when there is no graphics driver.
- Both the Wii U and PC versions accept any ROM file name in `rom/`.
### Testing
- Automatic launcher updates without plugins (M2C): hand-over test published
  as the pre-release "handover-test".

## [0.4.21] - 2026-12-08
### Fixed
- The console could hang when powering off after playing (from the game or
  after Exit game). Launcher 7 now cleans up when the app closes: the crash
  screen handlers are removed (they pointed into the closed app) and the
  update check's network thread and libraries are shut down.
- "audio: buffer ran dry" is no longer logged just after closing the menu
  (the sound queue empties while the game is paused; that is expected).
### Changed
- Self-building engine: the game code made from your ROM is saved to
  `cache/game-code.bin` on the SD card and reused, so "Preparing
  EarthBound..." takes the full ~1.6 s only the first time and after an
  update.

## [0.4.20] - 2026-12-08
### Added
- **Self-building engine, phase B (Wii U):** with launcher 6, the game no
  longer needs a `game.elf` built on a PC. If there is none (or it was made
  for an older engine), the engine makes the game code from your ROM at
  start-up ("Preparing EarthBound..."), directly as PowerPC machine code, in
  about a second, and runs it. Engine updates then always apply; "needs a
  rebuild on your PC" no longer happens.
- The machine code is checked on a PC before release: run in a PowerPC
  simulator, it matches the compiled game's RAM, picture and sound frame for
  frame (tools/native/check_machine_code.sh; 8000 frames of play tested). An
  x86-64 back end for the PC version passes the same check.
- Launcher 6: `game.elf` is optional; places code the engine builds.
### Notes
- Older launchers keep using `game.elf` as before. To try the self-build:
  copy the launcher from the Wii U ZIP, then rename `modules/game.elf`
  (e.g. to `game.elf.bak`).

## [0.4.19] - 2026-12-08
### Added
- Self-building engine, phase A: the translator is now a small C program,
  `ebtranslate`, in the Windows (x64, x86, ARM64) and Linux ZIPs. From your
  ROM and `codemap.bin` it makes the game code in about a tenth of a second,
  byte-for-byte the same as before, with no Python, disassembly sources or
  assembler needed. The Wii U build script runs it automatically from `rom/`.
- `data/codemap.bin`: where the game's instructions are (addresses and
  lengths only; no game bytes).
- docs/SELF_BUILD.md: the plan for phase B (the Wii U builds its own code on
  first start).

## [0.4.18] - 2026-12-08
### Fixed
- After an update installs, the menu now says how to start it. With
  launcher 3, Exit game becomes **Exit and update** (open the game again
  afterwards), and Restart's prompt says it does not start the update. With
  launcher 4 and later it is **Restart and update**, which restarts the app.
  A notice appears after the install, and the Updates page says the same.
- The "newer launcher" line on the Updates page now says it is optional.
- Notices too wide for the 4:3 picture are kept inside it.
### Added
- Launcher 5: engines can look up any Wii U system function themselves, so
  future features should rarely need a new launcher (copying it is optional).
### Planned
- M2B is now the **self-building engine**: players only supply their `.sfc`;
  the game builds its own code on first start and after updates, on every
  platform (docs/SELF_BUILD.md). It replaces the PC-builder plan.
- M2C: automatic launcher updates through a small optional Aroma plugin.

## [0.4.17] - 2026-12-07
### Changed
- Enhanced Options: **Back to the game** is now the first item (and selected
  when the menu opens). Restart game and Exit game stay at the bottom.
- Advanced now holds only "Save logs to SD card".
### Removed
- Sending logs to the developer (problem reports over the network) and the
  relay that went with it. Logs stay on your SD card only.
### Planned
- M2B, the next milestone: a one-click builder so players only drop in their
  `.sfc` (now docs/SELF_BUILD.md).

## [0.4.16] - 2026-12-07
### Added
- **Restart game** and **Exit game** in Enhanced Options, each asking "Are you
  sure?" (No / Yes, No selected). Restart starts again from power-on; saves
  are kept. After an update was installed it reads **Restart and update** and
  restarts the whole app so the new version starts (needs launcher 4; with
  launcher 3 the game restarts and the update starts the next time you open
  it).
- **Advanced** page: "Save logs to SD card" (on by default) and "Send problem
  reports" (off by default), plus "Send a report now". Reports go to a small
  relay that files them as GitHub issues (tools/report-relay); the game holds
  no GitHub key. After a session that ended unexpectedly, its log is sent at
  the next start if reports are on.
- Log retention: one log per session (`logs/session-<date>.log`, current one
  `logs/latest.log`), at most 1 MB each, and the logs folder is kept under
  4 MB by removing the oldest.
- Windows ARM64 release ZIP (patcher).
- Launcher 4: problem-report sending, Restart and update, Exit through the
  system. The Updates page says when a newer launcher is available (copy it
  from the Wii U ZIP: a running launcher can't replace itself).
### Changed
- Engines now state the oldest launcher they work on (min_launcher 3), so
  in-game updates keep working on launcher 3. CI checks that every engine
  only needs what launcher 3 provides.

## [0.4.15] - 2026-12-07
### Fixed
- Switching the picture size to or from 16:9 widescreen in Enhanced Options
  now changes the picture behind the menu straight away, instead of only
  after the menu is closed. (Characters standing in the new side areas
  appear as soon as the game resumes.)

## [0.4.14] - 2026-12-07
### Fixed
- Crash (frozen screen) about five seconds after start-up, around the APE
  logo, when "Check at start-up" was on: the update check ran on a thread
  the engine module could not safely run network code on. All network work
  now runs on a dedicated thread inside the launcher with its own large
  stack, and the engine only starts transfers and checks on them once a
  frame. The check also waits for the console's internet connection and
  fails cleanly with a message when there is none.
### Added
- Crash screen: if anything ever crashes, the Wii U shows where (module and
  offset) instead of freezing, so it can be photographed and reported.
- Launcher 3 (needed by this engine; the updater says so on older ones).
### Removed
- Every remaining trace of the retired reference emulator, including in the
  project's Git history and branches.

## [0.4.13] - 2026-12-07
### Added
- In-game updater: Enhanced Options > Updates shows the installed version and
  whether a newer one exists, with "Check now", "Download and install" and
  "Check at start-up". The download is verified (SHA-1) and installed for the
  next start; your game code, saves and settings are kept. A short notice
  appears in game when an update is found. If a new version needs the game
  code rebuilt or a newer launcher, it says so instead of installing.
- Releases now come as one ZIP per platform (Wii U, Windows x64, Windows x86,
  Linux x64), each with its own version file for the updater. The Wii U ZIP
  unzips straight onto the SD card.
- Launcher 2: HTTPS support for the updater, and automatic fallback to the
  previous engine if a new one ever fails to load.
### Removed
- The development-only reference core and everything tied to it.

## [0.4.12] - 2026-12-07
### Added
- Releases are built and published automatically by GitHub Actions when a
  version tag is pushed: the Wii U launcher, the engine module, the Windows
  patcher and `latest.json` (the manifest the in-game updater will read).
  No game code or ROM data is ever included.
- CHANGELOG.md and an updated README.
### Fixed
- The log no longer reports an empty sound buffer at start-up (it is always
  empty for the first frame and could not be heard).

## [0.4.11] - 2026-12-07
### Changed
- The Wii U app is now a small launcher plus two modules loaded at start-up:
  `modules/engine.elf` (menus, graphics, sound; published in Releases) and
  `modules/game.elf` (EarthBound's code translated from your ROM; built on
  your PC, never published). This is what makes in-app updates possible
  without distributing game code.
- Engine and game code check they belong together and explain on screen if
  something is missing or needs rebuilding.

## [0.4.10] - 2026-12-07
### Fixed
- The Enhanced Options menu always uses the controller's own A (OK), B (back),
  + and -, whatever the game buttons are remapped to.
- A strip of stray pixels on the last line, visible on the GamePad.

## [0.4.9] - 2026-12-07
### Added
- Control remapping (Enhanced Options > Controls): press-to-assign, one job per
  button, left stick on/off, reset to default.

## [0.4.8] - 2026-12-07
### Fixed
- Widescreen: screens that stay 4:3 (title, intro, story scenes) get black
  sides instead of the screen's backdrop colour.

## [0.4.7] - 2026-12-07
### Fixed
- Buildings and trees cover the player and other characters again (sprite and
  background drawing order).

## [0.4.6] - 2026-12-07
### Changed
- The picture is drawn about twice as fast, with identical output.
### Fixed
- Choppy sound when the game fell slightly behind; playback now bridges small
  gaps smoothly.
- Widescreen: people and objects past the right edge of the 4:3 area are drawn.
- Battles stay widescreen through their closing fade.

## [0.4.5] - 2026-12-07
### Added
- Widescreen battles: the battle background fills 16:9.
### Changed
- Enhanced Options: A starts editing a setting, the D-pad changes it, A saves
  it immediately, B cancels.

## [0.4.4] - 2026-12-07
### Changed
- The SD card folder is now `wiiu/apps/earthbound-enhanced/`; saves and
  settings are carried over from the old folder.
### Fixed
- An enemy could be invisible in battle with widescreen on.

## [0.4.3] - 2026-12-07
### Fixed
- Garbled picture when choosing 16:9 Widescreen from the menu.
- A black block in the middle of the screen after loading a save in widescreen.

## [0.4.2] - 2026-12-07
### Added
- True 16:9 widescreen on the overworld: more of the world is shown, built
  from the map data the game already has loaded.

## [0.4.1] - 2026-12-07
### Added
- Native TV resolution (1080p when the Wii U is set to 1080p); picture sizes
  scale to it; 16:9 Stretch.

## [0.4.0] - 2026-12-07
### Added
- Enhanced Options menu (right stick button, or - and + together): picture
  size, smoothing, scanlines, ambient side borders, volume, FPS counter.
  Drawn in EarthBound's own font and window style; saved to `settings.ini`.

## [0.3.0] - 2026-12-06
### Added
- Native sound: the game's sound driver translated to native code with a
  native sound chip implementation.

## [0.2.0] - 2026-12-06
### Added
- Native port: EarthBound's code translated to C and compiled for the Wii U.
  No emulator.

## [0.1.0] - 2026-12-05
### Added
- First playable proof of concept (emulator based, now retired).
