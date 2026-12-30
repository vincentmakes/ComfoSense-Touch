#!/usr/bin/env python3
"""Cut the picture pieces of the device demo (js/sim.js) from firmware renders.

Usage: python3 tools/render_sim.py [--lvgl DIR] [--work DIR] [--out DIR] [--jobs N]

Builds the PC screen renderer (scripts/screen-render, the firmware's own LVGL
screens), renders every state a piece needs as a full 480 x 480 frame, cuts the
pieces out and writes assets/sim/: atlas-common.png, atlas-<lang>.png (the six
language atlases have the same layout) and sim.json (pieces, hit rectangles,
draw offsets, start state; read by js/sim.js and js/viewer.js).

Nothing is guessed:
- a piece's rectangle is the bounding box of every pixel that differs between
  the states it stands for (all values, all six languages), looked for inside a
  zone around the firmware object (the renderer's `coords`), grown by MARGIN
  pixels where that does not reach into another piece's changing pixels;
- a piece used for several states (a pressed button at every speed, a common
  piece in every language, a time at the start and at the end position) must
  be pixel-identical in all of them;
- every rendered frame is composed again from the base picture
  (assets/screens/<page>-<lang>.png) and the pieces, in the drawing order of
  js/sim.js; one differing pixel stops the tool;
- the hit rectangles are the renderer's `coords`, the start state its own
  `state` report of the committed base pictures.

The output is byte for byte reproducible (fixed state order, fixed packing,
fixed PNG settings, no timestamps). Python 3 and Pillow only; the renderer
needs cc, g++, make and the LVGL 9.1.0 sources (scripts/screen-render/README.md).
"""
import argparse
import io
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

TOOLS = Path(__file__).resolve().parent
WEBSITE = TOOLS.parent
REPO = WEBSITE.parent
RENDER = REPO / 'scripts' / 'screen-render'
SCREENS = WEBSITE / 'assets' / 'screens'
OUT_DEFAULT = WEBSITE / 'assets' / 'sim'

LANGS = ['en', 'de', 'fr', 'it', 'nl', 'es']
PAGES = ['main', 'performance', 'settings', 'network']
SIZE = 480
MARGIN = 2          # safety margin around a piece's changing pixels
ZONE_GROW = 8       # zone around a firmware object in which its changes are looked for
SLOT_MS = 100       # simulated time per state in a renderer script
STATES_PER_SCRIPT = 400
TIMES = list(range(0, 1440, 30))
BRIGHT = list(range(5, 101))
PORTAL_MIN = list(range(1, 11))   # "Closes in N min" of a portal opened with START (600 s, rounded up)
PRESSABLE_MAIN = ['minus', 'plus', 'boost', 'mode', 'profile']
STEPPERS = ['startMinus', 'startPlus', 'endMinus', 'endPlus']


def mode_face(s):
    """js/sim.js modeFace(): a temporary speed shows the MANUAL button (and the clock)."""
    return 'manual' if s['temp'] else s['mode']


# js/sim.js PRESSED_PIECE
PRESSED_PIECE = {
    'minus': lambda s: 'minus_p', 'plus': lambda s: 'plus_p', 'boost': lambda s: 'boost_p',
    'mode': lambda s: 'mode_%s_p' % mode_face(s), 'profile': lambda s: 'profile%d_p' % s['profile'],
    'startMinus': lambda s: 'startMinus_p', 'startPlus': lambda s: 'startPlus_p',
    'endMinus': lambda s: 'endMinus_p', 'endPlus': lambda s: 'endPlus_p',
    'lang': lambda s: 'langbtn_p',
    'setup': lambda s: 'setup_stop_p' if s['portal'] else 'setup_start_p',
    'msgCancel': lambda s: 'msg_cancel_p', 'msgOff': lambda s: 'msg_off_p',
}
# js/sim.js pressable things of the NETWORK page -> the renderer's `coords` name
PRESS_COORDS = {'setup': 'setupbtn', 'msgCancel': 'msgbtn0', 'msgOff': 'msgbtn1'}


class Fail(Exception):
    pass


def hhmm(m):
    return '%02d%02d' % (m // 60, m % 60)


def clock(m):
    return '%02d:%02d' % (m // 60, m % 60)


# ---------------------------------------------------------------- rectangles [x, y, w, h]

def r_grow(r, n):
    return [r[0] - n, r[1] - n, r[2] + 2 * n, r[3] + 2 * n]


def r_clip(r):
    x1, y1 = max(0, r[0]), max(0, r[1])
    x2, y2 = min(SIZE, r[0] + r[2]), min(SIZE, r[1] + r[3])
    return [x1, y1, max(0, x2 - x1), max(0, y2 - y1)]


def r_union(a, b):
    if a is None:
        return b
    if b is None:
        return a
    x1, y1 = min(a[0], b[0]), min(a[1], b[1])
    x2, y2 = max(a[0] + a[2], b[0] + b[2]), max(a[1] + a[3], b[1] + b[3])
    return [x1, y1, x2 - x1, y2 - y1]


def r_meets(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def r_box(r):
    return (r[0], r[1], r[0] + r[2], r[1] + r[3])


def r_shift(r, dx):
    return [r[0] + dx, r[1], r[2], r[3]]


def diff_box(a, b, zone=None):
    """Bounding box [x, y, w, h] of the pixels that differ between a and b (inside zone), or None."""
    if zone is not None:
        z = r_box(zone)
        bb = ImageChops.difference(a.crop(z), b.crop(z)).getbbox()
        if bb is None:
            return None
        return [bb[0] + zone[0], bb[1] + zone[1], bb[2] - bb[0], bb[3] - bb[1]]
    bb = ImageChops.difference(a, b).getbbox()
    return None if bb is None else [bb[0], bb[1], bb[2] - bb[0], bb[3] - bb[1]]


# ---------------------------------------------------------------- states
# A state is a dict like js/sim.js `state`, plus page and lang:
#   page, lang, speed 0..3, boost None | minutes (0 = boost picture without timer),
#   mode 'auto'|'manual', temp bool (mode auto with a speed set by hand: the
#   MANUAL button and the clock), profile 0..2, list bool, bri 5..100, on bool, start, end
#   (minutes of the day), wifi bool (on and connected, or off), portal None |
#   minutes left 1..10 (START), msg bool ("Turn Wi-Fi off?" shown, Wi-Fi on and
#   NETWORK page only), pressed None | name (minus, plus, boost, mode, profile,
#   item0..2, switch, startMinus.., lang, dot0..3, slider, netswitch, setup,
#   msgCancel, msgOff)

SETTINGS_NAMES = {'brightpanel', 'slider', 'pct', 'nightpanel', 'switch', 'startMinus', 'startPlus', 'endMinus',
                  'endPlus', 'startTime', 'endTime', 'lang', 'langlabel', 'devicepanel'}
NETWORK_NAMES = {'netswitch', 'setupbtn', 'qrbox', 'qr', 'msgshade', 'msgbox', 'msgbtn0', 'msgbtn1',
                 'netwifipanel', 'netsetuppanel', 'netoppanel', 'netstatus', 'netcloses', 'nettime'}
# labels: their width follows the language (not compared across languages, never a zone);
# 'filter' = the filter line of the main page
LABEL_NAMES = {'filter', 'langlabel', 'netstatus', 'netcloses', 'nettime'}


def name_page(name):
    """(page, list open) of the section a `coords` name is read in."""
    if name.startswith('performance.'):
        return ('performance', False)
    if name.startswith('settings.') or name in SETTINGS_NAMES:
        return ('settings', False)
    if name.startswith('network.') or name in NETWORK_NAMES:
        return ('network', False)
    if name == 'list' or name.startswith('item'):
        return ('main', True)
    return ('main', False)


def state_id(st):
    return json.dumps(st, sort_keys=True)


def make_state(base_state, **kw):
    st = dict(base_state)
    st.update(kw)
    return st


class Renderer:
    def __init__(self, lvgl, work, jobs):
        self.lvgl = lvgl
        self.work = Path(work)
        self.jobs = jobs
        self.bin = RENDER / 'build' / 'native' / 'render'
        self.coords = {}
        self.setup = None
        self.n_runs = 0

    def build(self):
        cmd = ['make', '-C', str(RENDER), '-j%d' % self.jobs]
        if self.lvgl:
            cmd.append('LVGL_DIR=' + str(self.lvgl))
        r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode != 0:
            raise Fail('renderer build failed:\n' + r.stdout)
        if not self.bin.exists():
            raise Fail('renderer not found at %s' % self.bin)

    def _run(self, lines, name, extra_args=()):
        d = self.work / name
        if d.exists():
            shutil.rmtree(d)
        d.mkdir(parents=True)
        script = self.work / (name + '.txt')
        script.write_text('\n'.join(lines) + '\n')
        return subprocess.Popen([str(self.bin), str(script), str(d), *extra_args],
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True), d

    def run(self, lines, name, extra_args=()):
        p, d = self._run(lines, name, extra_args)
        out, _ = p.communicate()
        self.n_runs += 1
        if p.returncode != 0 or '[check]' in out and 'FAIL' in out:
            raise Fail('renderer script %s failed (exit %d):\n%s' % (name, p.returncode, out[-3000:]))
        return out, d

    # The setup lines of the site scripts (sample values, Wi-Fi, fan data, device info)
    def read_setup(self):
        lines = (RENDER / 'scripts' / 'site_en.txt').read_text().splitlines()
        setup = []
        for ln in lines:
            m = re.match(r'^(\d+) call (.+)$', ln)
            if m and int(m.group(1)) == 1000 and not m.group(2).startswith('lang '):
                setup.append(m.group(2))
        if 'sample_state' not in setup:
            raise Fail('site_en.txt: no "call sample_state" at t=1000')
        self.setup = setup

    def site_check(self):
        """Run the six site scripts with a `state` report at each shot: the start
        state, and the frames must equal the committed base pictures."""
        starts = set()
        base = {}
        procs = []
        for lang in LANGS:
            lines = []
            for ln in (RENDER / 'scripts' / ('site_%s.txt' % lang)).read_text().splitlines():
                m = re.match(r'^(\d+) shot (\S+)\.ppm$', ln)
                if m:
                    lines.append('%s state' % m.group(1))
                lines.append(ln)
            procs.append((lang,) + self._run(lines, 'site-' + lang))
        for lang, p, d in procs:
            out, _ = p.communicate()
            self.n_runs += 1
            if p.returncode != 0:
                raise Fail('site script %s failed:\n%s' % (lang, out[-2000:]))
            for m in re.finditer(r'^\[state\] .*$', out, re.M):
                starts.add(re.sub(r't=\d+ page \S+ ', '', m.group(0)))
            for page in PAGES:
                f = Image.open(d / ('%s-%s.ppm' % (page, lang))).convert('RGB')
                committed = Image.open(SCREENS / ('%s-%s.png' % (page, lang))).convert('RGB')
                if diff_box(f, committed) is not None:
                    raise Fail('site script %s: %s differs from the committed %s-%s.png (re-render the screens first)'
                               % (lang, page, page, lang))
                base[(page, lang)] = committed
            shutil.rmtree(d)
        # one state for all pages and languages but the language itself
        norm = {re.sub(r'lang \S+ ', '', s) for s in starts}
        if len(norm) != 1:
            raise Fail('the base pictures do not share one state: %s' % sorted(starts))
        m = re.match(r'^\[state\] fan (\S+) timer (\S+) mode (\S+) profile (\d) list (\d) bri (\d+) night (\d) (\d\d):(\d\d) (\d\d):(\d\d)'
                     r' wifi (-?\d) net (-?\d) (\d) portal (\d) (\d+) msg (\S+) time (\d)$',
                     norm.pop())
        if not m:
            raise Fail('cannot read the renderer state report')
        fan, timer = m.group(1), m.group(2)
        if fan not in '0123' or timer != '-' or m.group(3) not in ('auto', 'manual') or m.group(5) != '0':
            raise Fail('unexpected start state: %s' % m.group(0))
        # NETWORK start (js/sim.js): Wi-Fi on and connected (icon at full signal), portal
        # closed, no message, time from internet
        if m.group(12, 13, 14, 15, 17, 18) != ('3', '1', '3', '0', 'none', '1'):
            raise Fail('unexpected NETWORK start state (want wifi 3 net 1 3 portal 0 msg none time 1): %s' % m.group(0))
        start = {
            'page': 'main', 'lang': 'en', 'speed': int(fan), 'boost': None, 'mode': m.group(3),
            'temp': False, 'profile': int(m.group(4)), 'list': False, 'bri': int(m.group(6)), 'on': m.group(7) == '1',
            'start': int(m.group(8)) * 60 + int(m.group(9)), 'end': int(m.group(10)) * 60 + int(m.group(11)),
            'wifi': True, 'portal': None, 'msg': False,
            'pressed': None,
        }
        return start, base

    def read_coords(self, lang='en'):
        """`coords all` on each page (and on the main page with the list open); a
        name is taken only from the section of its own page."""
        sections = [('main', False), ('main', True), ('performance', False), ('settings', False), ('network', False)]
        c = {}
        for page, lst in sections:
            lines = ['1000 call ' + x for x in self.setup] + ['1000 call lang ' + lang, '1100 call goto main']
            if page != 'main':
                lines.append('1100 call goto ' + page)
            if lst:
                lines.append('1100 call dd_open')
            if page == 'network':
                # portal open: the "Closes in" line is placed
                lines.append('1100 call net portal=1 stop=1 min=10')
            lines += ['1110 page ' + page, '1110 coords all', '1110 end']
            out, d = self.run(lines, 'coords-%s-%s%s' % (lang, page, '-list' if lst else ''))
            shutil.rmtree(d)
            for m in re.finditer(r'^\[coords\] (\S+) (-?\d+) (-?\d+) (\d+) (\d+) (\d+)$', out, re.M):
                name = m.group(1)
                if name_page(name) == (page, lst):
                    c[name] = [int(m.group(i)) for i in range(2, 7)]
        return c

    def press_point(self, st):
        p = st['pressed']
        c = self.coords
        if p.startswith('dot'):
            r = c['%s.%s' % (st['page'], p)]
        else:
            r = c[PRESS_COORDS.get(p, p)]
        return r[0] + r[2] // 2, r[1] + r[3] // 2

    def state_lines(self, st, t, shot):
        L = []

        def a(dt, s):
            L.append('%d %s' % (t + dt, s))
        a(0, 'call dd_close')
        a(0, 'call goto main')
        if st['page'] != 'main':
            a(0, 'call goto ' + st['page'])
        a(0, 'call lang ' + st['lang'])
        if st['boost'] is None:
            a(0, 'call fan%d' % st['speed'])
        elif st['boost'] == 0:
            a(0, 'call fan0')
            a(0, 'call boost')
        else:
            a(0, 'call boost_min %d' % st['boost'])
        if st['temp'] and st['mode'] != 'auto':
            raise Fail('the clock needs mode auto: %s' % state_id(st))
        a(0, 'call ' + ('temp' if st['temp'] else st['mode']))
        a(0, 'call profile %d' % st['profile'])
        a(0, 'call bri %d' % st['bri'])
        a(0, 'call night_on' if st['on'] else 'call night_off')
        a(0, 'call times %s %s' % (clock(st['start']), clock(st['end'])))
        # Wi-Fi on and connected, or off (main.cpp updateNetworkScreen(), updateDeviceInfo(),
        # WiFi::updateWiFiIcon(): no signal while not connected)
        w, pm = st['wifi'], st['portal']
        a(0, 'call wifi %d' % (3 if w else -1))
        a(0, 'call device_info' if w else 'call device_offline')
        a(0, 'call net on=%d state=%d time=%d portal=%d stop=1 min=%d'
          % (w, 3 if w else 0, 1 if w else 2, pm is not None, pm or 0))
        if st['list']:
            a(0, 'call dd_open')
        if st['msg']:
            if st['page'] != 'network' or not w:
                raise Fail('the message needs the NETWORK page and Wi-Fi on: %s' % state_id(st))
            # a tap on the switch shows it; the rest of the slot moves by 40 ms
            sx, sy = self.press_point(make_state(st, pressed='netswitch'))
            a(4, 'touch %d %d' % (sx, sy))
            a(14, 'release')
            t += 40
        if st['pressed']:
            x, y = self.press_point(st)
            # the touch is read (every 5 ms) before the redraw that shows the pressed look
            a(10, 'touch %d %d' % (x, y))
            a(16, 'call refresh')
            a(18, 'shot %s.ppm' % shot)
            a(19, 'release')
        else:
            a(16, 'call refresh')
            a(18, 'shot %s.ppm' % shot)
        return L

    def render(self, states):
        """Full frames of the given states: {state_id: Image}."""
        uniq = []
        seen = set()
        for st in states:
            k = state_id(st)
            if k not in seen:
                seen.add(k)
                uniq.append(st)
        frames = {}
        chunks = [uniq[i:i + STATES_PER_SCRIPT] for i in range(0, len(uniq), STATES_PER_SCRIPT)]
        pending = list(enumerate(chunks))
        running = []
        base_n = self.n_runs
        while pending or running:
            while pending and len(running) < self.jobs:
                i, chunk = pending.pop(0)
                lines = ['1000 call ' + c for c in self.setup]
                t = 1100
                for j, st in enumerate(chunk):
                    lines += self.state_lines(st, t, 's%04d' % j)
                    t += SLOT_MS
                lines.append('%d end' % t)
                p, d = self._run(lines, 'states-%d-%d' % (base_n, i))
                running.append((p, d, chunk))
            p, d, chunk = running.pop(0)
            out, _ = p.communicate()
            self.n_runs += 1
            if p.returncode != 0:
                raise Fail('renderer failed (exit %d):\n%s' % (p.returncode, out[-3000:]))
            for j, st in enumerate(chunk):
                f = d / ('s%04d.ppm' % j)
                im = Image.open(f).convert('RGB')
                im.load()
                frames[state_id(st)] = im
            shutil.rmtree(d)
        return frames


# ---------------------------------------------------------------- pieces in drawing order (js/sim.js pieceList)

def piece_list(st, time_end_dx):
    keys = []
    if st['page'] == 'main':
        keys.append(('wifiicon_on' if st['wifi'] else 'wifiicon_off', 0))
        if st['boost'] is not None:
            keys.append(('fanboost', 0))
            if st['boost'] > 0:
                keys.append(('timer%02d' % st['boost'], 0))
        else:
            keys.append(('fan%d' % st['speed'], 0))
        keys.append(('mode_' + mode_face(st), 0))
        if st['temp']:
            keys.append(('modeclock', 0))
        keys.append(('profile%d' % st['profile'], 0))
        p = st['pressed']
        if p and p in PRESSED_PIECE:
            keys.append((PRESSED_PIECE[p](st), 0))
        if st['list']:
            keys.append(('list%d' % st['profile'], 0))
            if p and p.startswith('item'):
                keys.append(('list%d_p%s' % (st['profile'], p[4:]), 0))
    elif st['page'] == 'settings':
        keys.append(('devinfo_on' if st['wifi'] else 'devinfo_off', 0))
        keys.append(('night_on' if st['on'] else 'night_off', 0))
        t = 'time' if st['on'] else 'timeoff'
        keys.append((t + hhmm(st['start']), 0))
        keys.append((t + hhmm(st['end']), time_end_dx))
        keys.append(('sw_on' if st['on'] else 'sw_off', 0))
        keys.append(('pct%03d' % st['bri'], 0))
        keys.append(('sl%03d' % st['bri'], 0))
        p = st['pressed']
        if p and p in PRESSED_PIECE:
            keys.append((PRESSED_PIECE[p](st), 0))
    elif st['page'] == 'network':
        keys.append(('net_on' if st['wifi'] else 'net_off', 0))
        keys.append(('nettime_net' if st['wifi'] else 'nettime_unit', 0))
        if st['portal']:
            keys.append(('portal', 0))
            keys.append(('closes%02d' % st['portal'], 0))
        p = st['pressed']
        if p == 'setup':
            keys.append((PRESSED_PIECE[p](st), 0))
        if st['msg']:
            keys.append(('msg', 0))
            if st['portal']:
                keys += [('msgportalL', 0), ('msgportalR', 0)]
            if p in ('msgCancel', 'msgOff'):
                keys.append((PRESSED_PIECE[p](st), 0))
    return keys


def compose(st, base, crops, time_end_dx):
    """The frame of `st` from the base picture and the pieces. crops[lang][key] = (Image, [x, y])."""
    im = base[(st['page'], st['lang'])].copy()
    for key, dx in piece_list(st, time_end_dx):
        c = crops[st['lang']].get(key)
        if c is None:
            raise Fail('no piece %s (state %s)' % (key, state_id(st)))
        im.paste(c[0], (c[1][0] + dx, c[1][1]))
    return im


# ---------------------------------------------------------------- the piece groups

class Group:
    """Pieces cut from the same rectangle. members: [(key, [states...], ref_fn)]
    The first state of a key is its source; the others must give the same picture.
    ref_fn(state) = the state to compare with (the same without what the piece shows)."""

    def __init__(self, name, scope, page, zone, members, shift=None):
        self.name, self.scope, self.page, self.zone, self.members = name, scope, page, zone, members
        self.shift = shift      # time pieces: also used at x + shift (the end position)
        self.raw = None
        self.rect = None

    def states(self, langs):
        out = []
        for key, sts, ref in self.members:
            for st in sts:
                for lang in langs:
                    s = make_state(st, lang=lang)
                    out += [s, ref(s)]
        return out


def build_groups(start, c, langs):
    S = lambda **kw: make_state(start, **kw)
    same = lambda **kw: (lambda s: make_state(s, **kw))
    unpressed = same(pressed=None)
    G = []
    fan = c['fan']
    # fan area: the four speeds and the boost picture without a timer, against the start speed
    G.append(Group('fan', 'common', 'main', fan,
                   [('fan%d' % s, [S(speed=s)], same(speed=start['speed'])) for s in range(4)]
                   + [('fanboost', [S(boost=0)], same(boost=None))]))
    # boost timer on the hub, against the boost picture without a timer
    G.append(Group('timer', 'common', 'main', fan,
                   [('timer%02d' % m, [S(boost=m), S(boost=m, mode='manual', profile=2)], same(boost=0))
                    for m in range(1, 100)]))
    mz = r_grow(c['mode'], ZONE_GROW)
    G.append(Group('mode', 'lang', 'main', mz, [
        ('mode_auto', [S(mode='auto')], same(mode='manual')),
        # the button beside the clock is the same picture (only compared: its ref is itself)
        ('mode_manual', [S(mode='manual'), S(temp=True)], same(mode='auto')),
        ('mode_auto_p', [S(mode='auto', pressed='mode'), S(mode='auto', pressed='mode', boost=20)],
         unpressed),
        ('mode_manual_p', [S(mode='manual', pressed='mode'), S(mode='manual', pressed='mode', boost=20),
                           S(temp=True, pressed='mode'), S(temp=True, pressed='mode', boost=20)],
         unpressed),
    ]))
    # the clock right of the button (a temporary speed), against lasting MANUAL
    G.append(Group('modeclock', 'common', 'main', r_grow(c['modeclock'], ZONE_GROW), [
        ('modeclock', [S(temp=True), S(temp=True, speed=0, profile=2), S(temp=True, boost=20),
                       S(temp=True, pressed='mode'), S(temp=True, list=True), S(temp=True, wifi=False)],
         same(mode='manual', temp=False))]))
    pz = r_grow(c['profile'], ZONE_GROW)
    pm = []
    for p in range(3):
        o = (p + 1) % 3
        pm.append(('profile%d' % p, [S(profile=p)], same(profile=o)))
    for p in range(3):
        o = (p + 1) % 3
        # pressed: closed, and pressed while the list is open (the press that closes it)
        pm.append(('profile%d_p' % p, [S(profile=p, pressed='profile'), S(profile=p, pressed='profile', list=True),
                                       S(profile=p, pressed='profile', boost=7)],
                   unpressed))
    G.append(Group('profile', 'lang', 'main', pz, pm))
    lz = r_grow(c['list'], ZONE_GROW)
    G.append(Group('list', 'lang', 'main', lz,
                   [('list%d' % p, [S(profile=p, list=True)] + [S(profile=p, list=True, speed=s) for s in (0, 1, 3)]
                     + [S(profile=p, list=True, boost=m) for m in (1, 45)],
                     same(list=False)) for p in range(3)]))
    for i in range(3):
        iz = r_grow(c['item%d' % i], ZONE_GROW)
        G.append(Group('item%d' % i, 'lang', 'main', iz,
                       [('list%d_p%d' % (p, i), [S(profile=p, list=True, pressed='item%d' % i),
                                                 S(profile=p, list=True, pressed='item%d' % i, boost=99)],
                         unpressed) for p in range(3)]))
    for b in ('minus', 'plus', 'boost'):
        ctx = [S(pressed=b), S(pressed=b, speed=0), S(pressed=b, speed=3), S(pressed=b, boost=20),
               S(pressed=b, boost=1, mode='manual', profile=1)]
        G.append(Group(b, 'common', 'main', r_grow(c[b], ZONE_GROW), [(b + '_p', ctx, unpressed)]))
    # settings page
    P = lambda **kw: S(page='settings', **kw)
    G.append(Group('sw', 'common', 'settings', r_grow(c['switch'], ZONE_GROW), [
        ('sw_on', [P(on=True)], same(on=False)), ('sw_off', [P(on=False)], same(on=True))]))
    np_ = c['nightpanel']
    sw = c['switch']
    nz = [np_[0], sw[1] + sw[3] + 2, np_[2], np_[1] + np_[3] - (sw[1] + sw[3] + 2)]
    G.append(Group('night', 'lang', 'settings', nz, [
        ('night_on', [P(on=True)], same(on=False)), ('night_off', [P(on=False)], same(on=True))]))
    st_, sp = c['startMinus'], c['startPlus']
    tl = c['startTime']
    tz = [st_[0] + st_[2], tl[1] - ZONE_GROW, sp[0] - (st_[0] + st_[2]), tl[3] + 2 * ZONE_GROW]
    dx = c['endTime'][0] - tl[0]
    tm = []
    for look, on in (('time', True), ('timeoff', False)):
        for t in TIMES:
            o = (t + 720) % 1440
            # the time at the start position, and at the end position of another state
            tm.append(('%s%s' % (look, hhmm(t)), [P(on=on, start=t, end=o), P(on=on, start=o, end=t)],
                       same(on=True, start=start['start'], end=start['end'])))
    G.append(Group('time', 'common', 'settings', tz, tm, shift=dx))
    bp = c['brightpanel']
    sl = c['slider']
    sl_top = sl[1] - sl[4]
    G.append(Group('pct', 'common', 'settings', [bp[0], bp[1], bp[2], sl_top - bp[1]],
                   [('pct%03d' % v, [P(bri=v)], same(bri=start['bri'] if v != start['bri'] else 5)) for v in BRIGHT]))
    G.append(Group('sl', 'common', 'settings', [bp[0], sl_top, bp[2], bp[1] + bp[3] - sl_top],
                   [('sl%03d' % v, [P(bri=v)], same(bri=start['bri'] if v != start['bri'] else 5)) for v in BRIGHT]))
    for s in STEPPERS:
        G.append(Group(s, 'common', 'settings', r_grow(c[s], ZONE_GROW), [
            (s + '_p', [P(pressed=s), P(pressed=s, start=0, end=1410), P(pressed=s, start=1410, end=0, bri=5)],
             unpressed)]))
    G.append(Group('langbtn', 'lang', 'settings', r_grow(c['lang'], ZONE_GROW), [
        ('langbtn_p', [P(pressed='lang'), P(pressed='lang', on=False, bri=100)], unpressed)]))
    # Wi-Fi off on the main page (the icon without signal) and the settings page (DEVICE panel)
    G.append(Group('wifiicon', 'common', 'main', r_grow(c['wifi'], ZONE_GROW), [
        ('wifiicon_on', [S(wifi=True)], same(wifi=False)),
        ('wifiicon_off', [S(wifi=False), S(wifi=False, boost=20, mode='manual', list=True)], same(wifi=True))]))
    G.append(Group('devinfo', 'lang', 'settings', c['devicepanel'], [
        ('devinfo_on', [P(wifi=True)], same(wifi=False)),
        ('devinfo_off', [P(wifi=False), P(wifi=False, on=False, bri=5)], same(wifi=True))]))
    # NETWORK page
    N = lambda **kw: S(page='network', **kw)
    G.append(Group('netwifi', 'lang', 'network', c['netwifipanel'], [
        ('net_on', [N(wifi=True), N(wifi=True, portal=4)], same(wifi=False)),
        ('net_off', [N(wifi=False), N(wifi=False, portal=4)], same(wifi=True))]))
    G.append(Group('nettime', 'lang', 'network', c['netoppanel'], [
        ('nettime_net', [N(wifi=True), N(wifi=True, portal=9)], same(wifi=False)),
        ('nettime_unit', [N(wifi=False), N(wifi=False, portal=9)], same(wifi=True))]))
    G.append(Group('portal', 'lang', 'network', c['netsetuppanel'], [
        ('portal', [N(portal=10), N(portal=10, wifi=False)], same(portal=None))]))
    # "Closes in N min": left of the QR code, on the line of the label
    sp, qb, cl = c['netsetuppanel'], c['qrbox'], c['netcloses']
    cz = [sp[0], cl[1] - ZONE_GROW, qb[0] - sp[0], cl[3] + 2 * ZONE_GROW]
    G.append(Group('closes', 'lang', 'network', cz,
                   [('closes%02d' % m, [N(portal=m), N(portal=m, wifi=False)], same(portal=10)) for m in PORTAL_MIN]))
    G.append(Group('setupbtn', 'lang', 'network', r_grow(c['setupbtn'], ZONE_GROW), [
        ('setup_start_p', [N(pressed='setup'), N(pressed='setup', wifi=False)], unpressed),
        ('setup_stop_p', [N(pressed='setup', portal=10), N(pressed='setup', portal=1, wifi=False)], unpressed)]))
    # the message: the whole screen under the 60 % shade, over the page with the portal closed
    G.append(Group('msg', 'lang', 'network', [0, 0, SIZE, SIZE], [('msg', [N(msg=True)], same(msg=False))]))
    # under the shade the open portal shows only beside the message box (one pixel column each side)
    mb = c['msgbox']
    pz_y = [sp[1] - ZONE_GROW, sp[3] + 2 * ZONE_GROW]
    G.append(Group('msgportalL', 'common', 'network', [0, pz_y[0], mb[0] + 1, pz_y[1]], [
        ('msgportalL', [N(msg=True, portal=10), N(msg=True, portal=1)], same(portal=None))]))
    G.append(Group('msgportalR', 'common', 'network', [mb[0] + mb[2] - 1, pz_y[0], SIZE - (mb[0] + mb[2] - 1), pz_y[1]], [
        ('msgportalR', [N(msg=True, portal=10), N(msg=True, portal=1)], same(portal=None))]))
    G.append(Group('msgbtn0', 'lang', 'network', r_grow(c['msgbtn0'], ZONE_GROW), [
        ('msg_cancel_p', [N(msg=True, pressed='msgCancel'), N(msg=True, pressed='msgCancel', portal=7)], unpressed)]))
    G.append(Group('msgbtn1', 'lang', 'network', r_grow(c['msgbtn1'], ZONE_GROW), [
        ('msg_off_p', [N(msg=True, pressed='msgOff'), N(msg=True, pressed='msgOff', portal=7)], unpressed)]))
    return G, dx


# ---------------------------------------------------------------- the proof states (also used by check_sim_pixels.py)

def proof_states(start):
    """The states the composition is checked on (render_sim.py with its own composition,
    check_sim_pixels.py with js/sim.js in Chromium)."""
    S = lambda **kw: make_state(start, **kw)
    out = []
    for lang in LANGS:
        for speed in range(4):
            for mode in ('auto', 'manual'):
                for prof in range(3):
                    out.append(S(lang=lang, speed=speed, mode=mode, profile=prof))
    for lang in ('en', 'fr'):
        for m in (1, 7, 20, 45, 99):
            for mode in ('auto', 'manual'):
                for prof in range(3):
                    out.append(S(lang=lang, boost=m, mode=mode, profile=prof))
    for lang in LANGS:
        for prof in range(3):
            for speed in range(4):
                out.append(S(lang=lang, list=True, profile=prof, speed=speed))
            out.append(S(lang=lang, list=True, profile=prof, boost=20))
    # every pressed piece in at least two states
    pressed = [
        S(pressed='minus', speed=0, lang='de'), S(pressed='minus', boost=45, mode='manual', lang='it'),
        S(pressed='plus', speed=3, lang='nl'), S(pressed='plus', profile=2, lang='es'),
        S(pressed='boost', boost=99, lang='fr'), S(pressed='boost', speed=1, mode='manual', lang='en'),
        S(pressed='mode', mode='auto', lang='de'), S(pressed='mode', mode='auto', boost=3, lang='es'),
        S(pressed='mode', mode='manual', lang='fr'), S(pressed='mode', mode='manual', speed=0, lang='nl'),
    ]
    for p in range(3):
        pressed += [S(pressed='profile', profile=p, lang=LANGS[p]), S(pressed='profile', profile=p, list=True, lang=LANGS[p + 3]),
                    S(pressed='profile', profile=p, speed=0, mode='manual', lang='en')]
        for i in range(3):
            pressed += [S(pressed='item%d' % i, list=True, profile=p, lang=LANGS[(p + i) % 6]),
                        S(pressed='item%d' % i, list=True, profile=p, boost=12, lang=LANGS[(p + i + 2) % 6])]
    for s in STEPPERS:
        pressed += [S(page='settings', pressed=s, lang='en'), S(page='settings', pressed=s, start=0, end=1410, bri=99, lang='it'),
                    S(page='settings', pressed=s, start=690, end=1110, bri=5, lang='nl')]
    pressed += [S(page='settings', pressed='lang', lang=l) for l in LANGS]
    pressed += [S(page='settings', pressed='lang', on=False, lang='de')]
    # presses without a pressed look on the device
    pressed += [S(page='settings', pressed='switch', lang='en'), S(page='settings', pressed='switch', on=False, lang='fr'),
                S(page='settings', pressed='slider', bri=37, lang='es'), S(pressed='dot2', lang='en'),
                S(page='settings', pressed='dot0', lang='it'), S(pressed='dot3', lang='nl'),
                S(page='settings', pressed='dot3', wifi=False, lang='de')]
    # NETWORK page: pressed START / STOP, message buttons, the switch (no pressed look), dots
    N = lambda **kw: S(page='network', **kw)
    for i, lang in enumerate(LANGS):
        pressed += [N(pressed='setup', lang=lang), N(pressed='setup', portal=PORTAL_MIN[i], lang=lang),
                    N(pressed='setup', wifi=False, lang=lang), N(pressed='setup', wifi=False, portal=10 - i, lang=lang),
                    N(msg=True, pressed='msgCancel', lang=lang), N(msg=True, pressed='msgCancel', portal=1 + i, lang=lang),
                    N(msg=True, pressed='msgOff', lang=lang), N(msg=True, pressed='msgOff', portal=5 + i, lang=lang),
                    N(pressed='netswitch', lang=lang), N(pressed='netswitch', wifi=False, portal=3, lang=lang),
                    N(pressed='dot%d' % (i % 3), lang=lang)]
    out += pressed
    # Wi-Fi on / off x portal closed / open at every minute value, with and without the
    # message (Wi-Fi on only), and Wi-Fi off on the other pages
    for lang in LANGS:
        for w in (True, False):
            for pm in [None] + PORTAL_MIN:
                out.append(N(lang=lang, wifi=w, portal=pm))
                if w:
                    out.append(N(lang=lang, wifi=w, portal=pm, msg=True))
        out += [S(lang=lang, wifi=False), S(lang=lang, wifi=False, speed=0, mode='manual', profile=2),
                S(lang=lang, wifi=False, boost=33, list=True), S(lang=lang, page='performance', wifi=False),
                S(page='settings', lang=lang, wifi=False), S(page='settings', lang=lang, wifi=False, on=False, bri=100)]
    # MANUAL with the clock (a temporary speed): every speed and profile, boost, the open
    # list, the pressed mode button with and without a boost, the other presses, no Wi-Fi
    T = lambda **kw: S(temp=True, **kw)
    for i, lang in enumerate(LANGS):
        for prof in range(3):
            out += [T(lang=lang, speed=speed, profile=prof) for speed in range(4)]
            out += [T(lang=lang, boost=m, profile=prof) for m in (1, 20, 99)]
            out += [T(lang=lang, pressed='mode', profile=prof), T(lang=lang, pressed='mode', boost=20, profile=prof),
                    T(lang=lang, list=True, profile=prof), T(lang=lang, list=True, boost=20, profile=prof),
                    T(lang=lang, list=True, pressed='item%d' % ((i + prof) % 3), profile=prof),
                    T(lang=lang, pressed='profile', profile=prof), T(lang=lang, list=True, pressed='profile', profile=prof)]
        for b in ('minus', 'plus', 'boost'):
            out += [T(lang=lang, pressed=b, speed=i % 4), T(lang=lang, pressed=b, boost=20 + i)]
        out += [T(lang=lang, pressed='dot%d' % (1 + i % 3)), T(lang=lang, wifi=False),
                T(lang=lang, wifi=False, boost=33, list=True)]
    pairs = [(1320, 360), (0, 1410), (1410, 0), (0, 30), (660, 1110), (1110, 660), (690, 1050), (1050, 690),
             (120, 210), (30, 1380), (600, 1200), (750, 1260)]
    for lang in LANGS:
        for bri in (5, 6, 37, 60, 99, 100):
            for on in (True, False):
                for s, e in pairs:
                    out.append(S(page='settings', lang=lang, bri=bri, on=on, start=s, end=e))
    rnd = random.Random(20261220)
    for _ in range(200):
        page = rnd.choice(['main', 'main', 'settings', 'performance', 'network'])
        st = S(page=page, lang=rnd.choice(LANGS), wifi=rnd.random() < 0.7)
        if page == 'main':
            st['mode'] = rnd.choice(['auto', 'manual'])
            st['profile'] = rnd.randrange(3)
            if rnd.random() < 0.3:
                st['boost'] = rnd.randint(1, 99)
                st['speed'] = 3
            else:
                st['speed'] = rnd.randrange(4)
            st['list'] = rnd.random() < 0.3
            r = rnd.random()
            if st['list']:
                if r < 0.3:
                    st['pressed'] = 'item%d' % rnd.randrange(3)
                elif r < 0.45:
                    st['pressed'] = 'profile'
            elif r < 0.5:
                st['pressed'] = rnd.choice(PRESSABLE_MAIN + ['dot1', 'dot2', 'dot3'])
        elif page == 'settings':
            st['bri'] = rnd.randint(5, 100)
            st['on'] = rnd.random() < 0.6
            st['start'] = rnd.choice(TIMES)
            st['end'] = rnd.choice([t for t in TIMES if t != st['start']])
            if rnd.random() < 0.4:
                choices = ['lang', 'switch', 'dot0', 'dot1'] + (STEPPERS if st['on'] else [])
                st['pressed'] = rnd.choice(choices)
        elif page == 'network':
            st['portal'] = rnd.choice([None, None] + PORTAL_MIN)
            st['msg'] = st['wifi'] and rnd.random() < 0.3
            if rnd.random() < 0.4:
                st['pressed'] = rnd.choice(['msgCancel', 'msgOff'] if st['msg'] else ['setup', 'netswitch', 'dot0', 'dot1', 'dot2'])
        else:
            if rnd.random() < 0.3:
                st['pressed'] = rnd.choice(['dot0', 'dot2', 'dot3'])
        out.append(st)
    return out


# ---------------------------------------------------------------- cutting

def cut_groups(groups, frames, base, langs):
    """Rectangles of the groups and the crops: crops[lang][key] = (Image, [x, y])."""
    fr = lambda st: frames[state_id(st)]
    # 1. the changing pixels (raw box) of every group
    for g in groups:
        raw = None
        for key, sts, ref in g.members:
            for st in sts:
                for lang in langs:
                    s = make_state(st, lang=lang)
                    a, b = fr(s), fr(ref(s))
                    raw = r_union(raw, diff_box(a, b, g.zone))
                    if g.shift:
                        z = r_shift(g.zone, g.shift)
                        e = diff_box(a, b, z)
                        raw = r_union(raw, r_shift(e, -g.shift) if e else None)
        if raw is None:
            raise Fail('group %s: no pixel changes' % g.name)
        # the zone must hold the changes with room to spare (else the zone is too small)
        z = r_clip(g.zone)
        for side, touch in (('left', raw[0] <= z[0] and z[0] > 0), ('top', raw[1] <= z[1] and z[1] > 0),
                            ('right', raw[0] + raw[2] >= z[0] + z[2] and z[0] + z[2] < SIZE),
                            ('bottom', raw[1] + raw[3] >= z[1] + z[3] and z[1] + z[3] < SIZE)):
            if touch:
                raise Fail('group %s: changes reach the %s edge of the zone %s (raw %s)' % (g.name, side, g.zone, raw))
        g.raw = raw
    # 2. grow by MARGIN, only over pixels that are the same in every rendered frame
    #    of the page (never over what another piece changes)
    masks = {}
    for st_key, im in frames.items():
        st = json.loads(st_key)
        page = st['page']
        d = ImageChops.difference(im, base[(page, st['lang'])]).convert('L')
        masks[page] = ImageChops.lighter(masks[page], d) if page in masks else d
    for g in groups:
        mask = masks[g.page]
        r = list(g.raw)
        for side in range(4):
            for _ in range(MARGIN):
                t = list(r)
                strip = None
                if side == 0:
                    t[0] -= 1; t[2] += 1; strip = [t[0], t[1], 1, t[3]]
                elif side == 1:
                    t[1] -= 1; t[3] += 1; strip = [t[0], t[1], t[2], 1]
                elif side == 2:
                    t[2] += 1; strip = [t[0] + t[2] - 1, t[1], 1, t[3]]
                else:
                    t[3] += 1; strip = [t[0], t[1] + t[3] - 1, t[2], 1]
                if r_clip(t) != t:
                    break
                strips = [strip] + ([r_shift(strip, g.shift)] if g.shift else [])
                if any(mask.crop(r_box(x)).getbbox() is not None for x in strips):
                    break
                r = t
        g.rect = r
    # 3. crops; every state of a key (and every language for a common piece) gives the same picture
    crops = {lang: {} for lang in langs}
    for g in groups:
        box = r_box(g.rect)
        pos = [g.rect[0], g.rect[1]]
        for key, sts, ref in g.members:
            for lang in langs:
                src = 'en' if g.scope == 'common' else lang
                first = crops[src].get(key)
                # a time piece: sts[0] has it at the start position, sts[1] at the end position
                for st in (sts[:1] if g.shift else sts):
                    s = make_state(st, lang=lang)
                    im = fr(s).crop(box)
                    if first is None:
                        first = (im, pos)
                        continue
                    d = diff_box(first[0], im)
                    if d is not None:
                        raise Fail('piece %s: the picture differs in state %s (at %s of the piece)' % (key, state_id(s), d))
                crops[lang][key] = first
                # a time picture at the end position: the same crop moved by shift
                if g.shift:
                    s = make_state(sts[1], lang=lang)
                    e = fr(s).crop(r_box(r_shift(g.rect, g.shift)))
                    d = diff_box(first[0], e)
                    if d is not None:
                        raise Fail('piece %s: differs at the end position (x + %d) in %s at %s' % (key, g.shift, lang, d))
    return crops


# ---------------------------------------------------------------- packing and PNG

def pack(sizes):
    """sizes: [(key, w, h)] -> (W, H, {key: (x, y)}). Shelf packing, fixed order;
    the width with the smallest area wins (ties: the narrower)."""
    order = sorted(sizes, key=lambda s: (-s[2], -s[1], s[0]))
    maxw = max(s[1] for s in sizes)
    best = None
    for W in range(max(64, (maxw + 7) // 8 * 8), 2049, 8):
        x = y = shelf = 0
        pos = {}
        for key, w, h in order:
            if x + w > W:
                y += shelf
                x = shelf = 0
            if shelf == 0:
                shelf = h
            pos[key] = (x, y)
            x += w
        H = y + shelf
        cand = (W * H, W, H, pos)
        if best is None or cand[:2] < best[:2]:
            best = cand
    return best[1], best[2], best[3]


def png_bytes(im):
    """The smaller of RGB and an exact palette (only when the picture has at most 256 colours)."""
    outs = []
    b = io.BytesIO()
    im.save(b, 'PNG', optimize=True)
    outs.append(b.getvalue())
    colors = im.getcolors(256)
    if colors is not None:
        cols = sorted(c for _, c in colors)
        flat = [v for c in cols for v in c]
        lut = {bytes(c): i for i, c in enumerate(cols)}
        data = im.tobytes()
        p = Image.frombytes('P', im.size, bytes(lut[data[i:i + 3]] for i in range(0, len(data), 3)))
        p.putpalette(flat)
        if p.convert('RGB').tobytes() != data:
            raise Fail('palette conversion is not exact')
        b = io.BytesIO()
        p.save(b, 'PNG', optimize=True)
        outs.append(b.getvalue())
    return min(outs, key=lambda o: (len(o), o))


def make_atlas(crops_by_lang, keys, langs):
    """One layout for all the given languages. Pieces identical in every language
    share their place. Returns ({lang: png bytes}, {key: [sx, sy, w, h]})."""
    canon = {}
    first_of = {}
    for k in keys:
        sig = tuple((crops_by_lang[l][k][0].size, crops_by_lang[l][k][0].tobytes()) for l in langs)
        if sig in first_of:
            canon[k] = first_of[sig]
        else:
            first_of[sig] = k
            canon[k] = k
    uniq = [k for k in keys if canon[k] == k]
    sizes = [(k, crops_by_lang[langs[0]][k][0].width, crops_by_lang[langs[0]][k][0].height) for k in uniq]
    W, H, pos = pack(sizes)
    pngs = {}
    for l in langs:
        im = Image.new('RGB', (W, H), (0, 0, 0))
        for k in uniq:
            im.paste(crops_by_lang[l][k][0], pos[k])
        pngs[l] = (png_bytes(im), im)
    table = {}
    for k in keys:
        c = canon[k]
        x, y = pos[c]
        img = crops_by_lang[langs[0]][k][0]
        table[k] = [x, y, img.width, img.height]
    return pngs, table


# ---------------------------------------------------------------- hit rectangles

def hit_rects(c, measured_slider_x):
    def dots(page):
        rs = []
        for i in range(len(PAGES)):
            r = c['%s.dot%d' % (page, i)]
            w, h = max(16, r[2]), max(24, r[3])
            rs.append([r[0] + r[2] // 2 - w // 2, r[1] + r[3] // 2 - h // 2, w, h])
        return rs
    sl = c['slider']
    hit = {
        'main': {
            'minus': c['minus'][:4], 'plus': c['plus'][:4], 'boost': c['boost'][:4],
            'mode': c['mode'][:4], 'profile': c['profile'][:4],
            'listItems': [c['item%d' % i][:4] for i in range(3)], 'list': c['list'][:4],
            'dots': dots('main'),
        },
        'performance': {'dots': dots('performance')},
        'settings': {
            'slider': [sl[0] - sl[4], sl[1] - sl[4], sl[2] + 2 * sl[4], sl[3] + 2 * sl[4]],
            'sliderX': measured_slider_x,
            'switch': c['switch'][:4],
            'startMinus': c['startMinus'][:4], 'startPlus': c['startPlus'][:4],
            'endMinus': c['endMinus'][:4], 'endPlus': c['endPlus'][:4],
            'lang': c['lang'][:4],
            'dots': dots('settings'),
        },
        'network': {
            'netswitch': c['netswitch'][:4], 'setup': c['setupbtn'][:4],
            # while the message is shown its shade takes every press: only its buttons react
            'msgCancel': c['msgbtn0'][:4], 'msgOff': c['msgbtn1'][:4],
            'dots': dots('network'),
        },
    }
    # the grown dots overlap neither each other nor another pressable thing of their page
    for page, h in hit.items():
        rects = [(n, r) for n, r in h.items() if n not in ('dots', 'sliderX', 'listItems', 'list', 'msgCancel', 'msgOff')]
        for i, d in enumerate(h['dots']):
            for j, e in enumerate(h['dots']):
                if i < j and r_meets(d, e):
                    raise Fail('%s: dots %d and %d overlap' % (page, i, j))
            for n, r in rects:
                if r_meets(d, r):
                    raise Fail('%s: dot %d overlaps %s' % (page, i, n))
    return hit


def slider_value(x, sx):
    """js/sim.js sliderValue() (lv_slider.c update_knob_pos())."""
    x5, x100 = sx
    w = x100 - x5
    num = (x - x5) * 95 + w // 2
    v = int(num / w) + 5        # C / JS Math.trunc
    return max(5, min(100, v))


def knob_centres(frames, start, c):
    """Knob centre x for every value: the white knob in the slider band, LVGL's
    centre (left + width / 2)."""
    sl = c['slider']
    out = {}
    for v in BRIGHT:
        im = frames[state_id(make_state(start, page='settings', bri=v))]
        band = im.crop((sl[0], sl[1] - sl[4], sl[0] + sl[2], sl[1] + sl[3] + sl[4]))
        r, g, b = band.split()
        white = ImageChops.multiply(ImageChops.multiply(r.point(lambda p: 255 if p >= 250 else 0),
                                                        g.point(lambda p: 255 if p >= 250 else 0)),
                                    b.point(lambda p: 255 if p >= 250 else 0))
        bb = white.getbbox()
        if bb is None:
            raise Fail('no knob found at brightness %d' % v)
        out[v] = (sl[0] + bb[0], bb[2] - bb[0])
    widths = {w for _, w in out.values()}
    if len(widths) != 1:
        raise Fail('knob width changes with the value: %s' % sorted(widths))
    w = widths.pop()
    return {v: x + w // 2 for v, (x, _) in out.items()}, w


def firmware_taps(r, c, centres):
    """Tap the slider at each knob centre in the renderer; the value the firmware sets."""
    sl = c['slider']
    y = sl[1] + sl[3] // 2
    lines = ['1000 call ' + x for x in r.setup] + ['1000 call goto settings']
    t = 1100
    for v in BRIGHT:
        # from another value, so that the tap has to set it
        lines += ['%d call bri %d' % (t, 100 if v < 53 else 5), '%d touch %d %d' % (t + 10, centres[v], y),
                  '%d release' % (t + 20), '%d brightness' % (t + 80)]
        t += SLOT_MS
    lines.append('%d end' % t)
    out, d = r.run(lines, 'slider-taps')
    shutil.rmtree(d)
    vals = [int(m.group(1)) for m in re.finditer(r'^\[check\] t=\d+ brightness sets \d+ saves \d+ value (\d+)$', out, re.M)]
    if len(vals) != len(BRIGHT):
        raise Fail('slider taps: %d answers for %d taps' % (len(vals), len(BRIGHT)))
    return dict(zip(BRIGHT, vals))


# ---------------------------------------------------------------- main

def write_json(path, data):
    def enc(o, ind):
        pad = ' ' * ind
        if isinstance(o, dict):
            if all(isinstance(v, list) and all(not isinstance(e, (list, dict)) for e in v) for v in o.values()) and len(o) > 8:
                items = ['%s  %s: %s' % (pad, json.dumps(k), json.dumps(v, separators=(',', ':'))) for k, v in o.items()]
            else:
                items = ['%s  %s: %s' % (pad, json.dumps(k), enc(v, ind + 2)) for k, v in o.items()]
            return '{\n' + ',\n'.join(items) + '\n' + pad + '}'
        return json.dumps(o, separators=(', ', ': '))
    path.write_text(enc(data, 0) + '\n')


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--lvgl', help='folder of the LVGL 9.1.0 sources (default: the renderer\'s own default)')
    ap.add_argument('--work', help='work folder for scripts and frames (default: a temporary folder, removed)')
    ap.add_argument('--out', default=str(OUT_DEFAULT), help='output folder (default: website/assets/sim)')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 2, help='renderer runs in parallel')
    args = ap.parse_args(argv)

    tmp = None
    work = args.work
    if not work:
        tmp = tempfile.mkdtemp(prefix='render_sim-')
        work = tmp
    Path(work).mkdir(parents=True, exist_ok=True)
    try:
        return run(args, work)
    except Fail as e:
        print('render_sim: FAIL: %s' % e, file=sys.stderr)
        return 1
    finally:
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)


def run(args, work):
    r = Renderer(args.lvgl, work, max(1, args.jobs))
    print('building the renderer')
    r.build()
    r.read_setup()
    start, base = r.site_check()
    print('start state of the base pictures:', state_id(start))
    c = r.read_coords('en')
    for lang in LANGS[1:]:
        cl = r.read_coords(lang)
        diffs = sorted(k for k in set(c) | set(cl) if k not in LABEL_NAMES and c.get(k) != cl.get(k))
        if diffs:
            raise Fail('coords differ in %s: %s' % (lang, diffs))
    r.coords = c

    groups, dx = build_groups(start, c, LANGS)
    states = [s for g in groups for s in g.states(LANGS)]
    print('rendering %d piece states' % len({state_id(s) for s in states}))
    starts = [make_state(start, page=page, lang=lang) for lang in LANGS for page in PAGES]
    frames = r.render(states + starts)
    # the start state, rendered the way the pieces are, equals the base pictures
    for st in starts:
        if diff_box(frames[state_id(st)], base[(st['page'], st['lang'])]) is not None:
            raise Fail('the start state on %s/%s differs from the base picture' % (st['page'], st['lang']))
    crops = cut_groups(groups, frames, base, LANGS)

    # slider: knob centre for every value, and the value js/sim.js computes there
    centres, knob_w = knob_centres(frames, start, c)
    sx = [centres[5], centres[100]]
    bad = [(v, centres[v], slider_value(centres[v], sx)) for v in BRIGHT if slider_value(centres[v], sx) != v]
    if bad:
        raise Fail('slider: value at the knob centre differs from js/sim.js sliderValue(): %s' % bad[:10])
    # and the firmware: a tap at the knob centre of v sets v
    taps = firmware_taps(r, c, centres)
    bad = [(v, got) for v, got in taps.items() if got != v]
    if bad:
        raise Fail('slider: a tap at the knob centre gives another value in the firmware: %s' % bad[:10])
    sl = c['slider']
    # the firmware's own indicator: x1 + pad (16) .. x2 - pad
    print('slider: knob %d px, centre at 5 %% = %d, at 100 %% = %d (slider %s)' % (knob_w, sx[0], sx[1], sl[:4]))

    # every rendered state composes back to its frame
    allst = {state_id(s): s for s in states}
    extra = proof_states(start)
    print('rendering %d check states' % len(extra))
    frames.update(r.render(extra))
    for s in extra:
        allst[state_id(s)] = s
    nbad = 0
    for k, st in allst.items():
        im = compose(st, base, crops, dx)
        d = diff_box(im, frames[k])
        if d is not None:
            nbad += 1
            if nbad <= 10:
                print('  mismatch in %s at %s' % (k, d), file=sys.stderr)
    if nbad:
        raise Fail('%d of %d states do not compose back to their frame' % (nbad, len(allst)))
    print('composition check: %d states, 0 differing pixels' % len(allst))

    hit = hit_rects(c, sx)

    # atlases
    common_keys = [k for g in groups if g.scope == 'common' for k, _, _ in g.members]
    lang_keys = [k for g in groups if g.scope == 'lang' for k, _, _ in g.members]
    pos_of = {k: g.rect for g in groups for k, _, _ in g.members}
    cpng, ctab = make_atlas({'en': crops['en']}, common_keys, ['en'])
    lpng, ltab = make_atlas(crops, lang_keys, LANGS)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    files = {'atlas-common.png': cpng['en'][0]}
    for l in LANGS:
        files['atlas-%s.png' % l] = lpng[l][0]
    for n, data in files.items():
        (out / n).write_bytes(data)
    pieces = {
        'common': {k: ctab[k] + pos_of[k][:2] for k in common_keys},
        'lang': {k: ltab[k] + pos_of[k][:2] for k in lang_keys},
    }
    manifest = {
        'version': 1,
        'size': SIZE,
        'langs': LANGS,
        'pages': PAGES,
        'atlases': dict([('common', 'atlas-common.png')] + [(l, 'atlas-%s.png' % l) for l in LANGS]),
        'pieces': pieces,
        'hit': hit,
        'draw': {'timeEndDx': dx},
        'start': {'speed': start['speed'], 'mode': start['mode'], 'temp': start['temp'],
                  'profile': start['profile'],
                  'brightness': start['bri'],
                  'night': {'on': start['on'], 'start': start['start'], 'end': start['end']},
                  'wifi': start['wifi']},
    }
    write_json(out / 'sim.json', manifest)

    # the written atlases give the same pieces
    for n, lang_set in [('atlas-common.png', ['en'])] + [('atlas-%s.png' % l, [l]) for l in LANGS]:
        im = Image.open(out / n).convert('RGB')
        tab = pieces['common'] if n == 'atlas-common.png' else pieces['lang']
        for k, (x, y, w, h, _, _) in tab.items():
            if diff_box(im.crop((x, y, x + w, y + h)), crops[lang_set[0]][k][0]) is not None:
                raise Fail('%s: piece %s does not read back' % (n, k))
    total = 0
    print('groups (rectangle x, y, w, h; changing pixels):')
    for g in groups:
        print('  %-10s %-6s %-8s rect %-20s raw %s' % (g.name, g.scope, g.page, g.rect, g.raw))
    for n in sorted(files):
        total += len(files[n])
        print('  %-18s %7d bytes' % (n, len(files[n])))
    print('  %-18s %7d bytes' % ('total', total))
    print('renderer runs: %d; wrote %s' % (r.n_runs, out))
    return 0


if __name__ == '__main__':
    sys.exit(main())
