# Companion fonts for the screen texts

The ASCII fonts of the screen (`defaultsmall_1`, `largebold_1`, LVGL's
`lv_font_montserrat_14`) stay as they are. The letters outside ASCII that the
texts in `src/ui/i18n/strings.c` need are in small companion fonts, set as the
LVGL `fallback` of the ASCII font of the same face and size:

| Companion font | Face | Fallback of |
|---|---|---|
| `defaultsmall_1_extra` | Montserrat Regular 16 px | `defaultsmall_1` |
| `largebold_1_extra` | Montserrat Bold 18 px | `largebold_1` |
| `lv_font_montserrat_14_extra` | Montserrat Medium 14 px | `lv_font_montserrat_14` (through a RAM copy, `GUI_font_montserrat_14`) |

The letters are listed in `src/ui/i18n/font_chars.h`. After a text needs a new
letter: add it there, run `bash scripts/fonts/generate_fonts.sh` from the
repository root (needs node; fetches the fonts from npm, or
`FONT_DIR=...` with `montserrat-latin-400.woff`, `-500.woff`, `-700.woff`),
then `test/host/strings_test.cpp`, which fails while a letter is missing in
the list or in the generated fonts.

Licence of Montserrat: `OFL.txt`.
