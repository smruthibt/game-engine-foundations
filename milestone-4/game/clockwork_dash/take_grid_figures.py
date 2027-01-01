#!/usr/bin/env python3
"""Takes the write-up's four-window figures and its merged event-log listings.

Each scene is one client-server race on this machine: a headless server and up to four
client windows tiled on the screen. Keys are scripted with --keys, which goes through the
engine's InputEvents exactly like a real key. Every process runs with --event-log, and
this script stamps each line it prints with one shared clock as the line arrives. That
is what lets the logs of five processes merge into one timeline (stdout is line-buffered
in main.cpp, so a line arrives when it is printed).

Captures are triggered by events. When a chosen line appears in a chosen process's log,
the whole screen is captured a set delay later with macOS screencapture. One capture is
one instant across every window. Only the game windows are kept: each is cut out by its
on-screen bounds and masked to its exact outline, so nothing on the desktop ends up in a
figure. The full-screen capture is deleted as soon as the windows are cut out of it. A
picture with more than one window always has windows of the same size.

Needs: macOS, the Screen Recording permission for the app that runs this script, and
Pillow. Do not type while it runs, because the focused game window would get the keys.

Run from the milestone-4 folder after building:
    python3 game/clockwork_dash/take_grid_figures.py            # every scene
    python3 game/clockwork_dash/take_grid_figures.py saw cogs   # some of them
"""
import re
import subprocess
import sys
import threading
import time
from pathlib import Path

from PIL import Image, ImageFilter, ImageOps

GAME = Path('build/clockwork_dash')
OUT = Path('game/clockwork_dash/screenshots')
W, H = 832, 468          # a small client window: 16:9, and four fit above the Dock
TITLE = 32               # the macOS title bar above a window's content, in points
GRID = {'P1': (32, 64), 'P2': (864, 64), 'P3': (32, 564), 'P4': (864, 564)}
WINDOWS_JS = r'''
ObjC.import('CoreGraphics'); ObjC.import('AppKit');
var list = ObjC.deepUnwrap(ObjC.castRefToObject($.CGWindowListCopyWindowInfo($.kCGWindowListOptionOnScreenOnly, 0)));
var out = ['screen\t' + $.NSScreen.mainScreen.frame.size.width];
for (var w of list) if ((w.kCGWindowName || '').indexOf('Clockwork Dash |') == 0)
  out.push([w.kCGWindowName, w.kCGWindowNumber, w.kCGWindowBounds.X, w.kCGWindowBounds.Y, w.kCGWindowBounds.Width, w.kCGWindowBounds.Height].join('\t'));
out.join('\n');
'''


class Race:
    """One server and its clients. Each output line is kept as (seconds, process, text)."""

    def __init__(self, name, port):
        self.name, self.port = name, port
        self.lines, self.lock, self.find_lock = [], threading.Lock(), threading.Lock()
        self.triggers, self.shots, self.threads = [], [], []
        self.procs, self.bounds, self.masks, self.screen_points = {}, {}, {}, 0.0
        self.t0 = time.monotonic()

    def now(self):
        return time.monotonic() - self.t0

    def start(self, tag, args):
        p = subprocess.Popen([str(GAME)] + args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             text=True, bufsize=1)
        self.procs[tag] = p
        t = threading.Thread(target=self._read, args=(tag, p), daemon=True)
        t.start()
        self.threads.append(t)

    def server(self, seconds):
        self.start('server', ['server', '--port-base', str(self.port), '--seconds', str(seconds), '--event-log'])
        time.sleep(1.0)

    def client(self, tag, seconds, keys='', size=(W, H), at=None):
        x, y = at or GRID[tag]
        args = ['client', '--port-base', str(self.port), '--x', str(x), '--y', str(y),
                '--width', str(size[0]), '--height', str(size[1]), '--seconds', str(seconds), '--event-log']
        if keys:
            args += ['--keys', keys]
        self.start(tag, args)
        time.sleep(0.4)

    def on(self, tag, pattern, name, delays=(0.0,), nth=1):
        """Capture the screen at each delay after the nth line of tag's log matching pattern."""
        self.triggers.append({'tag': tag, 're': re.compile(pattern), 'name': name,
                              'delays': delays, 'nth': nth, 'seen': 0})

    def _read(self, tag, p):
        for raw in p.stdout:
            t = self.now()
            line = raw.rstrip('\n')
            with self.lock:
                self.lines.append((t, tag, line))
                fire = []
                for trig in self.triggers:
                    if trig['tag'] == tag and trig['seen'] < trig['nth'] and trig['re'].search(line):
                        trig['seen'] += 1
                        if trig['seen'] == trig['nth']:
                            fire.append(trig)
            for trig in fire:
                for i, d in enumerate(trig['delays']):
                    name = trig['name'] + ('' if len(trig['delays']) == 1 else f'_{i}')
                    timer = threading.Timer(d, self._capture, args=(name, tag, t, d))
                    timer.start()
                    self.threads.append(timer)

    def _capture(self, name, tag, at, delay):
        path = OUT / f'raw_{self.name}_{name}.png'
        started = self.now()
        subprocess.run(['screencapture', '-x', '-t', 'png', str(path)], check=True)
        with self.find_lock:  # after the capture, so finding the windows never delays it
            if len(self.bounds) < sum(tag != 'server' for tag in self.procs):
                self._find_windows()
        with self.lock:
            self.shots.append({'name': name, 'path': path, 'trigger': tag, 'trigger_at': at,
                               'delay': delay, 'taken_at': started, 'bounds': dict(self.bounds),
                               'masks': self.masks, 'screen': self.screen_points})

    def _find_windows(self):
        out = subprocess.run(['osascript', '-l', 'JavaScript', '-e', WINDOWS_JS],
                             capture_output=True, text=True, check=True).stdout.strip().splitlines()
        screen_points = float(out[0].split('\t')[1])
        for row in out[1:]:
            title, number, x, y, w, h = row.split('\t')
            player = title.split('CS Player ')[-1]
            self.bounds[player] = tuple(float(v) for v in (x, y, w, h))
            self.masks[player] = window_shape(number)
        self.screen_points = screen_points

    def wait(self):
        for tag, p in self.procs.items():
            if tag != 'server':
                p.wait()
        for t in list(self.threads):
            t.join()
        server = self.procs.get('server')
        if server and server.poll() is None:
            server.terminate()
            server.wait()
        log = OUT / f'{self.name}.log'
        with self.lock:
            log.write_text(''.join(f'{t:8.3f} {tag:<6} {line}\n' for t, tag, line in sorted(self.lines)))
            notes = OUT / f'{self.name}_captures.txt'
            notes.write_text(''.join(
                f"{s['name']}: {s['delay']:.2f} s after a line of {s['trigger']} at {s['trigger_at']:.3f}, "
                f"captured at {s['taken_at']:.3f}\n" for s in sorted(self.shots, key=lambda s: s['taken_at'])))
        try:
            for s in self.shots:
                compose(s)
        finally:
            for raw in OUT.glob('raw_*.png'):
                raw.unlink()  # a full-screen capture shows the desktop, so it is never kept


def window_shape(number):
    """The window's exact outline, from macOS's own capture of that one window.

    screencapture -l captures a single window, without its shadow (-o), and leaves
    everything outside the window transparent. Only fully opaque pixels are kept, and the
    edge is pulled in by two more pixels, so no pixel of a cut-out mixes with the desktop.
    """
    path = OUT / f'raw_shape_{number}.png'
    try:
        subprocess.run(['screencapture', '-x', '-o', f'-l{number}', str(path)], check=True)
        with Image.open(path) as im:
            alpha = im.getchannel('A')
        solid = alpha.point(lambda a: 255 if a == 255 else 0)
        # The window's own 1-pixel outline is blended with what lies behind it, so it is
        # dropped on every side, not only at the corners.
        solid = ImageOps.expand(solid.crop((1, 1, solid.width - 1, solid.height - 1)), border=1, fill=0)
        return solid.filter(ImageFilter.MinFilter(3))
    finally:
        path.unlink(missing_ok=True)


def window(capture, bounds, scale, shape):
    """Cuts one window, title bar included, out of a full-screen capture."""
    x, y, w, h = (round(v * scale) for v in bounds)
    im = capture.crop((x, y, x + w, y + h)).convert('RGBA')
    if shape.size != im.size:
        raise RuntimeError(f'window outline is {shape.size}, but the window is {im.size}')
    im.putalpha(shape)
    return im


def compose(shot):
    """Writes the cut-out windows, and a 2x2 grid of them when there are four."""
    capture = Image.open(shot['path']).convert('RGB')
    scale = capture.width / shot['screen']  # pixels per point: 2 on a Retina screen
    cuts = {}
    for player, bounds in shot['bounds'].items():
        cut = window(capture, bounds, scale, shot['masks'][player])
        cuts[player] = cut
        flat = Image.new('RGB', cut.size, 'white')
        flat.paste(cut, mask=cut)
        flat.save(shot['path'].with_name(shot['path'].stem.replace('raw_', '') + f'_P{player}.png'))
    if len(cuts) == 4:
        gap = round(12 * scale)
        cw, ch = cuts['1'].size
        grid = Image.new('RGB', (2 * cw + gap, 2 * ch + gap), 'white')
        for i, player in enumerate('1234'):
            grid.paste(cuts[player], ((i % 2) * (cw + gap), (i // 2) * (ch + gap)), cuts[player])
        grid.save(shot['path'].with_name(shot['path'].stem.replace('raw_', '') + '_grid.png'))


# ---------------------------------------------------------------------------------------
# Scenes. Triggers are set before the clients start, so no line can come before its
# trigger. Times in --keys are seconds since that client's window opened. A runner's
# 3-second countdown starts when it joins, so its keys start at about 3.1 s. Clients join
# 0.4 s apart: P1 is owner 0, P2 owner 1, and so on.

def scene_start_dash():
    """All four runners in their countdowns, then P2 dashes with S+D."""
    r = Race('start_dash', 9310)
    r.server(14)
    r.on('P4', r'raise  replay_record_start', 'start', (0.45,))
    r.on('P2', r'raise  chord', 'dash', (0.0, 0.05, 0.10))
    r.client('P1', 7.4)
    r.client('P2', 7.0, 'D@3.1-3.55,D@3.62-3.85,S@3.62-3.75')
    r.client('P3', 6.6)
    r.client('P4', 6.2)
    return r


def scene_saw():
    """P2 runs into the first saw: death, spawn and kill cam, while the others keep racing."""
    r = Race('saw', 9330)
    r.server(20)
    # A downed runner blinks on each window's own frame, so take a burst and keep a
    # frame in which all four windows show it.
    r.on('P2', r'handle race_notice .*kind=death', 'death', tuple(0.06 + 0.035 * i for i in range(10)))
    r.on('P1', r'handle race_notice .*kind=spawn', 'spawn', (0.05, 0.15))
    r.on('P2', r'handle replay_play', 'killcam', tuple(4.9 + 0.045 * i for i in range(15)))
    r.client('P1', 12.4, 'D@3.1-3.7,Space@4.6-4.8,A@7.0-7.5,Space@8.6-8.8,D@10.4-11.0')
    r.client('P2', 12.0, 'D@3.1-5.0')
    r.client('P3', 11.6, 'D@3.1-3.5,Space@5.0-5.2,D@6.4-6.9,A@8.0-8.4,Space@10.0-10.2')
    r.client('P4', 11.2, 'Space@3.3-3.5,D@5.4-5.9,Space@7.2-7.4,A@8.3-8.7,D@9.5-9.9')
    return r


def scene_cogs():
    """P2's death drops a cog. P2 skips its kill cam, and P1 runs over and takes the cog."""
    r = Race('cogs', 9350)
    r.server(24)
    r.on('P2', r'handle replay_stop', 'cogdrop', (0.3,))
    r.on('P1', r'handle race_notice .*kind=cog_taken', 'cogtaken', (0.3, 0.5))
    r.client('P1', 11.0, 'D@7.2-8.8,A@8.8-9.15')
    r.client('P2', 10.6, 'D@3.1-5.0,D@6.2-6.22')
    r.client('P3', 17.5)  # stays past the cog's rust time, so the log shows the rust was cancelled
    r.client('P4', 9.8)
    return r


def scene_restart():
    """Everyone is racing. P1 presses R, and only P1's run starts again."""
    r = Race('restart', 9390)
    r.server(16)
    r.on('P1', r'handle race_notice .*kind=restart', 'restart', (0.25, 0.45))
    r.client('P1', 8.0, 'D@3.1-3.8,R@5.4-5.5')
    r.client('P2', 7.6, 'D@3.1-4.0')
    r.client('P3', 7.2, 'D@3.1-3.5')
    r.client('P4', 6.8, 'Space@3.3-3.5')
    return r


def scene_replay():
    """P1, alone in a full-size window, stops the race-long recording and records a fresh
    clip by hand. It then plays, pauses, resumes, speeds up and stops the clip, plays it
    again to the end, and turns recording back on. That is all eight replay events."""
    r = Race('replay', 9410)
    r.server(22)
    r.on('P1', r'handle replay_record_stop', 'recoff', (0.35,))
    r.on('P1', r'handle replay_play', 'play', (0.7,))
    r.on('P1', r'handle replay_pause', 'paused', (0.3,))
    r.on('P1', r'handle replay_speed', 'fast', (0.15,))
    r.on('P1', r'handle replay_record_start', 'recon', (0.35,), nth=3)
    r.client('P1', 14.5, 'L@3.1-3.15,L@4.0-4.05,'                                   # stop, then a fresh clip
                         'D@4.1-4.8,Space@4.5-4.65,A@5.1-5.7,Space@5.5-5.65,D@6.0-6.6,Space@6.4-6.55,'
                         'L@7.0-7.05,P@7.5-7.55,O@8.4-8.45,O@9.0-9.05,3@9.2-9.25,'  # stop, play, pause, resume, 2x
                         'P@9.7-9.75,P@10.2-10.25,L@13.5-13.55',                    # stop, play to the end, record
             size=(1280, 720), at=(224, 96))
    return r


def scene_rust():
    """P1 runs into the saw and skips its kill cam. Nobody takes its cog, which rusts away."""
    r = Race('rust', 9370)
    r.server(24)
    r.on('P1', r'handle race_notice .*kind=cog_drop', 'age', (1.6, 5.0, 9.2, 9.4))
    r.on('P1', r'handle race_notice .*kind=cog_rust', 'rusted', (0.2,))
    r.client('P1', 17.5, 'D@3.1-5.2,D@6.3-6.32', size=(1280, 720), at=(224, 96))
    return r


SCENES = {'start_dash': scene_start_dash, 'saw': scene_saw, 'cogs': scene_cogs,
          'restart': scene_restart, 'replay': scene_replay, 'rust': scene_rust}


def main(names):
    if not GAME.exists():
        sys.exit(f'{GAME} is missing. Build first, from the milestone-4 folder.')
    OUT.mkdir(parents=True, exist_ok=True)
    for name in names or SCENES:
        print(f'scene {name}', flush=True)
        race = SCENES[name]()
        race.wait()
        time.sleep(0.5)
    print(f'Figures and logs written to {OUT}')


if __name__ == '__main__':
    main(sys.argv[1:])
