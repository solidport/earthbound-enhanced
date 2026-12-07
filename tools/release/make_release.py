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
            z.writestr(zipfile.ZipInfo(arc, date_time=(2026, 1, 1, 0, 0, 0)), data)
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

# PC: the patcher for now (the PC game follows in a later milestone)
for plat, sfx, ext in [("Windows-x64", "x64", ".exe"), ("Windows-x86", "x86", ".exe"),
                       ("Windows-ARM64", "arm64", ".exe"), ("Linux-x64", "linux", "")]:
    pack(plat, [("ebpatch" + ext, rd("ebpatch-%s%s" % (sfx, ext))),
                ("ebtranslate" + ext, rd("ebtranslate-%s%s" % (sfx, ext))),
                ("codemap.bin", rd("codemap.bin")),
                ("rom/PUT-YOUR-ROM-HERE.txt", b"Copy your EarthBound (USA) ROM into this folder (any name ending in .sfc)\n")],
         extra="1. Unzip this ZIP into a folder.\n"
               "2. Copy your EarthBound (USA) ROM into the rom folder (any name ending in .sfc).\n"
               "3. Run ebpatch: it checks your ROM and copies it to your Wii U SD card\n"
               "   (it finds the ROM in the rom folder by itself).\n"
               "   ebtranslate (developers): makes the game code from the ROM in rom/ into game-code/.\n"
               "The PC version of the game follows in a later release (milestone M7).\n")

with open(os.path.join(out, "notes.md"), "w", encoding="utf-8") as f:
    f.write((notes or "See CHANGELOG.md.") +
            "\n\n---\n**Downloads**: one ZIP per platform. Wii U: unzip onto the root of the SD card.\n\n"
            "No game code or ROM data is included. You need your own EarthBound (USA) ROM: "
            "put it in the ZIP's `rom` folder. On the Wii U the game makes its code from it.\n")
