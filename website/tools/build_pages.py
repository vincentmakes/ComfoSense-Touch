#!/usr/bin/env python3
"""Build steps on the copied pages of the site.

Usage: python3 tools/build_pages.py _site [--lastmod YYYY-MM-DD]

Run by build.sh after the copies and before tools/stamp_assets.py.

1. FAQ structured data. A page with a [data-faq] element (the main page,
   index.html, must have one) gets one
   <script type="application/ld+json" data-built="faq"> block before
   </head>: a schema.org FAQPage whose mainEntity lists the visible
   questions in their order. Each <details> inside [data-faq] is one
   question: the question is the text of its <summary>, the answer the
   text of its .faq-answer element (tags removed, entities decoded, white
   space collapsed, <br> read as a space, link texts kept as plain text). The source pages have
   no such block: the visible list is the only place a question is written.
   The JSON keeps non-ASCII letters as they are and writes every "<" as
   \\u003c, so no text can end the script element.
2. sitemap.xml at the site root: one <url> per .html page, <loc> = the
   page's <link rel="canonical">, <lastmod> = --lastmod if given, else the
   date of the last git commit that touched the website folder, else of
   HEAD, else today (UTC) (the clone may be shallow, or git missing).

Fails (exit 1, one line per problem on stderr, no file changed) when a page
has no canonical address, more than one [data-faq], a [data-faq] without a
question, a question without question text or answer text, an existing
data-built="faq" block (a page built twice), no </head> to insert before,
or when index.html has no [data-faq]. Files are written only when every
page was processed (each through a temporary file and a rename).
Prints one line: the questions per page and the sitemap.
Python 3, standard library only.
"""

import datetime
import json
import os
import re
import subprocess
import sys
from html.parser import HTMLParser
from xml.sax.saxutils import escape as xml_escape

MAIN_PAGE = 'index.html'
SITEMAP = 'sitemap.xml'
BUILT_ATTR = 'data-built'
FAQ_BUILT = 'faq'
LASTMOD = re.compile(r'^\d{4}-\d{2}-\d{2}$')
VOID = {'area', 'base', 'br', 'col', 'embed', 'hr', 'img', 'input', 'link', 'meta',
        'param', 'source', 'track', 'wbr'}
WEBSITE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class BuildError(Exception):
    """A problem that stops the build; the message names the page."""


def collapse(text):
    """White space runs to one space, trimmed."""
    return ' '.join(text.split())


class PageParser(HTMLParser):
    """Reads what the build needs from one page: canonical address, the
    [data-faq] lists (question and answer texts), data-built blocks."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.canonical = None
        self.faq_lists = []      # one list of [question, answer] per [data-faq]
        self.built = []          # data-built values found
        self.stack = []          # names of the open non-void elements
        self.faq_depth = None    # depth of the open [data-faq], or None
        self.item = None         # [question parts, answer parts] of the open <details>
        self.item_depth = None
        self.capture = None      # 'q' or 'a' while inside summary / .faq-answer
        self.capture_depth = None

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == 'link' and (a.get('rel') or '').lower() == 'canonical' and a.get('href'):
            self.canonical = a['href'].strip()
        if a.get(BUILT_ATTR) is not None:
            self.built.append(a.get(BUILT_ATTR))
        if tag in VOID:
            if tag == 'br':
                self.handle_data(' ')   # a line break separates words
            return
        self.stack.append(tag)
        depth = len(self.stack)
        if 'data-faq' in a:
            self.faq_lists.append([])
            if self.faq_depth is None:
                self.faq_depth = depth
            return
        if self.faq_depth is None:
            return
        if tag == 'details' and self.item is None:
            self.item = [[], []]
            self.item_depth = depth
            self.faq_lists[-1].append(self.item)
        elif self.item is not None and self.capture is None:
            classes = (a.get('class') or '').split()
            if tag == 'summary':
                self.capture, self.capture_depth = 'q', depth
            elif 'faq-answer' in classes:
                self.capture, self.capture_depth = 'a', depth

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        if tag not in VOID:
            self.handle_endtag(tag)

    def handle_endtag(self, tag):
        """An end tag closes its element and every element opened inside it
        that was left without an end tag (e.g. a <p> without </p>); an end
        tag with no open element of that name is ignored."""
        if tag in VOID or tag not in self.stack:
            return
        while self.stack:
            depth = len(self.stack)
            name = self.stack.pop()
            if self.capture is not None and depth == self.capture_depth:
                self.capture = self.capture_depth = None
            if self.item is not None and depth == self.item_depth:
                self.item = self.item_depth = None
            if self.faq_depth is not None and depth == self.faq_depth:
                self.faq_depth = None
            if name == tag:
                break

    def handle_data(self, data):
        if self.capture is not None and self.item is not None:
            self.item[0 if self.capture == 'q' else 1].append(data)


def parse_page(text):
    parser = PageParser()
    parser.feed(text)
    parser.close()
    return parser


def faq_items(text, where='page'):
    """The visible questions of a page as [(question, answer)], or None when
    the page has no [data-faq]. Raises BuildError on a broken list."""
    lists = parse_page(text).faq_lists
    if not lists:
        return None
    if len(lists) > 1:
        raise BuildError(f'{where}: {len(lists)} [data-faq] elements, expected at most one')
    items = []
    for n, (q_parts, a_parts) in enumerate(lists[0], 1):
        question, answer = collapse(''.join(q_parts)), collapse(''.join(a_parts))
        if not question:
            raise BuildError(f'{where}: [data-faq] question {n} has no <summary> text')
        if not answer:
            raise BuildError(f'{where}: [data-faq] question {n} ({question!r}) has no .faq-answer text')
        items.append((question, answer))
    if not items:
        raise BuildError(f'{where}: [data-faq] has no question (<details>)')
    return items


def faq_jsonld(items):
    """schema.org FAQPage for [(question, answer)]."""
    return {
        '@context': 'https://schema.org',
        '@type': 'FAQPage',
        'mainEntity': [
            {'@type': 'Question', 'name': q,
             'acceptedAnswer': {'@type': 'Answer', 'text': a}}
            for q, a in items
        ],
    }


def script_json(data):
    """JSON for inside a <script> element: no "<", so nothing can end it."""
    return json.dumps(data, ensure_ascii=False, indent=2).replace('<', '\\u003c')


def faq_block(items):
    body = script_json(faq_jsonld(items)).replace('\n', '\n  ')
    return (f'  <script type="application/ld+json" {BUILT_ATTR}="{FAQ_BUILT}">\n'
            f'  {body}\n  </script>\n')


def build_page(text, where):
    """(new text or None when unchanged, number of questions, canonical)."""
    parser = parse_page(text)
    if not parser.canonical:
        raise BuildError(f'{where}: no <link rel="canonical" href="...">')
    if FAQ_BUILT in parser.built:
        raise BuildError(f'{where}: already has a {BUILT_ATTR}="{FAQ_BUILT}" block (built twice?)')
    items = faq_items(text, where)
    if items is None:
        return None, 0, parser.canonical
    head_end = re.search(r'</head\s*>', text, re.IGNORECASE)
    if head_end is None:
        raise BuildError(f'{where}: no </head> to insert the FAQ block before')
    i = head_end.start()
    return text[:i] + faq_block(items) + text[i:], len(items), parser.canonical


def sitemap_xml(entries):
    """sitemap.xml text for [(loc, lastmod)]."""
    lines = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">']
    for loc, lastmod in entries:
        lines += ['  <url>', f'    <loc>{xml_escape(loc)}</loc>',
                  f'    <lastmod>{lastmod}</lastmod>', '  </url>']
    lines.append('</urlset>')
    return '\n'.join(lines) + '\n'


def git_date(cwd, *args):
    try:
        out = subprocess.run(['git', 'log', '-1', '--format=%cs', *args], cwd=cwd,
                             capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.SubprocessError):
        return None
    value = out.stdout.strip()
    return value if out.returncode == 0 and LASTMOD.match(value) else None


def default_lastmod(website_dir=WEBSITE_DIR):
    """Last commit that touched website_dir, else HEAD, else today (UTC)."""
    if os.path.isdir(website_dir):
        found = git_date(website_dir, '--', '.') or git_date(website_dir)
        if found:
            return found
    return datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%d')


def html_pages(site):
    """Relative POSIX paths of the .html pages, main page first."""
    pages = []
    for dirpath, dirs, files in os.walk(site):
        dirs.sort()
        for name in sorted(files):
            if name.endswith('.html'):
                pages.append(os.path.relpath(os.path.join(dirpath, name), site).replace(os.sep, '/'))
    pages.sort(key=lambda p: (p != MAIN_PAGE, p.count('/'), p))
    return pages


def build(site, lastmod):
    """{relative path: new text} for the site, and a summary. Raises
    BuildError listing every problem; nothing is written here."""
    problems, outputs, counts, entries = [], {}, [], []
    pages = html_pages(site)
    if MAIN_PAGE not in pages:
        problems.append(f'{MAIN_PAGE}: missing')
    for rel in pages:
        with open(os.path.join(site, rel), encoding='utf-8', newline='') as fh:
            text = fh.read()
        try:
            new, count, canonical = build_page(text, rel)
        except BuildError as exc:
            problems.append(str(exc))
            continue
        if rel == MAIN_PAGE and count == 0:
            problems.append(f'{MAIN_PAGE}: no [data-faq] (the questions of the main page)')
        if new is not None:
            outputs[rel] = new
            counts.append(f'{rel} {count} questions')
        entries.append((canonical, lastmod))
    if problems:
        raise BuildError('\n'.join(problems))
    outputs[SITEMAP] = sitemap_xml(entries)
    summary = (f'build_pages: FAQ {", ".join(counts) or "none"}; '
               f'{SITEMAP} {len(entries)} page(s), lastmod {lastmod}')
    return outputs, summary


def write_all(site, outputs):
    """Every file through a temporary file in its folder, then renamed."""
    temps = []
    try:
        for rel, text in outputs.items():
            path = os.path.join(site, rel)
            tmp = path + '.build-tmp'
            with open(tmp, 'w', encoding='utf-8', newline='') as fh:
                fh.write(text)
            temps.append((tmp, path))
        for tmp, path in temps:
            os.replace(tmp, path)
    finally:
        for tmp, _ in temps:
            if os.path.exists(tmp):
                os.remove(tmp)


def main(argv):
    args = argv[1:]
    lastmod = None
    if len(args) == 3 and args[1] == '--lastmod':
        lastmod = args[2]
        args = args[:1]
    if len(args) != 1:
        print('usage: build_pages.py <built site folder> [--lastmod YYYY-MM-DD]', file=sys.stderr)
        return 2
    if lastmod is not None:
        try:
            ok = bool(LASTMOD.match(lastmod)) and datetime.date.fromisoformat(lastmod) is not None
        except ValueError:
            ok = False
        if not ok:
            print(f'build_pages: --lastmod {lastmod!r} is not a date YYYY-MM-DD', file=sys.stderr)
            return 1
    site = os.path.abspath(args[0])
    if not os.path.isdir(site):
        print(f'build_pages: {site} is not a folder', file=sys.stderr)
        return 1
    try:
        outputs, summary = build(site, lastmod or default_lastmod())
    except BuildError as exc:
        for line in str(exc).splitlines():
            print(f'build_pages: {line}', file=sys.stderr)
        return 1
    write_all(site, outputs)
    print(summary)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
