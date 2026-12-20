# tools

Files to regenerate the site's generated assets and to check the build. None of them is copied to `_site` (`build.sh` copies only `index.html`, `css/`, `js/`, `assets/` and the Cloudflare files). Every script finds its files from its own location, so it runs from any directory.

- `convert_models.py`: turns the two 3MF print files of the repository (`docs/3d models/WallMount/Wall Mount Waveshare LCD 4in.3mf`, `docs/3d models/box_bridge_RS485_CAN v7.3mf`) into the meshes of the viewer (`assets/models/wall.json`, `bridge.json`). Python 3, standard library only. With no arguments it reads those two files and writes `assets/models/`; other files can be given.
  `python3 tools/convert_models.py`
  `python3 tools/convert_models.py WALL.3mf BRIDGE.3mf [OUT_DIR]`
- `render_stills.js` with `still.html`: renders the still pictures (`assets/stills/*.png`, 1040 × 1040) shown before the 3D model loads and without WebGL. Run it after any change to the models, materials, markers or cameras in `js/devices.js`.
  `node tools/render_stills.js`
- `render_og.js` with `og.html`: renders `assets/og.png` (1200 × 630, the `og:image`) from the wall still, then reduces it to 256 colours when Pillow is there. Needs Inter installed locally (the page itself uses `assets/fonts/`). Run it after `render_stills.js`.
  `node tools/render_og.js`
- `check_site.py`: checks the built site: every local file the page, the CSS and the JS refer to exists, every screen picture `assets/screens/<page>-<lang>.png` for the `PAGES` and `LANGS` of `js/devices.js` exists, the `og:image` / `twitter:image` file exists, the model JSON files parse, and nothing (script, stylesheet, font, image, preconnect) is loaded from another host.
  `bash build.sh && python3 tools/check_site.py _site`

The two Node scripts need Playwright with Chromium (`npm i playwright`, `npx playwright install chromium`).

Third-party files served by the site:
- `js/vendor/`: three.js 0.187.0 (MIT, `js/vendor/LICENSE`, `js/vendor/README.txt`).
- `assets/fonts/inter-latin-wght-normal.woff2`: Inter, variable weight, latin subset, from the npm package `@fontsource-variable/inter` 5.3.2 (SIL Open Font License 1.1, `assets/fonts/LICENSE-Inter.txt`).
