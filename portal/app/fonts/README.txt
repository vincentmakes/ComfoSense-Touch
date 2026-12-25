Fonts of the web app (/app): Montserrat Regular, Medium and Bold, the typeface
of the touch screen, as WOFF2 subsets (ASCII, the degree sign, the middle dot
and the letters of GUI_FONT_EXTRA_CHARS in src/ui/i18n/font_chars.h).

Source: npm package typeface-montserrat 1.1.13 (latin files).
Made by: bash scripts/portal/make_app_fonts.sh (run once, results committed).
Licence: SIL Open Font License 1.1, OFL.txt (that npm package has no licence
file; the text is the LICENSE of the npm package @fontsource/montserrat 5.3.1).
scripts/portal/build.py puts the .woff2 files into src/portal/app_page.h.
