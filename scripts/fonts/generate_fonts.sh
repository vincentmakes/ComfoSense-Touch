#!/bin/bash
# Generates the companion fonts with the letters outside ASCII that the
# screen texts need (src/ui/i18n/font_chars.h). Each one is the LVGL
# fallback of an ASCII font of the same face and size:
#
#   defaultsmall_1_extra.c         Montserrat Regular 16 px  -> defaultsmall_1
#   largebold_1_extra.c            Montserrat Bold 18 px     -> largebold_1
#   lv_font_montserrat_14_extra.c  Montserrat Medium 14 px   -> lv_font_montserrat_14
#
# Source of the faces: the npm package typeface-montserrat 1.1.13 (latin
# subset, WOFF). With the options below it gives the glyphs of
# defaultsmall_1.c and largebold_1.c byte for byte, and the metrics of
# LVGL's built-in lv_font_montserrat_14, so accented letters match the
# letters around them. Licence: SIL Open Font License 1.1 (OFL.txt).
#
# Needs node (npx). From the repository root:
#   bash scripts/fonts/generate_fonts.sh
# Without network: FONT_DIR=/path/with/the/woff/files bash scripts/fonts/generate_fonts.sh
# (montserrat-latin-400.woff, -500.woff, -700.woff). The font files are not
# committed.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/src/ui/Content/assets/fonts"
CHARS_H="$ROOT/src/ui/i18n/font_chars.h"
CONV="npx --yes lv_font_conv@1.5.3"

CHARS="$(sed -n 's/^#define GUI_FONT_EXTRA_CHARS "\(.*\)"$/\1/p' "$CHARS_H")"
if [ -z "$CHARS" ]; then
  echo "no GUI_FONT_EXTRA_CHARS in $CHARS_H" >&2
  exit 1
fi

TMP=""
if [ -z "${FONT_DIR:-}" ]; then
  TMP="$(mktemp -d)"
  trap 'rm -rf "$TMP"' EXIT
  (cd "$TMP" && npm pack --silent typeface-montserrat@1.1.13 >/dev/null && tar xzf typeface-montserrat-1.1.13.tgz)
  FONT_DIR="$TMP/package/files"
fi

gen() {   # gen WOFF SIZE NAME
  $CONV --bpp 4 --size "$2" --no-compress --font "$FONT_DIR/$1" --symbols "$CHARS" \
        --format lvgl --lv-font-name "$3" -o "$OUT/$3.c"
  # Same include as the other font files (PlatformIO and the host build find
  # "lvgl.h"); no local paths in the "Opts:" line. No "sed -i": its syntax
  # differs between GNU and BSD sed (macOS).
  sed -e 's|#include "lvgl/lvgl.h"|#include "lvgl.h"|' -e "s|$FONT_DIR/||; s|$OUT/||" \
      "$OUT/$3.c" > "$OUT/$3.c.tmp"
  mv "$OUT/$3.c.tmp" "$OUT/$3.c"
  echo "wrote $OUT/$3.c"
}

gen montserrat-latin-400.woff 16 defaultsmall_1_extra
gen montserrat-latin-700.woff 18 largebold_1_extra
gen montserrat-latin-500.woff 14 lv_font_montserrat_14_extra
