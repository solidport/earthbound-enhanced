#!/usr/bin/env python3
"""Packs the release: one ZIP per platform plus a small version file per
platform that the in-game updater reads. Run by .github/workflows/release.yml.

  make_release.py <version> <repo> <inputs dir> <out dir>

inputs/: earthbound-enhanced.wuhb engine.elf eb_abi.txt launcher_version.txt
         min_launcher.txt cacert.pem ebpatch-x64.exe ebpatch-x86.exe
         ebpatch-arm64.exe ebpatch-linux, ebtranslate-<same> codemap.bin CHANGELOG.md
ZIPs are stored (not compressed) so the Wii U can unpack them without a
decompressor. No game code or ROM data is ever packed."""
import hashlib, json, os, re, sys, zipfile

version, repo, src, out = sys.argv[1:5]
tag = "v" + version
base = f"https://github.com/{repo}/releases/download/{tag}/"
os.makedirs(out, exist_ok=True)

def rd(name):
    return open(os.path.join(src, name), "rb").read()

def sha1(b):
    return hashlib.sha1(b).hexdigest()

log = open(os.path.join(src, "CHANGELOG.md"), encoding="utf-8").read()
m = re.search(r"^## \[?" + re.escape(version) + r"\]?.*?$(.*?)(?=^## |\Z)", log, re.M | re.S)
notes = m.group(1).strip() if m else ""

README = """EarthBound Enhanced {v} - {plat}

This package contains no game code or ROM data. You need your own
EarthBound (USA) ROM. See https://github.com/{repo} for instructions.
{extra}"""

def pack(plat, files, extra="", more=None):
    name = f"EarthBound-Enhanced-{version}-{plat}.zip"
    path = os.path.join(out, name)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:
        for arc, data in files:
            zi = zipfile.ZipInfo(arc, date_time=(2026, 1, 1, 0, 0, 0))
            base_name = arc.rsplit("/", 1)[-1]
            exe = "." not in base_name or base_name.endswith(".exe")
            zi.external_attr = (0o100755 if exe else 0o100644) << 16    # Linux programs stay runnable
            zi.create_system = 3
            z.writestr(zi, data)
        z.writestr(zipfile.ZipInfo("README.txt", date_time=(2026, 1, 1, 0, 0, 0)),
                   README.format(v=version, plat=plat, repo=repo, extra=extra))
    data = open(path, "rb").read()
    manifest = {"platform": plat, "version": version, "tag": tag,
                "zip": {"url": base + name, "size": len(data), "sha1": sha1(data)}}
    manifest.update(more or {})
    manifest["notes"] = notes[:2000]
    with open(os.path.join(out, f"EarthBound-Enhanced-{plat}.json"), "w") as f:
        json.dump(manifest, f, indent=2)
    print(f"{name}: {len(data)} bytes")

# Wii U: unzip onto the root of the SD card
app = "wiiu/apps/earthbound-enhanced/"
engine = rd("engine.elf")
pack("WiiU",
     [(app + "earthbound-enhanced.wuhb", rd("earthbound-enhanced.wuhb")),
      (app + "modules/engine.elf", engine),
      (app + "cacert.pem", rd("cacert.pem")),
      (app + "rom/PUT-YOUR-ROM-HERE.txt", b"Copy your EarthBound (USA) ROM into this folder as earthbound.sfc\n")],
     extra="1. Unzip onto the root of your SD card.\n"
           "2. Copy your EarthBound (USA) ROM to wiiu/apps/earthbound-enhanced/rom/earthbound.sfc\n"
           "3. Open EarthBound Enhanced from the Wii U Menu. The first start shows\n"
           "   \"Preparing EarthBound...\" for about two seconds while the game makes its\n"
           "   code from your ROM.\n"
           "Updating with this ZIP replaces the app and the engine; saves and settings are kept.\n",
     more={"engine_path": app + "modules/engine.elf", "engine_sha1": sha1(engine),
           "abi": rd("eb_abi.txt").decode().strip(),
           "min_launcher": int(rd("min_launcher.txt").decode().strip()),
           "launcher_version": int(rd("launcher_version.txt").decode().strip())})

# PC: the game itself where the self-building engine has a back end
# (x86-64 now), plus the tools on every PC. Each ZIP has a rom/ folder.
ROM_NOTE = ("rom/PUT-YOUR-ROM-HERE.txt", b"Copy your EarthBound (USA) ROM into this folder (any name ending in .sfc)\n")
for plat, sfx, ext, game in [("Windows-x64", "x64", ".exe", True), ("Windows-x86", "x86", ".exe", False),
                             ("Windows-ARM64", "arm64", ".exe", False), ("Linux-x64", "linux", "", True)]:
    files = [("ebpatch" + ext, rd("ebpatch-%s%s" % (sfx, ext))),
             ("ebtranslate" + ext, rd("ebtranslate-%s%s" % (sfx, ext))),
             ("codemap.bin", rd("codemap.bin")), ROM_NOTE]
    if game:
        files.insert(0, ("EarthBound Enhanced" + ext if ext else "earthbound-enhanced",
                         rd("earthbound-enhanced-%s%s" % (sfx, ext))))
        if ext == ".exe":
            files.insert(1, ("SDL2.dll", rd("SDL2.dll")))
        extra = ("1. Unzip this ZIP into a folder.\n"
                 "2. Copy your EarthBound (USA) ROM into the rom folder (any name ending in .sfc).\n"
                 "3. Start EarthBound Enhanced%s. It makes the game code from your ROM by\n"
                 "   itself (about a tenth of a second) and starts. Saves, settings and logs\n"
                 "   are kept in this folder.\n"
                 "%s"
                 "Also included: ebpatch (checks your ROM and copies it to a Wii U SD card) and\n"
                 "ebtranslate (developers: the game code as C, from the ROM in rom/).\n"
                 % (ext and " (EarthBound Enhanced.exe)" or " (./earthbound-enhanced)",
                    "" if ext else "   Needs SDL2: on Debian/Ubuntu: sudo apt install libsdl2-2.0-0\n"))
    else:
        extra = ("The game itself is not available for this PC yet (it needs its own code\n"
                 "builder; Windows x64 and Linux x64 have it). Included tools:\n"
                 "1. Copy your EarthBound (USA) ROM into the rom folder (any name ending in .sfc).\n"
                 "2. Run ebpatch: it checks your ROM and copies it to your Wii U SD card.\n"
                 "   ebtranslate (developers): makes the game code from the ROM in rom/ into game-code/.\n")
    pack(plat, files, extra=extra)

with open(os.path.join(out, "notes.md"), "w", encoding="utf-8") as f:
    f.write((notes or "See CHANGELOG.md.") +
            "\n\n---\n**Downloads**: one ZIP per platform. Wii U: unzip onto the root of the SD card.\n\n"
            "No game code or ROM data is included. You need your own EarthBound (USA) ROM: "
            "put it in the ZIP's `rom` folder. On the Wii U the game makes its code from it.\n")
