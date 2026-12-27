"""MkDocs hook: writes llms.txt at the root of the built documentation site.

llms.txt (llmstxt.org) is a short Markdown summary of a site for language
models: one "# " heading, a summary, then sections of links. This one is
made from the navigation of mkdocs.yml at every build, so it never falls
behind the pages: one "## " section per top-level entry of nav, one link per
page (nested groups are flattened), then the project's other places.

Named in mkdocs.yml under "hooks:". The build fails when the site has no
site_url (the links are full addresses) or the navigation has no page.
Standard library only.
"""

import os

from mkdocs.exceptions import PluginError

OUTPUT = 'llms.txt'
# Top-level pages of nav (the home page) are listed under this heading
TOP_SECTION = 'Documentation'
AUTHOR_LINE = 'Made by Vincent Verdet (https://cv.verdet.me).'
PROJECT = [
    ('ComfoSense Touch website', 'https://comfosense-touch.verdet.me/',
     'the devices in 3D, the screens, the features'),
    ('Install from the browser', 'https://comfosense-touch.verdet.me/install/',
     'put the firmware on a new board, or update a device, over USB'),
    ('Source code', 'https://github.com/vincentmakes/ComfoSense-Touch',
     'the firmware, the 3D print files and this documentation, on GitHub'),
    ('Website llms.txt', 'https://comfosense-touch.verdet.me/llms.txt',
     "the website's own summary"),
]

_sections = []


def _pages(item):
    """Every page under a navigation item, in order."""
    if getattr(item, 'is_page', False):
        return [item]
    found = []
    for child in getattr(item, 'children', None) or []:
        found.extend(_pages(child))
    return found


def on_nav(nav, config, files):
    """Keeps the navigation as (section title, pages); titles are read later,
    once every page has been rendered."""
    del _sections[:]
    top = [item for item in nav.items if getattr(item, 'is_page', False)]
    if top:
        _sections.append((TOP_SECTION, top))
    for item in nav.items:
        if getattr(item, 'is_section', False):
            _sections.append((item.title, _pages(item)))
    return nav


def on_post_build(config):
    base = (config.get('site_url') or '').rstrip('/')
    if not base:
        raise PluginError('llms.txt: mkdocs.yml has no site_url (the links are full addresses)')
    if not any(pages for _, pages in _sections):
        raise PluginError('llms.txt: the navigation has no page')
    out = ['# ' + config['site_name'], '']
    if config.get('site_description'):
        out += ['> ' + config['site_description'], '']
    out += [AUTHOR_LINE, '']
    for title, pages in _sections:
        if not pages:
            continue
        out += ['## ' + title, '']
        for page in pages:
            if not page.title:
                raise PluginError(f'llms.txt: {page.file.src_uri} has no title')
            out.append(f'- [{page.title}]({base}/{page.url})')
        out.append('')
    out += ['## Project', '']
    for name, address, note in PROJECT:
        out.append(f'- [{name}]({address}): {note}')
    path = os.path.join(config['site_dir'], OUTPUT)
    with open(path, 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(out) + '\n')
