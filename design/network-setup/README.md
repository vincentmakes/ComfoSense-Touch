# Design: setup portal and NETWORK screen

Approved designs (21 Dec 2026) for the configuration without `secrets.h`.
Working material for the implementation, not part of the firmware, the
documentation site or the website.

- `portal/`: the setup page as one HTML file with sample data.
  `python3 build.py` writes `index.html` (texts from `i18n.json`, time zones
  from this machine's tzdata); `node shoot.js out` takes the screenshots
  (needs Playwright).
- `screen/`: drawing of the NETWORK screen (4th page) at 480 x 480 in the
  device's colours. `python3 build.py` (needs `segno` for the QR code) writes
  `network.html`, `node shoot.js out` renders every state and language. The
  font files (Montserrat 400 / 700, `montserrat-latin-*.woff` of the npm
  package `typeface-montserrat` 1.1.13) go to `fonts/` next to `screen/`;
  they are not committed.
- `texts-to-check.md`: the wording in six languages, as approved.
