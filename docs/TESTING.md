# Testing on Wii U

## One-time setup
1. Wii U running **Aroma** (https://wiiu.hacks.guide).
2. From the latest GitHub Actions run, download `earthbound-wiiu-wuhb` and
   `ebpatch-windows`, and unzip both into the same folder.

## Each build
1. Put the Wii U's SD card in your PC.
2. Run `ebpatch.exe`, drag in your ROM, press Enter, type the SD drive (e.g. `F:\`).
   Or from a terminal: `ebpatch.exe "path\to\EarthBound (USA).sfc" F:\`
3. Put the SD card back and launch **EarthBound** from the Wii U Menu.

## Sending results
- Log file: `SD:/wiiu/earthbound/logs/latest.log` (the run before is
  `previous.log`). Copy it somewhere on your PC to send.
- Live log over Wi-Fi: on your PC run `nc -ul 4405` (or devkitPro's
  `udplogserver`) while the app runs.
- For crashes: a photo of the screen plus the log.

## M0 checklist
- [ ] App appears on the Wii U Menu and launches
- [ ] ROM line says `OK - EarthBound (USA) verified`
- [ ] GamePad buttons, both sticks and touch update live
- [ ] Each wireless controller you own shows the right type and buttons:
      Wii Remote, + Nunchuk, + Classic Controller, Pro Controller
- [ ] (If you use HID-to-VPAD) USB/Bluetooth pads show up
- [ ] HOME exits cleanly back to the Wii U Menu
- [ ] `latest.log` exists and lists your button presses
