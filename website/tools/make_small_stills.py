#!/usr/bin/env python3
"""Smaller copies of the hero's still picture, for srcset.

The stills (tools/render_stills.js) are 1040 x 1040. The hero of the main page
shows its still at most 663 CSS pixels wide, so a screen with one device pixel
per CSS pixel (most computers) and a phone with less than two get a copy of
SMALL_WIDTH pixels instead: about 53 KB instead of 85 KB for the first picture
of the page. Sharper screens keep the 1040 one.

The Screens viewer and the wall device card show the same picture. They carry
the hero's srcset AND its sizes, word for word, although they are smaller on
the page: so the browser picks the same file for all three and fetches one.
With their own sizes a screen in between (a laptop at 125 %) would fetch the
large file for the hero and the small one for the others: more than before.
tools/check_site.py fails when the three differ. The other stills (other
pictures, below the first screen, loaded lazily) have no smaller copy.

  assets/stills/wall-main.png       ->  assets/stills/wall-main-700.png
  assets/stills/wall-main-<lang>.png ->  assets/stills/wall-main-<lang>-700.png

Usage: python3 tools/make_small_stills.py [--check]
  no argument: writes the copy of every hero still that exists
  --check: writes nothing; exit 1 when a copy is missing or has another size

Needs Pillow (not in CI: the copies are committed; tools/check_site.py checks
that the files named in the page's srcset exist and have the width they say).
tools/render_stills.js runs this after it rendered a hero still. A new still
needs a new copy: the copy is made from the picture, nothing else.
"""
import os
import re
import sys

SMALL_WIDTH = 700
HERO = 'wall-main'
STILLS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'assets', 'stills')
SOURCE = re.compile(r'^%s(-[a-z]{2})?\.png$' % re.escape(HERO))


def small_name(name):
    return name[:-len('.png')] + '-%d.png' % SMALL_WIDTH


def sources():
    return sorted(n for n in os.listdir(STILLS) if SOURCE.match(n))


def main(argv):
    check = argv[1:] == ['--check']
    if argv[1:] and not check:
        print(__doc__)
        return 2
    try:
        from PIL import Image
    except ImportError:
        print('make_small_stills.py: needs Pillow (pip install pillow)')
        return 1
    names = sources()
    if not names:
        print('make_small_stills.py: no %s*.png in %s' % (HERO, STILLS))
        return 1
    problems = []
    for name in names:
        src = os.path.join(STILLS, name)
        out = os.path.join(STILLS, small_name(name))
        with Image.open(src) as im:
            im.load()
            height = round(im.height * SMALL_WIDTH / im.width)
            if check:
                if not os.path.isfile(out):
                    problems.append('missing %s' % small_name(name))
                    continue
                with Image.open(out) as small:
                    if small.size != (SMALL_WIDTH, height):
                        problems.append('%s is %d x %d, expected %d x %d'
                                        % (small_name(name), small.width, small.height, SMALL_WIDTH, height))
                continue
            # BOX = the average of the area each new pixel covers. Compared
            # enlarged with LANCZOS and HAMMING: no visible difference, and
            # the file is a third smaller (LANCZOS: 81 KB, as large as the
            # 1040 picture). Pillow resamples RGBA with premultiplied alpha:
            # no dark edge around the device on its transparent background
            im.convert('RGBA').resize((SMALL_WIDTH, height), Image.BOX).save(out, optimize=True)
            print('wrote', small_name(name), os.path.getsize(out), 'bytes (from', os.path.getsize(src), 'bytes)')
    for p in problems:
        print('make_small_stills.py:', p)
    if check and not problems:
        print('make_small_stills.py: ok, %d small still(s)' % len(names))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
