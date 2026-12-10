# Hand-over test (development only)

Checks on a real Wii U that the automatic launcher update can work without
any plugin: our app opens a small helper from its `update/` folder, the helper
replaces our `.wuhb` (possible because we are closed then) and opens us again.

Unzip `EB-handover-test.zip` onto the SD card, open "EB hand-over test" from
the Wii U Menu and wait: it closes, the helper runs, then it comes back and
shows the results (also in `wiiu/apps/eb-handover-test/handover-test.log`).

Kept for reference: this was the check for milestone M2C. The updater that
shipped (0.4.22) turned out not to need the helper at all: unmounting the
running bundle lets the game replace its own `.wuhb`, and new launchers are
put in place when the game closes.
