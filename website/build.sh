#!/bin/bash
# Build script for Cloudflare Pages.
# Copies only the public files to _site/. Never copied: tools/, functions/
# and anything else not listed here. Works from any directory (cd to the
# script's folder).
#
# functions/ (the install counter, functions/api/[[path]].js) is found by
# Cloudflare Pages at the project root (website/), not in _site/: it must not
# be copied. _routes.json (copied) runs the function for /api/* only.
#
# Firmware for the install page (install/), written to _site/firmware/ by
# tools/fetch_firmware.py:
#   FIRMWARE_DIR set  -> from that folder; a failure fails the build.
#   CF_PAGES=1        -> from the latest GitHub release (Cloudflare Pages);
#                        a failure only prints a warning, the page then
#                        shows the manual way.
#   else (local, CI)  -> no firmware.
#
# Then tools/build_pages.py: the main page in every language of i18n/
# (index.html = English, <lang>/index.html for each i18n/<lang>.json; i18n/
# itself is never copied), the FAQ structured data of each (built from its
# visible questions) and sitemap.xml (from the canonical address of every
# page); a failure (a missing or unknown key, an untranslated text, ...)
# fails the build.
#
# Then tools/minify_css.py takes the comments and the indentation out of the
# style sheets in _site/css (not out of the sources); a failure fails the build.
#
# Last step: tools/stamp_assets.py adds ?v=<version> to the addresses of the
# files under assets/ in the pages (and data-asset-version on <html>, read by
# js/viewer.js), so a changed file gets a new address; a failure fails the build.

set -e

# FIRMWARE_DIR may be relative to the caller's directory: make it absolute
# before the cd below.
if [ -n "$FIRMWARE_DIR" ]; then
  case "$FIRMWARE_DIR" in
    /*) ;;
    *) FIRMWARE_DIR="$PWD/$FIRMWARE_DIR" ;;
  esac
fi

cd "$(dirname "$0")"

echo "Building site..."

rm -rf _site
mkdir -p _site

cp index.html _site/
# The page for unknown addresses: with it Cloudflare Pages answers them with
# status 404, without it with the main page and status 200.
cp 404.html _site/
cp -r install _site/
cp -r css _site/
cp -r js _site/
cp -r assets _site/

# Icon and web app manifest at the site root (the other icons: assets/brand/)
cp favicon.ico site.webmanifest _site/

# Cloudflare Pages config and crawler files
[ -f _headers ] && cp _headers _site/
cp _routes.json _site/
[ -f robots.txt ] && cp robots.txt _site/
# Summary of the site for language models (llmstxt.org)
cp llms.txt _site/

# Firmware for the install page
if [ -n "$FIRMWARE_DIR" ]; then
  echo "Firmware from $FIRMWARE_DIR"
  if ! python3 tools/fetch_firmware.py --from-dir "$FIRMWARE_DIR" --out _site/firmware; then
    echo "ERROR: the firmware in FIRMWARE_DIR is not usable (see the line above)" >&2
    exit 1
  fi
elif [ "$CF_PAGES" = "1" ]; then
  echo "Firmware from the latest GitHub release"
  if ! python3 tools/fetch_firmware.py --from-release --out _site/firmware; then
    echo ""
    echo "WARNING: no firmware files, the install page shows the manual way"
    echo ""
  fi
else
  echo "No firmware (set FIRMWARE_DIR, or CF_PAGES=1 for the latest release): the install page shows the manual way"
fi

# FAQ structured data and sitemap.xml (after the copies, before the stamp)
if ! python3 tools/build_pages.py _site --i18n i18n; then
  echo "ERROR: the pages could not be built (see the lines above)" >&2
  exit 1
fi

# Smaller style sheets: comments and indentation out of the copies in
# _site/css (the sources in css/ stay as written)
if ! python3 tools/minify_css.py _site/css; then
  echo "ERROR: the style sheets could not be made smaller (see the line above)" >&2
  exit 1
fi

# Asset version on the addresses under assets/ (after every copy)
if ! python3 tools/stamp_assets.py _site; then
  echo "ERROR: the asset addresses could not be given a version (see the lines above)" >&2
  exit 1
fi

echo "Build complete. Output in _site/"
ls -la _site/
