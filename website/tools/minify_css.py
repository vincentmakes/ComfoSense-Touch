#!/usr/bin/env python3
"""Makes the published CSS files smaller: comments and indentation out.

Run by build.sh on _site/css. The sources in css/ stay as they are written,
with their comments; only the copies in _site change.

Usage: python3 tools/minify_css.py <file.css | folder> [...]

What it does, and nothing else, so no rule can change:
  - a comment /* ... */ becomes one space; a comment that starts with /*!
    stays (a licence note)
  - a run of spaces and tabs becomes one space
  - spaces around a line break and empty lines go: every line that is left
    starts with its first character
Never touched: the text of a string ('...' or "...", also over an escaped
line break) and of an unquoted url(...). Line breaks stay where there is
something on both sides, so a value written over several lines keeps its
gaps and the file can still be read.

Checked before a file is written: the result holds the same strings, url()
values and other characters in the same order (only spaces, tabs and line
breaks may differ, and never to nothing between two characters that had a
gap), and a second run changes nothing. Exit 1, and no file is changed,
when a comment, a string or a url( has no end or a check fails.

Standard library only. Test: tools/test_minify_css.py (in CI).
"""
import os
import re
import sys

URL_START = re.compile(r'url\(\s*(?![\s\'"])', re.IGNORECASE)
SPACES = re.compile(r'[ \t\r\f]+')
AROUND_BREAK = re.compile(r' ?\n[ \n]*')


class MinifyError(Exception):
    pass


def tokens(text):
    """(kind, text) pieces of a style sheet: 'code', 'string', 'url' (an
    unquoted url(...) with its brackets), 'comment', 'keep' (a /*! comment)."""
    out = []
    i = start = 0
    n = len(text)

    def flush(end):
        if end > start:
            out.append(('code', text[start:end]))

    while i < n:
        c = text[i]
        if c == '/' and text.startswith('/*', i):
            end = text.find('*/', i + 2)
            if end < 0:
                raise MinifyError('a comment has no end (line %d)' % (text.count('\n', 0, i) + 1))
            flush(i)
            out.append(('keep' if text.startswith('/*!', i) else 'comment', text[i:end + 2]))
            i = start = end + 2
        elif c in '\'"':
            j = i + 1
            while j < n and text[j] != c:
                if text[j] == '\n':
                    j = n
                    break
                j += 2 if text[j] == '\\' else 1
            if j >= n:
                raise MinifyError('a string has no end (line %d)' % (text.count('\n', 0, i) + 1))
            flush(i)
            out.append(('string', text[i:j + 1]))
            i = start = j + 1
        elif c in 'uU' and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] in '-_')) and URL_START.match(text, i):
            end = text.find(')', i)
            if end < 0:
                raise MinifyError('a url( has no end (line %d)' % (text.count('\n', 0, i) + 1))
            flush(i)
            out.append(('url', text[i:end + 1]))
            i = start = end + 1
        else:
            i += 1
    flush(n)
    return out


def pieces(text):
    """The style sheet as ('code' | 'fixed', text) pieces: a comment is one
    space of code, neighbouring code is joined (so a gap is judged as a
    whole), strings, url() values and kept comments are fixed."""
    out = []
    for kind, piece in tokens(text.replace('\r\n', '\n')):
        kind, piece = ('code', ' ') if kind == 'comment' else ('code' if kind == 'code' else 'fixed', piece)
        if out and out[-1][0] == kind == 'code':
            out[-1] = (kind, out[-1][1] + piece)
        else:
            out.append((kind, piece))
    return out


def minify(text):
    """The smaller style sheet (see the module text)."""
    result = ''.join(AROUND_BREAK.sub('\n', SPACES.sub(' ', piece)) if kind == 'code' else piece
                     for kind, piece in pieces(text)).strip(' \n')
    return result + '\n' if result else ''


def outline(text):
    """What must not change: the fixed pieces as they are, the code with every
    gap written as one space (so a gap that vanished shows)."""
    out = [re.sub(r'\s+', ' ', piece) if kind == 'code' else '\x00' + piece + '\x00' for kind, piece in pieces(text)]
    if out and not out[0].startswith('\x00'):
        out[0] = out[0].lstrip(' ')
    if out and not out[-1].endswith('\x00'):
        out[-1] = out[-1].rstrip(' ')
    return ''.join(out)


def checked(text, name='the file'):
    small = minify(text)
    if outline(small) != outline(text):
        raise MinifyError('%s: the result is not the same style sheet' % name)
    if minify(small) != small:
        raise MinifyError('%s: a second run changes the result' % name)
    return small


def css_files(paths):
    files = []
    for path in paths:
        if os.path.isdir(path):
            for root, dirs, names in os.walk(path):
                dirs.sort()
                files += [os.path.join(root, n) for n in sorted(names) if n.endswith('.css')]
        elif os.path.isfile(path):
            files.append(path)
        else:
            raise MinifyError('%s: no such file or folder' % path)
    if not files:
        raise MinifyError('no .css file in %s' % ', '.join(paths))
    return files


def main(argv):
    if len(argv) < 2 or argv[1] in ('-h', '--help'):
        print(__doc__)
        return 2
    try:
        work = []
        for path in css_files(argv[1:]):
            with open(path, encoding='utf-8', newline='') as fh:
                text = fh.read()
            work.append((path, text, checked(text, path)))
    except (MinifyError, OSError, UnicodeDecodeError) as e:
        print('minify_css.py: %s' % e, file=sys.stderr)
        return 1
    before = after = 0
    for path, text, small in work:
        if small != text:
            with open(path, 'w', encoding='utf-8', newline='') as fh:
                fh.write(small)
        before += len(text.encode('utf-8'))
        after += len(small.encode('utf-8'))
    print('minify_css.py: %d file(s), %d -> %d bytes' % (len(work), before, after))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
