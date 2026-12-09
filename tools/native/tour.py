#!/usr/bin/env python3
"""A tour of the whole game for testing: the party is put at each of the
game's door and warp destinations in turn (read from your ROM's table), the
save is loaded there and the party walks a square, in the mode you choose
(Original, 3D on the CPU, 3D as the GPU draws it, sound on the DSP model).
Each stop: did the game keep running (no error, no hang), and a few pictures.

  tour.py ROM SAVE EVENTS OUT [--modes orig,cpu3d,gpu3d,dsp] [--every N]
                              [--only 1,5,9] [--exe jittest] [--frames N]

SAVE is a save file whose slot 1 the EVENTS (a replay events file, see
replay.py) load from the file menu; the party is moved in slot 1. Pictures go
to OUT/<mode>/<stop>_<frame>.ppm, and a summary to OUT/summary.txt.
"""
import argparse, os, struct, subprocess, sys, tempfile, time

R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TABLE = 0xD5EBAB            # TELEPORT_DESTINATION_TABLE (US), 8 bytes an entry
COUNT = 234

MODES = {
    'orig':  {},
    'cpu3d': {'EB_V3': '2'},
    'gpu3d': {'EB_V3': '2', 'EB_V3HW': '1'},
    'fp3d':  {'EB_V3': '3', 'EB_V3HW': '1'},
    'dsp':   {'EB_SNDHW': '1', 'EB_V3': '2', 'EB_V3HW': '1'},
}

def rom_offset(rom, addr):
    hdr = 512 if len(rom) % 1024 == 512 else 0
    return hdr + (addr & 0x3FFFFF)

def destinations(rom):
    o = rom_offset(rom, TABLE)
    out = []
    for i in range(COUNT):
        x, y, d, style, _ = struct.unpack_from('<HHBBH', rom, o + i * 8)
        out.append((i, x, y))
    return out

def move_slot1(save, x, y):
    """the leader of slot 1 (both copies) to pixel (x, y), checksums fixed"""
    d = bytearray(save)
    for blk in (0, 1):
        b = blk * 0x500
        gs = b + 32
        struct.pack_into('<HHHH', d, gs + 128, 0, x, 0, y)
        body = d[b + 32:b + 0x500]
        add = sum(body) & 0xFFFF
        xo = 0
        for i in range(0, len(body), 2): xo ^= body[i] | body[i + 1] << 8
        struct.pack_into('<HH', d, b + 28, add, xo)
    return bytes(d)

def main():
    a = argparse.ArgumentParser()
    a.add_argument('rom'); a.add_argument('save'); a.add_argument('events'); a.add_argument('out')
    a.add_argument('--modes', default='orig,gpu3d')
    a.add_argument('--every', type=int, default=1, help='every Nth destination')
    a.add_argument('--only', default='')
    a.add_argument('--exe', default=os.environ.get('EB_JITTEST', ''))
    a.add_argument('--load', type=int, default=1320, help='frame the slot is loaded by (the events)')
    a.add_argument('--page', default='2')
    o = a.parse_args()
    rom = open(o.rom, 'rb').read()
    save = open(o.save, 'rb').read()
    base_events = [l for l in open(o.events) if int(l.split()[0]) <= o.load]
    if not o.exe: sys.exit('--exe: a jittest built with replay.py build() or tools/native (EB_JITTEST)')
    dests = destinations(rom)
    if o.only: dests = [dests[int(i)] for i in o.only.split(',')]
    else: dests = [d for d in dests if d[0] % o.every == 0 and d[0] > 0]
    os.makedirs(o.out, exist_ok=True)
    # walk: right, down, left, up (60 frames each), then talk/check (A)
    L = o.load + 150
    walk = [(L, 0x0100), (L + 60, 0x0400), (L + 120, 0x0200), (L + 180, 0x0800), (L + 240, 0x0000),
            (L + 260, 0x0080), (L + 266, 0x0000), (L + 300, 0x0080), (L + 306, 0x0000)]
    end = L + 400
    shots = [L - 10, L + 90, L + 210, L + 390]
    summary = []
    with tempfile.TemporaryDirectory() as tmp:
        for mode in o.modes.split(','):
            env0 = dict(os.environ, EB_QUIET='1', EB_REPLAY_PAGE=o.page, **MODES[mode])
            md = os.path.join(o.out, mode); os.makedirs(md, exist_ok=True)
            for i, x, y in dests:
                sv = os.path.join(tmp, 'save.srm')
                open(sv, 'wb').write(move_slot1(save, x * 8, y * 8))
                ev = os.path.join(tmp, 'events.txt')
                with open(ev, 'w') as f:
                    f.writelines(base_events)
                    for fr, pad in walk: f.write(f'{fr} {pad:04X} -1\n')
                dd = os.path.join(tmp, 'dump'); os.makedirs(dd, exist_ok=True)
                for fn in os.listdir(dd): os.remove(os.path.join(dd, fn))
                env = dict(env0, EB_REPLAY=ev, EB_DUMP_DIR=dd, EB_DUMP_FROM=str(shots[0]),
                           EB_DUMP_EVERY='1', EB_DUMP_ONLY=','.join(map(str, shots)))
                t0 = time.time()
                try:
                    r = subprocess.run([o.exe, o.rom, sv, str(end), '-', R + '/data/codemap.bin'], env=env,
                                       capture_output=True, text=True, timeout=300)
                    err = r.stderr
                    ok = r.returncode == 0 and 'stopped normally' in err
                    why = '' if ok else (err.strip().splitlines() or ['exit %d' % r.returncode])[-1]
                    asan = 'ERROR: AddressSanitizer' in err or ('runtime error' in err and 'left shift' not in err.split('runtime error')[1][:80])
                    if asan: ok = False; why = 'sanitizer: ' + [l for l in err.splitlines() if 'ERROR' in l or 'runtime error' in l][0]
                except subprocess.TimeoutExpired:
                    ok, why = False, 'hang (over 300 s)'
                for fn in os.listdir(dd):
                    os.replace(os.path.join(dd, fn), os.path.join(md, '%03d_%s' % (i, fn)))
                line = '%s stop %3d at %4d,%4d: %s %s (%.1f s)' % (mode, i, x * 8, y * 8, 'ok' if ok else 'FAILED', why, time.time() - t0)
                print(line, flush=True)
                summary.append(line)
    open(os.path.join(o.out, 'summary.txt'), 'w').write('\n'.join(summary) + '\n')
    bad = [s for s in summary if 'FAILED' in s]
    print('%d stops, %d failed' % (len(summary), len(bad)))
    sys.exit(1 if bad else 0)

if __name__ == '__main__':
    main()
