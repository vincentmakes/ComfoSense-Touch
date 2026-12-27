"""MkDocs hook: gives the theme's search box an accessible name.

Material for MkDocs writes the search box as <div class="md-search"
role="dialog"> without a name. A dialog without a name is a fault for screen
readers and for software that reads the page's accessibility tree (Lighthouse:
"ARIA dialog and alertdialog nodes should have an accessible name"). This
adds aria-label="Search" to it on every page.

Named in mkdocs.yml under "hooks:". Does nothing where the element is not
found or already has a name (a later version of the theme), so a theme
update never fails the build. Standard library only.
"""

import re

LABEL = 'Search'
DIALOG = re.compile(r'<div class="md-search"[^>]*\brole="dialog"[^>]*>')


def name_dialog(html):
    """html with the search dialog named (unchanged when it has a name)."""
    def named(match):
        tag = match.group(0)
        if 'aria-label' in tag:      # aria-label or aria-labelledby
            return tag
        return tag[:-1] + f' aria-label="{LABEL}">'
    return DIALOG.sub(named, html, count=1)


def on_post_page(output, page, config):
    return name_dialog(output)


def on_post_template(output_content, template_name, config):
    # The pages that are not made from a Markdown file (404.html)
    return name_dialog(output_content)
