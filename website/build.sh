#!/bin/bash
# Build script for Cloudflare Pages.
# Copies only the public files to _site/. Never copied: tools/ and anything
# else not listed here. Works from any directory (cd to the script's folder).

set -e
cd "$(dirname "$0")"

echo "Building site..."

rm -rf _site
mkdir -p _site

cp index.html _site/
cp -r css _site/
cp -r js _site/
cp -r assets _site/

# Cloudflare Pages config and crawler files
[ -f _headers ] && cp _headers _site/
[ -f robots.txt ] && cp robots.txt _site/
[ -f sitemap.xml ] && cp sitemap.xml _site/

echo "Build complete. Output in _site/"
ls -la _site/
