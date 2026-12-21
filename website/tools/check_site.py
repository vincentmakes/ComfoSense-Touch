#!/usr/bin/env python3
"""Check a built site folder for missing local files.

Usage: python3 tools/check_site.py _site

Fails (exit 1) when a local file is referenced but missing:
  - from every .html page of the site (index.html, install/index.html, ...):
    href, src, srcset, and url() in inline styles, resolved from the page's
    own folder;
  - from every CSS file under css/: url(...) and @import;
  - from the JS files under js/ (not js/vendor/): any quoted relative path
    ending in .js, .json, .png, .svg, .jpg or .webp. A path with a folder is
    resolved from the page (or from the module for ./ and ../); a bare file
    name, which the code joins to a folder held in a variable, must exist
    somewhere in the site;
and when a JSON file under assets/models/ does not parse.
The screen pictures are loaded by a computed path ('screens/' + page + '-'
+ lang + '.png'): the PAGES and LANGS arrays are read from js/devices.js
and every assets/screens/<page>-<lang>.png must exist. An og:image or
twitter:image address on the page's own canonical host must point to a
file in the site (every page). index.html and install/index.html must exist.
The install page: js/install.js names the vendored ESP Web Tools folder
(js/vendor/esp-web-tools-<version>/); it must exist with the entry file
install.js names, its LICENSE and THIRD-PARTY-NOTICES.txt, and some .js
file of it must have ewt-install-dialog, ewt-page-message, class="icon" and
every emoji key of DIALOG_ICONS in js/install.js (the dialog pictures; the
table must be readable). When firmware/
exists (build with FIRMWARE_DIR, or CF_PAGES=1 and a release with the
files): manifest.json and firmware.json parse, their versions are equal,
the manifest has one build, chip family ESP32-S3, with one part at
offset 0, and that part and the update file exist with the size and sha256
firmware.json gives. Without firmware/ the summary says "no firmware".
The checks below for screen pictures, models and the device demo belong to
the main page (index.html).
The device demo (js/sim.js) needs assets/sim/sim.json: it must parse, every
atlas it names must be a PNG file in assets/sim/ (one for "common" and one
per language), its langs must equal LANGS of js/devices.js, every piece
rectangle [sx, sy, w, h, dx, dy] must lie inside its atlas picture (size
read from the PNG header) and inside the 480 x 480 screen, and hit must have
a table for every page of PAGES with one page dot per page, its pages must
equal PAGES, and the pieces a page needs (PAGE_PIECES: the NETWORK page,
the Wi-Fi off looks of the main and settings pages) must be in the manifest.
Also fails when a page would load something from another host: a script,
stylesheet, preload, preconnect, image or frame with an absolute address in
any .html page, or a url() / @import to another host in the CSS (links to
other sites with <a href> are fine).
Asset version (tools/stamp_assets.py, run by build.sh): every page must
have data-asset-version on <html>, equal to asset_version() of the site
(recomputed here), and every src / srcset address of an <img> or <source>
that points under assets/ must end in ?v=<that version>.
Passes with a one-line summary. Python 3, standard library only.
"""

import hashlib
import json
import os
import re
import struct
import sys
from html.parser import HTMLParser
from urllib.parse import unquote, urlsplit

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stamp_assets import ATTR as ASSET_ATTR, asset_target, asset_version  # noqa: E402

JS_PATH = re.compile(r"""(['"`])((?:\.{1,2}/|/)?[A-Za-z0-9_\-./%]+\.(?:js|json|png|svg|jpg|webp))\1""")
CSS_URL = re.compile(r"""url\(\s*(['"]?)([^'")]+)\1\s*\)""")
CSS_IMPORT = re.compile(r"""@import\s+(['"])([^'"]+)\1""")
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'
SIM_SCREEN = 480  # the device demo's screen, 480 x 480 pixels
# Pieces and hit areas js/sim.js needs on a page (pieceList(), hitTest()),
# beyond the dots: a page whose pieces are missing fails here, not in the browser
PAGE_PIECES = {
    'main': ['wifiicon_on', 'wifiicon_off'],
    'settings': ['devinfo_on', 'devinfo_off'],
    'network': ['net_on', 'net_off', 'nettime_net', 'nettime_unit', 'portal']
               + ['closes%02d' % m for m in range(1, 11)]
               + ['setup_start_p', 'setup_stop_p', 'msg', 'msgportalL', 'msgportalR', 'msg_cancel_p', 'msg_off_p'],
}
PAGE_HITS = {'network': ['netswitch', 'setup', 'msgCancel', 'msgOff']}


def is_local(ref):
    ref = ref.strip()
    if not ref or ref.startswith('#'):
        return False
    parts = urlsplit(ref)
    if parts.scheme or parts.netloc or ref.startswith('//'):
        return False
    return True


def resolve(site, base_dir, ref):
    """Path on disk for a reference made from a file in base_dir."""
    path = unquote(urlsplit(ref.strip()).path)
    if not path:
        return None
    if path.startswith('/'):
        full = os.path.join(site, path.lstrip('/'))
    else:
        full = os.path.join(base_dir, path)
    full = os.path.normpath(full)
    if full.endswith(os.sep) or os.path.isdir(full):
        full = os.path.join(full, 'index.html')
    return full


class RefParser(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.refs = []
        self.inline_css = []
        self.external = []
        self.canonical = None
        self.meta_images = []
        self.html_tags = []    # (line, value of data-asset-version or None)
        self.image_refs = []   # (line, tag, address) of <img> / <source> src, srcset

    def handle_starttag(self, tag, attrs):
        a0 = dict(attrs)
        if tag == 'html':
            self.html_tags.append((self.getpos()[0], a0.get(ASSET_ATTR)))
        if tag in ('img', 'source'):
            if tag == 'img' and a0.get('src'):
                self.image_refs.append((self.getpos()[0], tag, a0['src'].strip()))
            for item in (a0.get('srcset') or '').split(','):
                if item.strip():
                    self.image_refs.append((self.getpos()[0], tag, item.split()[0]))
        if tag == 'link' and (a0.get('rel') or '').lower() == 'canonical' and a0.get('href'):
            self.canonical = a0['href'].strip()
        if tag == 'meta' and (a0.get('property') or a0.get('name')) in ('og:image', 'twitter:image') and a0.get('content'):
            self.meta_images.append((self.getpos()[0], a0.get('property') or a0.get('name'), a0['content'].strip()))
        # resources the browser fetches by itself (not <a> links, not meta)
        if tag in ('script', 'img', 'source', 'iframe', 'video', 'audio', 'link'):
            a = dict(attrs)
            rel = (a.get('rel') or '').lower()
            if tag != 'link' or rel in ('stylesheet', 'preload', 'preconnect', 'dns-prefetch',
                                        'modulepreload', 'prefetch', 'icon', 'manifest'):
                for key in ('src', 'href', 'srcset'):
                    value = (a.get(key) or '').strip()
                    if value and not is_local(value.split()[0]) and not value.startswith(('#', 'data:')):
                        self.external.append((self.getpos()[0], value))
        for name, value in attrs:
            if value is None:
                continue
            if name in ('href', 'src'):
                # <use href="#..."> and in-page anchors are skipped by is_local
                self.refs.append((self.getpos()[0], value))
            elif name in ('srcset', 'imagesrcset'):
                for item in value.split(','):
                    item = item.strip()
                    if item:
                        self.refs.append((self.getpos()[0], item.split()[0]))
            elif name == 'style':
                self.inline_css.append((self.getpos()[0], value))

    def handle_data(self, data):
        if self.lasttag == 'style':
            self.inline_css.append((self.getpos()[0], data))


def png_size(path):
    """(width, height) from a PNG file's IHDR header, or None."""
    try:
        with open(path, 'rb') as fh:
            head = fh.read(24)
    except OSError:
        return None
    if len(head) < 24 or head[:8] != PNG_SIGNATURE or head[12:16] != b'IHDR':
        return None
    return struct.unpack('>II', head[16:24])


def check_sim(site, arrays, problems):
    """Checks assets/sim/sim.json, the manifest of the device demo (js/sim.js).

    Fails when it is missing or does not parse, when an atlas it names is
    missing or not a PNG, when its langs differ from LANGS of js/devices.js,
    when a piece [sx, sy, w, h, dx, dy] lies outside its atlas picture or
    outside the screen, or when hit lacks a page of PAGES.
    Returns the number of piece rectangles checked."""
    rel = 'assets/sim/sim.json'
    path = os.path.join(site, rel)
    if not os.path.isfile(path):
        problems.append(f'{rel}: missing (manifest of the device demo, js/sim.js)')
        return 0
    try:
        with open(path, encoding='utf-8') as fh:
            sim = json.load(fh)
    except (ValueError, UnicodeDecodeError) as exc:
        problems.append(f'{rel}: not valid JSON ({exc})')
        return 0
    if not isinstance(sim, dict):
        problems.append(f'{rel}: not a JSON object')
        return 0

    langs = sim.get('langs')
    if arrays.get('LANGS') and langs != arrays['LANGS']:
        problems.append(f'{rel}: langs {langs} differ from LANGS {arrays["LANGS"]} of js/devices.js')
    if not isinstance(langs, list):
        langs = []

    # Atlas sizes; "common" serves pieces.common, every language pieces.lang
    atlases = sim.get('atlases')
    if not isinstance(atlases, dict) or not atlases:
        problems.append(f'{rel}: "atlases" missing or empty')
        atlases = {}
    sizes = {}
    for key, name in sorted(atlases.items()):
        atlas_rel = f'assets/sim/{name}'
        atlas = os.path.normpath(os.path.join(site, 'assets', 'sim', str(name)))
        if not os.path.isfile(atlas):
            problems.append(f'{rel}: missing atlas {atlas_rel} (atlases.{key})')
            continue
        size = png_size(atlas)
        if size is None:
            problems.append(f'{rel}: atlas {atlas_rel} (atlases.{key}) is not a PNG file')
            continue
        sizes[key] = size
    for key in ['common'] + langs:
        if key not in atlases:
            problems.append(f'{rel}: no atlas for "{key}" in atlases')

    # Piece rectangles: inside their atlas picture and inside the screen
    count = 0
    tables = sim.get('pieces')
    if not isinstance(tables, dict):
        problems.append(f'{rel}: "pieces" missing')
        tables = {}
    for table, atlas_keys in (('common', ['common']), ('lang', langs)):
        entries = tables.get(table)
        if not isinstance(entries, dict):
            problems.append(f'{rel}: pieces.{table} missing')
            continue
        for key, r in sorted(entries.items()):
            count += 1
            where = f'{rel}: piece {table}.{key} {r}'
            if (not isinstance(r, list) or len(r) != 6
                    or not all(isinstance(v, int) and not isinstance(v, bool) for v in r)):
                problems.append(f'{where} is not [sx, sy, w, h, dx, dy] (six integers)')
                continue
            sx, sy, w, h, dx, dy = r
            if w <= 0 or h <= 0:
                problems.append(f'{where} is empty')
                continue
            if dx < 0 or dy < 0 or dx + w > SIM_SCREEN or dy + h > SIM_SCREEN:
                problems.append(f'{where} lies outside the {SIM_SCREEN} x {SIM_SCREEN} screen')
            outside = [f'{atlases[k]} ({sizes[k][0]} x {sizes[k][1]})' for k in atlas_keys
                       if k in sizes and (sx < 0 or sy < 0
                                          or sx + w > sizes[k][0] or sy + h > sizes[k][1])]
            if outside:
                problems.append(f'{where} lies outside atlas {", ".join(outside)}')

    # Hit areas: one table per page of js/devices.js
    hit = sim.get('hit')
    if not isinstance(hit, dict):
        hit = {}
    pages = arrays.get('PAGES', [])
    if pages and sim.get('pages') != pages:
        problems.append(f'{rel}: pages {sim.get("pages")} differ from PAGES {pages} of js/devices.js')
    for page in pages:
        h = hit.get(page)
        if not isinstance(h, dict):
            problems.append(f'{rel}: hit has no page "{page}" (PAGES of js/devices.js)')
            continue
        dots = h.get('dots')
        if not isinstance(dots, list) or len(dots) != len(pages):
            problems.append(f'{rel}: hit.{page}.dots: {len(dots) if isinstance(dots, list) else "no"} dots for {len(pages)} pages')
        for name in PAGE_HITS.get(page, []):
            r = h.get(name)
            if not (isinstance(r, list) and len(r) == 4):
                problems.append(f'{rel}: hit.{page}.{name} missing (js/sim.js hitTest())')
        for key in PAGE_PIECES.get(page, []):
            if not any(isinstance(tables.get(t), dict) and key in tables[t] for t in ('common', 'lang')):
                problems.append(f'{rel}: no piece {key} for the {page} page (js/sim.js pieceList())')
    return count


def check_page(site, page, check, problems, version):
    """Checks one .html page: local references (from the page's folder),
    loads from another host, og:image / twitter:image on the page's own
    canonical host, the asset version (data-asset-version on <html>, ?v= on
    the <img> / <source> addresses under assets/). Returns the number of
    og:image files checked."""
    source = os.path.relpath(page, site)
    base_dir = os.path.dirname(page)
    parser = RefParser()
    with open(page, encoding='utf-8') as fh:
        parser.feed(fh.read())
    for line, ref in parser.refs:
        check(source, line, base_dir, ref)
    for line, css in parser.inline_css:
        for m in CSS_URL.finditer(css):
            check(source, line, base_dir, m.group(2))
    for line, ref in parser.external:
        problems.append(f'{source}:{line}: loads {ref} from another host')

    # Asset version (tools/stamp_assets.py)
    if len(parser.html_tags) != 1:
        problems.append(f'{source}: {len(parser.html_tags)} <html> start tags, expected one')
    elif parser.html_tags[0][1] != version:
        problems.append(f'{source}:{parser.html_tags[0][0]}: {ASSET_ATTR} is '
                        f'{parser.html_tags[0][1]!r}, the site\'s asset version is {version!r} '
                        '(build with build.sh, it runs tools/stamp_assets.py)')
    for line, tag, ref in parser.image_refs:
        if asset_target(site, base_dir, ref) is None:
            continue
        if urlsplit(ref).query != 'v=' + version:
            problems.append(f'{source}:{line}: <{tag}> {ref} lacks ?v={version}')

    count = 0
    canon_host = urlsplit(parser.canonical).netloc if parser.canonical else None
    for line, key, ref in parser.meta_images:
        parts = urlsplit(ref)
        if parts.netloc and parts.netloc != canon_host:
            continue
        count += 1
        target = os.path.normpath(os.path.join(site, unquote(parts.path).lstrip('/')))
        if not os.path.isfile(target):
            problems.append(f'{source}:{line}: {key} {ref} has no file in the site '
                            f'({os.path.relpath(target, site)})')
    return count


INSTALLER = re.compile(r"""['"]\./vendor/(esp-web-tools-[0-9]+(?:\.[0-9]+)*)/([A-Za-z0-9_.\-]+\.js)['"]""")


def check_installer(site, problems):
    """The vendored ESP Web Tools folder named in js/install.js exists, with
    its entry file, LICENSE and THIRD-PARTY-NOTICES.txt. Returns the folder name or None."""
    rel = 'js/install.js'
    try:
        with open(os.path.join(site, rel), encoding='utf-8') as fh:
            text = fh.read()
    except OSError:
        problems.append(f'{rel}: missing (script of the install page)')
        return None
    found = INSTALLER.findall(text)
    if len(found) != 1:
        problems.append(f"{rel}: expected one './vendor/esp-web-tools-<version>/<file>.js', "
                        f'found {len(found)}')
        return None
    folder, entry = found[0]
    path = os.path.join(site, 'js', 'vendor', folder)
    if not os.path.isdir(path):
        problems.append(f'{rel}: names js/vendor/{folder}/, which is missing')
        return None
    for name in (entry, 'LICENSE', 'THIRD-PARTY-NOTICES.txt'):
        if not os.path.isfile(os.path.join(path, name)):
            problems.append(f'js/vendor/{folder}/{name}: missing')
    check_dialog_names(rel, text, folder, path, problems)
    return folder


# The table of install.js: const DIALOG_ICONS = { '<emoji>': '<name>', ... };
DIALOG_ICONS = re.compile(r"""^const DIALOG_ICONS = \{ ?([^\n{}]*?) ?\};$""", re.M)
DIALOG_ICON = re.compile(r"""'([^'\\\x00-\x7f]+)': '([a-z]+)'""")
DIALOG_NAMES = ('ewt-install-dialog', 'ewt-page-message', 'class="icon"')


def check_dialog_names(rel, text, folder, path, problems):
    """install.js lays pictures over the dialog's emoji (DIALOG_ICONS): every
    name it relies on and every emoji key must still be in a .js file of the
    vendored folder."""
    found = DIALOG_ICONS.findall(text)
    if len(found) != 1:
        problems.append(f'{rel}: expected one line "const DIALOG_ICONS = {{ ... }};", found {len(found)}')
        return
    body = found[0]
    keys = [m.group(1) for m in DIALOG_ICON.finditer(body)]
    if not keys or DIALOG_ICON.sub('', body).replace(',', '').strip():
        problems.append(f"{rel}: DIALOG_ICONS cannot be read (expected '<emoji>': '<name>', ...)")
        return
    sources = []
    for name in sorted(os.listdir(path)):
        if name.endswith('.js'):
            with open(os.path.join(path, name), encoding='utf-8') as fh:
                sources.append(fh.read())
    for needle in DIALOG_NAMES + tuple(keys):
        if not any(needle in src for src in sources):
            shown = needle if needle.isascii() else needle.encode('unicode_escape').decode('ascii')
            problems.append(f'js/vendor/{folder}/: no .js file has {shown} '
                            '(install.js lays pictures over the dialog with it)')


def file_matches(path, size, digest):
    """None when the file has this size and sha256, else what differs."""
    if not os.path.isfile(path):
        return 'missing'
    if os.path.getsize(path) != size:
        return f'{os.path.getsize(path)} bytes, firmware.json says {size}'
    h = hashlib.sha256()
    with open(path, 'rb') as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b''):
            h.update(chunk)
    if h.hexdigest() != str(digest).lower():
        return 'sha256 differs from firmware.json'
    return None


def check_firmware(site, problems):
    """Checks firmware/ (install page) when it exists. Returns its version,
    or None when there is no firmware/ (or it is broken)."""
    folder = os.path.join(site, 'firmware')
    if not os.path.isdir(folder):
        return None
    data = {}
    for name in ('manifest.json', 'firmware.json'):
        try:
            with open(os.path.join(folder, name), encoding='utf-8') as fh:
                data[name] = json.load(fh)
        except OSError:
            problems.append(f'firmware/{name}: missing')
        except (ValueError, UnicodeDecodeError) as exc:
            problems.append(f'firmware/{name}: not valid JSON ({exc})')
    if len(data) != 2:
        return None
    manifest, meta = data['manifest.json'], data['firmware.json']
    if not isinstance(manifest, dict) or not isinstance(meta, dict):
        problems.append('firmware/: manifest.json and firmware.json must be JSON objects')
        return None
    before = len(problems)

    version = meta.get('version')
    if not isinstance(version, str) or manifest.get('version') != version:
        problems.append(f'firmware/: version of manifest.json ({manifest.get("version")!r}) '
                        f'differs from firmware.json ({version!r})')
    entries = {}
    for part in ('factory', 'update'):
        entry = meta.get(part)
        if (not isinstance(entry, dict) or not isinstance(entry.get('file'), str)
                or '/' in entry['file'] or not isinstance(entry.get('size'), int)):
            problems.append(f'firmware/firmware.json: {part} has no file name and size')
            continue
        entries[part] = entry

    builds = manifest.get('builds')
    if not isinstance(builds, list) or len(builds) != 1 or not isinstance(builds[0], dict):
        problems.append('firmware/manifest.json: must have exactly one build')
    else:
        build = builds[0]
        if build.get('chipFamily') != 'ESP32-S3':
            problems.append(f'firmware/manifest.json: chipFamily {build.get("chipFamily")!r} '
                            "is not 'ESP32-S3'")
        parts = build.get('parts')
        if (not isinstance(parts, list) or len(parts) != 1 or not isinstance(parts[0], dict)
                or parts[0].get('offset') != 0 or isinstance(parts[0].get('offset'), bool)):
            problems.append('firmware/manifest.json: must have exactly one part, at offset 0')
        elif 'factory' in entries and parts[0].get('path') != entries['factory']['file']:
            problems.append(f'firmware/manifest.json: part {parts[0].get("path")!r} is not '
                            f'the factory file {entries["factory"]["file"]!r} of firmware.json')

    for part, entry in sorted(entries.items()):
        wrong = file_matches(os.path.join(folder, entry['file']), entry['size'],
                             entry.get('sha256'))
        if wrong:
            problems.append(f'firmware/{entry["file"]} ({part}): {wrong}')

    return version if len(problems) == before else None


def main(argv):
    if len(argv) != 2:
        print('usage: check_site.py <built site folder>', file=sys.stderr)
        return 2
    site = os.path.abspath(argv[1])
    index = os.path.join(site, 'index.html')
    if not os.path.isfile(index):
        print(f'check_site: {index} not found', file=sys.stderr)
        return 1

    problems = []
    checked = 0

    def check(source, line, base_dir, ref):
        nonlocal checked
        if not is_local(ref):
            return
        target = resolve(site, base_dir, ref)
        if target is None:
            return
        checked += 1
        rel = os.path.relpath(target, site)
        if rel.startswith('..'):
            problems.append(f'{source}:{line}: {ref} points outside the site')
        elif not os.path.isfile(target):
            problems.append(f'{source}:{line}: missing {rel}')

    # Every .html page: local references from its own folder, nothing
    # loaded from another host, og:image / twitter:image file
    pages = []
    for dirpath, dirs, files in os.walk(site):
        dirs.sort()
        for name in sorted(files):
            if name.endswith('.html'):
                pages.append(os.path.join(dirpath, name))
    for required in ('index.html', os.path.join('install', 'index.html')):
        if not os.path.isfile(os.path.join(site, required)):
            problems.append(f'{required}: missing')
    version = asset_version(site)
    for page in pages:
        images = check_page(site, page, check, problems, version)  # check() counts too
        checked += images

    # CSS files
    css_dir = os.path.join(site, 'css')
    for dirpath, _, files in os.walk(css_dir):
        for name in sorted(files):
            if not name.endswith('.css'):
                continue
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, site)
            with open(path, encoding='utf-8') as fh:
                for n, text in enumerate(fh, 1):
                    for m in CSS_URL.finditer(text):
                        ref = m.group(2)
                        if ref.startswith('data:'):
                            continue
                        if not is_local(ref):
                            problems.append(f'{rel}:{n}: loads {ref} from another host')
                        check(rel, n, dirpath, ref)
                    for m in CSS_IMPORT.finditer(text):
                        if not is_local(m.group(2)):
                            problems.append(f'{rel}:{n}: loads {m.group(2)} from another host')
                        check(rel, n, dirpath, m.group(2))

    # JS files (own code only). Paths in JS are taken as relative to the page
    # (fetch, img.src, import maps) unless they start with ./ or ../, which
    # resolve from the module itself (import statements, new URL(..., import.meta.url)).
    nonlocal_bare = []
    js_dir = os.path.join(site, 'js')
    vendor = os.path.join(js_dir, 'vendor')
    for dirpath, dirs, files in os.walk(js_dir):
        if os.path.abspath(dirpath).startswith(vendor):
            continue
        for name in sorted(files):
            if not name.endswith('.js'):
                continue
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, site)
            with open(path, encoding='utf-8') as fh:
                for n, text in enumerate(fh, 1):
                    for m in JS_PATH.finditer(text):
                        ref = m.group(2)
                        if '${' in ref or not is_local(ref):
                            continue
                        if '/' not in ref:
                            # A bare file name is joined to a folder held in a
                            # variable (e.g. 'wall.json' under assets/models/):
                            # it must exist somewhere in the site.
                            nonlocal_bare.append((rel, n, ref))
                            continue
                        base = dirpath if ref.startswith(('./', '../')) else site
                        check(rel, n, base, ref)

    if nonlocal_bare:
        names = set()
        for dirpath, _, files in os.walk(site):
            names.update(files)
        for rel, n, ref in nonlocal_bare:
            checked += 1
            if ref not in names:
                problems.append(f'{rel}:{n}: missing {ref} (no file of that name in the site)')

    # Screen pictures: one per page and language, as named in js/devices.js
    devices = os.path.join(site, 'js', 'devices.js')
    arrays = {}
    try:
        with open(devices, encoding='utf-8') as fh:
            text = fh.read()
    except OSError:
        text = ''
        problems.append('js/devices.js: missing (needed for the screen picture check)')
    for name in ('PAGES', 'LANGS'):
        m = re.search(r'export\s+const\s+%s\s*=\s*\[([^\]]*)\]' % name, text)
        values = re.findall(r"""['"]([^'"]+)['"]""", m.group(1)) if m else []
        if text and not values:
            problems.append(f'js/devices.js: "export const {name} = [...]" not found or empty '
                            '(needed for the screen picture check)')
        arrays[name] = values
    for page in arrays.get('PAGES', []):
        for lang in arrays.get('LANGS', []):
            checked += 1
            rel = f'assets/screens/{page}-{lang}.png'
            if not os.path.isfile(os.path.join(site, rel)):
                problems.append(f'js/devices.js: missing {rel} (page {page}, language {lang})')

    # Model files must parse
    models = 0
    models_dir = os.path.join(site, 'assets', 'models')
    for dirpath, _, files in os.walk(models_dir):
        for name in sorted(files):
            if not name.endswith('.json'):
                continue
            path = os.path.join(dirpath, name)
            models += 1
            try:
                with open(path, encoding='utf-8') as fh:
                    json.load(fh)
            except (ValueError, UnicodeDecodeError) as exc:
                problems.append(f'{os.path.relpath(path, site)}: not valid JSON ({exc})')

    # Device demo (js/sim.js): manifest, atlases, piece rectangles, hit areas
    pieces = check_sim(site, arrays, problems)

    # Install page: the vendored installer and, when present, the firmware
    installer = check_installer(site, problems)
    firmware = check_firmware(site, problems)
    has_firmware = os.path.isdir(os.path.join(site, 'firmware'))

    if problems:
        print(f'check_site: {len(problems)} problem(s) in {site}:', file=sys.stderr)
        for p in problems:
            print('  ' + p, file=sys.stderr)
        return 1

    print(f'check_site: ok, {len(pages)} page(s), asset version {version}, '
          f'{checked} local references found, '
          f'{models} model file(s) parse, '
          f'{pieces} demo piece(s) fit their atlas and the screen, installer {installer}, '
          + (f'firmware {firmware} (files match firmware.json)' if has_firmware
             else 'no firmware'))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
