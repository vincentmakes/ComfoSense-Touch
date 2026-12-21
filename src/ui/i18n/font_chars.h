#ifndef GUI_I18N_FONT_CHARS_H
#define GUI_I18N_FONT_CHARS_H

// Letters outside ASCII that the texts in strings.c use (UTF-8). The
// companion fonts (Content/assets/fonts/*_extra.c, fallback of the ASCII
// fonts) hold exactly these; scripts/fonts/generate_fonts.sh reads the
// string below. Add a letter here when a text needs it, regenerate the fonts
// and run test/host/strings_test.cpp, which fails while one is missing.
#define GUI_FONT_EXTRA_CHARS "¿ÀÁÄÇÉÊÍÑÓÖÜàäçéíñóöûü"

#endif
