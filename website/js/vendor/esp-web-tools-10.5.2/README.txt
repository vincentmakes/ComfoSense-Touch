ESP Web Tools 10.5.2 (npm package "esp-web-tools"), Apache License 2.0 (LICENSE).
It writes a firmware to an ESP board over USB from the browser (Web Serial).
Used by install/ (js/install.js loads install-button.js only when the
firmware is on the site and the browser has Web Serial).

- Where from: https://registry.npmjs.org/esp-web-tools/-/esp-web-tools-10.5.2.tgz
  (npm pack esp-web-tools@10.5.2), sha256 of the tarball:
  35681b4f1910a95f51a592ad9701f059ff60d2902ad94df9e1ad7ee59ab6b7ca
- Files: every file of dist/web/ in the package (install-button.js and the
  chunks it imports), unchanged. LICENSE is the package's LICENSE file.
- The bundle also holds code of lit (BSD-3-Clause), @material/web
  (Apache-2.0), esptool-js (Apache-2.0, with pako, MIT and Zlib),
  @improv-wifi/serial-sdk (Apache-2.0) and tslib (0BSD). The minified files
  carry no licence comments of their own: THIRD-PARTY-NOTICES.txt lists each
  package with its version (from the package-lock.json of the 10.5.2 tag)
  and the full text of its own LICENSE file from npm.
- It loads nothing from another host. Its dialogs have links to other sites
  (USB driver pages, esphome.github.io), which are only links.

To update: npm pack esp-web-tools@<version>, copy dist/web/*.js and LICENSE
into a new folder js/vendor/esp-web-tools-<version>/, change the folder name
in js/install.js, update this file and THIRD-PARTY-NOTICES.txt (versions
from the new tag's package-lock.json), delete the old folder. The folder name
carries the version because /js/vendor/* is cached for a year (_headers).
After an update, look at the dialog's pictures (success and failure pages):
DIALOG_ICONS in js/install.js.
