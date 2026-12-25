# Languages of the main page

The main page (`website/index.html`) is written in English. Each file
`<lang>.json` in this folder gives one more version of it, built by
`tools/build_pages.py` (run by `build.sh`) at `/<lang>/`. A language exists
on the site when its file exists here. This folder is not copied to the
site.

The languages, and their order in every menu, are `LANGS` of
`js/devices.js`: `en`, `de`, `fr`, `it`, `nl`, `es` (the six languages of
the firmware). A file for any other language fails the build. English has
no file: its texts are `index.html` and `EN` in `js/i18n.js`.

The install page (`/install/`) stays English and has no language menu.
There is no redirect by browser language. `assets/brand/og.png` is one
picture for every language.

## What a language file holds

One JSON object:

- every key of `index.html`, with the text in the language:
  - `data-i18n="key"` on an element: the inner HTML of the element. The
    text may hold the same tags as the English one (`<strong>`, `<em>`,
    `<a href="...">`, `<code>`, `<br>`, ...), with the same attributes, and
    the text inside `<code>` stays as in English (it is a name: an MQTT
    topic, a file, a command).
  - `data-i18n-attr="alt:key;aria-label:key2"`: attribute texts (no tags).
  - `meta.title` (1 to 70 characters) and `meta.description` (50 to 160
    characters): the search engine limits. Both must differ from every
    other language's.
- `"js"`: the texts the scripts show or speak (marker names, aria texts,
  the spoken hints of the device demo). The keys are those of `EN` in
  `js/i18n.js`. A text may not hold a tag, and it must have the same
  `{placeholders}` as the English one (`"BOOST, {min} Minuten"`).

The build fails, and writes nothing, on a missing, unknown or empty key,
on other tags than in English, and on a text equal to the English one
(most likely not translated). A word that is the same in every language
("FAQ", "Home Assistant", "Bypass") goes into `SAME_AS_ENGLISH` in
`tools/build_pages.py`.

A marker name (`"js"` `marker.<id>`) must be the bold start of its feature
in the list (the `<strong>` of the `<li data-feature="<id>">` key, without
the colon): the marker numbers point at the list, so both say the same.

## Words

The words of the screen come from the firmware, and the page uses the
same ones:

- `src/ui/i18n/strings.c`: the screen texts in six languages (Zehnder's
  naming, from the ComfoAir Q and ComfoSense C manuals). Page names, button
  names, panel titles, "Fan speed", "Boost", ... on the page are the words
  of that table.
- `portal/web/i18n.json`: the setup page of the device (Wi-Fi, MQTT, setup
  portal words).

Facts only from the README and the documentation pages; the English page is
the reference. The model sentence of the FAQ (Q350, Q450, Q600, tested on a
Q350) keeps its facts.

## Adding a language

From `website/`:

1. Start from the English texts:
   `python3 tools/build_pages.py --keys > i18n/<lang>.json`
2. Translate every value (keep the keys, the tags and the `<code>` texts;
   keep the `{placeholders}` in `"js"`). Check the words against
   `src/ui/i18n/strings.c` and `portal/web/i18n.json`.
3. Render the language stills (the pictures without WebGL; needs
   Playwright with Chromium):
   `node tools/render_stills.js <lang>`
   This writes the six stills `assets/stills/*-<lang>.png`. Commit them.
   One of them, `webapp-main-<lang>.png`, shows the bridge box and a phone
   with the picture `assets/webapp/main-<lang>.png`, which is there for
   every language of `LANGS` (`node tools/render_webapp.js`);
   `check_site.py` fails while one is missing.
4. Build and check:
   `bash build.sh && python3 tools/check_site.py _site`
   The build names every problem of the file, one line each.
5. Look at it in a browser (needs Playwright with Chromium):
   `node tools/shots_lang.js <lang> /tmp/shots-<lang>`
   It checks the page (top bar on one row from 1200 px, no text cut, no
   page wider than the window, marker names, the spoken BOOST text, no
   request to another host) and writes screenshots of every part, light
   and dark, desktop and phone. Look at the pictures: a longer word can
   still look wrong without being cut.
6. Commit `i18n/<lang>.json` and the stills.

Nothing else changes: the language menus, the hreflang links, the
sitemap and the language buttons of the viewers follow the files here.

## When the English page changes

A new or changed text in `index.html` needs a key (`data-i18n` or
`data-i18n-attr`) and its text in every language file here, or the build
fails. A new text in a script goes into `EN` of `js/i18n.js` (and the
`"js"` object of every file); `node tools/test_i18n.mjs` checks that every
key is used and every used key exists. A change of a model or camera needs
the stills of every language again (`node tools/render_stills.js en de ...`).
