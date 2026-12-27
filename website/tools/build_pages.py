#!/usr/bin/env python3
"""Build steps on the copied pages of the site.

Usage: python3 tools/build_pages.py _site [--i18n FOLDER] [--lastmod YYYY-MM-DD]
       python3 tools/build_pages.py --keys > i18n/<lang>.json   (a template)

Run by build.sh after the copies and before tools/stamp_assets.py.

0. Languages of the main page (--i18n FOLDER; build.sh passes i18n). Every
   FOLDER/<lang>.json of a language of LANGS (js/devices.js) gives the page
   <lang>/index.html; index.html stays English. Keys in index.html:
   data-i18n="key" (the inner HTML of the element is the text) and
   data-i18n-attr="attr:key;attr2:key2" (attribute texts). A language file
   is one JSON object: every key of the page, and "js": every key of EN in
   js/i18n.js (the texts of the scripts). A language page gets the texts,
   ../ before every local address (srcset too; anchors and absolute
   addresses stay), its <html lang>, canonical, og:url and og:locale, the
   viewers' data-lang, the language buttons' aria-pressed, the stills
   assets/stills/<name>-<lang>.png of the viewers with screen pages (the
   file must exist: node tools/render_stills.js <lang>; the same for a
   still named in srcset, also the smaller <name>-<lang>-<width>.png of
   tools/make_small_stills.py), inLanguage, url
   and description in the JSON-LD blocks, and the "js" table as
   <script type="application/json" id="i18n"> before </head>. With more than
   one language every version gets the hreflang alternates (each language,
   x-default = English) after the canonical link and og:locale:alternate;
   with English only the language menus (data-lang-menu) are left out, else
   the links (data-lang-link) of languages not built. The build attributes
   are removed from every version. Strict: a missing, unknown or empty key,
   a key with other tags or <code> texts than the English one, an attribute
   text with a tag, a "js" text with other {placeholders} or a "<", a text
   equal to the English one (unless its key is in SAME_AS_ENGLISH), a title
   or description out of the search engine limits or equal to another
   language's, a marker name in "js" that is not the <strong> text of its
   feature in the list (marker.<id>) all fail the build. --keys prints a
   language file with the English texts (start of a translation).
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
2. sitemap.xml at the site root: one <url> per .html page (but 404.html,
   the page for unknown addresses: it has no canonical address and is left
   out; one with a canonical link fails), <loc> = the
   page's <link rel="canonical"> (with the language versions as
   xhtml:link alternates when there is more than one), <lastmod> = --lastmod if given, else the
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
import html
import json
import os
import re
import subprocess
import sys
from collections import Counter
from html.parser import HTMLParser
from urllib.parse import urlsplit
from xml.sax.saxutils import escape as xml_escape

MAIN_PAGE = 'index.html'
# The page Cloudflare Pages serves with status 404 for every unknown address:
# no canonical address, not in sitemap.xml.
NOT_FOUND_PAGE = '404.html'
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


# ---------------------------------------------------------------------------
# Languages of the main page
# ---------------------------------------------------------------------------

I18N_ATTR = 'data-i18n'            # inner HTML of the element = the text of the key
I18N_ATTRS = 'data-i18n-attr'      # "attr:key;attr2:key2": attribute texts
LANG_LINK = 'data-lang-link'       # a language link (top bar menu, footer row)
LANG_MENU = 'data-lang-menu'       # a whole language menu (removed with English only)
LANG_CURRENT = 'data-lang-current'  # inner text = code of the page's language
BUILD_ATTRS = (I18N_ATTR, I18N_ATTRS, LANG_LINK, LANG_MENU, LANG_CURRENT)
I18N_SCRIPT_ID = 'i18n'            # <script type="application/json" id="i18n">: the "js" table
JS_KEYS_FILE = 'js/i18n.js'        # EN: the keys of the "js" table and their English text
JS_KEYS_BLOCK = re.compile(r'^// BEGIN EN[^\n]*\nexport const EN = (\{.*?\});\n// END EN$', re.S | re.M)
DEVICES_FILE = 'js/devices.js'     # LANGS (the languages and their order) and PAGES
OG_LOCALES = {'en': 'en_US', 'de': 'de_DE', 'fr': 'fr_FR', 'it': 'it_IT', 'nl': 'nl_NL', 'es': 'es_ES'}
TITLE_MAX = 70                     # <title>, characters (check_site.py checks the same)
DESCRIPTION_MIN, DESCRIPTION_MAX = 50, 160
# Keys whose text may be the same as the English one (the same word in every
# language). Any other translated text equal to the English one fails the
# build: it is most likely a text that was not translated.
SAME_AS_ENGLISH = {
    'nav.ha', 'ha.eyebrow',          # Home Assistant
    'footer.faq',                    # FAQ
    'video.eyebrow',                 # Demo
    'nav.menu',                      # Menu (fr, it, nl)
    'marker.bypass',                 # Bypass
    'marker.wifi',                   # Wi-Fi
    'sim.profile.normal', 'sim.profile.warm',   # profile names (NORMAL, WARM on the screen)
    'stat.mobile',                   # Mobile (fr)
    'screens.page.performance', 'sim.page.performance',   # PERFORMANCE (fr screen)
    'screens.page_label', 'sim.page',   # Page (fr)
    'video.meta',                    # 2 min · YouTube (nl)
    'nav.docs',                      # Docs (nl)
    'mount.controls', 'mount.pause',   # Animation (de, fr), Pause (de, fr)
}
# Attributes that hold a local address (rewritten with ../ on a language page)
ADDRESS_ATTRS = ('href', 'src', 'poster', 'manifest', 'action', 'data')
SRCSET_ATTRS = ('srcset', 'imagesrcset')
START_TAG = re.compile(r'<[A-Za-z][A-Za-z0-9-]*(?:\s+[^\s"\'>/=]+(?:\s*=\s*(?:"[^"]*"|\'[^\']*\'|[^\s"\'>]+))?)*\s*/?>')
ATTR_IN_TAG = re.compile(r'(\s)([^\s"\'>/=]+)(?:(\s*=\s*)(?:"([^"]*)"|\'([^\']*)\'|([^\s"\'>]+)))?')
PLACEHOLDER = re.compile(r'\{(\w+)\}')
LD_BLOCK = re.compile(r'(<script type="application/ld\+json">\n)(.*?)(\n\s*</script>)', re.S)
STILL = re.compile(r'^assets/stills/([a-z0-9]+)-([a-z0-9]+)\.png$')
# the same still in another width, for srcset (tools/make_small_stills.py)
STILL_SIZED = re.compile(r'^assets/stills/([a-z0-9]+)-([a-z0-9]+)-(\d+)\.png$')


def read_js_array(text, name):
    """Values of `export const NAME = ['a', 'b'];` in a script, or None."""
    m = re.search(r'export\s+const\s+%s\s*=\s*\[([^\]]*)\]' % name, text)
    return re.findall(r"""['"]([^'"]+)['"]""", m.group(1)) if m else None


def site_arrays(site):
    """LANGS and PAGES of js/devices.js in the site (None when unreadable)."""
    try:
        with open(os.path.join(site, DEVICES_FILE), encoding='utf-8') as fh:
            text = fh.read()
    except OSError:
        return None, None
    return read_js_array(text, 'LANGS'), read_js_array(text, 'PAGES')


def js_keys(path):
    """EN of js/i18n.js: {key: English text}. Raises BuildError."""
    try:
        with open(path, encoding='utf-8') as fh:
            text = fh.read()
    except OSError:
        raise BuildError(f'{JS_KEYS_FILE}: missing (the keys of the "js" table)')
    found = JS_KEYS_BLOCK.findall(text)
    if len(found) != 1:
        raise BuildError(f'{JS_KEYS_FILE}: expected one block "// BEGIN EN ... export const EN = {{...}}; // END EN"')
    try:
        data = json.loads(found[0])
    except ValueError as exc:
        raise BuildError(f'{JS_KEYS_FILE}: the EN block is not strict JSON ({exc})')
    if not isinstance(data, dict) or not data or not all(isinstance(v, str) and v for v in data.values()):
        raise BuildError(f'{JS_KEYS_FILE}: EN must be an object of non-empty texts')
    return data


class Element:
    __slots__ = ('tag', 'attrs', 'start', 'tag_end', 'inner_end', 'end', 'line')

    def __init__(self, tag, attrs, start, tag_end, line):
        self.tag, self.attrs, self.start, self.tag_end, self.line = tag, attrs, start, tag_end, line
        self.inner_end = self.end = None


class SourceParser(HTMLParser):
    """Start tags (with their place in the text) and, for the elements the
    language build changes inside or removes, where their content ends."""

    WATCH = (I18N_ATTR, LANG_LINK, LANG_MENU, LANG_CURRENT)

    def __init__(self, text):
        super().__init__(convert_charrefs=True)
        self.text = text
        self.line_starts = [0]
        for m in re.finditer('\n', text):
            self.line_starts.append(m.end())
        self.tags = []        # every start tag: Element (inner_end only for watched ones)
        self.stack = []       # (name, Element or None)
        self.problems = []

    def here(self):
        line, col = self.getpos()
        return self.line_starts[line - 1] + col

    def handle_starttag(self, tag, attrs):
        start = self.here()
        raw = self.get_starttag_text()
        el = Element(tag, dict(attrs), start, start + len(raw), self.getpos()[0])
        self.tags.append(el)
        if tag in VOID or raw.endswith('/>'):
            return
        watched = any(a in el.attrs for a in self.WATCH)
        if watched and I18N_ATTR in el.attrs and any(e is not None and I18N_ATTR in e.attrs for _, e in self.stack):
            self.problems.append(f'line {el.line}: {I18N_ATTR}="{el.attrs[I18N_ATTR]}" inside another {I18N_ATTR} element')
        self.stack.append((tag, el if watched else None))

    def handle_endtag(self, tag):
        if tag in VOID or tag not in [n for n, _ in self.stack]:
            return
        start = self.here()
        close = self.text.find('>', start)
        while self.stack:
            name, el = self.stack.pop()
            if el is not None:
                if name != tag:
                    self.problems.append(f'line {el.line}: <{name}> closed by </{tag}>')
                el.inner_end, el.end = start, close + 1
            if name == tag:
                break


def parse_source(text, where):
    p = SourceParser(text)
    p.feed(text)
    p.close()
    for el in p.tags:
        if any(a in el.attrs for a in SourceParser.WATCH) and el.tag not in VOID and el.end is None:
            p.problems.append(f'line {el.line}: <{el.tag}> has no end tag')
    if p.problems:
        raise BuildError('\n'.join(f'{where}: {x}' for x in p.problems))
    return p.tags


def attr_spec(value, where):
    """'alt:key;aria-label:key2' -> [(attr, key)]."""
    out = []
    for part in value.split(';'):
        attr, sep, key = part.partition(':')
        if not sep or not attr.strip() or not key.strip():
            raise BuildError(f'{where}: {I18N_ATTRS}="{value}" is not "attribute:key;..."')
        out.append((attr.strip(), key.strip()))
    return out


def source_keys(text, where):
    """The keys of the page: {key: (kind, English text)} in page order, kind
    'html' (inner HTML, as written) or 'attr' (attribute text, entities
    decoded), plus the parsed tags. A key used twice must have the same
    English text both times."""
    tags = parse_source(text, where)
    keys, problems = {}, []

    def add(key, kind, value, line):
        if key in keys and keys[key] != (kind, value):
            problems.append(f'{where}:{line}: key {key} is used with another text than before')
        keys.setdefault(key, (kind, value))
        if not value.strip():
            problems.append(f'{where}:{line}: key {key} has no English text')

    for el in tags:
        if I18N_ATTR in el.attrs:
            key = (el.attrs[I18N_ATTR] or '').strip()
            if not key:
                problems.append(f'{where}:{el.line}: empty {I18N_ATTR}')
            elif el.tag in VOID:
                problems.append(f'{where}:{el.line}: {I18N_ATTR} on <{el.tag}>, which has no content')
            else:
                add(key, 'html', text[el.tag_end:el.inner_end], el.line)
        if I18N_ATTRS in el.attrs:
            for attr, key in attr_spec(el.attrs[I18N_ATTRS] or '', f'{where}:{el.line}'):
                if el.attrs.get(attr) is None:
                    problems.append(f'{where}:{el.line}: {I18N_ATTRS} names {attr}, which the tag does not have')
                else:
                    add(key, 'attr', el.attrs[attr], el.line)
    if problems:
        raise BuildError('\n'.join(problems))
    return keys, tags


class Markup(HTMLParser):
    """The tags of a text (each start tag with all its attributes, the end
    tags) and the content of its <code> elements."""

    def __init__(self):
        super().__init__(convert_charrefs=False)
        self.starts, self.ends, self.codes, self.code_depth = Counter(), Counter(), [], 0

    def handle_starttag(self, tag, attrs):
        self.starts[(tag, tuple(sorted((k, v or '') for k, v in attrs)))] += 1
        if tag == 'code':
            self.code_depth += 1
            self.codes.append('')

    def handle_endtag(self, tag):
        self.ends[tag] += 1
        if tag == 'code' and self.code_depth:
            self.code_depth -= 1

    def _text(self, data):
        if self.code_depth:
            self.codes[-1] += data

    handle_data = _text

    def handle_entityref(self, name):
        self._text(f'&{name};')

    def handle_charref(self, name):
        self._text(f'&#{name};')


def markup(value):
    m = Markup()
    m.feed(value)
    m.close()
    return m.starts, m.ends, m.codes


def plain(value):
    """Text of an inner HTML value: tags removed, entities decoded, white space collapsed."""
    return collapse(html.unescape(re.sub(r'<[^>]*>', ' ', value)))


def load_language(path, lang, keys, js_en, where):
    """Reads and checks website/i18n/<lang>.json against the page's keys and
    EN of js/i18n.js. Returns ({key: text}, {js key: text}); raises
    BuildError listing every problem."""
    try:
        with open(path, encoding='utf-8') as fh:
            data = json.load(fh)
    except OSError as exc:
        raise BuildError(f'{where}: cannot be read ({exc})')
    except (ValueError, UnicodeDecodeError) as exc:
        raise BuildError(f'{where}: not valid JSON ({exc})')
    if not isinstance(data, dict):
        raise BuildError(f'{where}: not a JSON object')
    problems = []
    js = data.get('js')
    if not isinstance(js, dict):
        problems.append(f'{where}: no "js" object (the texts of the scripts, keys of EN in {JS_KEYS_FILE})')
        js = {}
    page = {k: v for k, v in data.items() if k != 'js'}

    for key in keys:
        if key not in page:
            problems.append(f'{where}: missing key {key} (English: {plain(keys[key][1])[:60]!r})')
    for key in page:
        if key not in keys:
            problems.append(f'{where}: unknown key {key} (index.html has no such key)')
    for key in js_en:
        if key not in js:
            problems.append(f'{where}: missing "js" key {key} (English: {js_en[key][:60]!r})')
    for key in js:
        if key not in js_en:
            problems.append(f'{where}: unknown "js" key {key} (not in EN of {JS_KEYS_FILE})')

    entries = ([(False, k, v) for k, v in page.items() if k in keys]
               + [(True, k, v) for k, v in js.items() if k in js_en])
    for is_js, name, value in entries:
        label = f'"js" key {name}' if is_js else f'key {name}'
        if not isinstance(value, str):
            problems.append(f'{where}: {label} is not a text')
            continue
        if not value.strip():
            problems.append(f'{where}: {label} is empty')
            continue
        if is_js:
            english = js_en[name]
            if set(PLACEHOLDER.findall(value)) != set(PLACEHOLDER.findall(english)):
                problems.append(f'{where}: {label} must have the placeholders {sorted(set(PLACEHOLDER.findall(english)))}'
                                f' of the English text, has {sorted(set(PLACEHOLDER.findall(value)))}')
            if '<' in value:
                problems.append(f'{where}: {label} has a "<" (the scripts show their texts as plain text)')
            same = collapse(value) == collapse(english)
        else:
            kind, english = keys[name]
            if kind == 'html':
                if markup(value) != markup(english):
                    e_starts, e_ends, e_codes = markup(english)
                    v_starts, v_ends, v_codes = markup(value)
                    if e_codes != v_codes and (e_starts, e_ends) == (v_starts, v_ends):
                        problems.append(f'{where}: {label}: the <code> texts must stay as in English ({e_codes})')
                    else:
                        problems.append(f'{where}: {label}: the tags differ from the English text '
                                        f'(English {sorted(tag_list(e_starts))}, here {sorted(tag_list(v_starts))})')
                same = collapse(value) == collapse(english)
            else:
                if '<' in value or '>' in value:
                    problems.append(f'{where}: {label} is an attribute text: no tags')
                same = collapse(value) == collapse(english)
        if same and name not in SAME_AS_ENGLISH:
            problems.append(f'{where}: {label} is the same as the English text '
                            f'(not translated? If the word is the same in every language, '
                            f'add the key to SAME_AS_ENGLISH in tools/build_pages.py)')

    if not problems:
        title, desc = plain(page.get('meta.title', '')), plain(page.get('meta.description', ''))
        if 'meta.title' in keys and not 1 <= len(title) <= TITLE_MAX:
            problems.append(f'{where}: meta.title has {len(title)} characters, expected 1 to {TITLE_MAX}')
        if 'meta.description' in keys and not DESCRIPTION_MIN <= len(desc) <= DESCRIPTION_MAX:
            problems.append(f'{where}: meta.description has {len(desc)} characters, '
                            f'expected {DESCRIPTION_MIN} to {DESCRIPTION_MAX}')
    if problems:
        raise BuildError('\n'.join(problems))
    return page, js


def tag_list(starts):
    out = []
    for (tag, attrs), n in starts.items():
        shown = tag + ''.join(f' {k}="{v}"' for k, v in attrs if k in ('href', 'class'))
        out += [shown] * n
    return out


def set_attr(raw, name, value):
    """Start tag text with attribute `name` set to `value` (escaped),
    replaced in place or added before the end of the tag."""
    esc = html.escape(value, quote=True)
    pattern = re.compile(r'(\s)' + re.escape(name) + r'(\s*=\s*(?:"[^"]*"|\'[^\']*\'|[^\s"\'>]+))?(?=[\s/>])')
    if pattern.search(raw):
        return pattern.sub(lambda m: f'{m.group(1)}{name}="{esc}"', raw, count=1)
    end = len(raw) - (2 if raw.endswith('/>') else 1)
    return raw[:end].rstrip() + f' {name}="{esc}"' + raw[end:]


def del_attr(raw, name):
    return re.sub(r'\s+' + re.escape(name) + r'(?:\s*=\s*(?:"[^"]*"|\'[^\']*\'|[^\s"\'>]+))?(?=[\s/>])', '', raw, count=1)


def relocate(ref):
    """A local address of the main page, seen from a page one folder down."""
    value = ref.strip()
    if not value or value.startswith(('#', '/')):
        return ref
    parts = urlsplit(value)
    if parts.scheme or parts.netloc:
        return ref
    if value.startswith('./'):
        value = value[2:]
    return '../' + value


def relocate_tags(text):
    """Every local address in the start tags of text gets ../ (srcset: every
    candidate); anchors, absolute addresses and other schemes stay."""
    def tag(m):
        raw = m.group(0)

        def attr(a):
            name = a.group(2).lower()
            value = a.group(4) if a.group(4) is not None else a.group(5)
            if value is None or a.group(3) is None:
                return a.group(0)
            q = '"' if a.group(4) is not None else "'"
            if name in ADDRESS_ATTRS:
                new = relocate(html.unescape(value))
            elif name in SRCSET_ATTRS:
                parts = []
                for item in html.unescape(value).split(','):
                    bits = item.strip().split(None, 1)
                    if bits:
                        parts.append(' '.join([relocate(bits[0])] + bits[1:]))
                new = ', '.join(parts)
            else:
                return a.group(0)
            if html.unescape(value) == new:
                return a.group(0)
            return f'{a.group(1)}{a.group(2)}{a.group(3)}{q}{html.escape(new, quote=True)}{q}'
        if raw.startswith('</') or raw.startswith('<!'):
            return raw
        return ATTR_IN_TAG.sub(attr, raw)
    return START_TAG.sub(tag, text)


def line_indent(text, pos):
    start = text.rfind('\n', 0, pos) + 1
    return re.match(r'[ \t]*', text[start:]).group(0)


def page_url(base, lang):
    return base if lang == 'en' else f'{base}{lang}/'


def language_page(text, tags, lang, built, base, keys, page, js, pages, site, where):
    """The main page in `lang` (English: the source made clean) from the
    source text. Raises BuildError."""
    problems = []
    edits = []          # (start, end, new text)
    removed = []        # (start, end): elements left out (languages not built)
    multi = len(built) > 1
    url = page_url(base, lang)

    for el in tags:
        a = el.attrs
        # a language link or menu that is not built: left out with the line it is on
        if (LANG_LINK in a and a[LANG_LINK] not in built) or (LANG_MENU in a and not multi):
            start = text.rfind('\n', 0, el.start)
            end = el.end if el.end is not None else el.tag_end
            removed.append((start if text[start + 1:el.start].strip() == '' else el.start, end))
            continue
        raw = text[el.start:el.tag_end]
        new = raw
        if I18N_ATTRS in a and lang != 'en':
            for attr, key in attr_spec(a[I18N_ATTRS], f'{where}:{el.line}'):
                new = set_attr(new, attr, page[key])
        if el.tag == 'html':
            new = set_attr(new, 'lang', lang)
        if el.tag == 'link' and (a.get('rel') or '').lower() == 'canonical':
            new = set_attr(new, 'href', url)
        if el.tag == 'meta' and a.get('property') == 'og:url':
            new = set_attr(new, 'content', url)
        if el.tag == 'meta' and a.get('property') == 'og:locale':
            new = set_attr(new, 'content', OG_LOCALES[lang])
        if 'data-viewer' in a and 'data-lang' in a:
            new = set_attr(new, 'data-lang', lang)
        if 'data-set-lang' in a and 'aria-pressed' in a:
            new = set_attr(new, 'aria-pressed', 'true' if a['data-set-lang'] == lang else 'false')
        if LANG_LINK in a:
            new = del_attr(new, 'aria-current')
            if a[LANG_LINK] == lang:
                new = set_attr(new, 'aria-current', 'true')
        if el.tag == 'img' and 'viewer-still' in (a.get('class') or '').split() and lang != 'en':
            m = STILL.match(a.get('src') or '')
            if m and m.group(2) in pages:
                still = f'assets/stills/{m.group(1)}-{m.group(2)}-{lang}.png'
                if not os.path.isfile(os.path.join(site, still)):
                    problems.append(f'{where}:{el.line}: missing {still} (the still of this viewer in {lang}; '
                                    f'node tools/render_stills.js {lang})')
                new = set_attr(new, 'src', still)
            # srcset: the same still in other widths, <name>-<page>[-<width>].png
            if a.get('srcset'):
                items = []
                for item in a['srcset'].split(','):
                    parts = item.split()
                    ms = parts and (STILL.match(parts[0]) or STILL_SIZED.match(parts[0]))
                    if ms and ms.group(2) in pages:
                        width = '-' + ms.group(3) if ms.re is STILL_SIZED else ''
                        parts[0] = f'assets/stills/{ms.group(1)}-{ms.group(2)}-{lang}{width}.png'
                        if not os.path.isfile(os.path.join(site, parts[0])):
                            problems.append(f'{where}:{el.line}: missing {parts[0]} (srcset of this viewer\'s still in {lang}; '
                                            + ('python3 tools/make_small_stills.py)' if width else f'node tools/render_stills.js {lang})'))
                    items.append(' '.join(parts))
                if items != [' '.join(i.split()) for i in a['srcset'].split(',')]:
                    new = set_attr(new, 'srcset', ', '.join(i for i in items if i))
        for attr in BUILD_ATTRS:
            while re.search(r'\s' + re.escape(attr) + r'(?=[\s=/>])', new):
                new = del_attr(new, attr)
        if new != raw:
            edits.append((el.start, el.tag_end, new))
        # inner HTML
        if I18N_ATTR in a and lang != 'en':
            edits.append((el.tag_end, el.inner_end, page[a[I18N_ATTR]]))
        if LANG_CURRENT in a:
            edits.append((el.tag_end, el.inner_end, lang.upper()))
        # after the canonical link: the alternates; after og:locale: the other locales
        if multi and el.tag == 'link' and (a.get('rel') or '').lower() == 'canonical':
            ind = line_indent(text, el.start)
            links = ''.join(f'\n{ind}<link rel="alternate" hreflang="{l}" href="{page_url(base, l)}">' for l in built)
            links += f'\n{ind}<link rel="alternate" hreflang="x-default" href="{base}">'
            edits.append((el.tag_end, el.tag_end, links))
        if multi and el.tag == 'meta' and a.get('property') == 'og:locale':
            ind = line_indent(text, el.start)
            alts = ''.join(f'\n{ind}<meta property="og:locale:alternate" content="{OG_LOCALES[l]}">'
                           for l in built if l != lang)
            edits.append((el.tag_end, el.tag_end, alts))
    if problems:
        raise BuildError('\n'.join(problems))

    # an element left out takes everything inside it along (also a link inside a menu left out)
    removed = [r for r in removed if not any(o != r and o[0] <= r[0] and r[1] <= o[1] for o in removed)]
    edits = [e for e in edits if not any(s <= e[0] and e[1] <= t for s, t in removed)]
    edits += [(s, t, '') for s, t in removed]
    edits.sort(key=lambda e: (e[0], e[1]))
    out, pos = [], 0
    for start, end, new in edits:
        if start < pos:
            raise BuildError(f'{where}: overlapping changes near offset {start} (build_pages.py)')
        out.append(text[pos:start])
        out.append(new)
        pos = end
    out.append(text[pos:])
    result = ''.join(out)

    if lang != 'en':
        result = relocate_tags(result)
    result = structured_data(result, lang, url, where)
    if lang != 'en':
        head_end = re.search(r'</head\s*>', result, re.IGNORECASE)
        body = script_json(js).replace('\n', '\n  ')
        block = f'  <script type="application/json" id="{I18N_SCRIPT_ID}">\n  {body}\n  </script>\n'
        result = result[:head_end.start()] + block + result[head_end.start():]
    return result


def structured_data(text, lang, url, where):
    """The static JSON-LD blocks follow the page: inLanguage, url and
    description (= the page's meta description). English: only checked."""
    desc = None
    for m in re.finditer(r'<meta\s[^>]*>', text):
        tag = m.group(0)
        if re.search(r'\sname="description"', tag):
            c = re.search(r'\scontent="([^"]*)"', tag)
            desc = html.unescape(c.group(1)) if c else None
    problems = []

    def block(m):
        try:
            data = json.loads(m.group(2))
        except ValueError as exc:
            problems.append(f'{where}: an application/ld+json block is not valid JSON ({exc})')
            return m.group(0)
        if not isinstance(data, dict):
            return m.group(0)
        changed = dict(data)
        if 'inLanguage' in changed:
            changed['inLanguage'] = lang
        if 'url' in changed:
            changed['url'] = url
        if 'description' in changed and desc is not None:
            changed['description'] = desc
        if changed == data:
            return m.group(0)
        if lang == 'en':
            problems.append(f'{where}: the {data.get("@type")} block must have inLanguage "en", url {url} '
                            'and the meta description as description')
            return m.group(0)
        ind = line_indent(text, m.start())
        body = json.dumps(changed, ensure_ascii=False, indent=2).replace('<', '\\u003c').replace('\n', '\n' + ind)
        return m.group(1) + ind + body + m.group(3)
    result = LD_BLOCK.sub(block, text)
    if problems:
        raise BuildError('\n'.join(problems))
    return result


def check_markers(tags, keys, page, js, js_en, lang, where):
    """The name of a marker (js marker.<id>) is the bold start of its list
    item (<li data-feature="<id>">): the two must say the same."""
    problems = []
    for el in tags:
        fid = el.attrs.get('data-feature')
        key = el.attrs.get(I18N_ATTR)
        if el.tag != 'li' or not fid or not key or f'marker.{fid}' not in js_en:
            continue
        value = keys[key][1] if lang == 'en' else page[key]
        m = re.search(r'<strong>(.*?)</strong>', value, re.S)
        name = (js_en if lang == 'en' else js)[f'marker.{fid}']
        bold = plain(m.group(1)).rstrip(':').strip() if m else None
        if bold != name:
            problems.append(f'{where}: "js" marker.{fid} is {name!r}, the list item {key} starts with {bold!r}: '
                            'the marker and the list must say the same')
    return problems


def language_files(folder, langs):
    """{lang: path} of website/i18n/<lang>.json. Raises BuildError on a JSON
    file that is not a language of LANGS (English has no file)."""
    found = {}
    if not folder:
        return found
    if not os.path.isdir(folder):
        raise BuildError(f'--i18n {folder}: not a folder')
    bad = []
    for name in sorted(os.listdir(folder)):
        if not name.endswith('.json'):
            continue
        lang = name[:-5]
        if langs is None:
            bad.append(f'i18n/{name}: {DEVICES_FILE} (LANGS) cannot be read')
        elif lang == 'en':
            bad.append(f'i18n/{name}: English has no file (its texts are index.html and {JS_KEYS_FILE})')
        elif lang not in langs:
            bad.append(f'i18n/{name}: {lang} is not a language of LANGS {langs} ({DEVICES_FILE})')
        else:
            found[lang] = os.path.join(folder, name)
    if bad:
        raise BuildError('\n'.join(bad))
    return found


def build_languages(site, source, i18n_dir):
    """{relative path: text} of the main page in every built language
    (index.html = English, <lang>/index.html), and the built languages in
    LANGS order. Raises BuildError."""
    langs, pages = site_arrays(site)
    files = language_files(i18n_dir, langs)
    keys, tags = source_keys(source, MAIN_PAGE)
    built = ['en'] + [l for l in (langs or []) if l in files]
    problems = []
    for l in built:
        if l not in OG_LOCALES:
            problems.append(f'{DEVICES_FILE}: language {l} has no og:locale in OG_LOCALES (tools/build_pages.py)')
    for l in files:
        if os.path.exists(os.path.join(site, l, 'index.html')):
            problems.append(f'{l}/index.html: already in the site (built twice?)')
    links = [el.attrs[LANG_LINK] for el in tags if LANG_LINK in el.attrs]
    menus = sum(1 for el in tags if LANG_MENU in el.attrs)
    if langs and links and links != langs * menus:
        problems.append(f'{MAIN_PAGE}: the {LANG_LINK} links {links} must be LANGS {langs} once per {LANG_MENU}')
    js_en = {}
    texts = {}
    if files or any(I18N_ATTR in el.attrs or I18N_ATTRS in el.attrs for el in tags):
        try:
            js_en = js_keys(os.path.join(site, JS_KEYS_FILE))
        except BuildError as exc:
            if files:
                problems.append(str(exc))
    if js_en:
        problems += check_markers(tags, keys, {}, {}, js_en, 'en', MAIN_PAGE)
    for l, path in files.items():
        where = f'i18n/{l}.json'
        try:
            texts[l] = load_language(path, l, keys, js_en, where)
        except BuildError as exc:
            problems.append(str(exc))
            continue
        problems += check_markers(tags, keys, texts[l][0], texts[l][1], js_en, l, where)
    # titles and descriptions: one per language
    seen = {}
    for l in built:
        for key in ('meta.title', 'meta.description'):
            if key not in keys:
                continue
            value = plain(keys[key][1] if l == 'en' else texts[l][0][key]) if (l == 'en' or l in texts) else None
            if value is None:
                continue
            if (key, value) in seen:
                problems.append(f'{key} of {l} is the same as the one of {seen[(key, value)]}')
            seen.setdefault((key, value), l)
    if problems:
        raise BuildError('\n'.join(problems))
    base = None
    for el in tags:
        if el.tag == 'link' and (el.attrs.get('rel') or '').lower() == 'canonical':
            base = (el.attrs.get('href') or '').strip()
    if len(built) > 1 and (not base or not base.endswith('/')):
        raise BuildError(f'{MAIN_PAGE}: the canonical address must end in "/" (the language pages are <address><lang>/)')
    out = {}
    for l in built:
        where = MAIN_PAGE if l == 'en' else f'{l}/{MAIN_PAGE}'
        page, js = texts.get(l, ({}, {}))
        try:
            out[MAIN_PAGE if l == 'en' else f'{l}/{MAIN_PAGE}'] = language_page(
                source, tags, l, built, base, keys, page, js, pages or [], site, where)
        except BuildError as exc:
            problems.append(str(exc))
    if problems:
        raise BuildError('\n'.join(problems))
    return out, built, base


def print_keys(website_dir=WEBSITE_DIR):
    """A language file with the English texts: every key of index.html in
    page order and the "js" table (EN of js/i18n.js)."""
    with open(os.path.join(website_dir, MAIN_PAGE), encoding='utf-8') as fh:
        keys, _ = source_keys(fh.read(), MAIN_PAGE)
    data = {k: v for k, (_, v) in keys.items()}
    data['js'] = js_keys(os.path.join(website_dir, JS_KEYS_FILE))
    return json.dumps(data, ensure_ascii=False, indent=2) + '\n'


# ---------------------------------------------------------------------------
# Sitemap, the whole build
# ---------------------------------------------------------------------------

def sitemap_xml(entries):
    """sitemap.xml text for [(loc, lastmod, alternates)]; alternates =
    [(hreflang, address)] or empty."""
    alt = any(a for _, _, a in entries)
    lines = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9"'
             + (' xmlns:xhtml="http://www.w3.org/1999/xhtml">' if alt else '>')]
    for loc, lastmod, alternates in entries:
        lines += ['  <url>', f'    <loc>{xml_escape(loc)}</loc>', f'    <lastmod>{lastmod}</lastmod>']
        lines += [f'    <xhtml:link rel="alternate" hreflang="{h}" href="{xml_escape(u)}"/>' for h, u in alternates]
        lines.append('  </url>')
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


def build(site, lastmod, i18n_dir=None):
    """{relative path: new text} for the site, and a summary. Raises
    BuildError listing every problem; nothing is written here."""
    problems, outputs, counts, entries = [], {}, [], []
    pages = html_pages(site)
    texts = {}
    for rel in pages:
        with open(os.path.join(site, rel), encoding='utf-8', newline='') as fh:
            texts[rel] = fh.read()
    built, base = ['en'], None
    if MAIN_PAGE not in pages:
        problems.append(f'{MAIN_PAGE}: missing')
    elif FAQ_BUILT in parse_page(texts[MAIN_PAGE]).built:
        problems.append(f'{MAIN_PAGE}: already has a {BUILT_ATTR}="{FAQ_BUILT}" block (built twice?)')
    else:
        try:
            versions, built, base = build_languages(site, texts[MAIN_PAGE], i18n_dir)
        except BuildError as exc:
            problems.append(str(exc))
        else:
            texts.update(versions)
            for rel in versions:
                if rel not in pages:
                    pages.append(rel)
    pages.sort(key=lambda p: (p.count('/') > 1 or not p.endswith(MAIN_PAGE) or p.split('/')[0] not in built + [MAIN_PAGE],
                              p.count('/'), p))
    main_pages = {MAIN_PAGE if l == 'en' else f'{l}/{MAIN_PAGE}' for l in built}
    alternates = ([(l, page_url(base, l)) for l in built] + [('x-default', base)]) if len(built) > 1 else []
    for rel in pages:
        if rel == NOT_FOUND_PAGE:
            if parse_page(texts[rel]).canonical:
                problems.append(f'{rel}: has a <link rel="canonical"> (the page for unknown addresses '
                                'has no address of its own and is not in the sitemap)')
            continue
        try:
            new, count, canonical = build_page(texts[rel], rel)
        except BuildError as exc:
            problems.append(str(exc))
            continue
        if rel in main_pages and count == 0:
            problems.append(f'{rel}: no [data-faq] (the questions of the main page)')
        if new is not None:
            outputs[rel] = new
            counts.append(f'{rel} {count} questions')
        elif texts[rel] is not None and rel in main_pages:
            outputs[rel] = texts[rel]
        entries.append((canonical, lastmod, alternates if rel in main_pages else []))
    if problems:
        raise BuildError('\n'.join(problems))
    outputs[SITEMAP] = sitemap_xml(entries)
    summary = (f'build_pages: languages {", ".join(built)}; FAQ {", ".join(counts) or "none"}; '
               f'{SITEMAP} {len(entries)} page(s), lastmod {lastmod}')
    return outputs, summary


def write_all(site, outputs):
    """Every file through a temporary file in its folder, then renamed."""
    temps = []
    made = []
    try:
        for rel, text in outputs.items():
            path = os.path.join(site, rel)
            folder = os.path.dirname(path)
            if not os.path.isdir(folder):
                os.makedirs(folder)
                made.append(folder)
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


USAGE = ('usage: build_pages.py <built site folder> [--i18n FOLDER] [--lastmod YYYY-MM-DD]\n'
         '       build_pages.py --keys   (a language file with the English texts, on stdout)')


def main(argv):
    args = argv[1:]
    if args == ['--keys']:
        try:
            sys.stdout.write(print_keys())
        except BuildError as exc:
            for line in str(exc).splitlines():
                print(f'build_pages: {line}', file=sys.stderr)
            return 1
        return 0
    lastmod = i18n_dir = None
    rest = []
    while args:
        a = args.pop(0)
        if a in ('--lastmod', '--i18n') and args:
            if a == '--lastmod':
                lastmod = args.pop(0)
            else:
                i18n_dir = os.path.abspath(args.pop(0))
        else:
            rest.append(a)
    if len(rest) != 1 or rest[0].startswith('--'):
        print(USAGE, file=sys.stderr)
        return 2
    if lastmod is not None:
        try:
            ok = bool(LASTMOD.match(lastmod)) and datetime.date.fromisoformat(lastmod) is not None
        except ValueError:
            ok = False
        if not ok:
            print(f'build_pages: --lastmod {lastmod!r} is not a date YYYY-MM-DD', file=sys.stderr)
            return 1
    site = os.path.abspath(rest[0])
    if not os.path.isdir(site):
        print(f'build_pages: {site} is not a folder', file=sys.stderr)
        return 1
    try:
        outputs, summary = build(site, lastmod or default_lastmod(), i18n_dir)
    except BuildError as exc:
        for line in str(exc).splitlines():
            print(f'build_pages: {line}', file=sys.stderr)
        return 1
    write_all(site, outputs)
    print(summary)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
