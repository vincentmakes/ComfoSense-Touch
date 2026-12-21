#!/usr/bin/env python3
"""Give the addresses of the built site's assets a version.

Usage: python3 tools/stamp_assets.py _site

/assets/* is cached for a month (_headers) and the file names never change.
So the build adds ?v=<version> to the addresses: a changed file gets a new
address, and a visitor never sees an old picture.

The version V is one for the whole site: the first 10 hex digits of a
sha256 over every file under <site>/assets/, in the sorted order of the
POSIX relative path; for each file: the path (UTF-8), one NUL byte, the
file length as decimal text, one NUL byte, the content. The same files
give the same V on any machine (asset_version()).

In every *.html page under the site:
  - the <html> start tag gets data-asset-version="V" (js/viewer.js reads
    it and adds ?v=V to every address it builds under assets/);
  - src of <img>, and every candidate of srcset of <img> and <source>, get
    ?v=V when the address is local and points (from the page's folder) to
    a file under <site>/assets/.
Nothing else is changed: not <link> (favicon; the font preload must stay
equal to the address in the CSS, or the font loads twice), not the
absolute og:image / twitter:image, not the CSS or JS files.

Fails (exit 1, one line per problem on stderr, no file changed) when a page
has not exactly one <html> start tag, a page already has
data-asset-version, an address to stamp already has a query, or an address
under assets/ points to a missing file. The pages are written only when all
were processed without a problem.
Prints one line: the version and the number of addresses per page.
Python 3, standard library only.
"""

import hashlib
import html
import os
import re
import sys
from html.parser import HTMLParser
from urllib.parse import unquote, urlsplit

VERSION_LENGTH = 10
ATTR = 'data-asset-version'
# src / srcset attribute with a quoted value, inside one start tag
TAG_ATTR = re.compile(r"""(?<=\s)(src|srcset)(\s*=\s*)(?:"([^"]*)"|'([^']*)')""", re.IGNORECASE)
TAG_ATTR_UNQUOTED = re.compile(r"""(?<=\s)(src|srcset)\s*=\s*[^\s"'>]""", re.IGNORECASE)


def asset_files(site_dir):
    """Sorted list of (POSIX relative path under assets/, absolute path)."""
    root = os.path.join(site_dir, 'assets')
    found = []
    for dirpath, dirs, files in os.walk(root):
        dirs.sort()
        for name in files:
            full = os.path.join(dirpath, name)
            rel = os.path.relpath(full, root).replace(os.sep, '/')
            found.append((rel, full))
    found.sort(key=lambda item: item[0])
    return found


def asset_version(site_dir):
    """The site-wide version of everything under <site_dir>/assets/."""
    h = hashlib.sha256()
    for rel, full in asset_files(site_dir):
        with open(full, 'rb') as fh:
            data = fh.read()
        h.update(rel.encode('utf-8'))
        h.update(b'\0')
        h.update(str(len(data)).encode('ascii'))
        h.update(b'\0')
        h.update(data)
    return h.hexdigest()[:VERSION_LENGTH]


def html_pages(site_dir):
    pages = []
    for dirpath, dirs, files in os.walk(site_dir):
        dirs.sort()
        for name in sorted(files):
            if name.endswith('.html'):
                pages.append(os.path.join(dirpath, name))
    return pages


class TagFinder(HTMLParser):
    """Start tags of <html>, <img> and <source> with their place in the text."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.tags = []  # (tag, line, column, raw start tag text, attrs)

    def handle_starttag(self, tag, attrs):
        if tag in ('html', 'img', 'source'):
            line, col = self.getpos()
            self.tags.append((tag, line, col, self.get_starttag_text(), attrs))

    handle_startendtag = handle_starttag


def asset_target(site_dir, page_dir, ref):
    """Absolute path when ref is a local address under <site>/assets/, else None."""
    ref = ref.strip()
    if not ref or ref.startswith('#'):
        return None
    parts = urlsplit(ref)
    if parts.scheme or parts.netloc or ref.startswith('//'):
        return None
    path = unquote(parts.path)
    if not path:
        return None
    if path.startswith('/'):
        full = os.path.join(site_dir, path.lstrip('/'))
    else:
        full = os.path.join(page_dir, path)
    full = os.path.normpath(full)
    assets = os.path.join(os.path.normpath(site_dir), 'assets') + os.sep
    return full if full.startswith(assets) else None


def stamp_ref(site_dir, page_dir, ref, version, where, problems):
    """ref with ?v=version when it points under assets/ (else unchanged).
    Returns (new ref, 1 when stamped else 0)."""
    target = asset_target(site_dir, page_dir, ref)
    if target is None:
        return ref, 0
    parts = urlsplit(ref.strip())
    if parts.query or '?' in ref:
        problems.append(f'{where}: {ref} already has a query')
        return ref, 0
    if not os.path.isfile(target):
        problems.append(f'{where}: {ref} points to a missing file '
                        f'({os.path.relpath(target, site_dir)})')
        return ref, 0
    stripped = ref.strip()
    base, hash_mark, fragment = stripped.partition('#')
    return base + '?v=' + version + hash_mark + fragment, 1


def stamp_srcset(site_dir, page_dir, value, version, where, problems):
    count = 0
    out = []
    for item in value.split(','):
        lead = item[:len(item) - len(item.lstrip())]
        body = item.strip()
        if not body:
            out.append(item)
            continue
        url, sep, rest = body.partition(' ')
        new, n = stamp_ref(site_dir, page_dir, url, version, where, problems)
        count += n
        trail = item[len(item.rstrip()):]
        out.append(lead + new + sep + rest + trail)
    return ','.join(out), count


def process_page(site_dir, page, version, problems):
    """Returns (new text, number of addresses stamped); problems are appended."""
    rel_page = os.path.relpath(page, site_dir).replace(os.sep, '/')
    page_dir = os.path.dirname(page)
    with open(page, encoding='utf-8', newline='') as fh:
        text = fh.read()
    finder = TagFinder()
    finder.feed(text)
    finder.close()

    line_starts = [0]
    for m in re.finditer('\n', text):
        line_starts.append(m.end())

    html_tags = [t for t in finder.tags if t[0] == 'html']
    if len(html_tags) != 1:
        problems.append(f'{rel_page}: {len(html_tags)} <html> start tags, expected exactly one')
        return None, 0
    if any(name == ATTR for name, _ in html_tags[0][4]):
        problems.append(f'{rel_page}: already has {ATTR} (stamped twice?)')
        return None, 0

    edits = []  # (start offset, end offset, new raw tag)
    count = 0
    for tag, line, col, raw, attrs in finder.tags:
        start = line_starts[line - 1] + col
        if text[start:start + len(raw)] != raw:
            problems.append(f'{rel_page}:{line}: could not find the <{tag}> start tag in the text')
            continue
        where = f'{rel_page}:{line}'
        if tag == 'html':
            end = len(raw) - (2 if raw.endswith('/>') else 1)
            new_raw = raw[:end].rstrip() + f' {ATTR}="{version}"' + raw[end:]
            edits.append((start, start + len(raw), new_raw))
            continue
        if TAG_ATTR_UNQUOTED.search(raw):
            problems.append(f'{where}: <{tag}> has an unquoted src or srcset')
            continue

        def repl(m):
            nonlocal count
            name = m.group(1).lower()
            quote = '"' if m.group(3) is not None else "'"
            value = html.unescape(m.group(3) if m.group(3) is not None else m.group(4))
            if name == 'src' and tag == 'img':
                new, n = stamp_ref(site_dir, page_dir, value, version, where, problems)
            elif name == 'srcset':
                new, n = stamp_srcset(site_dir, page_dir, value, version, where, problems)
            else:
                return m.group(0)
            if not n:
                return m.group(0)
            count += n
            return m.group(1) + m.group(2) + quote + html.escape(new, quote=True) + quote

        new_raw = TAG_ATTR.sub(repl, raw)
        if new_raw != raw:
            edits.append((start, start + len(raw), new_raw))

    for start, end, new_raw in sorted(edits, reverse=True):
        text = text[:start] + new_raw + text[end:]
    return text, count


def main(argv):
    if len(argv) != 2:
        print('usage: stamp_assets.py <built site folder>', file=sys.stderr)
        return 2
    site_dir = os.path.abspath(argv[1])
    if not os.path.isdir(os.path.join(site_dir, 'assets')):
        print(f'stamp_assets: {site_dir}/assets not found', file=sys.stderr)
        return 1
    version = asset_version(site_dir)
    problems = []
    results = []
    for page in html_pages(site_dir):
        text, count = process_page(site_dir, page, version, problems)
        results.append((page, text, count))
    if problems:
        for p in problems:
            print('stamp_assets: ' + p, file=sys.stderr)
        print(f'stamp_assets: {len(problems)} problem(s), no file changed', file=sys.stderr)
        return 1
    for page, text, _ in results:
        with open(page, 'w', encoding='utf-8', newline='') as fh:
            fh.write(text)
    counts = ', '.join(f'{os.path.relpath(p, site_dir).replace(os.sep, "/")} {n}'
                       for p, _, n in results)
    print(f'stamp_assets: version {version}, addresses stamped: {counts}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
