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
and every assets/screens/<page>-<lang>.png must exist, and
assets/screens/network-first-<lang>.png (the first start, js/mounting.js)
for every language. The pictures of the web app (section #web-app) too:
assets/webapp/main-<lang>.png (the phone's screen in the 3D model), a PNG
of 780 x 1688 pixels, for every language. An og:image or
twitter:image address on the page's own canonical host must point to a
file in the site (every page). index.html and install/index.html must exist.
The install page: js/install.js names the vendored ESP Web Tools folder
(js/vendor/esp-web-tools-<version>/); it must exist with the entry file
install.js names, its LICENSE and THIRD-PARTY-NOTICES.txt, and some .js
file of it must have ewt-install-dialog, ewt-page-message, class="icon" and
every emoji key of DIALOG_ICONS in js/install.js (the dialog pictures; the
table must be readable), and label="<INSTALL_COMPLETE of js/install.js>"
(the page the install counter counts on). Install counter: js/install.js
names '/api/installed', _routes.json exists, parses and has include equal
to ["/api/*"] (the function runs for nothing else), and there is no
functions/ folder in the site (Cloudflare Pages reads it from the project
root, website/; it is never served). When firmware/
exists (build with FIRMWARE_DIR, or CF_PAGES=1 and a release with the
files): manifest.json and firmware.json parse, their versions are equal,
the manifest has one build, chip family ESP32-S3, with one part at
offset 0, and no new_install_prompt_erase (a new device is always erased),
and that part and the update file exist with the size and sha256
firmware.json gives; manifest-update.json ("Update or repair") parses, has
the version of firmware.json, new_install_prompt_erase true, one build
ESP32-S3 with exactly four parts at 0, 32768, 57344 and 65536, the last one
the update file of firmware.json, every part file there and not empty, the
three cut files of 0x8000, 0x1000 and 0x2000 bytes, and no part starting in
or reaching into the settings area 0x9000-0xdfff (offset + file size).
Without firmware/ the summary says "no firmware". Always: install/index.html
has the two <esp-web-install-button> elements, manifest
../firmware/manifest.json and ../firmware/manifest-update.json, and
_headers has "Access-Control-Allow-Origin: *" in the /firmware/* block and
in no other block (the device's own setup page fetches from there).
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
Search engines: every page must have exactly one <h1>, a <title> of 1 to
70 characters, a meta description of 50 to 160 characters and a canonical
link (404.html, the page Cloudflare Pages serves with status 404 for every
unknown address, is the exception: it must exist, have no canonical link
and say <meta name="robots" content="noindex">; no other page may say
noindex; without 404.html every unknown address would answer with the main
page and status 200), and every <script type="application/ld+json"> block must parse as
JSON with "@context" "https://schema.org" and an "@type" (addresses inside
such a block are text, not loads). The main page must have a
SoftwareApplication block, a WebSite block and exactly one FAQPage block,
equal to what tools/build_pages.py computes from its visible questions
([data-faq]). sitemap.xml must exist, parse and list exactly the canonical
addresses of the pages, each with a lastmod YYYY-MM-DD, and robots.txt must
name it (Sitemap: <main page's host>/sitemap.xml).
Languages of the main page (tools/build_pages.py --i18n): index.html is
English, <lang>/index.html another language of LANGS (js/devices.js; no
other two-letter folder with an index.html). The main page checks above
(SoftwareApplication, WebSite, one FAQPage equal to the visible questions)
apply to every version. Each version: <html lang> is its language, its
canonical is the English one + <lang>/, og:locale is its locale and
og:locale:alternate the others, every viewer's data-lang is its language,
its title and meta description differ from every other version's. With
more than one language: the same hreflang alternates on every version (each
built language and x-default = English), the language links (class
lang-link) are the built languages in LANGS order twice (top bar menu,
footer row), each leads to that version, aria-current="true" only on the
page's own; a language page has one <script id="i18n"> that parses, with
exactly the keys of EN in js/i18n.js and non-empty texts; the English page
has none; every version's <url> in sitemap.xml has the same alternates.
With English only: no language links. No page keeps a build attribute
(data-i18n, data-i18n-attr, data-lang-link, data-lang-menu,
data-lang-current), and no page but the main page has language links.
llms.txt (llmstxt.org, the site's summary for language models): must
exist, hold Markdown and no HTML, start with its one "# " heading, name the
author, have Markdown links, each a full address, and every link to the
site's own host must lead to a built file.
Top bar (every version of the main page, install/index.html and 404.html): every
section link (class nav-link) is inside .nav-sections, inside #nav-links;
exactly one button link (class nav-cta), Install, in .nav-actions, leading
to the install page; on the main page versions the language menu
(details.lang-menu) is not inside #nav-links.
Mounting animation: every version of the main page has a
<section id="mounting"> with a [data-mounting] element and the seven steps
of js/mounting_steps.js (LIST), in its order, as [data-mount-step] items.
Web app: every version of the main page has a <section id="web-app"> with
one viewer (data-viewer) of the device "webapp" in its own language and that
language's still, assets/stills/webapp-main.png or webapp-main-<lang>.png.
Author credit (CLAUDE.md, "Author and credit (never remove)"): every
version of the main page has a <section id="about"> that names Vincent
Verdet, holds an <img> of assets/about/vincent-verdet.jpeg (the file must
exist) and links to github.com/vincentmakes, linkedin.com/in/vincent-verdet,
cv.verdet.me and ko-fi.com/vincentmakes, and its JSON-LD SoftwareApplication
has a Person named Vincent Verdet as author; the footer of every page names
Vincent Verdet and links to the About section (#about of the main page).
These checks must never be loosened or removed.
Logo and icons (every page): one <symbol id="i-logo">, used
(<use href="#i-logo">) in the top bar's .nav-logo and in the footer's
.footer-brand, both with aria-label "ComfoSense Touch" (the name is drawn,
not text); the icon links favicon.ico, assets/brand/favicon.svg and
apple-touch-icon.png and the manifest link site.webmanifest, each leading
to that file of the site, which must exist. site.webmanifest parses, has
name and short_name "ComfoSense Touch" and names at least one icon, one of
them maskable; every icon exists and is a PNG of the size it says.
Passes with a one-line summary. Python 3, standard library only.
"""

import hashlib
import html
import json
import os
import re
import struct
import sys
import xml.etree.ElementTree as ET
from html.parser import HTMLParser
from urllib.parse import unquote, urlsplit

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stamp_assets import ATTR as ASSET_ATTR, asset_target, asset_version  # noqa: E402
from build_pages import (BuildError, faq_items, faq_jsonld, BUILD_ATTRS, I18N_SCRIPT_ID,  # noqa: E402
                         NOT_FOUND_PAGE,
                         JS_KEYS_FILE, OG_LOCALES, js_keys)

JS_PATH = re.compile(r"""(['"`])((?:\.{1,2}/|/)?[A-Za-z0-9_\-./%]+\.(?:js|json|png|svg|jpg|webp))\1""")
CSS_URL = re.compile(r"""url\(\s*(['"]?)([^'")]+)\1\s*\)""")
CSS_IMPORT = re.compile(r"""@import\s+(['"])([^'"]+)\1""")
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'
SIM_SCREEN = 480  # the device demo's screen, 480 x 480 pixels
# Pieces and hit areas js/sim.js needs on a page (pieceList(), hitTest()),
# beyond the dots: a page whose pieces are missing fails here, not in the browser
PAGE_PIECES = {
    'main': ['wifiicon_on', 'wifiicon_off', 'modeclock'],
    'settings': ['devinfo_on', 'devinfo_off'],
    'network': ['net_on', 'net_off', 'nettime_net', 'nettime_unit', 'portal']
               + ['closes%02d' % m for m in range(1, 11)]
               + ['setup_start_p', 'setup_stop_p', 'msg', 'msgportalL', 'msgportalR', 'msg_cancel_p', 'msg_off_p'],
}
WEBAPP_SIZE = (780, 1688)  # assets/webapp/main-<lang>.png (tools/render_webapp.js)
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
                                        'modulepreload', 'prefetch', 'icon', 'apple-touch-icon', 'manifest'):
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

TITLE_MAX = 70
DESCRIPTION_MIN, DESCRIPTION_MAX = 50, 160
SITEMAP_NS = '{http://www.sitemaps.org/schemas/sitemap/0.9}'
LASTMOD = re.compile(r'^\d{4}-\d{2}-\d{2}$')


class SeoParser(HTMLParser):
    """h1 count, <title> text, meta description, canonical link and the
    texts of the application/ld+json blocks of one page."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.h1 = 0
        self.titles = []
        self.descriptions = []
        self.canonical = None
        self.robots = []      # contents of <meta name="robots">
        self.ld = []          # (line, text)
        self._in = None       # 'title' or 'ld' while inside one

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == 'h1':
            self.h1 += 1
        elif tag == 'title':
            self.titles.append('')
            self._in = 'title'
        elif tag == 'meta' and (a.get('name') or '').lower() == 'description':
            self.descriptions.append(a.get('content') or '')
        elif tag == 'meta' and (a.get('name') or '').lower() == 'robots':
            self.robots.append((a.get('content') or '').lower())
        elif tag == 'link' and (a.get('rel') or '').lower() == 'canonical' and a.get('href'):
            self.canonical = a['href'].strip()
        elif tag == 'script' and (a.get('type') or '').strip().lower() == 'application/ld+json':
            self.ld.append((self.getpos()[0], ''))
            self._in = 'ld'

    def handle_endtag(self, tag):
        if tag in ('title', 'script'):
            self._in = None

    def handle_data(self, data):
        if self._in == 'title':
            self.titles[-1] += data
        elif self._in == 'ld':
            line, text = self.ld[-1]
            self.ld[-1] = (line, text + data)


MAIN_LANG_PAGE = re.compile(r'^([a-z]{2})/index\.html$')


def is_main_page(source):
    """index.html or a language version of it (<lang>/index.html)."""
    return source == 'index.html' or bool(MAIN_LANG_PAGE.match(source))


def ld_types(block):
    t = block.get('@type')
    return [t] if isinstance(t, str) else [x for x in t if isinstance(x, str)] if isinstance(t, list) else []


def check_seo(site, pages, problems):
    """Title, description, h1, canonical and JSON-LD of every page, the FAQ
    block of the main page, sitemap.xml and robots.txt. Returns the number
    of JSON-LD blocks checked."""
    blocks = 0
    canonicals = []
    main_canonical = None
    for page in pages:
        source = os.path.relpath(page, site).replace(os.sep, '/')
        with open(page, encoding='utf-8') as fh:
            text = fh.read()
        p = SeoParser()
        p.feed(text)
        if p.h1 != 1:
            problems.append(f'{source}: {p.h1} <h1> elements, expected exactly one')
        if len(p.titles) != 1:
            problems.append(f'{source}: {len(p.titles)} <title> elements, expected one')
        else:
            title = ' '.join(p.titles[0].split())
            if not 1 <= len(title) <= TITLE_MAX:
                problems.append(f'{source}: <title> has {len(title)} characters, expected 1 to {TITLE_MAX}')
        if len(p.descriptions) != 1:
            problems.append(f'{source}: {len(p.descriptions)} meta descriptions, expected one')
        else:
            n = len(' '.join(p.descriptions[0].split()))
            if not DESCRIPTION_MIN <= n <= DESCRIPTION_MAX:
                problems.append(f'{source}: meta description has {n} characters, '
                                f'expected {DESCRIPTION_MIN} to {DESCRIPTION_MAX}')
        noindex = any('noindex' in r for r in p.robots)
        if source == NOT_FOUND_PAGE:
            # The page for unknown addresses: no address of its own
            if p.canonical:
                problems.append(f'{source}: has a <link rel="canonical"> (it is served for every '
                                'unknown address and has none of its own)')
            if not noindex:
                problems.append(f'{source}: no <meta name="robots" content="noindex">')
        elif noindex:
            problems.append(f'{source}: <meta name="robots"> says noindex (only {NOT_FOUND_PAGE} may)')
        elif not p.canonical:
            problems.append(f'{source}: no <link rel="canonical">')
        else:
            canonicals.append(p.canonical)
            if source == 'index.html':
                main_canonical = p.canonical

        parsed = []
        for line, raw in p.ld:
            blocks += 1
            try:
                data = json.loads(raw)
            except ValueError as exc:
                problems.append(f'{source}:{line}: application/ld+json block is not valid JSON ({exc})')
                continue
            if not isinstance(data, dict):
                problems.append(f'{source}:{line}: application/ld+json block is not a JSON object')
                continue
            if data.get('@context') != 'https://schema.org':
                problems.append(f'{source}:{line}: application/ld+json "@context" is '
                                f'{data.get("@context")!r}, expected "https://schema.org"')
            if not ld_types(data):
                problems.append(f'{source}:{line}: application/ld+json block has no "@type"')
            parsed.append((line, data))

        if not is_main_page(source):
            continue
        for wanted in ('SoftwareApplication', 'WebSite'):
            if not any(wanted in ld_types(d) for _, d in parsed):
                problems.append(f'{source}: no application/ld+json block of @type {wanted}')
        faqs = [(line, d) for line, d in parsed if 'FAQPage' in ld_types(d)]
        if len(faqs) != 1:
            problems.append(f'{source}: {len(faqs)} FAQPage blocks, expected exactly one '
                            '(build with build.sh, it runs tools/build_pages.py)')
            continue
        try:
            items = faq_items(text, source)
        except BuildError as exc:
            problems.append(str(exc))
            continue
        if items is None:
            problems.append(f'{source}: no [data-faq] (the visible questions)')
        elif faqs[0][1] != faq_jsonld(items):
            problems.append(f'{source}:{faqs[0][0]}: the FAQPage block differs from the visible '
                            'questions ([data-faq]; tools/build_pages.py builds it)')

    # sitemap.xml: exactly the canonical addresses, each with a lastmod
    rel = 'sitemap.xml'
    path = os.path.join(site, rel)
    if not os.path.isfile(path):
        problems.append(f'{rel}: missing (tools/build_pages.py writes it)')
    else:
        try:
            root = ET.parse(path).getroot()
        except ET.ParseError as exc:
            problems.append(f'{rel}: does not parse ({exc})')
            root = None
        if root is not None:
            if root.tag != SITEMAP_NS + 'urlset':
                problems.append(f'{rel}: root element is {root.tag}, expected urlset of {SITEMAP_NS}')
            locs = []
            for url in root.findall(SITEMAP_NS + 'url'):
                loc = (url.findtext(SITEMAP_NS + 'loc') or '').strip()
                lastmod = (url.findtext(SITEMAP_NS + 'lastmod') or '').strip()
                locs.append(loc)
                if not LASTMOD.match(lastmod):
                    problems.append(f'{rel}: <url> {loc!r} has lastmod {lastmod!r}, expected YYYY-MM-DD')
            if sorted(locs) != sorted(canonicals):
                problems.append(f'{rel}: lists {sorted(locs)}, the pages\' canonical addresses are '
                                f'{sorted(canonicals)}')

    # robots.txt names the sitemap
    robots = os.path.join(site, 'robots.txt')
    wanted = None
    if main_canonical:
        parts = urlsplit(main_canonical)
        wanted = f'{parts.scheme}://{parts.netloc}/sitemap.xml'
    try:
        with open(robots, encoding='utf-8') as fh:
            lines = [ln.strip() for ln in fh]
    except OSError:
        problems.append('robots.txt: missing')
        lines = []
    named = [ln.split(':', 1)[1].strip() for ln in lines if ln.lower().startswith('sitemap:')]
    if lines and wanted and wanted not in named:
        problems.append(f'robots.txt: no line "Sitemap: {wanted}" (found {named})')
    return blocks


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


class LangParser(HTMLParser):
    """What the language versions of the main page must agree on: <html
    lang>, canonical, hreflang alternates, og:locale(s), language links,
    viewers' data-lang, the i18n script block, build attributes left over."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.lang = None
        self.canonical = None
        self.alternates = []      # (hreflang, href)
        self.locale = []
        self.locale_alt = []
        self.links = []           # (line, href, hreflang, aria-current)
        self.viewers = []         # (line, data-lang)
        self.i18n = []            # (line, text)
        self.leftover = []        # (line, attribute)
        self.title = ''
        self.description = None
        self._in = None

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        line = self.getpos()[0]
        for name, _ in attrs:
            if name in BUILD_ATTRS:
                self.leftover.append((line, name))
        rel = (a.get('rel') or '').lower()
        if tag == 'html':
            self.lang = a.get('lang')
        elif tag == 'link' and rel == 'canonical':
            self.canonical = (a.get('href') or '').strip()
        elif tag == 'link' and rel == 'alternate' and a.get('hreflang'):
            self.alternates.append((a['hreflang'], (a.get('href') or '').strip()))
        elif tag == 'meta' and a.get('property') == 'og:locale':
            self.locale.append(a.get('content'))
        elif tag == 'meta' and a.get('property') == 'og:locale:alternate':
            self.locale_alt.append(a.get('content'))
        elif tag == 'meta' and (a.get('name') or '').lower() == 'description':
            self.description = ' '.join((a.get('content') or '').split())
        elif tag == 'title':
            self._in = 'title'
        elif tag == 'a' and 'lang-link' in (a.get('class') or '').split():
            self.links.append((line, a.get('href') or '', a.get('hreflang'), a.get('aria-current')))
        elif 'data-viewer' in a:
            self.viewers.append((line, a.get('data-lang')))
        elif tag == 'script' and a.get('id') == I18N_SCRIPT_ID:
            self.i18n.append((line, ''))
            self._in = 'i18n'

    def handle_endtag(self, tag):
        if tag in ('title', 'script'):
            self._in = None

    def handle_data(self, data):
        if self._in == 'title':
            self.title += data
        elif self._in == 'i18n':
            line, text = self.i18n[-1]
            self.i18n[-1] = (line, text + data)


def check_languages(site, pages, langs, problems):
    """The language versions of the main page (index.html = English,
    <lang>/index.html). Returns the built languages in LANGS order."""
    found = {}
    for page in pages:
        source = os.path.relpath(page, site).replace(os.sep, '/')
        p = LangParser()
        with open(page, encoding='utf-8') as fh:
            p.feed(fh.read())
        for line, name in p.leftover:
            problems.append(f'{source}:{line}: {name} left in the built page (tools/build_pages.py removes it)')
        if source == 'index.html':
            found['en'] = (source, p)
            continue
        m = MAIN_LANG_PAGE.match(source)
        if m:
            if m.group(1) == 'en' or m.group(1) not in langs:
                problems.append(f'{source}: {m.group(1)} is not a language of LANGS {langs} (js/devices.js), '
                                'or it is English (English is index.html)')
            else:
                found[m.group(1)] = (source, p)
        elif p.links:
            problems.append(f'{source}: has language links (only the main page has a language menu)')
    built = ['en'] + [l for l in langs if l != 'en' and l in found] if 'en' in found else []
    if 'en' not in found:
        return built
    base = found['en'][1].canonical or ''
    url = {l: base if l == 'en' else f'{base}{l}/' for l in built}
    multi = len(built) > 1
    wanted_alt = sorted([(l, url[l]) for l in built] + [('x-default', base)]) if multi else []
    try:
        js_en = js_keys(os.path.join(site, JS_KEYS_FILE)) if multi else {}
    except BuildError as exc:
        problems.append(str(exc))
        js_en = {}
    titles, descriptions = {}, {}
    for l in built:
        source, p = found[l]
        if p.lang != l:
            problems.append(f'{source}: <html lang="{p.lang}">, expected "{l}"')
        if p.canonical != url[l]:
            problems.append(f'{source}: canonical {p.canonical!r}, expected {url[l]!r}')
        if sorted(p.alternates) != wanted_alt:
            problems.append(f'{source}: hreflang alternates {sorted(p.alternates)}, expected {wanted_alt}')
        if p.locale != [OG_LOCALES.get(l)]:
            problems.append(f'{source}: og:locale {p.locale}, expected [{OG_LOCALES.get(l)!r}]')
        alt = sorted(OG_LOCALES.get(o) for o in built if o != l)
        if sorted(p.locale_alt) != alt:
            problems.append(f'{source}: og:locale:alternate {sorted(p.locale_alt)}, expected {alt}')
        title = ' '.join(p.title.split())
        if title in titles:
            problems.append(f'{source}: same <title> as {titles[title]}')
        titles.setdefault(title, source)
        if p.description in descriptions:
            problems.append(f'{source}: same meta description as {descriptions[p.description]}')
        descriptions.setdefault(p.description, source)
        for line, value in p.viewers:
            if value is not None and value != l:
                problems.append(f'{source}:{line}: viewer data-lang="{value}", expected "{l}"')
        # language links: every built language, twice (top bar, footer), own one current
        if not multi:
            if p.links:
                problems.append(f'{source}: language links, but only English is built')
        else:
            got = [h for _, _, h, _ in p.links]
            if got != built * 2:
                problems.append(f'{source}: language links {got}, expected {built * 2} '
                                '(the top bar menu and the footer row)')
            for line, href, hreflang, current in p.links:
                target = os.path.normpath(os.path.join(os.path.dirname(source), href, 'index.html'))
                want = 'index.html' if hreflang == 'en' else f'{hreflang}/index.html'
                if target.replace(os.sep, '/') != want:
                    problems.append(f'{source}:{line}: language link {href!r} ({hreflang}) does not lead to {want}')
                if (current == 'true') != (hreflang == l):
                    problems.append(f'{source}:{line}: aria-current on the {hreflang} link is {current!r}')
        # the "js" texts: on a language page only, every key of EN
        if l == 'en' or not js_en:
            if p.i18n:
                problems.append(f'{source}:{p.i18n[0][0]}: i18n block on the English page '
                                f'(the English texts are {JS_KEYS_FILE})')
            continue
        if len(p.i18n) != 1:
            problems.append(f'{source}: {len(p.i18n)} <script id="{I18N_SCRIPT_ID}"> blocks, expected one')
            continue
        line, raw = p.i18n[0]
        try:
            table = json.loads(raw)
        except ValueError as exc:
            problems.append(f'{source}:{line}: the i18n block is not valid JSON ({exc})')
            continue
        if not isinstance(table, dict) or sorted(table) != sorted(js_en):
            problems.append(f'{source}:{line}: the i18n block\'s keys differ from EN of {JS_KEYS_FILE}')
        elif not all(isinstance(v, str) and v for v in table.values()):
            problems.append(f'{source}:{line}: the i18n block has an empty or non-text value')
    return built


class NavParser(HTMLParser):
    """The top bar's links and where they are: for every <a> and <details>
    inside <nav id="nav">, its classes, href and the classes and ids of the
    elements around it."""

    VOID = {'area', 'base', 'br', 'col', 'embed', 'hr', 'img', 'input', 'link', 'meta',
            'source', 'track', 'wbr', 'use', 'path', 'circle', 'rect', 'line'}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.stack = []           # (tag, classes, id) of the open elements
        self.items = []           # (line, tag, classes, href, [(classes, id) around])

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        classes = set((a.get('class') or '').split())
        around = [(c, i) for _, c, i in self.stack]
        if any(i == 'nav' for _, i in around) and tag in ('a', 'details'):
            self.items.append((self.getpos()[0], tag, classes, a.get('href'), around))
        if tag not in self.VOID:
            self.stack.append((tag, classes, a.get('id')))

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        if tag not in self.VOID and self.stack:
            self.stack.pop()

    def handle_endtag(self, tag):
        for n in range(len(self.stack) - 1, -1, -1):
            if self.stack[n][0] == tag:
                del self.stack[n:]
                return


def main_canonical_of(site):
    """The canonical address of the main page, or None."""
    p = SeoParser()
    try:
        with open(os.path.join(site, 'index.html'), encoding='utf-8') as fh:
            p.feed(fh.read())
    except OSError:
        return None
    return p.canonical


LLMS_FILE = 'llms.txt'
LLMS_LINK = re.compile(r'\[([^\]]+)\]\(([^)\s]+)\)')


def check_llms(site, main_canonical, problems):
    """llms.txt (llmstxt.org): Markdown, not a page; one "# " heading, first;
    links; the author's name; every link to the site itself leads to a built
    file. Returns the number of links."""
    path = os.path.join(site, LLMS_FILE)
    if not os.path.isfile(path):
        problems.append(f'{LLMS_FILE}: missing (build.sh copies it)')
        return 0
    with open(path, encoding='utf-8') as fh:
        text = fh.read()
    lines = text.split('\n')
    if re.search(r'<!doctype|<html|<body', text, re.IGNORECASE):
        problems.append(f'{LLMS_FILE}: holds HTML, expected Markdown')
    filled = [ln for ln in lines if ln.strip()]
    if not filled or not filled[0].startswith('# ') or not filled[0][2:].strip():
        problems.append(f'{LLMS_FILE}: the first line is not a "# " heading with the site\'s name')
    h1 = [ln for ln in lines if ln.startswith('# ')]
    if len(h1) != 1:
        problems.append(f'{LLMS_FILE}: {len(h1)} "# " headings, expected exactly one')
    if AUTHOR not in text:
        problems.append(f'{LLMS_FILE}: does not name {AUTHOR}: {CREDIT_RULE}')
    links = [(i + 1, m.group(2)) for i, ln in enumerate(lines) for m in LLMS_LINK.finditer(ln)]
    if not links:
        problems.append(f'{LLMS_FILE}: no Markdown link')
    host = urlsplit(main_canonical).netloc if main_canonical else None
    for line, href in links:
        parts = urlsplit(href)
        if parts.scheme not in ('http', 'https') or not parts.netloc:
            problems.append(f'{LLMS_FILE}:{line}: {href} is not a full address (agents read the file '
                            'from other places too)')
        elif parts.netloc == host:
            target = resolve(site, site, parts.path or '/')
            if not os.path.isfile(target):
                problems.append(f'{LLMS_FILE}:{line}: {href} leads to no file of the site')
    return len(links)


def check_nav(site, pages, problems):
    """The top bar of the main page versions and the install page (see the
    module text)."""
    for page in pages:
        source = os.path.relpath(page, site).replace(os.sep, '/')
        main_page = source == 'index.html' or bool(MAIN_LANG_PAGE.match(source))
        if not main_page and source not in ('install/index.html', NOT_FOUND_PAGE):
            continue
        p = NavParser()
        with open(page, encoding='utf-8') as fh:
            p.feed(fh.read())

        def inside(around, cls=None, ident=None):
            return any((cls and cls in c) or (ident and ident == i) for c, i in around)

        links = [x for x in p.items if x[1] == 'a' and 'nav-link' in x[2]]
        if not links:
            problems.append(f'{source}: no section link (a.nav-link) in the top bar')
        for line, _, _, _, around in links:
            if not (inside(around, 'nav-sections') and inside(around, ident='nav-links')):
                problems.append(f'{source}:{line}: section link outside #nav-links .nav-sections')
        ctas = [x for x in p.items if x[1] == 'a' and 'nav-cta' in x[2]]
        if len(ctas) != 1:
            problems.append(f'{source}: {len(ctas)} button links (nav-cta) in the top bar, expected one (Install)')
        else:
            line, _, _, href, around = ctas[0]
            if not inside(around, 'nav-actions'):
                problems.append(f'{source}:{line}: the Install button is not in .nav-actions')
            if (href or '').startswith('/'):      # root-absolute (404.html)
                target = os.path.normpath((href or '').lstrip('/'))
            else:
                target = os.path.normpath(os.path.join(os.path.dirname(source), href or ''))
            if target != 'install':
                problems.append(f'{source}:{line}: the button of the top bar leads to {href!r}, not to the install page')
        if main_page:
            for line, tag, classes, _, around in p.items:
                if tag == 'details' and 'lang-menu' in classes and inside(around, ident='nav-links'):
                    problems.append(f'{source}:{line}: the language menu is inside #nav-links '
                                    '(it stays in the bar at every width: after #nav-links)')


def check_sitemap_alternates(site, built, problems):
    """With more than one language every language page's <url> in
    sitemap.xml has the same xhtml:link alternates as the pages."""
    if len(built) < 2:
        return
    try:
        root = ET.parse(os.path.join(site, 'sitemap.xml')).getroot()
    except (OSError, ET.ParseError):
        return      # reported by check_seo()
    xhtml = '{http://www.w3.org/1999/xhtml}link'
    urls = {(u.findtext(SITEMAP_NS + 'loc') or '').strip(): u for u in root.findall(SITEMAP_NS + 'url')}
    base = None
    with open(os.path.join(site, 'index.html'), encoding='utf-8') as fh:
        p = LangParser()
        p.feed(fh.read())
        base = p.canonical
    wanted = sorted([(l, base if l == 'en' else f'{base}{l}/') for l in built] + [('x-default', base)])
    for l in built:
        loc = base if l == 'en' else f'{base}{l}/'
        u = urls.get(loc)
        if u is None:
            continue    # reported by check_seo()
        got = sorted((x.get('hreflang'), x.get('href')) for x in u.findall(xhtml) if x.get('rel') == 'alternate')
        if got != wanted:
            problems.append(f'sitemap.xml: <url> {loc} has alternates {got}, expected {wanted}')


# Author credit: never loosen or remove (CLAUDE.md, "Author and credit (never remove)")
AUTHOR = 'Vincent Verdet'
AUTHOR_PHOTO = 'assets/about/vincent-verdet.jpeg'
AUTHOR_LINKS = ('github.com/vincentmakes', 'linkedin.com/in/vincent-verdet', 'cv.verdet.me',
                'ko-fi.com/vincentmakes')
CREDIT_RULE = 'the author credit must stay (see CLAUDE.md, "Author and credit (never remove)")'
LD_SCRIPT = re.compile(r'<script\b[^>]*type="application/ld\+json"[^>]*>(.*?)</script>', re.S)


class CreditParser(HTMLParser):
    """Text, images and links inside <section id="about"> and <footer>."""

    VOID = NavParser.VOID | {'img', 'source'}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.stack = []                      # open elements: (tag, part or None)
        self.parts = {'about': None, 'footer': None}   # part -> {'text', 'imgs', 'links'}
        self.link = None                     # (part, href, text pieces) of the open <a>

    def part(self):
        for _, name in reversed(self.stack):
            if name:
                return name
        return None

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        name = None
        if tag == 'section' and a.get('id') == 'about':
            name = 'about'
        elif tag == 'footer':
            name = 'footer'
        if name and self.parts[name] is None:
            self.parts[name] = {'text': [], 'imgs': [], 'links': [], 'line': self.getpos()[0]}
        cur = name or self.part()
        if cur and tag == 'img':
            self.parts[cur]['imgs'].append(a.get('src') or '')
        if cur and tag == 'a':
            self.link = (cur, a.get('href') or '', [])
        if tag not in self.VOID:
            self.stack.append((tag, name))

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        if tag not in self.VOID and self.stack:
            self.stack.pop()

    def handle_endtag(self, tag):
        if tag == 'a' and self.link:
            cur, href, text = self.link
            self.parts[cur]['links'].append((href, ' '.join(''.join(text).split())))
            self.link = None
        for n in range(len(self.stack) - 1, -1, -1):
            if self.stack[n][0] == tag:
                del self.stack[n:]
                return

    def handle_data(self, data):
        cur = self.part()
        if cur:
            self.parts[cur]['text'].append(data)
            if self.link:
                self.link[2].append(data)


MOUNT_STEP = re.compile(r'<li\b[^>]*\bdata-mount-step="([a-z]+)"')


def check_mounting(site, pages, problems):
    """Every version of the main page has the section #mounting with the
    animation's element and its seven steps, in the order of
    js/mounting_steps.js (LIST)."""
    try:
        with open(os.path.join(site, 'js', 'mounting_steps.js'), encoding='utf-8') as fh:
            m = re.search(r'const LIST = \[(.*?)\n\];', fh.read(), re.S)
    except OSError:
        m = None
    wanted = re.findall(r"\['([a-z]+)'", m.group(1)) if m else []
    if len(wanted) != 7:
        problems.append(f'js/mounting_steps.js: {len(wanted)} step(s) in LIST, expected 7')
        return
    for page in pages:
        source = os.path.relpath(page, site).replace(os.sep, '/')
        if not is_main_page(source):
            continue
        with open(page, encoding='utf-8') as fh:
            m = re.search(r'<section\b[^>]*\bid="mounting"[^>]*>(.*?)</section>', fh.read(), re.S)
        body = m.group(1) if m else ''
        if 'data-mounting' not in body:
            problems.append(f'{source}: no <section id="mounting"> with a [data-mounting] element')
        elif MOUNT_STEP.findall(body) != wanted:
            problems.append(f'{source}: steps {MOUNT_STEP.findall(body)} in #mounting, expected {wanted} (js/mounting_steps.js)')


STILL_IMG = re.compile(r'<img\b[^>]*>')
STILL_WIDTH = re.compile(r'-(\d+)(?=\.png$)')


def check_still_sizes(site, pages, problems):
    """A viewer's still with srcset (the hero: the 1040 px picture and the
    smaller copy of tools/make_small_stills.py): every candidate is
    "<address> <N>w", a PNG N pixels wide, of the same picture as src (same
    name, so the same language; the copy's name ends in -<N>), src is one of
    them, and the tag has sizes. On every version of the main page the hero's
    still must have one: without it the first picture of the page is the
    large one on every screen. And every other still of that page with the
    hero's picture must have the hero's srcset and sizes, word for word:
    else the browser can pick another file for it and fetch both. Returns
    the number of candidates checked."""
    count = 0
    for page in pages:
        source = os.path.relpath(page, site).replace(os.sep, '/')
        with open(page, encoding='utf-8') as fh:
            text = fh.read()
        hero = re.search(r'<div\b[^>]*\sid="hero-viewer"[^>]*>\s*(<img\b[^>]*>)', text)
        if is_main_page(source) and not (hero and re.search(r'\ssrcset="', hero.group(1))):
            problems.append(f'{source}: the still of #hero-viewer has no srcset (the smaller copy, tools/make_small_stills.py)')
        elif is_main_page(source):
            pick = lambda tag: [re.findall(r'\s%s="([^"]*)"' % k, tag) for k in ('src', 'srcset', 'sizes')]
            want = pick(hero.group(1))
            for tag in STILL_IMG.findall(text):
                if re.search(r'\sclass="[^"]*\bviewer-still\b', tag) and pick(tag)[0] == want[0] and pick(tag) != want:
                    problems.append(f'{source}: a still with the hero\'s picture has another srcset or sizes than the hero\'s '
                                    f'(the browser would fetch two files): {pick(tag)[1:]}, expected {want[1:]}')
        for tag in STILL_IMG.findall(text):
            if not re.search(r'\sclass="[^"]*\bviewer-still\b', tag):
                continue
            srcset = re.search(r'\ssrcset="([^"]*)"', tag)
            if srcset is None:
                continue
            src = re.search(r'\ssrc="([^"]*)"', tag)
            name = lambda address: os.path.basename(urlsplit(html.unescape(address)).path)
            own = name(src.group(1)) if src else ''
            if not re.search(r'\ssizes="[^"]+"', tag):
                problems.append(f'{source}: the still {own} has srcset but no sizes')
            names = []
            for item in html.unescape(srcset.group(1)).split(','):
                parts = item.split()
                if len(parts) != 2 or not re.fullmatch(r'[1-9]\d*w', parts[1]):
                    problems.append(f'{source}: srcset of the still {own}: "{item.strip()}" is not "<address> <N>w"')
                    continue
                count += 1
                width = int(parts[1][:-1])
                names.append(name(parts[0]))
                path = resolve(site, os.path.dirname(page), parts[0])
                size = png_size(path) if path and os.path.isfile(path) else None
                if size is None:
                    problems.append(f'{source}: srcset of the still {own}: {names[-1]} is missing or not a PNG')
                elif size[0] != width:
                    problems.append(f'{source}: srcset of the still {own}: {names[-1]} is {size[0]} pixels wide, '
                                    f'the page says {width}w')
                if STILL_WIDTH.sub('', names[-1]) != own:
                    problems.append(f'{source}: srcset of the still {own}: {names[-1]} is another picture '
                                    f'(expected {own} or its copy {own[:-4]}-<width>.png)')
                elif names[-1] != own and STILL_WIDTH.search(names[-1]).group(1) != str(width):
                    problems.append(f'{source}: srcset of the still {own}: {names[-1]} is listed as {width}w')
            if own and own not in names:
                problems.append(f'{source}: srcset of the still {own} does not list {own} itself')
    return count


def check_webapp(site, pages, langs, problems):
    """The web app's pictures (tools/render_webapp.js), one per language, and
    on every version of the main page the section #web-app with one viewer of
    the device "webapp" and its still, both in the page's language."""
    for lang in langs:
        rel = f'assets/webapp/main-{lang}.png'
        path = os.path.join(site, rel)
        if not os.path.isfile(path):
            problems.append(f'missing {rel} (web app picture, language {lang}: node tools/render_webapp.js {lang})')
        elif png_size(path) != WEBAPP_SIZE:
            problems.append(f'{rel}: not a PNG of {WEBAPP_SIZE[0]} x {WEBAPP_SIZE[1]} pixels (tools/render_webapp.js)')
    for page in pages:
        source = os.path.relpath(page, site).replace(os.sep, '/')
        if not is_main_page(source):
            continue
        lang = source.split('/')[0] if '/' in source else 'en'
        with open(page, encoding='utf-8') as fh:
            m = re.search(r'<section\b[^>]*\bid="web-app"[^>]*>(.*?)</section>', fh.read(), re.S)
        if m is None:
            problems.append(f'{source}: no <section id="web-app">')
            continue
        tags = re.findall(r'<div\b[^>]*\sdata-viewer[\s>][^>]*>?', m.group(1))
        viewers = [(re.findall(r'\sdata-device="([^"]*)"', t), re.findall(r'\sdata-lang="([^"]*)"', t)) for t in tags]
        if viewers != [(['webapp'], [lang])]:
            problems.append(f'{source}: #web-app needs one viewer with data-device="webapp" data-lang="{lang}" '
                            f'(found device and language {viewers})')
        want = 'assets/stills/webapp-main.png' if lang == 'en' else f'assets/stills/webapp-main-{lang}.png'
        stills = [re.findall(r'\ssrc="(?:\.\./)?([^"?]*)', t) for t in re.findall(r'<img\b[^>]*>', m.group(1))
                  if re.search(r'\sclass="[^"]*\bviewer-still\b', t)]
        if stills != [[want]]:
            problems.append(f'{source}: the still of the viewer in #web-app is {stills}, expected {want} '
                            f'(node tools/render_stills.js {lang})')


def ld_author_names(text):
    """Names of the Person authors of the page's SoftwareApplication blocks."""
    names = []
    for m in LD_SCRIPT.finditer(text):
        try:
            data = json.loads(m.group(1))
        except ValueError:
            continue
        if not isinstance(data, dict) or 'SoftwareApplication' not in ld_types(data):
            continue
        authors = data.get('author')
        for au in authors if isinstance(authors, list) else [authors]:
            if isinstance(au, dict) and 'Person' in ld_types(au) and isinstance(au.get('name'), str):
                names.append(au['name'])
    return names


def check_credit(site, pages, problems):
    """The author's About section, footer line and JSON-LD Person (see the
    module text). Never loosen these checks."""
    for page in pages:
        source = os.path.relpath(page, site).replace(os.sep, '/')
        with open(page, encoding='utf-8') as fh:
            text = fh.read()
        p = CreditParser()
        p.feed(text)
        page_dir = os.path.dirname(page)

        foot = p.parts['footer']
        if foot is None:
            problems.append(f'{source}: no <footer>; it must name {AUTHOR} with a link to the About '
                            f'section: {CREDIT_RULE}')
        else:
            words = ' '.join(''.join(foot['text']).split())
            if AUTHOR not in words:
                problems.append(f'{source}:{foot["line"]}: the footer does not name {AUTHOR}: {CREDIT_RULE}')
            to_about = False
            for href, _ in foot['links']:
                parts = urlsplit(href)
                if parts.fragment != 'about' or parts.scheme or parts.netloc:
                    continue
                # resolve(): also a root-absolute address ("/#about" on 404.html)
                target = resolve(site, page_dir, parts.path) if parts.path else page
                if is_main_page(os.path.relpath(target, site).replace(os.sep, '/')):
                    to_about = True
            if not to_about:
                problems.append(f'{source}:{foot["line"]}: the footer has no link to the About section '
                                f'(#about of the main page): {CREDIT_RULE}')

        if not is_main_page(source):
            continue
        sec = p.parts['about']
        if sec is None:
            problems.append(f'{source}: no <section id="about"> (the author, {AUTHOR}): {CREDIT_RULE}')
        else:
            line = sec['line']
            words = ' '.join(''.join(sec['text']).split())
            if AUTHOR not in words:
                problems.append(f'{source}:{line}: the About section does not name {AUTHOR}: {CREDIT_RULE}')
            photos = []
            for src in sec['imgs']:
                target = resolve(site, page_dir, src.split('?', 1)[0]) if is_local(src) else None
                if target and os.path.relpath(target, site).replace(os.sep, '/') == AUTHOR_PHOTO:
                    photos.append(target)
            if not photos:
                problems.append(f'{source}:{line}: the About section has no <img> of {AUTHOR_PHOTO} '
                                f'(the author\'s photo): {CREDIT_RULE}')
            elif not os.path.isfile(photos[0]):
                problems.append(f'{source}:{line}: {AUTHOR_PHOTO} is missing in the site: {CREDIT_RULE}')
            hrefs = [href for href, _ in sec['links']]
            for want in AUTHOR_LINKS:
                if not any(want in (urlsplit(h).netloc + urlsplit(h).path) for h in hrefs):
                    problems.append(f'{source}:{line}: the About section has no link to {want}: {CREDIT_RULE}')
        if AUTHOR not in ld_author_names(text):
            problems.append(f'{source}: the JSON-LD SoftwareApplication has no author Person named '
                            f'"{AUTHOR}": {CREDIT_RULE}')


LOGO_NAME = 'ComfoSense Touch'
# rel of a <link> -> the files of the site it must lead to, one link each
ICON_LINKS = {
    'icon': ['favicon.ico', 'assets/brand/favicon.svg'],
    'apple-touch-icon': ['assets/brand/apple-touch-icon.png'],
    'manifest': ['site.webmanifest'],
}


class BrandParser(NavParser):
    """The logo symbol, the places that use it and the icon links."""

    PLACES = {'nav-logo': '#nav', 'footer-brand': 'footer'}

    def __init__(self):
        super().__init__()
        self.symbols = 0
        self.names = {k: [] for k in self.PLACES}    # aria-label of every such element
        self.uses = {k: 0 for k in self.PLACES}      # <use href="#i-logo"> inside one
        self.icons = []                              # (line, rel, href)

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        around = [t for t, _, _ in self.stack] + ['#' + i for _, _, i in self.stack if i]
        inside = {c for _, classes, _ in self.stack for c in classes}
        if tag == 'symbol' and a.get('id') == 'i-logo':
            self.symbols += 1
        for cls, place in self.PLACES.items():
            if place not in around:
                continue
            if cls in (a.get('class') or '').split():
                self.names[cls].append(a.get('aria-label'))
            if tag == 'use' and cls in inside and a.get('href') == '#i-logo':
                self.uses[cls] += 1
        rel = (a.get('rel') or '').lower()
        if tag == 'link' and rel in ICON_LINKS:
            self.icons.append((self.getpos()[0], rel, (a.get('href') or '').strip()))
        super().handle_starttag(tag, attrs)


def check_brand(site, pages, problems):
    """The logo, the icon links and site.webmanifest (see the module text)."""
    for page in pages:
        source = os.path.relpath(page, site).replace(os.sep, '/')
        p = BrandParser()
        with open(page, encoding='utf-8') as fh:
            p.feed(fh.read())
        if p.symbols != 1:
            problems.append(f'{source}: {p.symbols} <symbol id="i-logo"> (the logo), expected one')
        for cls, where in (('nav-logo', 'top bar'), ('footer-brand', 'footer')):
            if p.uses[cls] != 1:
                problems.append(f'{source}: the {where} uses the logo {p.uses[cls]} times '
                                f'(<use href="#i-logo"> in .{cls}), expected once')
            if p.names[cls] != [LOGO_NAME]:
                problems.append(f'{source}: the {where}\'s .{cls} has aria-label {p.names[cls]}, '
                                f'expected one with "{LOGO_NAME}"')
        for rel, wanted in ICON_LINKS.items():
            found = []
            for line, r, href in p.icons:
                if r != rel:
                    continue
                target = resolve(site, os.path.dirname(page), href) if is_local(href) else None
                name = os.path.relpath(target, site).replace(os.sep, '/') if target else href
                found.append(name)
                if name not in wanted:
                    problems.append(f'{source}:{line}: <link rel="{rel}"> leads to {name or "nothing"}, '
                                    f'expected {" and ".join(wanted)}')
            for name in wanted:
                if found.count(name) != 1:
                    problems.append(f'{source}: {found.count(name)} <link rel="{rel}"> to {name}, expected one')

    for names in ICON_LINKS.values():
        for name in names:
            if not os.path.isfile(os.path.join(site, name)):
                problems.append(f'{name}: missing (every page links to it)')
    rel = 'site.webmanifest'
    path = os.path.join(site, rel)
    if not os.path.isfile(path):
        return
    try:
        with open(path, encoding='utf-8') as fh:
            manifest = json.load(fh)
    except (ValueError, UnicodeDecodeError) as exc:
        problems.append(f'{rel}: not valid JSON ({exc})')
        return
    if not isinstance(manifest, dict):
        problems.append(f'{rel}: not a JSON object')
        return
    for key in ('name', 'short_name'):
        if manifest.get(key) != LOGO_NAME:
            problems.append(f'{rel}: {key} is {manifest.get(key)!r}, expected "{LOGO_NAME}"')
    icons = manifest.get('icons')
    if not isinstance(icons, list) or not icons or not all(isinstance(i, dict) for i in icons):
        problems.append(f'{rel}: "icons" missing, empty or not a list of objects')
        return
    if not any('maskable' in str(i.get('purpose', '')).split() for i in icons):
        problems.append(f'{rel}: no icon with purpose "maskable"')
    for icon in icons:
        src = icon.get('src')
        target = resolve(site, site, src) if isinstance(src, str) and is_local(src) else None
        if not target or not os.path.isfile(target):
            problems.append(f'{rel}: icon {src!r} is not a file of the site')
            continue
        size = png_size(target)
        if size is None or icon.get('sizes') != f'{size[0]}x{size[1]}':
            problems.append(f'{rel}: icon {src} says sizes {icon.get("sizes")!r}, the file is '
                            + (f'{size[0]}x{size[1]}' if size else 'not a PNG'))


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
# The label install.js counts an install on: const INSTALL_COMPLETE = '...';
INSTALL_COMPLETE = re.compile(r"""^const INSTALL_COMPLETE = '([^'\\\n]+)';$""", re.M)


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
    labels = INSTALL_COMPLETE.findall(text)
    if len(labels) != 1:
        problems.append(f"{rel}: expected one line \"const INSTALL_COMPLETE = '...';\", found {len(labels)}")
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
    for label in labels[:1]:
        if not any('label="' + label + '"' in src for src in sources):
            problems.append(f'js/vendor/{folder}/: no .js file has label="{label}" '
                            '(install.js counts an install on it)')
    if "'/api/installed'" not in text:
        problems.append(f"{rel}: does not name '/api/installed' (install counter)")


def check_routes(site, problems):
    """_routes.json runs the Pages Function for /api/* only, and functions/
    is not in the site."""
    path = os.path.join(site, '_routes.json')
    try:
        with open(path, encoding='utf-8') as fh:
            routes = json.load(fh)
    except OSError:
        problems.append('_routes.json: missing (build.sh copies it; the install counter needs it)')
        routes = None
    except ValueError as exc:
        problems.append(f'_routes.json: not valid JSON ({exc})')
        routes = None
    if routes is not None and (not isinstance(routes, dict) or routes.get('include') != ['/api/*']):
        problems.append('_routes.json: "include" must be ["/api/*"]')
    if os.path.exists(os.path.join(site, 'functions')):
        problems.append('functions/: must not be in the site (Cloudflare Pages reads it from website/)')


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


# The settings (NVS) of the boards: no part of an update may touch them.
SETTINGS_AREA = (0x9000, 0xe000)
# manifest-update.json: (offset, file size or None for the update file)
UPDATE_PARTS = ((0, 0x8000), (32768, 0x1000), (57344, 0x2000), (65536, None))


def check_update_manifest(folder, version, entries, problems):
    """manifest-update.json of firmware/ ("Update or repair", keeps the
    settings): see the module text."""
    rel = 'firmware/manifest-update.json'
    try:
        with open(os.path.join(folder, 'manifest-update.json'), encoding='utf-8') as fh:
            manifest = json.load(fh)
    except OSError:
        problems.append(f'{rel}: missing')
        return
    except (ValueError, UnicodeDecodeError) as exc:
        problems.append(f'{rel}: not valid JSON ({exc})')
        return
    if not isinstance(manifest, dict):
        problems.append(f'{rel}: must be a JSON object')
        return
    if manifest.get('version') != version:
        problems.append(f'{rel}: version {manifest.get("version")!r} differs from '
                        f'firmware.json ({version!r})')
    if manifest.get('new_install_prompt_erase') is not True:
        problems.append(f'{rel}: new_install_prompt_erase must be true (the installer asks '
                        'before erasing; unticked keeps the settings)')
    builds = manifest.get('builds')
    if not isinstance(builds, list) or len(builds) != 1 or not isinstance(builds[0], dict):
        problems.append(f'{rel}: must have exactly one build')
        return
    if builds[0].get('chipFamily') != 'ESP32-S3':
        problems.append(f'{rel}: chipFamily {builds[0].get("chipFamily")!r} is not \'ESP32-S3\'')
    parts = builds[0].get('parts')
    if not isinstance(parts, list) or len(parts) != len(UPDATE_PARTS):
        problems.append(f'{rel}: must have exactly {len(UPDATE_PARTS)} parts')
        return
    for n, (part, (offset, size)) in enumerate(zip(parts, UPDATE_PARTS), 1):
        if not isinstance(part, dict):
            problems.append(f'{rel}: part {n} is not an object')
            continue
        path, got = part.get('path'), part.get('offset')
        if not isinstance(got, int) or isinstance(got, bool):
            problems.append(f'{rel}: part {n} ({path!r}) has no offset')
            continue
        if got != offset:
            problems.append(f'{rel}: part {n} ({path!r}) at offset {got}, expected {offset}')
        if not isinstance(path, str) or not path or '/' in path or path.startswith('.'):
            problems.append(f'{rel}: part {n} has no file name in firmware/')
            continue
        if size is None and 'update' in entries and path != entries['update']['file']:
            problems.append(f'{rel}: last part {path!r} is not the update file '
                            f'{entries["update"]["file"]!r} of firmware.json')
        target = os.path.join(folder, path)
        if not os.path.isfile(target):
            problems.append(f'{rel}: part {n} firmware/{path} missing')
            continue
        length = os.path.getsize(target)
        if length == 0:
            problems.append(f'{rel}: part {n} firmware/{path} is empty')
        elif size is not None and length != size:
            problems.append(f'{rel}: part {n} firmware/{path} is {length} bytes, expected {size}')
        start, end = SETTINGS_AREA
        if got < end and got + length > start:
            problems.append(f'{rel}: part {n} firmware/{path} (0x{got:x} to 0x{got + length:x}) '
                            f'reaches into the settings area 0x{start:x}-0x{end - 1:x}')


class InstallButtons(HTMLParser):
    """The manifest attribute of every <esp-web-install-button>."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.manifests = []

    def handle_starttag(self, tag, attrs):
        if tag == 'esp-web-install-button':
            self.manifests.append(dict(attrs).get('manifest'))


INSTALL_MANIFESTS = ['../firmware/manifest.json', '../firmware/manifest-update.json']


def check_install_buttons(site, problems):
    rel = 'install/index.html'
    try:
        with open(os.path.join(site, rel), encoding='utf-8') as fh:
            parser = InstallButtons()
            parser.feed(fh.read())
    except OSError:
        return  # reported as missing above
    if parser.manifests != INSTALL_MANIFESTS:
        problems.append(f'{rel}: <esp-web-install-button> manifests {parser.manifests}, '
                        f'expected {INSTALL_MANIFESTS} (New device, Update or repair)')


CORS_LINE = 'Access-Control-Allow-Origin: *'


def check_headers(site, problems):
    """_headers: the CORS line in the /firmware/* block and nowhere else."""
    try:
        with open(os.path.join(site, '_headers'), encoding='utf-8') as fh:
            lines = fh.read().splitlines()
    except OSError:
        problems.append('_headers: missing (build.sh copies it)')
        return
    block, found = None, []
    for line in lines:
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        if not line[0].isspace():
            block = line.strip()
        elif line.strip().lower().startswith('access-control-'):
            found.append((block, line.strip()))
    if (('/firmware/*', CORS_LINE) not in found):
        problems.append(f'_headers: no "{CORS_LINE}" in the /firmware/* block (the device\'s '
                        'setup page fetches firmware.json and the update file)')
    for where, line in found:
        if (where, line) != ('/firmware/*', CORS_LINE):
            problems.append(f'_headers: "{line}" in the {where} block (only /firmware/* '
                            f'has "{CORS_LINE}")')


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

    if 'new_install_prompt_erase' in manifest:
        problems.append('firmware/manifest.json: must not have new_install_prompt_erase '
                        '(New device: the board is always erased)')
    check_update_manifest(folder, version, entries, problems)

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
    if not os.path.isfile(os.path.join(site, NOT_FOUND_PAGE)):
        problems.append(f'{NOT_FOUND_PAGE}: missing (without it Cloudflare Pages answers every unknown '
                        'address with the main page and status 200)')
    version = asset_version(site)
    for page in pages:
        images = check_page(site, page, check, problems, version)  # check() counts too
        checked += images
    ld_blocks = check_seo(site, pages, problems)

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
    # and the NETWORK page at the first start, for the mounting animation
    for lang in arrays.get('LANGS', []):
        checked += 1
        rel = f'assets/screens/network-first-{lang}.png'
        if not os.path.isfile(os.path.join(site, rel)):
            problems.append(f'js/mounting.js: missing {rel} (first start, language {lang})')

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

    # Languages of the main page (tools/build_pages.py --i18n)
    built = check_languages(site, pages, arrays.get('LANGS', []), problems)
    check_sitemap_alternates(site, built, problems)
    check_nav(site, pages, problems)
    llms_links = check_llms(site, main_canonical_of(site), problems)
    check_mounting(site, pages, problems)
    check_webapp(site, pages, arrays.get('LANGS', []), problems)
    still_sizes = check_still_sizes(site, pages, problems)
    check_credit(site, pages, problems)
    check_brand(site, pages, problems)

    # Device demo (js/sim.js): manifest, atlases, piece rectangles, hit areas
    pieces = check_sim(site, arrays, problems)

    # Install page: the vendored installer and, when present, the firmware
    installer = check_installer(site, problems)
    check_routes(site, problems)
    check_install_buttons(site, problems)
    check_headers(site, problems)
    firmware = check_firmware(site, problems)
    has_firmware = os.path.isdir(os.path.join(site, 'firmware'))

    if problems:
        print(f'check_site: {len(problems)} problem(s) in {site}:', file=sys.stderr)
        for p in problems:
            print('  ' + p, file=sys.stderr)
        return 1

    print(f'check_site: ok, {len(pages)} page(s), languages {", ".join(built)}, asset version {version}, '
          f'{checked} local references found, {ld_blocks} JSON-LD block(s) and sitemap.xml ok, '
          f'{models} model file(s) parse, '
          f'{pieces} demo piece(s) fit their atlas and the screen, installer {installer}, '
          'author credit ok, logo, icons and site.webmanifest ok, _routes.json ok, '
          f'{NOT_FOUND_PAGE} ok, {LLMS_FILE} ok ({llms_links} links), still sizes ok ({still_sizes}), '
          + 'two install buttons, _headers ok, '
          + (f'firmware {firmware} (files match firmware.json, update manifest ok)' if has_firmware
             else 'no firmware'))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
