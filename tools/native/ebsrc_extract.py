#!/usr/bin/env python3
"""Prepare an ebsrc (EarthBound disassembly) build tree from the user's ROM.

Replaces the external `ebbinex` tool for our pipeline: every binary blob the
disassembly includes is copied byte-for-byte from the user's own ROM, and text
blocks are emitted as raw .BYTE data with their symbolic labels. Nothing here
contains game data; it only knows where ebsrc expects each file.

Usage: ebsrc_extract.py <ebsrc-dir> <rom.sfc> <build-dir>
"""
import os, sys, yaml

def main():
    ebsrc, rom_path, build = sys.argv[1:4]
    rom = open(rom_path, "rb").read()
    if len(rom) % 1024 == 512:
        rom = rom[512:]
    doc = yaml.safe_load(open(os.path.join(ebsrc, "earthbound.yml"), encoding="utf-8"))
    rename = doc.get("renameLabels", {}) or {}
    flyover_labels = doc.get("flyoverLabels", {}) or {}
    data_root = os.path.join(build, "data")
    counts = {}

    for e in doc["dumpEntries"]:
        ext = e["extension"]
        sub, name, off, size = e["subdir"], str(e["name"]), int(e["offset"]), int(e["size"])
        out_dir = os.path.join(data_root, sub)
        os.makedirs(out_dir, exist_ok=True)
        blob = rom[off:off + size]
        counts[ext] = counts.get(ext, 0) + 1

        if ext in ("ebtxt", "flyover"):
            labels = rename.get(name, {}) if ext == "ebtxt" else {
                (k & 0x3FFFFF) - off: v for k, v in flyover_labels.items()
                if off <= (k & 0x3FFFFF) < off + size}   # keys are SNES HiROM addresses
            sym_name = name + ".symbols.asm"
            with open(os.path.join(out_dir, sym_name), "w") as s:
                for rel in sorted(labels):
                    s.write(".GLOBAL %s: far\n" % labels[rel])
            with open(os.path.join(out_dir, name + "." + ext), "w") as f:
                f.write('.INCLUDE "%s"\n' % sym_name)
                pos = 0
                cuts = sorted(r for r in labels if 0 <= r < size) + [size]
                if 0 not in labels:
                    cuts = [0] + cuts
                for i, rel in enumerate(cuts[:-1]):
                    if rel in labels:
                        f.write("%s:\n" % labels[rel])
                    chunk = blob[rel:cuts[i + 1]]
                    for j in range(0, len(chunk), 32):
                        f.write("\t.BYTE " + ",".join("$%02X" % b for b in chunk[j:j + 32]) + "\n")
            continue

        fname = name + "." + ext + (".lzhal" if e["compressed"] else "")
        with open(os.path.join(out_dir, fname), "wb") as f:
            f.write(blob)

    # SPC700 sound driver binary: subpack 2 of audio pack 1, loaded at $0500
    p = 0x260000
    for _ in range(2):
        n = rom[p] | rom[p + 1] << 8
        p += 4 + n
    n = rom[p] | rom[p + 1] << 8
    dest = rom[p + 2] | rom[p + 3] << 8
    assert dest == 0x0500, hex(dest)
    driver = rom[p + 4:p + 4 + n - 0x16AE]
    with open(os.path.join(build, "main.spc700.bin"), "wb") as f:
        f.write(bytes(0x500) + driver)

    print("extracted:", ", ".join("%d %s" % (v, k) for k, v in sorted(counts.items())),
          "| spc driver %d bytes" % len(driver))

if __name__ == "__main__":
    main()
