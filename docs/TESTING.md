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
