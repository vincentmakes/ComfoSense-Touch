#!/usr/bin/env python3
"""Tests of tools/stamp_assets.py.

Usage: python3 tools/test_stamp_assets.py

The tests build made-up sites in a temporary folder:
  - asset_version(): the same tree gives the same version (also a copy made
    in another folder); one changed byte, a renamed file and an added file
    each give another version; it is 10 hex digits;
  - the run on a made-up page: <html> gets data-asset-version, img src, the
    two candidates of an img srcset and a source srcset get ?v=<version>,
    the ../assets/ form of a page in a subfolder too; a link href (favicon,
    font preload), an absolute og:image, an address outside assets/ and
    the CSS and JS files are left alone;
  - every failure (no <html> start tag, two of them, data-asset-version
    already there, an address with a query, a missing file under assets/)
    gives exit code 1, a line on stderr and no file changed (all pages of
    the site, also the good ones); a second run on a stamped site fails.
Exit 0 when all pass. Python 3, standard library only.
"""

import hashlib
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
STAMP = os.path.join(HERE, 'stamp_assets.py')
sys.path.insert(0, HERE)
from stamp_assets import asset_version  # noqa: E402

passed = 0
failed = []


def check(name, ok, detail=''):
    global passed
    if ok:
        passed += 1
    else:
        failed.append(f'{name}: {detail}')


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    mode = 'wb' if isinstance(data, bytes) else 'w'
    with open(path, mode, **({} if isinstance(data, bytes) else {'encoding': 'utf-8', 'newline': ''})) as fh:
        fh.write(data)


def read(path):
    with open(path, encoding='utf-8', newline='') as fh:
        return fh.read()


MAIN = """<!DOCTYPE html>
<html lang="en">
<head>
  <meta property="og:image" content="https://example.org/assets/og.png">
  <link rel="icon" href="assets/favicon.svg">
  <link rel="preload" href="assets/fonts/f.woff2" as="font" crossorigin>
  <link rel="stylesheet" href="css/site.css">
</head>
<body>
  <img class="viewer-still" src="assets/stills/a.png" alt="A" width="10">
  <picture>
    <source type="image/webp" srcset="assets/photos/p-800.webp 800w, assets/photos/p.webp 1600w" sizes="100vw">
    <img src='assets/photos/p.jpg' srcset="assets/photos/p-800.jpg 800w,assets/photos/p.jpg 1600w" alt="P">
  </picture>
  <img src="pictures/outside.png" alt="not under assets">
  <img src="data:image/gif;base64,R0lGODlhAQABAAAAACw=" alt="">
  <a href="assets/stills/a.png">link, not stamped</a>
  <script type="module" src="js/app.js"></script>
</body>
</html>
"""

SUB = """<!DOCTYPE html>
<html lang="en"><head><link rel="icon" href="../assets/favicon.svg"></head>
<body><img src="../assets/stills/a.png" alt=""><img src="/assets/photos/p.jpg" alt=""></body></html>
"""

CSS = "body { background: url(../assets/stills/a.png); }\n"
JS = "const a = '../assets/stills/a.png';\n"


def make_site(root):
    files = {
        'assets/og.png': b'og',
        'assets/favicon.svg': b'<svg/>',
        'assets/fonts/f.woff2': b'font',
        'assets/stills/a.png': b'\x89PNG still a',
        'assets/photos/p.jpg': b'jpg',
        'assets/photos/p-800.jpg': b'jpg800',
        'assets/photos/p.webp': b'webp',
        'assets/photos/p-800.webp': b'webp800',
        'pictures/outside.png': b'outside',
    }
    for rel, data in files.items():
        write(os.path.join(root, rel), data)
    write(os.path.join(root, 'index.html'), MAIN)
    write(os.path.join(root, 'install', 'index.html'), SUB)
    write(os.path.join(root, 'css', 'site.css'), CSS)
    write(os.path.join(root, 'js', 'app.js'), JS)


def snapshot(root):
    out = {}
    for dirpath, _, files in os.walk(root):
        for name in files:
            full = os.path.join(dirpath, name)
            with open(full, 'rb') as fh:
                out[os.path.relpath(full, root)] = hashlib.sha256(fh.read()).hexdigest()
    return out


def run(root):
    p = subprocess.run([sys.executable, STAMP, root], capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def test_version(tmp):
    a = os.path.join(tmp, 'v1')
    make_site(a)
    v = asset_version(a)
    check('version: 10 hex digits', len(v) == 10 and all(c in '0123456789abcdef' for c in v), v)
    check('version: same tree twice', asset_version(a) == v)
    b = os.path.join(tmp, 'other', 'place')
    shutil.copytree(a, b)
    check('version: a copy elsewhere', asset_version(b) == v)
    # files outside assets/ do not count
    write(os.path.join(b, 'index.html'), 'changed')
    check('version: a page change does not count', asset_version(b) == v)

    c = os.path.join(tmp, 'v-byte')
    shutil.copytree(a, c)
    write(os.path.join(c, 'assets/stills/a.png'), b'\x89PNG still b')
    check('version: one changed byte', asset_version(c) != v)

    d = os.path.join(tmp, 'v-rename')
    shutil.copytree(a, d)
    os.rename(os.path.join(d, 'assets/photos/p.jpg'), os.path.join(d, 'assets/photos/q.jpg'))
    check('version: a renamed file', asset_version(d) != v)

    e = os.path.join(tmp, 'v-add')
    shutil.copytree(a, e)
    write(os.path.join(e, 'assets/new.txt'), b'')
    check('version: an added (empty) file', asset_version(e) != v)

    f = os.path.join(tmp, 'v-move')
    shutil.copytree(a, f)
    os.makedirs(os.path.join(f, 'assets/x'))
    os.rename(os.path.join(f, 'assets/og.png'), os.path.join(f, 'assets/x/og.png'))
    check('version: a file moved to another folder', asset_version(f) != v)


def test_rewrite(tmp):
    root = os.path.join(tmp, 'site')
    make_site(root)
    v = asset_version(root)
    code, out, err = run(root)
    check('run: exit 0', code == 0, err)
    check('run: one line with the version and the counts',
          out.strip() == f'stamp_assets: version {v}, addresses stamped: index.html 6, install/index.html 2',
          out)
    main = read(os.path.join(root, 'index.html'))
    expect = (MAIN
              .replace('<html lang="en">', f'<html lang="en" data-asset-version="{v}">')
              .replace('src="assets/stills/a.png"', f'src="assets/stills/a.png?v={v}"')
              .replace('assets/photos/p-800.webp 800w, assets/photos/p.webp 1600w',
                       f'assets/photos/p-800.webp?v={v} 800w, assets/photos/p.webp?v={v} 1600w')
              .replace("src='assets/photos/p.jpg'", f"src='assets/photos/p.jpg?v={v}'")
              .replace('assets/photos/p-800.jpg 800w,assets/photos/p.jpg 1600w',
                       f'assets/photos/p-800.jpg?v={v} 800w,assets/photos/p.jpg?v={v} 1600w'))
    check('main page: exactly the expected changes', main == expect, main)
    check('main page: link href, og:image, <a>, outside, data: untouched',
          'href="assets/favicon.svg"' in main and 'href="assets/fonts/f.woff2"' in main
          and 'content="https://example.org/assets/og.png"' in main
          and '<a href="assets/stills/a.png">' in main and 'src="pictures/outside.png"' in main
          and 'src="data:image/gif' in main)
    sub = read(os.path.join(root, 'install', 'index.html'))
    check('subfolder page: ../assets/ and /assets/ stamped, link left',
          sub == SUB.replace('<html lang="en">', f'<html lang="en" data-asset-version="{v}">')
          .replace('src="../assets/stills/a.png"', f'src="../assets/stills/a.png?v={v}"')
          .replace('src="/assets/photos/p.jpg"', f'src="/assets/photos/p.jpg?v={v}"'), sub)
    check('CSS untouched', read(os.path.join(root, 'css', 'site.css')) == CSS)
    check('JS untouched', read(os.path.join(root, 'js', 'app.js')) == JS)

    before = snapshot(root)
    code, out, err = run(root)
    check('second run: exit 1', code == 1, out)
    check('second run: says so', 'already has data-asset-version' in err, err)
    check('second run: no file changed', snapshot(root) == before)


def failure_case(tmp, name, change, message):
    root = os.path.join(tmp, 'fail-' + name)
    make_site(root)
    change(root)
    before = snapshot(root)
    code, out, err = run(root)
    check(f'{name}: exit 1', code == 1, f'{code} {out} {err}')
    check(f'{name}: message', message in err, err)
    check(f'{name}: no output line on stdout', out == '', out)
    check(f'{name}: no file changed', snapshot(root) == before)


def edit_main(old, new):
    def change(root):
        p = os.path.join(root, 'index.html')
        text = read(p)
        assert old in text, old
        write(p, text.replace(old, new, 1))
    return change


def test_failures(tmp):
    failure_case(tmp, 'no html tag', edit_main('<html lang="en">', ''), '0 <html> start tags')
    failure_case(tmp, 'two html tags', edit_main('<body>', '<body><html>'), '2 <html> start tags')
    failure_case(tmp, 'attribute already there',
                 edit_main('<html lang="en">', '<html lang="en" data-asset-version="0123456789">'),
                 'already has data-asset-version')
    failure_case(tmp, 'query in src', edit_main('src="assets/stills/a.png"', 'src="assets/stills/a.png?x=1"'),
                 'already has a query')
    failure_case(tmp, 'query in srcset', edit_main('assets/photos/p.webp 1600w', 'assets/photos/p.webp?v=1 1600w'),
                 'already has a query')
    failure_case(tmp, 'missing file', edit_main('src="assets/stills/a.png"', 'src="assets/stills/gone.png"'),
                 'points to a missing file')

    # a problem in the second page leaves the first (good) page unchanged too
    def bad_sub(root):
        p = os.path.join(root, 'install', 'index.html')
        write(p, read(p).replace('../assets/stills/a.png', '../assets/stills/gone.png'))
    failure_case(tmp, 'missing file in the subfolder page', bad_sub, 'install/index.html')


def main():
    with tempfile.TemporaryDirectory() as tmp:
        test_version(tmp)
        test_rewrite(tmp)
        test_failures(tmp)
    if failed:
        print(f'test_stamp_assets: {len(failed)} failed, {passed} passed', file=sys.stderr)
        for f in failed:
            print('  ' + f, file=sys.stderr)
        return 1
    print(f'test_stamp_assets: ok, {passed} checks passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
