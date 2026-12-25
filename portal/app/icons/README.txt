Icons of the two link buttons of the web app (/app): Material icons
"Settings" (the setup page) and "Terminal" (the web log page), both in the
outlined variant.

Source: npm package @mui/icons-material 9.6.0, modules SettingsOutlined and
TerminalOutlined. The shapes are Google's Material icons, unchanged.
Used in: portal/app/index.html (class "links": at the bottom of an upright
window, left of the square in a wide one), where the path data (d="...") is
written into the page. No file of this folder is read by the build.
Licence: Apache License 2.0, LICENSE.txt (the text is the LICENSE of the npm
package @material-design-icons/svg 0.14.15, the same icons as SVG files; the
LICENSE of @mui/icons-material is the MIT licence of MUI's own code).
To replace an icon: copy the d="..." of its module (every path, 24 x 24) into
the page, change the names and the version here, then run
python3 scripts/portal/build.py.
