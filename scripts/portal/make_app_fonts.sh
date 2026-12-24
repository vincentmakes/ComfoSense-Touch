#!/bin/bash
# Makes the fonts of the web app (/app): WOFF2 subsets of Montserrat in the
# three weights the page uses, into portal/app/fonts/. Run once and commit the
# result; scripts/portal/build.py only embeds the files.
#
#   montserrat-400.woff2   Regular (defaultsmall_1 of the screen)
#   montserrat-500.woff2   Medium  (lv_font_montserrat_14 and _36)
#   montserrat-700.woff2   Bold    (largebold_1, font_1)
#
# Source: the npm package typeface-montserrat 1.1.13, the one the screen's own
# fonts are made from (scripts/fonts/generate_fonts.sh). It has no licence
# file: OFL.txt is the LICENSE of the npm package @fontsource/montserrat 5.3.1
# (the same typeface).
# Letters: ASCII, the degree sign, the middle dot and GUI_FONT_EXTRA_CHARS of
# src/ui/i18n/font_chars.h. Fails when a face lacks one of them, or when the
# three files together are larger than 45 KB.
#
# Needs npm, python3 and: pip install fonttools==4.69.1 brotli==1.2.1
#   bash scripts/portal/make_app_fonts.sh
# Another python (a venv): PYTHON=/path/to/python bash scripts/portal/make_app_fonts.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/portal/app/fonts"
CHARS_H="$ROOT/src/ui/i18n/font_chars.h"
PYTHON="${PYTHON:-python3}"
BUDGET=$((45 * 1024))

EXTRA="$(sed -n 's/^#define GUI_FONT_EXTRA_CHARS "\(.*\)"$/\1/p' "$CHARS_H")"
if [ -z "$EXTRA" ]; then
  echo "no GUI_FONT_EXTRA_CHARS in $CHARS_H" >&2
  exit 1
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/face" "$TMP/licence" "$TMP/out"
(cd "$TMP/face" && npm pack --silent typeface-montserrat@1.1.13 >/dev/null && tar xzf ./*.tgz)
(cd "$TMP/licence" && npm pack --silent @fontsource/montserrat@5.3.1 >/dev/null && tar xzf ./*.tgz)

for w in 400 500 700; do
  "$PYTHON" -I -m fontTools.subset "$TMP/face/package/files/montserrat-latin-$w.woff" \
    --unicodes=U+0020-007E --text="°·$EXTRA" --no-ignore-missing-unicodes \
    --layout-features=kern --no-hinting --desubroutinize \
    --flavor=woff2 --output-file="$TMP/out/montserrat-$w.woff2"
done

total=$(cat "$TMP"/out/*.woff2 | wc -c)
if [ "$total" -gt "$BUDGET" ]; then
  echo "$total bytes, more than the $BUDGET of the budget" >&2
  exit 1
fi
mkdir -p "$OUT"
cp "$TMP"/out/*.woff2 "$OUT/"
cp "$TMP/licence/package/LICENSE" "$OUT/OFL.txt"
(cd "$OUT" && wc -c ./*.woff2)
