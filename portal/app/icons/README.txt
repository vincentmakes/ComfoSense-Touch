Icons of the links between the device's pages: Material icons "Settings" (the
setup page) and "Terminal" (the web log page), both in the outlined variant.

Source: npm package @mui/icons-material 9.6.0, modules SettingsOutlined and
TerminalOutlined. The shapes are Google's Material icons, unchanged.
Used in: portal/app/index.html (class "links": at the bottom of an upright
window, left of the square in a wide one); portal/web/index.html (Terminal) and
the web log page in src/ota/ota.cpp (Settings), both in class "nav" at the top
right. The path data (d="...") is written into the pages. No file of this folder
is read by the build.
The icon of the links to the web app is not from here: it is the project's own
mark, the two paths of design/logo/logo/mark-small-dark.svg.
Licence: Apache License 2.0, LICENSE.txt (the text is the LICENSE of the npm
package @material-design-icons/svg 0.14.15, the same icons as SVG files; the
LICENSE of @mui/icons-material is the MIT licence of MUI's own code).
To replace an icon: copy the d="..." of its module (every path, 24 x 24) into
the pages, change the names and the version here, then run
python3 scripts/portal/build.py.
