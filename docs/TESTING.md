# Testing on Wii U

## One-time setup
1. Wii U running **Aroma** (https://wiiu.hacks.guide).
2. From the latest GitHub Actions run, download **`earthbound-enhanced-tester-bundle`**
   and unzip it. It contains `ebpatch.exe` and `earthbound-enhanced.wuhb`.

## Each build
1. Put the Wii U's SD card in your PC.
2. Run `ebpatch.exe`. It looks for your SD card straight away (a card with a
   `wiiu` folder is marked as the Wii U SD card). Drag in your ROM, press Enter,
   then press Enter again to use the detected card, or type a letter
   (`F`, `F:` and `F:\` all work).
   Or from a terminal: `ebpatch.exe "path\to\EarthBound (USA).sfc" F:\`
3. Put the SD card back and launch **EarthBound** from the Wii U Menu.

Everything goes in one folder on the SD card:
```
SD:/wiiu/apps/earthbound-enhanced/
  earthbound-enhanced.wuhb   the app (shows on the Wii U Menu)
  config.ini             settings
  rom/earthbound.sfc     your verified ROM
  logs/latest.log        this run's log (previous.log = the run before)
```
Only copy the `.wuhb`; an extra `.rpx` makes the app appear twice on the menu.

## Sending results
- Log file: `SD:/wiiu/apps/earthbound-enhanced/logs/latest.log` (the run before is
  `previous.log`). Copy it somewhere on your PC to send.
- Live log over Wi-Fi: on your PC run `nc -ul 4405` (or devkitPro's
  `udplogserver`) while the app runs.
- For crashes: a photo of the screen plus the log.

## M0 checklist
- [ ] App appears on the Wii U Menu and launches
- [ ] ROM line says `OK - EarthBound (USA) verified`
- [ ] GamePad buttons, both sticks and touch update live
- [x] (0.0.1) GamePad, Pro Controller, Wii Remote, Classic Controller verified
- [ ] Nunchuk
- [ ] Each wireless controller you own shows the right type and buttons:
      Wii Remote, + Nunchuk, + Classic Controller, Pro Controller
- [ ] (If you use HID-to-VPAD) USB/Bluetooth pads show up
- [x] (0.0.3) HOME Menu works
- [ ] HOME opens the HOME Menu instantly on every controller; closing it returns to the app
- [ ] Closing the app from the HOME Menu returns to the Wii U Menu
- [ ] `latest.log` exists and lists your button presses

## M1 checklist (0.1.0)
- [ ] App launches and the game boots to the title screen
- [ ] Music and sound play, no crackling
- [ ] Controls: A/B/X/Y, L/R (and ZL/ZR), START (+), SELECT (-), D-pad and left stick
- [ ] Works on GamePad, Pro Controller, Classic Controller
- [ ] Start a new game, save at a phone, exit via HOME, relaunch: save is there
- [ ] HOME Menu opens and closes without freezing
- [ ] Log shows `perf: 60.0 fps` lines (or tell me the numbers you see)
- [ ] Note anything that looks or sounds different from the original

The old controller test is still available as `earthbound-diagnostics-wuhb`.

## Whole-game tour (PC, development)
`tools/native/tour.py ROM SAVE EVENTS OUT --exe JITTEST --modes orig,gpu3d,...`
puts the party at each of the game's door and warp destinations (read from
your ROM), loads the save there, walks a square and talks, and reports any
stop where the game stopped or hung (with pictures of each stop). Modes:
`orig`, `cpu3d`, `gpu3d` (the GPU path's software model), `fp3d` (first
person), `dsp` (the sound chip path's model). Build JITTEST with
`tools/native/replay.py`'s build (or with `-fsanitize=address` to check memory).

### Story scenes and colour effects (PC, development)
jittest has hooks for the cases a replay rarely reaches:
`EB_FOCUS=from,entity,to` puts the game's camera on someone else from frame
`from` to `to` (as FOCUS_CAMERA_ON_NPC_ID does in story scenes; entity -1
picks the nearest person), `EB_CAMLOG=1` prints each change of the game's
camera mode and whether the 3D view is on, and `EB_SWIRLFX=r,g,b,half` turns
any battle swirl into another (`28,5,12,0` green, `0,31,31,0` red, `4,4,0,1`
the plain one; half `1` for the bosses'). Compare the 3D pictures (EB_V3=2 or
3, EB_V3HW=1) with Original's.

### Doors, walls and fades in 3D (PC, development)
jittest prints what the screen and the 3D view do, for a stretch of frames:
`EB_READYLOG=1` each change of brightness, the 3D view on or off and why,
and the party leader's place (doors show as a jump); `EB_PPULOG=from,to`
the screen registers and a hash of the colours every frame (fades done with
the colours, and the one-colour flash of a win with no battle, show there);
`EB_CAMBACK=from,to` the third person camera's distance and heading;
`EB_WALLMAP=frame` a map of the walls around the leader (`H` kept out of,
`T` the same with walk-behind art above, `s` passed); `EB_CGOUT=file` the
colours at the end. `EB_TURNTEST=9` says which wall stopped the camera.
`EB_FRAMEPROF=1` each frame's 2D picture and 3D view time (with
`-DV3_PROFILE`, the 3D view's stages and the wall chunks built);
`EB_COUNTERS=frame` people near the leader, the walls on the tiles south of
them and the collision around them; `EB_CROWNSTAT=frame` which body part
the art above solid tiles hides; `EB_SPRZ=frame` each character's height
range in the GPU scene (from 0, the ground).

### Frame pacing on PC (development)
The headless PC game takes `EB_REALCLOCK=1` (real time), `EB_HZ=n` (the
display's refresh rate) and `EB_PACE=0/1/2` (never, always, as decided).
`EB_REALCLOCK=1 EB_HZ=165 EB_PACE=2 EB_FRAMES=2500` takes about 40
seconds, and the log says `a timer keeps the game at 60.1` and
`perf: 60.1 fps`.

## 3D checklist (0.8.5)
- [ ] First person in a town: people's heads are about at eye level
      (grown-ups a little above); walk up to someone and they stay in view,
      head and all, while you talk.
- [ ] A shop or hotel counter in first and third person: the person behind
      it shows from the waist up over the counter, as in Original.
- [ ] Third person: everyone stands on the ground with their shadow under
      their feet.
- [ ] Walk around a town and a field in third person: `perf:` lines in the
      log stay near 60 fps.
- [ ] PC on a 120/144/165 Hz monitor: the game, music and sound run at
      normal speed; the log says `a timer keeps the game at 60.1`.

## Splash checklist (0.8.4)
- [ ] Start the game and wait: Nintendo, APE, HALKEN, then "solidport" with
      the version (v0.8.4) in the bottom right corner; it fades like the
      logos, then the game's opening plays.
- [ ] Start again and press A during the solidport screen: it fades out at
      once and the title screen comes.
- [ ] Start again and press A during the APE logo: the title screen comes,
      no solidport screen.
- [ ] Picture size 16:9 and 4:3: the dark background fills the picture; the
      version is in the corner. The GamePad shows it too.
- [ ] `logs/latest.log` has `splash: solidport, v0.8.4` (and `replay: splash
      skipped` when skipped).

## 3D checklist (0.8.3)
Third person, then first person (GPU, then Enhanced Options > CPU):
- [ ] Walk out of a shop (the drug store in Onett): the camera is outside,
      at a right angle with room; the screen doesn't flicker.
- [ ] Keep holding the stick through the door: Ness keeps walking the same
      way until you let go.
- [ ] Walk along streets and past buildings: they are solid from every side,
      never cut open near the camera; the camera never goes inside one.
- [ ] Stand with Ness's back to a building: the camera comes in front of it.
- [ ] Woods (Peaceful Rest Valley) and caves: the view stays usable.
- [ ] Win a battle without a fight (a weak enemy at a high level): the
      flash is plain red, blue and green, then black, then the map fades in
      with no stripes or black patches.
- [ ] Doors fade out evenly (no darker bands), indoors and outdoors.

## Second page of goods (0.9.5: a bag)
- [ ] Menu > Goods, L: page 2 shows only its own goods (nothing equipped,
      no key items, no teddy bears); R or L again: page 1 as it was.
- [ ] With page 2 showing, back out of Goods: open Goods again: page 1.
- [ ] Someone with nothing on page 2: L/R shows the same Goods window,
      empty ("Goods page 2"); L/R again: page 1; B leaves Goods (0.9.6).
- [ ] Page 2: Use a cookie: it is eaten (if page 1 was full, the note says
      what went to page 2 in its place). Give and Drop work.
- [ ] Page 2: Use a weapon or armour: "can be equipped" and it is now on
      page 1; Equip it from the menu's Equip.
- [ ] With someone's page 1 full, get something (a present, a shop): it
      arrives, and the note says which good went to page 2. A shop's
      "Equip it now?" equips the new one.
- [ ] Both pages full: "no room", as before.
- [ ] Save (call Dad), Restart, load: both pages as saved. A save from
      0.9.4 that was left on page 2 loads with everything in place.
- [ ] File screen: copy the slot, load the copy: the same two pages.
- [ ] With several party members: L/R in a member's goods list: the same
      member's list comes back on the turned page. L/R at the "Who?"
      choice: the choice comes back (on the first member).
- [ ] 3D view, menu open: people behind the menu windows look like
      themselves (no letters on them) (0.9.4).
- [ ] Third person, walking along a road with trees beside it (Twoson,
      by the river): the trees, signs and people beside the road stay as
      you pass them, also with the camera turned (right stick) to look
      down the road the other way or across it; only things that would
      cover Ness are left out, and a low fence in front of him stays (0.9.6).
- [ ] Third person: Ness with his back to a lone tree (Twoson, by the
      department store), camera turned to look at him past the tree: the
      tree has a gap where he stands, he is not hidden (0.9.6).
- [ ] Third person: Ness right against a building (Twoson department
      store's walls), camera turned all the way round: he is never hidden
      by the building's wall (0.9.6).

## 0.9.18 checklist
- [ ] Gameplay > Save when closing Off (offline): Exit: "Progress since your
      last save is lost."; nothing saved (no "save: progress saved").
- [ ] Save when closing On, offline: call Dad and save somewhere, walk far
      away, pick up something or win a battle, Restart: "Your progress is
      saved first"; load: at Dad's phone spot, with the new item / exp.
- [ ] Host or join a game: Gameplay > Save when closing shows On, greyed;
      A does nothing; the help says always on until you restart. Leave the
      game: still On. Restart: back to your own setting.
- [ ] Online, close during a battle (HOME) after taking some damage and
      using a good: loading is at the last Dad save spot with the HP as it
      was when closed and the good gone.
- [ ] Lose a battle (Save when closing On), "Continue?" No: the log says
      "saved on going back to the title after a game over" and "with the
      game over"; load: at the last Dad save spot, half the money carried,
      the leader up with full HP and 0 PP, the others knocked out. The same
      closing the game at "Continue?". Continue Yes: as the game does it.
- [ ] Show ticket: hand it in at the Chaos Theater, walk inside, Restart
      (Save when closing On), load: at the Dad spot; the ticket taker asks
      for a ticket again; buying one gets you in.
- [ ] Host: the chat says (to you) your IP address on your network (and on
      the internet once listed). Someone joins: (to you) their device and
      IP address, or "through your relay room (code ...)". The joiner: (to
      you) whose game and the host's IP address and/or relay code; no one
      else sees these lines.
- [ ] Keyboard (PC, and a USB keyboard on the Wii U), chat box open: X
      (or Emoji), arrows to one, Enter: it goes in the line, not sent; Esc in
      the emoji: back to the letters. Phrases: Enter sends the one picked;
      Esc: back to the letters; Esc again closes the chat.
- [ ] Trade (two players, on the screen together): A picks B on the Trade
      page: B's menu opens at "A wants to trade with you." (Yes on top).
      No: A is told "they said no". Yes: both are on the Trade page with
      each other's offer. Either calls it off: the Trade page closes for
      both. No answer for 30 seconds: a no. A battle on B's side: the
      question waits until it's over. A asks again within 30 seconds:
      "Wait N seconds to ask again."; B said no and A asks again sooner
      (another version or a fast clock): B isn't asked.
- [ ] Player Profile (Enhanced Options, while playing): the party's
      levels and play time are right; win a battle: Battles won and
      Enemies beaten go up; an enemy you easily outclass ("YOU WON!" at
      once) counts too; run from one: Ran away; lose one: Game overs.
      Beat a boss: Bosses beaten shows it, and in a New Game+ save it is
      a line of its own ("(NG+1)"). More than ten lines: Next page and
      Previous page, and L and R. Save with Dad, restart, load: the same
      numbers.
- [ ] 0.9.19 Goods with two or more in the party: in Paula's goods (after
      A), R: page 2 of Paula's goods, not Ness's; L: page 1, still Paula's. On page 2, choosing whose, move
      to someone else: their goods show page 1.
- [ ] 0.9.20 Goods with two or more in the party: Right to Paula on the
      Who? choice, then L or R: nothing happens (the tag says "Page 1 of
      2", no L/R). A into her goods, then L or R: her page 2, and back.
- [ ] 0.9.22 Display: Picture width (and height) on 100%: A, Left: 99%,
      Left: 98%, Right: 99%; Up and Down: no change. Keep pressing Left: it
      stops at 80%; Right: it stops at 100% (no jump from one end to the
      other).
- [ ] 0.9.22 Online, one player on New Game+ (say NG+2), the other on the
      original game: the NG+ player's name in blue in the chat (lines they
      say, whispers they send), over their head on the map (2D and 3D),
      and in Online players (on the TV and the GamePad). The other's name
      as before (gold tag, white in the chat). Player Profile: "Game mode:
      New Game+ 2" with "New Game+ 2" in blue; "Game mode: Original" for
      the other, plain. Their profile from View profile: the same.
- [ ] 0.9.22 Trade: on the Trade page, B: the trade's off for both ("You
      called it off..." for you, the other's Trade page closes). The same
      closing the menu (L3, or - and +) on the Trade page. Both ready,
      the swap going through: B does nothing, and it finishes.
- [ ] 0.9.22 Trade done: both get "It's a deal!" with "With: ...", "You
      gave: ...", "You got: ..." and OK. A closes it; B too. With the menu
      closed when it finishes: the window opens on its own.
- [ ] 0.9.21 Goods with two or more in the party: on Who?, as in the game
      itself: R does nothing, L opens their goods (as A does). In their
      goods, L or R: their page 2, and back.
- [ ] 0.9.21 Online (two players): the Online page shows "Online players
      2/16", no player lines and no Trade. In it, each line a dot and a
      small label, as on the GamePad: green "Online", yellow "Away" after
      15 minutes without a button (green again after one), and on the
      right "you, host", "in a battle" or "40 ms". "Ness" (gold: you) first, the
      other below; D-pad, stick and keyboard arrows move, A/Enter picks,
      B/Esc goes back. Yourself: Whisper (type a line: "(to yourself)
      ..." in your chat only; the other player sees nothing) and View
      profile, no Trade. The other: Whisper, View profile, Trade. Walk onto
      the other's screen: "Psst! You're close to ... You can trade now.
      How about it?" Stay there: nothing more. Leave for about 90 seconds
      and come back: nothing. Leave for over 2 minutes and come back: the
      note again.
- [ ] 0.9.21 Trade on a player's page: far apart (different screens):
      greyed, its help says to get on the same screen, A does nothing.
      On the screen together: A asks them. You: "Trade request", "Waiting
      for ... to answer...", the seconds counting down from 60, Cancel.
      They: "... would like to trade with you." Accept / Reject (and in
      their chat "Knock knock! ... would like to trade with you!"). Accept:
      both on the Trade page, "With: ..." (not a choice); "... said yes!
      Let's make a deal!". Reject: your window closes, "... said "No,
      thanks." Maybe next time!". Cancel or B: theirs closes, "... changed
      their mind. No trade this time!". No answer: off after a minute,
      "... didn't answer... napping, maybe?". A finished trade: "It's a
      deal! You gave ... to ... and got ... Fuzzy pickles!" (one side only:
      "You got $10 from ..." or "You gave ... to ...").
      The same from walking up and pressing A, a mouse click, and a
      GamePad tap on them.
- [ ] 0.9.21 The "Psst!" note: "Trade" lit and underlined; click it (TV,
      PC) or tap it (GamePad, Same as TV or the Chat screen): the request
      as above. A tap elsewhere on the chat window still opens the box.
- [ ] 0.9.21 Player Profile: "Device: Wii U" under the party (yours, and
      another player's from View profile; a PC player's "Windows").
- [ ] 0.9.21 Display: GamePad screen just above Show FPS; not in Camera.
      GamePad screen Online players: "Online players 2/16" at the top,
      you first; tap the other player: their page.
- [ ] 0.9.20 Sound: Played by: DSP: the first night, Pokey's theme
      in Ness's house has its deep bass, as with CPU (switch
      between the two in Enhanced Options to compare). Other tunes and
      sound effects play as before.
- [ ] 0.9.20 Host online: one "(to you) ... is hosting. Your IP address:
      ..." line, with the internet address, a few seconds in; it doesn't
      come again later. Type /showip: your address, to you only (the other
      player sees nothing). /showjoin: the join code (relay on), or that
      there's none. Joining: the one "You joined ..." line; /showjoin gives
      the code you joined with. /hello: "There's no /hello".
- [ ] 0.9.20 GamePad screen Players (online, two players): everyone
      listed with a green dot and "Online"; the host and "you" marked; one
      in a battle says so. Leave one player untouched for 15 minutes: their
      dot turns yellow, "Away", and the other's Online page says "away";
      press a button: green again. Tap the other player: Enhanced Options
      opens on their page (Whisper, View profile). Offline: a note to host
      or join. Enhanced Options open: the GamePad shows the TV.
- [ ] 0.9.20 GamePad screen Chat (online): the chat's lines above the
      keyboard, sharp; tap a letter: the box opens with that letter typed
      (on the TV too); send: back to waiting. The little arrows look back.
      No lines yet: "Nothing said yet." Offline: a note to host or join.
- [ ] 0.9.20 Wii U with a USB keyboard and mouse (or their receiver)
      plugged in before starting: the left stick button (GamePad or Pro
      Controller) opens Enhanced Options and it stays open; buttons, keys,
      clicks and taps all work in it, during the opening too. Esc opens and
      closes it. The game answers the controller as usual. If a key was
      reported held, the log says "keyboard: key N held since start-up".
- [ ] 0.9.19 Start-up with an update out: as the solidport splash comes
      up, press the left stick button: the splash ends and Enhanced
      Options opens straight away. Start again and wait: "Update ...
      available" shows once, after the splash, not before and after.
- [ ] 0.9.19 Sound > sound chip (DSP) on the Wii U: in Ness's house (and
      Onett), the bass line is as clear as with the CPU; switch between
      them and listen: about the same balance, nothing missing.
- [ ] 0.9.19 Chat with a keyboard: move onto Emoji, Enter (the emoji),
      Enter (one in the line), Enter again and again: the emoji open every
      time (never sent). On Space, type, Enter: a space (not sent); on
      Phrases: the phrases; on a letter or Send: sent. Type "hi :)": the smile as you type ")"; ":pizza:" a pizza at
      the second ":"; "XD" then a space: the laugh. "<30" stays. X, then R:
      the second page of emoji (L/R: 2 of 2); the line under them shows the
      name and what to type. In Online > Join by address: ":)" stays.
- [ ] 0.9.19 Trade page (online, two players): "Cash: $N" under
      Money, the money the player carries (not the bank); after a trade
      with money in it, the new amount.
- [ ] 0.9.19 New Game+: beat Giygas, let the credits run, put New Game+ in
      a slot, start it: Player Profile > Bosses beaten lists the finished
      playthrough's bosses (and any before it, tagged as they were) with
      the same counts; save with Dad, restart, load: still there; beat a
      boss: a new "(NG+n)" line for the new playthrough.
- [ ] 0.9.19 Player Profile on a save from before it (the level 21 save
      at the Chaos Theater): Bosses beaten shows Starman Junior, Frank,
      Frankystein Mark II, Titanic Ant, Cop, Captain Strong, Everdred,
      Mr. Carpainter and Mondo Mole, once each, in that order. Opening
      it again doesn't add more. Ness's Nightmare (late game) shows
      Ness's name.
      Online: host or join, and trade: the counts go up.
- [ ] 0.9.19 Online, two players: on the Online page pick the other
      player's line: their page has Whisper and View profile. View
      profile shows "Asking <name>..." then their profile (their party,
      play time, battles; Bosses beaten opens their boss pages); B goes
      back to their page, then the Online page. Your own line: View
      profile only, showing yours. Walk up to them and press A (or tap
      them): their page opens. The main menu's Player Profile shows
      yours again afterwards.
- [ ] 0.9.19 Chat "@": type @ (on the keyboard: after =): the other
      players are listed over the chat box; type a letter or two: only
      names starting so. Tab or Y puts the first in ("@Name "), again the
      next; Enter with the list up puts in the one picked (doesn't send);
      tap a name; Esc hides the list (Esc again closes the box). "@Name
      hello" sends a whisper. No list in a game's name, an address or a
      relay code.
- [ ] Save when closing on, in a battle that isn't won: Exit. Load: the
      party is back at the last call to Dad, the leader up with full HP
      and no PP, everyone else knocked out, half the money; the profile
      has one more game over. In a battle just won (the EXP text): Exit,
      load: the EXP is kept, nobody knocked out.
- [ ] Save when closing on: put goods on the second page (L/R in Goods),
      walk a bit, Exit (not saving with Dad). Load: page 2 has them, and
      nothing on page 1 came back twice.
- [ ] The Runaway Five's show with two or more in the party (after the
      first show, the man by the door: "one more show?", Yes, walk in):
      as the camera moves to the stage, everyone in the party slides off
      the screen together; nobody stays in the middle or floats onto the
      stage, and nobody floats back when the show ends.
- [ ] Chat box (and Game name, Join by address, Join by relay code): type
      a line, L a few times: the cursor moves back; A types a letter there
      (the rest moves along); B deletes the letter before the cursor; L at
      the start, B: nothing deleted, the box stays. R back to the end, R
      again: a space. A long line: the cursor stays in sight. + sends the
      whole line as shown.
- [ ] Online > Join a game > Join by address: the explanation reads "Type
      the host's address or name to join their game." (no example address,
      no port).
- [ ] PC: Display > Display mode: Full screen, then Window; F11 switches
      too; the choice is kept after a restart. Wii U: no Display mode line.
- [ ] Online, Onett at night (the meteorite): "Buzz Buzz now joins you.":
      the chat cheers Buzz Buzz; Picky joining gets his line too. Loading a
      save with Buzz Buzz along: no line.

## 0.9.17 checklist
- [ ] Fresh settings: Controls shows Y "(none)", Enhanced Options
      "L-stick", Online (preview) "Y", Switch camera "R-stick".
- [ ] Y in a game: Online (preview); Y again closes it. Left stick button:
      Enhanced Options; again closes it. - and + together: Enhanced Options.
- [ ] Right stick button while walking: "Camera: First person", then Third
      person, then Original; the setting is kept after a restart.
- [ ] Controls > Switch camera, press X: X switches the camera, and the
      game's X (Map) now has the right stick button (they swapped).
- [ ] Controls > Y (none), press the Online button: refused ("That one
      opens a menu: pick another"); Online keeps its button.
- [ ] A settings file from 0.9.16: Y opens Online, the game's Y has none.
- [ ] Display > Picture width 90%: the picture narrower, centred; Picture
      height 90%: shorter; both kept after a restart. Taps and clicks still
      land where they should; the chat window follows the picture.
- [ ] Online, in 16:9 widescreen: the chat window's first letter (the
      time) well inside the picture's left edge.
- [ ] Chat box: X shows the emoji (B or X: back); A puts one in the line,
      not sent; type on, + sends. The Emoji button (beside Phrases) does
      the same. Everyone's chat window shows the emoji in their colours.
- [ ] Join a game while it connects: Online shows "...: Connecting...",
      the host's address and/or Game join code, and Leave the game only;
      Leave stops joining. Once joined: Chat, the players, Chat window,
      Chat size and Trade announcements.
- [ ] Joined by relay code: Game Session and Online show "Game join code:
      ......" (no address). Joined on the network or by address: "Host's
      address: ..." (a typed name as typed), no code. Hosting: "Address:
      ..." and "Game join code: ......" on both pages; a long address fits.
- [ ] New Game+ slot started: no gear question; after naming, the party
      has its levels, gear and money ("with gear and money" in the log).
- [ ] Game name, Join by address, Join by relay code: Emoji greyed out, X
      does nothing; the chat box's own Say and To lines still have them.
- [ ] Quick battle text On, Instant text Off: in a battle the messages
      appear at once and move on after a moment; outside battles text is
      as the save's speed. (Slow: still waits for a button.)
- [ ] Keyboard Esc in Enhanced Options: Display > Esc: the first page;
      Esc again: closed. Advanced > About > Esc: Advanced. Controls,
      picking a button, Esc: called off, still in Controls. Trade > Back:
      Online.
- [ ] Online, a battle: the chat window stays (Shown), in the bottom-left
      corner as always. New lines: only briefly, as before.
- [ ] Enhanced Options: Gameplay (under Controls) has Instant text, Quick
      battle text and Save when closing; Display ends with Show FPS;
      Advanced has no Interface page. Settings from 0.9.16 keep their values.
- [ ] Enhanced Options: Display (no Graphics), Camera (experimental) at its
      top only while playing a save; B on Camera: back to Display.
- [ ] Online, a guardian (Mondo Mole, Titanic Ant...): the line as it
      begins and the beaten line (log: "online: a boss battle begins").
- [ ] Online, a boss battle (Frank, or a rematch): a line as it begins
      ("... squaring off against Frank!" or the like), and the beaten line
      when it's won; New Game+: "(NG+n)" in that round's colour. A
      wandering enemy: no line.
- [ ] Online, a Starman (or a Bionic Kraken): "Look out! ... ran into the
      Starman!" (not again within two minutes); beaten: "... beat the
      Starman! ..."; run away: no second line.
- [ ] Third or first person: the right stick turns and tilts the view and
      it stays there when let go (no swing back); diagonal pushes do both;
      walking goes the nearest of the eight ways to where the view points.
- [ ] Online, a battle: a SMAAAAASH!! by the party: a green line for
      everyone ("SMAAAAASH!! <name> ... <the enemy>"); an enemy's on the
      party: a red line. Nothing for the first moments after joining.
- [ ] Party of two or more, Ness's page 1 full, room on his page 2, room
      on Paula's page 1: open a present: Ness gets it ("Ness: ... to page
      2" note), not Paula. Ness's two pages full: Paula's page 1, then her
      page 2. Everyone's full: "no room", as before.
- [ ] Goods > Ness > L (page 2) > Give a good to Paula (room on her page 1):
      "Paula: ... to page 1", and it's on her page 1 at once. Paula's page
      1 full: it stays on her page 2. Ness gives one of his page 2 goods to
      himself, room on his page 1: it goes there (his list redrawn).
- [ ] Online, a party member knocked out or landing a SMAAAAASH!!: "Paula
      from Ness's party ..." (the hero himself: just "Ness").
- [ ] Offline, playing a save: Enhanced Options open, the world goes on
      (people walk, music plays), Ness stands still; closing it, he walks
      again. On the title screen the menu still pauses.

## 0.9.16 checklist
- [ ] Online > Host a game: Host Network Options (Relay, UPnP (less
      secure), Continue, Back); the cursor on Continue; A: Game name. The
      Online page has no Relay or UPnP lines, before or while hosting.
- [ ] Hosting with Relay On: "Friends anywhere can join you through the
      relay (code ......)". The log shows "relay: opening a room (try 1)".
      If a try fails, the log gives the reason and the next try comes after
      2, 4, 8, 15, 30 s, then each minute; the chat says it can't be reached
      only after the fifth try.
- [ ] Join a game > Join by relay code: type the code: joined through the
      relay. A wrong code: "no such room". Six letters typed in lower case
      work too.
- [ ] Chat box > Phrases: L and R turn the pages (GamePad and Pro
      Controller).
- [ ] Chat box open: ZL goes back through the chat, ZR comes back (held:
      on and on); the little arrows show when there is more. Closed: the
      newest lines again.
- [ ] Chat size Small, Medium, Large on the TV and the GamePad: all smaller
      than in 0.9.15, letters sharp, times before the names.
- [ ] Left stick button: Enhanced Options opens, and again closes it.
      Right stick button in a game: Online (preview) opens, and again
      closes it. - and + together still open Enhanced Options.
- [ ] Original view, online with a few chat lines: right stick up goes
      back through the chat window, down comes back. Third person: the
      right stick turns and tilts the camera only; with the chat box open
      it scrolls the chat and the camera stays still.
- [ ] Updates > Release notes: the right stick scrolls them (held: faster
      the further it's pushed).
- [ ] Stand next to another player, face them, press A: the Online page
      opens with them picked; the game's own menu doesn't open. Facing
      someone of the game (a shopkeeper): A works as usual.

## 0.9.15 checklist
- [ ] Advanced > Save when closing (Off at first). On: walk somewhere,
      Restart: "Your game is saved here first (slot n)"; load the slot:
      the same spot, the same party (no Buzz Buzz), the same money.
- [ ] A slot saved by Save when closing in 0.9.13 or 0.9.14: loads with the
      right party (the log: "had the story's flags 6 bytes early ... put
      right"); saved again, the log says nothing more about it.
- [ ] On the title screen or its demo, Restart: "Back to the title
      screen."; nothing saved (the log has no "saved here").
- [ ] Online, GamePad screen Same as TV: tap another player: the Online
      page opens with them picked. A USB mouse: the same with a click.
- [ ] GamePad screen Town map: a tap on the map picks nobody and opens
      nothing.

## 0.9.14 checklist
- [ ] Host (Relay on): "Friends anywhere can join you through the relay
      (code ......)"; Game Session shows the code. Another console joins by
      typing the code in Join by address: in, walking, chatting both ways.
- [ ] From the internet list (host's UPnP off): the player goes through the
      relay at once; host leaves: the player is told.
- [ ] Relay off while hosting: "Your relay room is closed"; on again: a new code.
- [ ] UPnP (less secure) is Off on a fresh settings file and after updating.
- [ ] Teleport (alpha, beta): "Whoosh! ... teleported to ...!" for everyone;
      a crash: the smoke line.
- [ ] A story boss beaten online: the boss line; in New Game+ with "(NG+n)"
      in that round's colour.
- [ ] Joining: "... joined from Wii U! ..." on every screen.
- [ ] Walk up to another player: "Psst! ... You can trade now" (once).
- [ ] Chat size Small, Medium, Large: the window and letters grow; a tap or
      click on it opens the chat box.
- [ ] Chat phrases: L/R turn the four pages; Down from the last row goes on.
- [ ] A USB mouse on the Wii U: pointer shown only while plugged in; hover,
      click, right-click, wheel in Enhanced Options. PC: the same with the
      computer's mouse.
- [ ] Advanced: no Save when closing; Exit says progress since the last
      save is lost; nothing saved on closing.
- [ ] New Game+ start: no Teleport for Ness.

## 0.9.13 checklist
- [ ] Host with a UPnP router: the chat says "Your router opened the door";
      the router's UPnP list shows UDP 52525 to the console, "EarthBound
      Enhanced"; a friend outside joins with nothing set up. Leave the game:
      the entry is gone.
- [ ] UPnP off on the router (or Online > Open router port Off): "didn't open
      the door by itself" (or nothing, when off); network games still work.
- [ ] Port 52525 already forwarded by hand to the console: hosting says the
      door is open and leaves the rule alone when you stop.
- [ ] Online, get a key item (a shop's For Sale sign, or one from the
      story): everyone sees a line for it once. Loading a save says nothing.
- [ ] Close the app while hosting, open it again within the hour and host:
      the door opens again (the log: "opened port", not "already comes").
- [ ] Online page while in a game: Leave the game is second last, above
      Back; not shown when not in a game. Open router port sits just under
      Host a game, On on a fresh settings file.
- [ ] While hosting with the door open, Open router port Off: "door is shut
      again", the router's entry is gone (the log: "closed port 52525
      again"). On again: "opened the door".

## 0.9.12 checklist
- [ ] Online (hosting is enough), a save with a Your Sanctuary guardian
      beaten (the Titanic Ant at Giant Step's end): a figure with "Rematch!"
      over it stands where the boss stood. Offline: nothing there.
- [ ] Talk to it (A, or Talk to): "<boss> is back, and it wants a
      rematch!", Yes/No. No (or B): "You decided to come back later.",
      nothing else happens; talk again: asked again.
- [ ] Yes: the boss's own battle, its HP about twice the usual (PSI
      Magnet/Check, or how long it lasts); the EXP and money at the end
      twice the usual. After it: "You beat <boss> again!", the figure is
      gone. No story scene, no flag changes (the sanctuary still works).
- [ ] Save (phone), quit, load: still gone. Don't save, Restart: it's
      back.
- [ ] Lose the rematch: the usual game over; continue: the boss still
      there.
- [ ] Beat a boss of the story while playing this version: online, it's
      back 24 hours later (log: "rematch: boss N beaten").
- [ ] Third person view: the figure stands there too.
- [ ] Its "Rematch!" tag hides while a text window is open.
- [ ] Join a game (from the list, or by address): once "You joined the
      game." shows, the menu is gone and you're in the game.
- [ ] Keyboard chat (PC, or a USB keyboard on Wii U): Enter on an empty
      line: the box stays; arrows onto Phrases, Enter: the phrases, Enter
      again sends the one picked; arrows onto Space then type "hi", Enter:
      sent; Esc closes the box (from the phrases too).

## 0.9.11 checklist
- [ ] Trade (two consoles, or two players): standing apart, Trade lists
      nobody ("Nobody's close"); on the screen together, the other player is
      listed. Pick them: they get "<name> wants to trade!". Each puts up
      goods/money and sees the other's ("<name> gives: ..."). One says ready:
      the other sees "<name> is ready!". Change something: both readies go.
      Both ready: the goods and money change hands on both sides, once,
      and the chat cheers the trade for everyone. Call it off: nothing
      changes. Walk apart while ready: not ready any more.
- [ ] Trade announcements off on either side: the trade happens, no cheer.
- [ ] A knockout in a battle while online: everyone sees "Bonk! <name> got
      knocked out by <enemy>..." (with the PSI move when it was one). The
      whole party down: one game over line naming the enemy.
- [ ] USB keyboard in the Wii U (log: "keyboard: 1 plugged in"): Enter opens
      the chat, letters type, Backspace deletes, Enter sends, Esc closes;
      Tab opens the Online page, Tab again closes the menu.
- [ ] GamePad touch: tap options in Enhanced Options (a value: tap it, then
      its arrows; tap outside the menu: back); tap letters and Send on the
      chat keyboard (also in the 3D views).

## 0.9.10 checklist
- [ ] Happy Happy Village, the hall full of blue cultists, third person and
      first person: each cultist stands as a flat figure where it kneels,
      rows of them one behind another (no towers, no blocks); the floor
      shows between and under them; walking up to them, Ness still can't
      pass, and the camera isn't stopped by them.
- [ ] Same hall, third person, starting from the spot inside the crowd
      (walk about near its front row): no black patches on the floor near
      the camera.
- [ ] Same hall with the original view: unchanged.
- [ ] Online, hosting: someone joins the party (a Teddy bear or Super plush
      bear bought at a department store does): the chat cheers with a line
      for them, naming Ness. Loading a save with a full party says nothing.
- [ ] The Online page while hosting shows the internet address again
      (nothing about it changing).
- [ ] Elsewhere in 3D (a town, a cliff, a building inside): walls, trees
      and rivers look as before.

## 0.9.9 checklist
- [ ] Join a game while someone hosts on another version (on the internet):
      their game shows "Name (internet, needs 0.9.x)"; picking it: "The host is
      running version 0.9.x." Your own version's games are listed first.
- [ ] Join by address: the keyboard opens with "Address:" (the last address
      already typed in); send an address with nobody there: the Online page
      opens, "Connecting...", then "Disconnected. Host or join a game to
      start" for an internet address, "No answer from ..." for one at home.
- [ ] Join by address with a name (like a dynamic DNS name): the log says
      "online: <name> is <address>"; a name that doesn't exist: "Couldn't
      find <name>." on the Online page. "host:port" uses that port;
      "host:abc": "After the colon goes a port (1 to 65535)."
- [ ] Join by address to a host on your network (its first address): you
      join as with the list.
- [ ] PC: host, and the game is listed on the internet ("online: listed on
      the internet" in the log); Join a game on PC shows internet games.

## 0.9.8 checklist
- [ ] The log at the start says "build: fades: palette fades stay within the
      palettes".
- [ ] A new game: Mum's "It's late, scoot off to bed now", Yes: the picture
      goes slowly to black (the house last), then "Later that night...";
      no junk tiles at any point.
- [ ] Online (host a game): open the game's menu (A) and move the cursor
      with the D-pad: only the cursor moves, your character stays put.
- [ ] Online, Happy Happy Village, the hall full of blue cultists: talk to
      one ("Oh, you'd like to be one of us?"): the talk goes on past "...go
      meet the great Mr. Carpainter as soon as possible." and you can walk
      again.

## 0.9.7 checklist
- [ ] A shop's Sell (Twoson department store): R turns the list to page 2
      ("Goods page 2"), L back; sell a good from page 2: the right good and
      price, "... now on page 1" (or "... went to page 2"); B on page 2: no
      sale, page 1 again.
- [ ] Escargo Express: storing a good from page 2 the same way.
- [ ] Fourside department store, returns counter: R shows page 2 in the
      list; a good from page 2 is returned (the right money); after the
      talk, what went to page 2 to make room comes back to page 1.
- [ ] Page 2 with nothing on it in a shop: "Nothing on page 2", page 1 stays.
- [ ] Goods on page 2 and a free slot on page 1 (use or sell something):
      once no window is open, "... back on page 1"; nothing lost (count).
- [ ] (Before 0.9.16: the left stick button.) Right stick button in a game: Enhanced Options at Online (preview);
      on the title or file screen: nothing. Camera and Online don't show in
      Enhanced Options on the title or file screen.
- [ ] Rumble on: a short shake on switching it on; SMAAAAASH!! shakes the
      GamePad, a Pro Controller and a Wii Remote (+ Classic Controller).
      The log says "their motors were ... now on".
- [ ] Online: open the game's menu (A): people and enemies on the map keep
      walking; Talk to someone: the world waits while they talk.
- [ ] Online, two players: one starts a battle; the other still sees them
      standing where it began, tag "Name (battle!)"; after it, they walk
      on from there (no flicker at the start or end).
- [ ] Online chat: a party member knocked out (a whisper to you only), a
      game over (to everyone), level 10/20..., Big League Bat found (not
      when bought).
- [ ] GPU 3D view: GamePad on the town map: the perf line's 2D picture is
      much faster; GamePad "Same as TV" or "Original 2D": its 2D picture
      still has the whole map; a battle's swirl still shows the map; the
      Enhanced Options background has the map.
- [ ] The purple river on the way to Peaceful Rest Valley lies flat in 3D,
      also after a battle there (log: "3d: water tiles", "3d: solid tiles
      seen most"); towns' blue roofs still stand.
- [ ] Enhanced Options: Online (preview) second, under Back to the game.
- [ ] Updates > View release notes: every version with a heading; the
      D-pad scrolls, L/R jump a version, B back to Updates; "Updates /
      View release notes" (no stray quote marks).

## Testing in the Cemu emulator (development)
Cemu 2.6 in portable mode (a `portable` folder beside Cemu.exe): the app
from the Wii U ZIP, `modules/engine.elf`, the ROM and saves go in
`portable/sdcard/wiiu/apps/earthbound-enhanced/`; File > Load the .wuhb.
Branches named `cemu-test*` publish their Wii U build as a draft release
("test-build") to try before a release. The game's log also appears in
Cemu's `log.txt` (Debug > Logging: OSConsole). Cemu runs the game slower
than the console (about 20-30 fps), and its picture sometimes lags a
frame behind, so judge sprites over several frames.
- (development) `test_items` checks the bag (showing, taking out, making
  room, old files) with every good counted; `test_goods` (with `EB_ROM`)
  saving, copying and erasing. Development builds log "dev: goods census"
  lines, the count of every good, at each step. Replays carry the turns and
  run the same hooks.

## Online checklist (0.9.0)
Two Wii Us (or a Wii U and a PC), both on 0.9.0, each with a save loaded.
- [ ] Host a game: the name box offers "<hero>'s game"; send it or change it.
      The Online page shows the name, then your network address and, a few
      seconds later on Wii U, your internet address.
- [ ] Join a game on the other: the game appears (network games first, then
      "(internet)" ones); the cursor moves onto it; join.
- [ ] Internet: with UDP 52525 forwarded to the host, a friend elsewhere sees
      the game in their Join list and can join.
- [ ] The chat window at the bottom left shows who joined and the chat;
      more lines while typing; in a battle it goes after a few seconds.
- [ ] On the Online page pick the other player: "To <name>:" box; the line
      arrives pink on their side only.
- [ ] Online > Trade: pick goods (and/or money), Send the offer. The other
      sees "<name> offers: ..." on their Trade page and in the chat window;
      Accept (try giving something back too). Both Goods screens and both
      wallets change once; nothing changes on Say no.
- [ ] Key items and equipped goods are not in the Give list.
- [ ] Find a rare item (or get one from a present): everyone sees a gold
      line about it. Buying from a shop or moving goods to Escargo Express
      says nothing.

### Drawing only some frames (development)
In jittest, `EB_SKIPRENDER=n` draws the picture only one frame in n (as the
PC and Wii U game do behind Enhanced Options while online). The game must
end in the same state: the 60,000-frame regression gives identical RAM with
`EB_SKIPRENDER=2` (checked for 0.9.2).

### Online 0.9.0 (PC, development)
`test_lobby` checks the game list's request and reply text; the lobby
workflow sends a real one to the live list and reads it back with the same
code. `test_items` checks goods and money in a made-up party (and, with
`EB_ROM`, which items are key, tradeable or rare). Headless PC games:
`EB_TEXT="frame=text|..."` types into the chat box and `T`/`E` in
`EB_KEYS` open and send it; building with `EB_CFLAGS=-DEB_ONLINE_TEST` adds
`EB_TEST_GIVE="frame:item"`, which puts an item in the party (a find).

## Online checklist (0.8.0)
Two Wii Us, or a Wii U and a PC, on the same network, both on 0.8.0, each
with a save loaded (out on the map).
- [ ] On one: Enhanced Options > Online (preview) > Host a game. The page says
      "Hosting at <address>".
- [ ] On the other: Online > Join a game. The host's game appears within a
      couple of seconds; pick it. Both logs say who joined.
- [ ] Walk to the same area: each sees the other walking, facing the right
      way, with the name tag; behind roofs and tree tops as your own party is.
- [ ] Same in Camera > Third person and First person.
- [ ] Chat: Online > Chat, type with the D-pad and A, + to send; try Phrases.
- [ ] Leave the game on one side, then close the app on the other: the
      remaining player is told each time.
- [ ] `logs/latest.log` lines starting with `online:` show what happened.

### Online (PC, development)
`test_netplay` runs sessions over localhost. In jittest,
`EB_REMOTE=from,dx,dy,sprite,dir,step,prio` puts another player near the
party leader from a frame on (-1: the leader's own; sprite -2 goes through
every sprite group): placed on the leader with the leader's own sprite, the
picture must not change at all (checked at standstill frames for 0.8.0), in
2D; the 3D views show it as a character. Two headless PC games
(tools/headless) can host and join each other on one computer.

### Levels past 99 and New Game+ (PC, development)
`EB_MAXLEVEL=255` gives the level limit New Game+ has (a replay's slot
setting sets it too: `rando m,seed,g,s,d,cycle` with a cycle above 0).
`EB_SETCHAR=frame,char,level,exp,stats,maxhp,maxpp` sets a party member
(1 Ness .. 4 Poo) at that frame, so the next battle levels them up from
there; `EB_WRAMOUT=file` writes work RAM and save RAM at the end, to compare
runs byte for byte. Checks made for 0.7.4: with the limit at 99 a replay ends
with the same RAM as before the change (first playthroughs are the
original); level 199 to 202 and 254 to 255 in one battle, stats stopping at
255 and HP / PP at 999 with the messages showing what was really added; the
status window at 255; a battle at NG+100 (x32). The PowerPC code (build
jittest with -DJIT_PPC and native/test/ppcsim.c, as check_machine_code.sh
does) must end with the same RAM as the x86-64 run.
A session recorded with 0.7.5 or 0.7.6 (which doubled New Game+'s
experience) drifts in a replay after its first New Game+ battle.
