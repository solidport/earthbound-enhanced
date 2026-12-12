#!/usr/bin/env python3
"""Play back a player's session from their log, frame for frame.

The game is deterministic: the same save, the same ROM layout and the same
buttons on the same frames give the same game. From 0.4.24 the log records
all three (input lines carry the frame number, "replay:" lines mark the
start, save page flips, the randomizer of the slot being played and the
widescreen setting; logs/replay-start.srm and replay-page<n>.srm hold the
saves as they were first read). Not yet replayed: the moment a New Game+
party is put back ("replay: ngplus applied"); the run differs after it.

  tools/native/replay.py <rom.sfc> <latest.log> <replay-start.srm> <out dir>
        [--from FRAME] [--to FRAME] [--every N] [--segment K]

Writes pictures (PNG if Pillow is installed, else PPM) of the chosen frames
to <out dir>, so a glitch a player saw can be looked at here. --segment picks
which start in the log (default: the last; Restart game begins a new one).
EB_WIDTH=1 builds the width audit in: any immediate the code map gives the
wrong register width is reported ("WIDTH ...") as it runs.
"""
import argparse, os, re, shutil, subprocess, sys, tempfile

R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

def parse(log, segment):
    """Events of one run of the game: (frame, kind, value). kind 'pad' value
    (pad, margin); 'page' value page; 'rando' value spec; 'splash' (the
    splash after the logos skipped) no value."""
    segs, cur = [], None
    for line in open(log, errors='replace'):
        m = re.search(r'replay: start \(frame \d+.*?wide margin (\d+)(?:, page (\d+))?\)', line)
        if m:
            cur = {'page': int(m.group(2) or 1), 'events': [(0, 'pad', (0, int(m.group(1))))]}
            segs.append(cur); continue
        if cur is None: continue
        m = re.search(r'input: ([0-9A-F]{4}) \(frame (\d+)\)', line)
        if m: cur['events'].append((int(m.group(2)), 'pad', (int(m.group(1), 16), -1))); continue
        m = re.search(r'replay: wide margin (\d+) \(frame (\d+)\)', line)
        if m: cur['events'].append((int(m.group(2)), 'margin', int(m.group(1)))); continue
        m = re.search(r'replay: page (\d+) \(frame (\d+)\)', line)
        if m: cur['events'].append((int(m.group(2)), 'page', int(m.group(1)))); continue
        m = re.search(r'replay: splash skipped \(frame (\d+)\)', line)
        if m: cur['events'].append((int(m.group(1)), 'splash', None)); continue
        m = re.search(r'replay: randomizer (\S+) \(frame (\d+)\)', line)
        if m: cur['events'].append((int(m.group(2)), 'rando', m.group(1))); continue
        m = re.search(r'replay: goods pages ([0-9A-F]+) \(frame (\d+)\)', line)
        if m: cur['events'].append((int(m.group(2)), 'goodspages', m.group(1))); continue
        m = re.search(r'replay: goods page flip \(frame (\d+)\)', line)
        if m: cur['events'].append((int(m.group(1)), 'goodsflip', None)); continue
        m = re.search(r'replay: goods back to page 1, as saved by 0\.9\.[34] \(frame (\d+)\)', line)
        if m: cur['events'].append((int(m.group(1)), 'goodsold', None)); continue
    if not segs: sys.exit('no "replay: start" in the log (needs 0.4.24 or later)')
    seg = segs[segment]
    seg['events'].sort(key=lambda e: e[0])       # stable: log order within a frame
    return seg, len(segs)

def build(tmp):
    inc = ['-I' + R + d for d in ('/native/runtime', '/common', '/native/translator', '/native/test')]
    rt = [R + '/native/runtime/' + f for f in ('snes_hw.c', 'ppu_render.c', 'widescreen.c', 'view3d.c', 'spc.c', 'dsp.c', 'dsp_hw.c', 'game_hooks.c', 'remote.c', 'jit_rt.c', 'jit_spc_rt.c', 'jit_spc.c')]
    rt += [R + '/common/' + f for f in ('rominfo.c', 'sha1.c', 'randomizer.c', 'ngplus.c', 'levels.c', 'eb_items.c', 'rematch.c', 'record.c')]
    ppc = bool(os.environ.get('EB_PPC'))          # the Wii U's code generator, run in the PowerPC simulator (slow)
    rt += [R + '/native/translator/' + f for f in ('recomp65.c', 'recomp_spc.c', 'optables.c', 'sbuf.c', 'mc.c', 'mc_ppc.c' if ppc else 'mc_x64.c')]
    if ppc: rt += [R + '/native/test/ppcsim.c']
    exe = os.path.join(tmp, 'jittest')
    subprocess.check_call(['cc', '-O2', '-w', *inc, '-DJIT', *(['-DJIT_PPC'] if ppc else []), '-DJT_RANDO', *(['-DJT_SLOG'] if os.environ.get('EB_SLOG') or os.environ.get('EB_WATCH') else []), *(['-DJT_WIDTH'] if os.environ.get('EB_WIDTH') else []), '-DEB_ENGINE_MODULE', *rt,
                           R + '/native/test/jittest.c', R + '/native/test/v3soft.c', R + '/native/test/ax_model.c', '-o', exe, '-lm'])
    return exe

def main():
    a = argparse.ArgumentParser()
    a.add_argument('rom'); a.add_argument('log'); a.add_argument('srm'); a.add_argument('out')
    a.add_argument('--from', dest='frm', type=int, default=0)
    a.add_argument('--to', type=int)
    a.add_argument('--every', type=int, default=30)
    a.add_argument('--segment', type=int, default=-1)
    o = a.parse_args()
    seg, n = parse(o.log, o.segment)
    ev = seg['events']
    last = ev[-1][0] if ev else 0
    to = o.to or last + 60
    print(f'{n} segment(s) in the log; playing segment {o.segment % n}: {len(ev)} events, last at frame {last}, '
          f'starting on save page {seg["page"]}')
    os.makedirs(o.out, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.environ.get('EB_JITTEST') or build(tmp)   # (a ready build, to compare two)
        evf = os.path.join(tmp, 'events.txt')
        logdir = os.path.dirname(os.path.abspath(o.log))
        pad = 0
        with open(evf, 'w') as f:
            for fr, kind, v in ev:
                if kind == 'pad': pad = v[0]; f.write(f'{fr} {pad:04X} {v[1]}\n')
                elif kind == 'margin': f.write(f'{fr} {pad:04X} {v}\n')
                elif kind == 'page': f.write(f'{fr} page {v} {os.path.join(logdir, f"replay-page{v}.srm")}\n')
                elif kind == 'rando': f.write(f'{fr} rando {v}\n')
                elif kind == 'splash': f.write(f'{fr} splash\n')
                elif kind == 'goodspages': f.write(f'{fr} goodspages {v}\n')
                elif kind == 'goodsflip': f.write(f'{fr} goodsflip\n')
                elif kind == 'goodsold': f.write(f'{fr} goodsold\n')
        env = dict(os.environ, EB_REPLAY=evf, EB_QUIET='1', EB_DUMP_DIR=o.out, EB_REPLAY_PAGE=str(seg['page']),
                   EB_DUMP_FROM=str(o.frm), EB_DUMP_EVERY=str(o.every))
        r = subprocess.run([exe, o.rom, o.srm, str(to), '-', R + '/data/codemap.bin'], env=env)
    try:
        from PIL import Image
        for fn in sorted(os.listdir(o.out)):
            if fn.endswith('.ppm'):
                Image.open(os.path.join(o.out, fn)).save(os.path.join(o.out, fn[:-4] + '.png'))
                os.remove(os.path.join(o.out, fn))
    except ImportError:
        pass
    sys.exit(r.returncode)

if __name__ == '__main__':
    main()
