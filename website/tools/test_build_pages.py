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
    added.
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


def main():
    with tempfile.TemporaryDirectory() as tmp:
        test_faq(tmp)
        test_lastmod(tmp)
        test_loose_markup(tmp)
        test_failures(tmp)
    if failed:
        print(f'test_build_pages: {len(failed)} failed, {passed} passed', file=sys.stderr)
        for f in failed:
            print('  ' + f, file=sys.stderr)
        return 1
    print(f'test_build_pages: ok, {passed} checks passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
