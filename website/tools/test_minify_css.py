#!/usr/bin/env python3
"""Tests of tools/minify_css.py.

Usage: python3 tools/test_minify_css.py

  - minify(): comments go (one space where two words would touch), a /*!
    comment stays, indentation and empty lines go, a run of spaces becomes
    one; strings and unquoted url(...) values are never touched (comment
    marks, runs of spaces, an escaped quote and an escaped line break in
    them); a value over several lines keeps its gaps; calc(), media queries,
    custom properties and attr() keep their single spaces; Windows line ends;
    a second run changes nothing;
  - the site's own style sheets (css/*.css): the result is the same style
    sheet (outline()), has no comment but the font licence note, is smaller,
    and every line starts with its first character;
  - the command: a folder and a file are rewritten; a comment, a string or a
    url( without an end, or a missing path, gives exit code 1, a line on
    stderr and no file changed (the good files of the same run too).
Exit 0 when all pass. Python 3, standard library only.
"""

import glob
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, 'minify_css.py')
SITE_CSS = os.path.join(os.path.dirname(HERE), 'css')
sys.path.insert(0, HERE)
from minify_css import MinifyError, checked, minify, outline, tokens  # noqa: E402

passed = 0
failed = []


def check(name, ok, detail=''):
    global passed
    if ok:
        passed += 1
    else:
        failed.append(f'{name}: {detail}')


def same(name, text, want):
    got = minify(text)
    check(name, got == want, f'{got!r}, expected {want!r}')
    check(name + ': second run', minify(got) == got, repr(minify(got)))
    check(name + ': same style sheet', outline(got) == outline(text), f'{outline(got)!r} / {outline(text)!r}')


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='') as fh:
        fh.write(text)


def read(path):
    with open(path, encoding='utf-8', newline='') as fh:
        return fh.read()


def run(*paths):
    return subprocess.run([sys.executable, TOOL, *paths], capture_output=True, text=True)


def test_minify():
    same('comment and indentation',
         '/* top */\n\n.a {\n  color: red;   /* why */\n\n  margin: 0;\n}\n',
         '.a {\ncolor: red;\nmargin: 0;\n}\n')
    same('comment over lines',
         '.a { color: red; }\n/* one\n   two\n   three */\n.b { color: blue; }\n',
         '.a { color: red; }\n.b { color: blue; }\n')
    same('kept comment', '/*! licence\n   note */\n.a  {  color: red  }\n', '/*! licence\n   note */\n.a { color: red }\n')
    same('comment between two words', '.a { margin: 0/* x */auto; }', '.a { margin: 0 auto; }\n')
    same('comment in a selector', '.a /* x */ .b,\n.c/**/{ top: 0 }', '.a .b,\n.c { top: 0 }\n')
    same('string with comment marks', ".a::before { content: '/* not  a  comment */'; }", ".a::before { content: '/* not  a  comment */'; }\n")
    same('string with spaces', '.a::before {\n  content: "a   b\\"  c";\n}', '.a::before {\ncontent: "a   b\\"  c";\n}\n')
    same('string over an escaped line break', '.a::before { content: "one \\\n   two"; }', '.a::before { content: "one \\\n   two"; }\n')
    same('string with the other quote', '.a::before { content: "it\'s  /*"; }  /* c */', '.a::before { content: "it\'s  /*"; }\n')
    same('unquoted url', '.a {\n  background: url(  data:image/svg+xml,/*x*/  ) no-repeat;\n}',
         '.a {\nbackground: url(  data:image/svg+xml,/*x*/  ) no-repeat;\n}\n')
    same('quoted url', ".a { background: url( 'a  b.png' )   center; }", ".a { background: url( 'a  b.png' ) center; }\n")
    same('font url', "@font-face {\n  src: url(../assets/fonts/x.woff2) format('woff2');\n}", "@font-face {\nsrc: url(../assets/fonts/x.woff2) format('woff2');\n}\n")
    same('a word that ends in url', '.curl(x) { top: 0 }', '.curl(x) { top: 0 }\n')
    same('value over lines', '.a {\n  transition: opacity .2s,\n              transform .2s;\n  margin: 0\n    auto;\n}',
         '.a {\ntransition: opacity .2s,\ntransform .2s;\nmargin: 0\nauto;\n}\n')
    same('calc', '.a { width: calc(100%  -  2px); height: calc( (100vw - 40px) * 1.07 ); }',
         '.a { width: calc(100% - 2px); height: calc( (100vw - 40px) * 1.07 ); }\n')
    same('media query', '@media (max-width: 720px)  and  (min-width: 360px) {\n\t.a { top: 0; }\n}\n',
         '@media (max-width: 720px) and (min-width: 360px) {\n.a { top: 0; }\n}\n')
    same('custom property and attr', ':root {\n  --gap:   8px;\n}\n.a::after { content: attr(data-title)  counter(step, decimal-leading-zero); }',
         ':root {\n--gap: 8px;\n}\n.a::after { content: attr(data-title) counter(step, decimal-leading-zero); }\n')
    same('descendant and child selectors', '.a   .b  >  .c:not(.d) + .e ~ .f { top: 0 }', '.a .b > .c:not(.d) + .e ~ .f { top: 0 }\n')
    same('Windows line ends', '.a {\r\n  color: red;\r\n}\r\n', '.a {\ncolor: red;\n}\n')
    same('only comments', '/* a */\n\n/* b */\n', '')
    same('empty', '', '')
    same('no end of line at the end', '.a{top:0}', '.a{top:0}\n')
    check('tokens: kinds', [k for k, _ in tokens("/*!k*/a/*c*/'s' url(x) b")] == ['keep', 'code', 'comment', 'string', 'code', 'url', 'code'],
          str(tokens("/*!k*/a/*c*/'s' url(x) b")))
    for name, bad in (('comment', '.a { top: 0 } /* never ends'), ('string', ".a { content: 'never ends; }\n.b { top: 0 }"),
                      ('url', '.a { background: url(never-ends; }')):
        try:
            minify(bad)
            check(f'no end: {name}', False, 'no error')
        except MinifyError as e:
            check(f'no end: {name}', 'has no end (line 1)' in str(e), str(e))
    check('outline sees a gap that vanished', outline('.a .b{top:0}') != outline('.a.b{top:0}'))
    check('outline sees a changed string', outline(".a{content:'a  b'}") != outline(".a{content:'a b'}"))


def test_site_files():
    files = sorted(glob.glob(os.path.join(SITE_CSS, '*.css')))
    check('site: style sheets found', len(files) >= 3, str(files))
    for path in files:
        name = os.path.basename(path)
        text = read(path)
        try:
            small = checked(text, name)
        except MinifyError as e:
            check(f'{name}: minified', False, str(e))
            continue
        kinds = [(k, t) for k, t in tokens(small) if k in ('comment', 'keep')]
        check(f'{name}: no comment left', all(k == 'keep' for k, _ in kinds), str(kinds[:2]))
        check(f'{name}: smaller', len(small) < len(text) * 0.9, f'{len(text)} -> {len(small)}')
        check(f'{name}: no indentation, no empty line', not any(line != line.strip() or not line for line in
                                                               ''.join(t if k == 'code' else 'x' for k, t in tokens(small)).rstrip('\n').split('\n')))
        check(f'{name}: as many rules', small.count('{') == sum(t.count('{') for k, t in tokens(text) if k == 'code')
              and small.count('}') == sum(t.count('}') for k, t in tokens(text) if k == 'code'))
    shell = minify(read(os.path.join(SITE_CSS, 'shell.css')))
    check('shell.css: the font licence note stays', 'SIL Open Font License' in shell and 'LICENSE-Inter.txt' in shell)


def test_command(tmp):
    good = '/* c */\n.a {\n  top: 0;\n}\n'
    root = os.path.join(tmp, 'ok')
    write(os.path.join(root, 'css', 'a.css'), good)
    write(os.path.join(root, 'css', 'sub', 'b.css'), good)
    write(os.path.join(root, 'css', 'note.txt'), '/* not css */\n')
    write(os.path.join(root, 'one.css'), good)
    r = run(os.path.join(root, 'css'), os.path.join(root, 'one.css'))
    check('command: exit 0', r.returncode == 0, r.stderr)
    check('command: says what it did', '3 file(s)' in r.stdout, r.stdout)
    for rel in ('css/a.css', 'css/sub/b.css', 'one.css'):
        check(f'command: {rel} rewritten', read(os.path.join(root, rel)) == '.a {\ntop: 0;\n}\n', read(os.path.join(root, rel)))
    check('command: other files left alone', read(os.path.join(root, 'css', 'note.txt')) == '/* not css */\n')
    r = run(os.path.join(root, 'css'))
    check('command: second run exit 0', r.returncode == 0, r.stderr)
    check('command: second run changes nothing', read(os.path.join(root, 'css', 'a.css')) == '.a {\ntop: 0;\n}\n')

    for name, bad, message in (('comment', '.b { top: 0 }\n/* open', 'a comment has no end (line 2)'),
                               ('string', '.b { content: "open }', 'a string has no end (line 1)'),
                               ('url', '.b { background: url(open }', 'a url( has no end (line 1)')):
        root = os.path.join(tmp, 'bad-' + name)
        write(os.path.join(root, 'css', 'a.css'), good)
        write(os.path.join(root, 'css', 'z.css'), bad)
        r = run(os.path.join(root, 'css'))
        check(f'command, {name} without end: exit 1', r.returncode == 1, f'exit {r.returncode}')
        check(f'command, {name} without end: message', message in r.stderr, r.stderr)
        check(f'command, {name} without end: no file changed',
              read(os.path.join(root, 'css', 'a.css')) == good and read(os.path.join(root, 'css', 'z.css')) == bad)
    root = os.path.join(tmp, 'missing')
    write(os.path.join(root, 'a.css'), good)
    r = run(os.path.join(root, 'a.css'), os.path.join(root, 'nothing'))
    check('command, missing path: exit 1', r.returncode == 1, f'exit {r.returncode}')
    check('command, missing path: no file changed', read(os.path.join(root, 'a.css')) == good)
    os.makedirs(os.path.join(root, 'empty'))
    r = run(os.path.join(root, 'empty'))
    check('command, folder without css: exit 1', r.returncode == 1 and 'no .css file' in r.stderr, r.stderr)
    r = run()
    check('command, no argument: exit 2', r.returncode == 2, f'exit {r.returncode}')


def main():
    test_minify()
    test_site_files()
    with tempfile.TemporaryDirectory() as tmp:
        test_command(tmp)
    if failed:
        print(f'test_minify_css: {len(failed)} failed, {passed} passed', file=sys.stderr)
        for f in failed:
            print('  ' + f, file=sys.stderr)
        return 1
    print(f'test_minify_css: ok, {passed} checks passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
