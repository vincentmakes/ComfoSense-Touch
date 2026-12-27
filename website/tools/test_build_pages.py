#!/usr/bin/env python3
"""Tests of tools/build_pages.py.

Usage: python3 tools/test_build_pages.py

The tests build made-up sites in a temporary folder:
  - the FAQ block: exactly one data-built="faq" block, before </head>, equal
    to the visible list (tags removed, entities such as &amp; and &rsquo;
    decoded, the text of a link inside an answer kept, <br> as a space,
    white space collapsed, the order kept); "</script>" written inside an answer cannot
    end the block; non-ASCII letters stay readable; the page is unchanged
    apart from the inserted block; a page without [data-faq] is unchanged;
  - loose markup in [data-faq]: a <p> without </p>, a stray end tag in a
    summary, three <details> = three items with the same texts;
  - sitemap.xml: one <url> per page with its canonical address, main page
    first, lastmod from --lastmod; default_lastmod() outside a git folder
    gives today (UTC);
  - every failure (a page without canonical address, a [data-faq] without
    question, a question without question text or without answer, two
    [data-faq], a page built twice, the main page without [data-faq], a bad
    --lastmod) gives exit code 1, a line on stderr and no file changed or
    added;
  - languages (--i18n): inner and attribute texts replaced, the build
    attributes removed, ../ before local addresses (srcset too; anchors and
    absolute addresses unchanged), <html lang>, canonical, og:url,
    og:locale and its alternates, hreflang alternates with x-default on
    every version, the viewers' data-lang and still, the language buttons'
    aria-pressed, aria-current on the own language link, the links of a
    language not built left out, the JSON-LD inLanguage / url /
    description, the i18n block (English has none), the sitemap alternates,
    the FAQ block in the language; English only = no menu, no alternates;
    every strict failure (missing, unknown, empty key; other tags; other
    <code> text; a text equal to English; a "js" key missing, unknown or
    with other placeholders; a tag in an attribute text; a title too long;
    a title equal to another language's; a marker name that differs from
    its list item; a missing still; a file of a language not in LANGS; an
    i18n/en.json) gives exit 1, a line on stderr and nothing written.
Exit 0 when all pass. Python 3, standard library only.
"""

import datetime
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, 'build_pages.py')
sys.path.insert(0, HERE)
from build_pages import default_lastmod, faq_items, faq_jsonld  # noqa: E402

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
    with open(path, 'w', encoding='utf-8', newline='') as fh:
        fh.write(data)


def read(path):
    with open(path, encoding='utf-8', newline='') as fh:
        return fh.read()


MAIN = """<!DOCTYPE html>
<html lang="en">
<head>
  <title>Main</title>
  <link rel="canonical" href="https://example.test/">
  <script type="application/ld+json">{"@context": "https://schema.org", "@type": "WebSite"}</script>
</head>
<body>
  <h1>Main</h1>
  <div class="faq" data-faq>
    <details class="faq-item" open>
      <summary><span>Salt &amp; pepper?</span><svg aria-hidden="true"><use href="#i-arrow"/></svg></summary>
      <div class="faq-answer"><p>Yes, it&rsquo;s   fine.
        Both <strong>work</strong>.</p></div>
    </details>
    <details class="faq-item">
      <summary>  Where is it?  </summary>
      <div class="faq-answer"><p>It is <a href="install/">installed from the browser</a>.<br>Done.</p></div>
    </details>
    <details class="faq-item">
      <summary>Script?</summary>
      <div class="faq-answer"><p>Write &lt;/script&gt; and &lt;!-- here, Zehnder&#8217;s W&auml;rme.</p></div>
    </details>
  </div>
</body>
</html>
"""

SUB = """<!DOCTYPE html>
<html lang="en">
<head>
  <title>Install</title>
  <link rel="canonical" href="https://example.test/install/">
</head>
<body><h1>Install</h1></body>
</html>
"""

EXPECTED = [
    ('Salt & pepper?', 'Yes, it\u2019s fine. Both work.'),
    ('Where is it?', 'It is installed from the browser. Done.'),
    ('Script?', 'Write </script> and <!-- here, Zehnder\u2019s W\u00e4rme.'),
]


def make_site(root, main=MAIN):
    write(os.path.join(root, 'index.html'), main)
    write(os.path.join(root, 'install', 'index.html'), SUB)


def snapshot(root):
    files = {}
    for dirpath, _, names in os.walk(root):
        for name in names:
            path = os.path.join(dirpath, name)
            files[os.path.relpath(path, root)] = read(path)
    return files


def run(root, *extra):
    return subprocess.run([sys.executable, BUILD, root, *extra], capture_output=True, text=True)


def blocks(text):
    return re.findall(r'<script type="application/ld\+json" data-built="faq">(.*?)</script>', text, re.S)


def test_faq(tmp):
    root = os.path.join(tmp, 'faq')
    make_site(root)
    check('faq_items reads the visible list', faq_items(MAIN) == EXPECTED, repr(faq_items(MAIN)))
    r = run(root, '--lastmod', '2026-01-31')
    check('run exits 0', r.returncode == 0, r.stderr)
    check('one summary line', 'index.html 3 questions' in r.stdout and 'lastmod 2026-01-31' in r.stdout, r.stdout)
    out = read(os.path.join(root, 'index.html'))
    found = blocks(out)
    check('exactly one FAQ block', len(found) == 1, str(len(found)))
    check('the block is before </head>', out.index('data-built="faq"') < out.index('</head>'))
    if found:
        data = json.loads(found[0])
        check('block equals the visible list', data == faq_jsonld(EXPECTED), json.dumps(data))
        check('FAQPage with Question / Answer',
              data.get('@type') == 'FAQPage' and data['mainEntity'][0]['@type'] == 'Question'
              and data['mainEntity'][0]['acceptedAnswer']['@type'] == 'Answer')
        check('no "<" in the block (</script> cannot end it)', '<' not in found[0])
        check('non-ASCII kept readable', 'W\u00e4rme' in found[0] and '\u2019' in found[0])
    # the rest of the page is unchanged
    without = re.sub(r'  <script type="application/ld\+json" data-built="faq">.*?</script>\n', '', out, flags=re.S)
    check('page unchanged apart from the block', without == MAIN)
    check('page without [data-faq] unchanged', read(os.path.join(root, 'install', 'index.html')) == SUB)
    # the built page still gives the same list (check_site.py reads it so)
    check('faq_items on the built page', faq_items(out) == EXPECTED)

    sitemap = read(os.path.join(root, 'sitemap.xml'))
    want = ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
            '  <url>\n    <loc>https://example.test/</loc>\n    <lastmod>2026-01-31</lastmod>\n  </url>\n'
            '  <url>\n    <loc>https://example.test/install/</loc>\n    <lastmod>2026-01-31</lastmod>\n  </url>\n'
            '</urlset>\n')
    check('sitemap content', sitemap == want, sitemap)
    check('no temporary file left', not any(n.endswith('.build-tmp') for n in snapshot(root)))

    # a second run fails (already built) and changes nothing
    before = snapshot(root)
    r = run(root, '--lastmod', '2026-02-01')
    check('second run fails', r.returncode == 1 and 'already has' in r.stderr, r.stderr)
    check('second run changes nothing', snapshot(root) == before)


NOT_FOUND = """<!DOCTYPE html>
<html lang="en">
<head>
  <title>Page not found</title>
  <meta name="robots" content="noindex">
</head>
<body><h1>Page not found</h1></body>
</html>
"""


def test_not_found_page(tmp):
    """404.html (the page for unknown addresses): no canonical needed, not in
    the sitemap, left as it is; with a canonical link the build fails."""
    root = os.path.join(tmp, 'notfound')
    make_site(root)
    write(os.path.join(root, '404.html'), NOT_FOUND)
    r = run(root, '--lastmod', '2026-01-31')
    check('404 page: run exits 0', r.returncode == 0, r.stderr)
    sitemap = read(os.path.join(root, 'sitemap.xml'))
    check('404 page: not in the sitemap', '404' not in sitemap and sitemap.count('<url>') == 2, sitemap)
    check('404 page: unchanged', read(os.path.join(root, '404.html')) == NOT_FOUND)

    root = os.path.join(tmp, 'notfound-canonical')
    make_site(root)
    write(os.path.join(root, '404.html'),
          NOT_FOUND.replace('</head>', '  <link rel="canonical" href="https://example.test/404">\n</head>'))
    before = snapshot(root)
    r = run(root, '--lastmod', '2026-01-31')
    check('404 page with a canonical: exit 1', r.returncode == 1, f'exit {r.returncode}')
    check('404 page with a canonical: message', '404.html: has a <link rel="canonical">' in r.stderr, r.stderr)
    check('404 page with a canonical: nothing changed or added', snapshot(root) == before)


def test_lastmod(tmp):
    plain = os.path.join(tmp, 'not-git')
    os.makedirs(plain)
    today = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%d')
    env_dir = os.environ.get('GIT_DIR')
    check('default_lastmod outside git = today (UTC)', env_dir is not None or default_lastmod(plain) == today,
          default_lastmod(plain))
    check('default_lastmod of the website folder is a date',
          re.match(r'^\d{4}-\d{2}-\d{2}$', default_lastmod()) is not None, default_lastmod())


def test_loose_markup(tmp):
    """Missing and stray end tags inside [data-faq] change nothing."""
    # (a) an answer whose <p> has no </p>
    no_p_end = MAIN.replace('Both <strong>work</strong>.</p></div>', 'Both <strong>work</strong>.</div>')
    check('answer <p> without </p>: same list', faq_items(no_p_end) == EXPECTED, repr(faq_items(no_p_end)))
    every_p = MAIN.replace('</p>', '')
    check('no </p> at all: same list', faq_items(every_p) == EXPECTED, repr(faq_items(every_p)))
    # (b) a stray </span> inside a summary
    stray = MAIN.replace('<summary>  Where is it?  </summary>', '<summary>  Where is it? </span> </summary>')
    check('stray </span> in a summary: same list', faq_items(stray) == EXPECTED, repr(faq_items(stray)))
    stray_em = MAIN.replace('<summary>Script?</summary>', '<summary>Script?</em></b></summary>')
    check('stray </em></b> in a summary: same list', faq_items(stray_em) == EXPECTED, repr(faq_items(stray_em)))
    # (c) three <details> always give three items, also with all of it at once
    both = no_p_end.replace('<summary>  Where is it?  </summary>', '<summary>  Where is it? </span> </summary>')
    both = both.replace('installed from the browser</a>.<br>Done.</p></div>', 'installed from the browser</a>.<br>Done.</div>')
    got = faq_items(both)
    check('three <details>, loose markup: three items', got is not None and len(got) == 3, repr(got))
    check('three <details>, loose markup: same texts', got == EXPECTED, repr(got))
    # the build of such a page gives the same block as the clean one
    root = os.path.join(tmp, 'loose')
    make_site(root, both)
    r = run(root, '--lastmod', '2026-01-31')
    found = blocks(read(os.path.join(root, 'index.html')))
    check('build of loose markup', r.returncode == 0 and len(found) == 1
          and json.loads(found[0]) == faq_jsonld(EXPECTED), r.stderr)


def failure_case(tmp, name, main, message, args=('--lastmod', '2026-01-31'), sub=None):
    root = os.path.join(tmp, 'fail-' + re.sub(r'\W+', '-', name))
    make_site(root, main)
    if sub is not None:
        write(os.path.join(root, 'install', 'index.html'), sub)
    before = snapshot(root)
    r = run(root, *args)
    check(f'{name}: exit 1', r.returncode == 1, f'exit {r.returncode}, stdout {r.stdout!r}')
    check(f'{name}: message', message in r.stderr, r.stderr)
    check(f'{name}: nothing changed or added', snapshot(root) == before)


def test_failures(tmp):
    failure_case(tmp, 'no canonical', MAIN.replace('  <link rel="canonical" href="https://example.test/">\n', ''),
                 'no <link rel="canonical"')
    failure_case(tmp, 'no canonical on the second page', MAIN, 'install/index.html: no <link rel="canonical"',
                 sub=SUB.replace('<link rel="canonical" href="https://example.test/install/">', ''))
    empty = re.sub(r'<div class="faq" data-faq>.*?\n  </div>', '<div class="faq" data-faq></div>', MAIN, flags=re.S)
    failure_case(tmp, 'faq without item', empty, 'has no question')
    failure_case(tmp, 'item without question', MAIN.replace('<summary>  Where is it?  </summary>', '<summary> </summary>'),
                 'question 2 has no <summary> text')
    failure_case(tmp, 'item without answer', MAIN.replace(
        '<div class="faq-answer"><p>It is <a href="install/">installed from the browser</a>.<br>Done.</p></div>', ''),
        'has no .faq-answer text')
    failure_case(tmp, 'two faq lists', MAIN.replace('</body>', '<div data-faq><details><summary>Q</summary>'
                                                    '<div class="faq-answer">A</div></details></div>\n</body>'),
                 '2 [data-faq] elements')
    failure_case(tmp, 'already built', MAIN.replace('</head>', '<script type="application/ld+json" data-built="faq">{}</script>\n</head>'),
                 'already has')
    nofaq = re.sub(r'  <div class="faq" data-faq>.*?\n  </div>\n', '', MAIN, flags=re.S)
    failure_case(tmp, 'main page without faq', nofaq, 'index.html: no [data-faq]')
    failure_case(tmp, 'bad lastmod', MAIN, 'is not a date', args=('--lastmod', '2026-13-01'))


# ---------------------------------------------------------------------------
# Languages
# ---------------------------------------------------------------------------

LANG_MAIN = """<!DOCTYPE html>
<html lang="en">
<head>
  <title data-i18n="meta.title">Main page title</title>
  <meta name="description" content="An English description that is long enough for the limit here." data-i18n-attr="content:meta.description">
  <link rel="canonical" href="https://example.test/">
  <meta property="og:url" content="https://example.test/">
  <meta property="og:locale" content="en_US">
  <link rel="stylesheet" href="css/a.css">
  <script type="application/ld+json">
  {
    "@context": "https://schema.org",
    "@type": "SoftwareApplication",
    "inLanguage": "en",
    "url": "https://example.test/",
    "description": "An English description that is long enough for the limit here.",
    "author": { "@type": "Person", "name": "Vincent Verdet", "url": "https://cv.example.test" }
  }
  </script>
</head>
<body>
  <nav>
    <a href="#faq" data-i18n="footer.faq">FAQ</a>
    <a href="install/" data-i18n="nav.install">Install</a>
    <a href="https://github.com/x/y">GitHub</a>
    <details class="lang-menu" data-lang-menu>
      <summary><span data-lang-current>EN</span></summary>
      <a class="lang-link" href="./" hreflang="en" lang="en" data-lang-link="en" aria-current="true">English</a>
      <a class="lang-link" href="de/" hreflang="de" lang="de" data-lang-link="de">Deutsch</a>
      <a class="lang-link" href="fr/" hreflang="fr" lang="fr" data-lang-link="fr">Fran&ccedil;ais</a>
    </details>
  </nav>
  <!-- AUTHOR CREDIT: never remove (see CLAUDE.md). -->
  <h1 data-i18n="hero.title">Control <em>your</em> unit</h1>
  <p data-i18n="hero.code">Send <code>ventilation_level_2</code> now.</p>
  <div class="viewer" data-viewer data-device="wall" data-page="main" data-lang="en">
    <img class="viewer-still" src="assets/stills/wall-main.png" srcset="assets/a.png 300w, ./assets/b.png 600w, assets/stills/wall-main-700.png 700w, assets/stills/wall-main.png 1040w" sizes="50vw" alt="A wall display" data-i18n-attr="alt:viewer.alt">
  </div>
  <button data-set-lang="en" aria-pressed="true">EN</button>
  <button data-set-lang="de" aria-pressed="false">DE</button>
  <ol><li data-feature="controls" data-i18n="kf.controls"><strong>Controls:</strong> speed and boost</li></ol>
  <div class="faq" data-faq>
    <details><summary data-i18n="faq.1.q">Which units?</summary>
      <div class="faq-answer" data-i18n="faq.1.a"><p>The Q350.</p></div></details>
  </div>
</body>
</html>
"""

LANG_JS = """// BEGIN EN (strict JSON, read by tools/build_pages.py)
export const EN = {
  "marker.controls": "Controls",
  "sim.boost": "BOOST, {minutes} minutes"
};
// END EN
"""

LANG_DE = {
    'meta.title': 'Titel der Hauptseite',
    'meta.description': 'Eine deutsche Beschreibung, die lang genug f\u00fcr die Grenze hier ist.',
    'footer.faq': 'FAQ',
    'nav.install': 'Installieren',
    'hero.title': 'Steuern Sie <em>Ihr</em> Ger\u00e4t',
    'hero.code': 'Senden Sie jetzt <code>ventilation_level_2</code>.',
    'viewer.alt': 'Ein Wanddisplay',
    'kf.controls': '<strong>Bedienung:</strong> Stufe und Boost',
    'faq.1.q': 'Welche Ger\u00e4te?',
    'faq.1.a': '<p>Das Q350.</p>',
    'js': {'marker.controls': 'Bedienung', 'sim.boost': 'BOOST, {minutes} Minuten'},
}


def make_lang_site(root, main=LANG_MAIN, de=LANG_DE, js=LANG_JS, extra=None):
    write(os.path.join(root, 'site', 'index.html'), main)
    write(os.path.join(root, 'site', 'install', 'index.html'), SUB)
    write(os.path.join(root, 'site', 'js', 'devices.js'),
          "export const PAGES = ['main', 'performance'];\nexport const LANGS = ['en', 'de', 'fr'];\n")
    write(os.path.join(root, 'site', 'js', 'i18n.js'), js)
    write(os.path.join(root, 'site', 'assets', 'stills', 'wall-main-de.png'), 'png')
    write(os.path.join(root, 'site', 'assets', 'stills', 'wall-main-de-700.png'), 'png')
    os.makedirs(os.path.join(root, 'i18n'), exist_ok=True)
    if de is not None:
        write(os.path.join(root, 'i18n', 'de.json'), json.dumps(de, ensure_ascii=False))
    for name, data in (extra or {}).items():
        write(os.path.join(root, 'i18n', name), data)


def lang_run(root, *extra):
    return run(os.path.join(root, 'site'), '--i18n', os.path.join(root, 'i18n'), '--lastmod', '2026-01-31', *extra)


def test_languages(tmp):
    root = os.path.join(tmp, 'lang')
    make_lang_site(root)
    r = lang_run(root)
    check('languages: run exits 0', r.returncode == 0, r.stderr)
    check('languages: summary', 'languages en, de' in r.stdout and 'de/index.html 1 questions' in r.stdout, r.stdout)
    site = os.path.join(root, 'site')
    en = read(os.path.join(site, 'index.html'))
    de = read(os.path.join(site, 'de', 'index.html'))
    check('no fr page (no fr.json)', not os.path.exists(os.path.join(site, 'fr')))
    for name, page in (('en', en), ('de', de)):
        check(f'{name}: build attributes removed',
              not re.search(r'data-i18n|data-lang-link|data-lang-menu|data-lang-current', page), page)
        check(f'{name}: hreflang alternates',
              '<link rel="alternate" hreflang="en" href="https://example.test/">\n'
              '  <link rel="alternate" hreflang="de" href="https://example.test/de/">\n'
              '  <link rel="alternate" hreflang="x-default" href="https://example.test/">' in page, page[:900])
        check(f'{name}: no link of a language not built', 'hreflang="fr"' not in page and 'Fran' not in page)
    # English: texts as written
    check('en: texts unchanged', '<h1>Control <em>your</em> unit</h1>' in en and 'alt="A wall display"' in en)
    check('en: og:locale alternate', '<meta property="og:locale:alternate" content="de_DE">' in en)
    check('en: aria-current on English', 'href="./" hreflang="en" lang="en" aria-current="true"' in en)
    check('en: current code', '<span>EN</span>' in en)
    check('en: no i18n block', 'id="i18n"' not in en)
    check('en: addresses unchanged', 'href="css/a.css"' in en and 'href="install/"' in en)
    # German
    check('de: lang', '<html lang="de">' in de)
    check('de: HTML comments kept (author credit)', '<!-- AUTHOR CREDIT: never remove (see CLAUDE.md). -->' in de
          and '<!-- AUTHOR CREDIT: never remove (see CLAUDE.md). -->' in en)
    check('de: canonical and og:url', '<link rel="canonical" href="https://example.test/de/">' in de
          and '<meta property="og:url" content="https://example.test/de/">' in de)
    check('de: og:locale', '<meta property="og:locale" content="de_DE">' in de
          and '<meta property="og:locale:alternate" content="en_US">' in de)
    check('de: title', '<title>Titel der Hauptseite</title>' in de)
    check('de: inner html', '<h1>Steuern Sie <em>Ihr</em> Ger\u00e4t</h1>' in de)
    check('de: attribute text', 'content="Eine deutsche Beschreibung, die lang genug f\u00fcr die Grenze hier ist."' in de
          and 'alt="Ein Wanddisplay"' in de)
    check('de: same-as-English key kept', '<a href="#faq">FAQ</a>' in de)
    check('de: ../ before local addresses', 'href="../css/a.css"' in de and 'href="../install/"' in de
          and 'href="../"' in de and 'href="../de/"' in de)
    check('de: srcset, the stills in German',
          'srcset="../assets/a.png 300w, ../assets/b.png 600w, ../assets/stills/wall-main-de-700.png 700w, '
          '../assets/stills/wall-main-de.png 1040w" sizes="50vw"' in de, de)
    check('de: anchors and other hosts unchanged', 'href="#faq"' in de and 'href="https://github.com/x/y"' in de)
    check('de: still in German', 'src="../assets/stills/wall-main-de.png"' in de)
    check('de: viewer data-lang', 'data-lang="de"' in de and 'data-lang="en"' not in de)
    check('de: aria-pressed', '<button data-set-lang="en" aria-pressed="false">' in de
          and '<button data-set-lang="de" aria-pressed="true">' in de)
    check('de: aria-current moved', 'hreflang="de" lang="de" aria-current="true"' in de
          and 'hreflang="en" lang="en">English' in de)
    check('de: current code', '<span>DE</span>' in de)
    m = re.search(r'<script type="application/json" id="i18n">(.*?)</script>', de, re.S)
    check('de: i18n block before </head>', m is not None and de.index('id="i18n"') < de.index('</head>'))
    if m:
        check('de: i18n block = "js"', json.loads(m.group(1)) == LANG_DE['js'], m.group(1))
    ld = re.findall(r'<script type="application/ld\+json">\n(.*?)\n\s*</script>', de, re.S)
    if ld:
        data = json.loads(ld[0])
        check('de: JSON-LD', data['inLanguage'] == 'de' and data['url'] == 'https://example.test/de/'
              and data['description'] == LANG_DE['meta.description'], ld[0])
        check('de: JSON-LD author kept (its own url not rewritten)',
              data.get('author') == {'@type': 'Person', 'name': 'Vincent Verdet', 'url': 'https://cv.example.test'}, ld[0])
    else:
        check('de: JSON-LD found', False)
    faq = blocks(de)
    check('de: FAQ block in German', len(faq) == 1 and json.loads(faq[0])['mainEntity'][0]['name'] == 'Welche Ger\u00e4te?')
    sitemap = read(os.path.join(site, 'sitemap.xml'))
    check('sitemap: three pages, alternates on the two versions',
          sitemap.count('<url>') == 3 and sitemap.count('hreflang="x-default"') == 2
          and 'xmlns:xhtml="http://www.w3.org/1999/xhtml"' in sitemap
          and '<loc>https://example.test/de/</loc>' in sitemap, sitemap)

    # English only: no menu, no alternates
    root = os.path.join(tmp, 'lang-en')
    make_lang_site(root, de=None)
    r = lang_run(root)
    en = read(os.path.join(root, 'site', 'index.html'))
    check('English only: exit 0', r.returncode == 0 and 'languages en;' in r.stdout, r.stdout + r.stderr)
    check('English only: no menu, no alternates', 'lang-menu' not in en and 'hreflang' not in en
          and 'og:locale:alternate' not in en and 'data-i18n' not in en, en)
    check('English only: sitemap without alternates', 'xhtml' not in read(os.path.join(root, 'site', 'sitemap.xml')))


def lang_failure(tmp, name, message, de=LANG_DE, main=LANG_MAIN, js=LANG_JS, extra=None, unlink=None):
    root = os.path.join(tmp, 'lfail-' + re.sub(r'\W+', '-', name))
    make_lang_site(root, main=main, de=de, js=js, extra=extra)
    if unlink:
        os.remove(os.path.join(root, 'site', unlink))
    before = snapshot(root)
    r = lang_run(root)
    check(f'{name}: exit 1', r.returncode == 1, f'exit {r.returncode}, stdout {r.stdout!r}')
    check(f'{name}: message', message in r.stderr, r.stderr)
    check(f'{name}: nothing changed or added', snapshot(root) == before)


def changed(**kw):
    d = dict(LANG_DE)
    d['js'] = dict(LANG_DE['js'])
    for k, v in kw.items():
        k = k.replace('__', '.')
        if k.startswith('js.'):
            if v is None:
                d['js'].pop(k[3:])
            else:
                d['js'][k[3:]] = v
        elif v is None:
            d.pop(k)
        else:
            d[k] = v
    return d


def test_language_failures(tmp):
    lang_failure(tmp, 'missing key', 'missing key hero.title', changed(hero__title=None))
    lang_failure(tmp, 'unknown key', 'unknown key hero.extra', dict(LANG_DE, **{'hero.extra': 'x'}))
    lang_failure(tmp, 'empty key', 'key nav.install is empty', changed(nav__install='  '))
    lang_failure(tmp, 'other tags', 'key hero.title: the tags differ', changed(hero__title='Steuern Sie <b>Ihr</b> Ger\u00e4t'))
    lang_failure(tmp, 'lost tag', 'key hero.title: the tags differ', changed(hero__title='Steuern Sie Ihr Ger\u00e4t'))
    lang_failure(tmp, 'other code text', 'the <code> texts must stay', changed(hero__code='Senden Sie <code>stufe_2</code>.'))
    lang_failure(tmp, 'same as English', 'key nav.install is the same as the English text', changed(nav__install='Install'))
    lang_failure(tmp, 'tag in an attribute text', 'is an attribute text: no tags', changed(viewer__alt='Ein <b>Display</b>'))
    lang_failure(tmp, 'js key missing', 'missing "js" key sim.boost', changed(js__sim__boost=None))
    lang_failure(tmp, 'js key unknown', 'unknown "js" key sim.other', changed(js__sim__other='x'))
    lang_failure(tmp, 'js placeholder', 'must have the placeholders', changed(js__sim__boost='BOOST, {minuten} Minuten'))
    lang_failure(tmp, 'js tag', 'has a "<"', changed(js__sim__boost='BOOST, <b>{minutes}</b>'))
    lang_failure(tmp, 'no js object', 'no "js" object', {k: v for k, v in LANG_DE.items() if k != 'js'})
    lang_failure(tmp, 'title too long', 'meta.title has 71 characters', changed(meta__title='T' * 71))
    fr = changed(meta__description='Une description fran\u00e7aise assez longue pour la limite fix\u00e9e ici.')
    lang_failure(tmp, 'title of another language', 'meta.title of fr is the same as the one of de',
                 extra={'fr.json': json.dumps(fr)})
    lang_failure(tmp, 'marker differs', '"js" marker.controls is \'Steuerung\'', changed(js__marker__controls='Steuerung'))
    lang_failure(tmp, 'missing still', 'missing assets/stills/wall-main-de.png', unlink=os.path.join('assets', 'stills', 'wall-main-de.png'))
    lang_failure(tmp, 'missing small still', 'missing assets/stills/wall-main-de-700.png (srcset',
                 unlink=os.path.join('assets', 'stills', 'wall-main-de-700.png'))
    lang_failure(tmp, 'language not in LANGS', 'i18n/pt.json: pt is not a language of LANGS', extra={'pt.json': '{}'})
    lang_failure(tmp, 'English file', 'i18n/en.json: English has no file', extra={'en.json': '{}'})
    lang_failure(tmp, 'not JSON', 'i18n/de.json: not valid JSON', de=None, extra={'de.json': '{'})


def main():
    with tempfile.TemporaryDirectory() as tmp:
        test_faq(tmp)
        test_not_found_page(tmp)
        test_lastmod(tmp)
        test_loose_markup(tmp)
        test_failures(tmp)
        test_languages(tmp)
        test_language_failures(tmp)
    if failed:
        print(f'test_build_pages: {len(failed)} failed, {passed} passed', file=sys.stderr)
        for f in failed:
            print('  ' + f, file=sys.stderr)
        return 1
    print(f'test_build_pages: ok, {passed} checks passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
