#!/usr/bin/env python3
"""Get the ready-made firmware for the install page (install/).

Usage:
  python3 tools/fetch_firmware.py --out DIR --from-dir FOLDER
  python3 tools/fetch_firmware.py --out DIR --from-release [--base-url URL]

Reads firmware.json from FOLDER or from the latest GitHub release, checks
it, gets the two files it names, checks the size and sha256 of each, and
only then writes into DIR:
  comfosense-touch-factory.bin   whole flash image, written at offset 0
  comfosense-touch-update.bin    the application alone (update page)
  firmware.json                  as read
  manifest.json                  for ESP Web Tools

firmware.json must have:
  {"version": "2.0.0", "chip": "ESP32-S3",
   "factory": {"file": "comfosense-touch-factory.bin", "size": N, "sha256": "<hex>"},
   "update":  {"file": "comfosense-touch-update.bin",  "size": N, "sha256": "<hex>"}}
(version: digits and dots; sizes: whole numbers above 0, below 16 MiB;
sha256: 64 hex digits). These keys are required; other keys (a field a later
release adds) are ignored.

Anything wrong = exit code 1, one line on stderr, and DIR is not changed:
the files are written to a temporary folder next to DIR, which then takes
its place. Downloads follow redirects, keep the TLS checks and stop after
--timeout seconds without data (default 30).
Python 3, standard library only.
"""

import argparse
import hashlib
import http.client
import json
import os
import re
import shutil
import sys
import tempfile
import time
import urllib.error
import urllib.request

RELEASE_URL = 'https://github.com/vincentmakes/ComfoSense-Touch/releases/latest/download/'
FACTORY = 'comfosense-touch-factory.bin'
UPDATE = 'comfosense-touch-update.bin'
CHIP = 'ESP32-S3'
MAX_SIZE = 16 * 1024 * 1024      # flash size of the boards: no file can be larger
MAX_JSON = 64 * 1024             # firmware.json is a few hundred bytes
FILE_DEADLINE = 600              # seconds for one whole file, however slow
VERSION = re.compile(r'^[0-9]+(\.[0-9]+)*$')
SHA256 = re.compile(r'^[0-9a-fA-F]{64}$')


class Fail(Exception):
    """One-line reason; the script exits with code 1."""


def is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def validate(meta):
    """Checks the shape of firmware.json. Returns its version."""
    if not isinstance(meta, dict):
        raise Fail('firmware.json: not a JSON object')
    # Known keys are required; unknown ones (a field a later release adds)
    # are ignored.
    missing = [k for k in ('version', 'chip', 'factory', 'update') if k not in meta]
    if missing:
        raise Fail(f'firmware.json: missing {", ".join(missing)}')
    version = meta['version']
    if not isinstance(version, str) or not VERSION.match(version):
        raise Fail(f'firmware.json: version {version!r} is not digits and dots')
    if meta['chip'] != CHIP:
        raise Fail(f'firmware.json: chip {meta["chip"]!r} is not {CHIP!r}')
    for part, name in (('factory', FACTORY), ('update', UPDATE)):
        entry = meta[part]
        if not isinstance(entry, dict):
            raise Fail(f'firmware.json: {part} is not an object')
        missing = [k for k in ('file', 'size', 'sha256') if k not in entry]
        if missing:
            raise Fail(f'firmware.json: {part} has no {", ".join(missing)}')
        if entry['file'] != name:
            raise Fail(f'firmware.json: {part}.file {entry["file"]!r} is not {name!r}')
        size = entry['size']
        if not is_int(size) or size <= 0 or size >= MAX_SIZE:
            raise Fail(f'firmware.json: {part}.size {size!r} is not a whole number '
                       f'above 0 and below {MAX_SIZE}')
        digest = entry['sha256']
        if not isinstance(digest, str) or not SHA256.match(digest):
            raise Fail(f'firmware.json: {part}.sha256 is not 64 hex digits')
    return version


def read_dir(folder, name, limit):
    path = os.path.join(folder, name)
    if not os.path.isfile(path):
        raise Fail(f'{name}: missing in {folder}')
    if os.path.getsize(path) > limit:
        raise Fail(f'{name}: larger than {limit} bytes')
    with open(path, 'rb') as fh:
        return fh.read()


def read_url(base, name, limit, timeout):
    url = base + name
    request = urllib.request.Request(url, headers={'User-Agent': 'comfosense-site-build'})
    start = time.monotonic()
    try:
        # urlopen follows redirects (GitHub sends the file from another host)
        # and checks the TLS certificate with the default context.
        with urllib.request.urlopen(request, timeout=timeout) as answer:
            chunks = []
            total = 0
            while True:
                chunk = answer.read(65536)
                if not chunk:
                    break
                total += len(chunk)
                if total > limit:
                    raise Fail(f'{name}: larger than {limit} bytes ({url})')
                if time.monotonic() - start > FILE_DEADLINE:
                    raise Fail(f'{name}: took more than {FILE_DEADLINE} s ({url})')
                chunks.append(chunk)
            return b''.join(chunks)
    except urllib.error.HTTPError as exc:
        raise Fail(f'{name}: HTTP {exc.code} ({url})')
    except urllib.error.URLError as exc:
        raise Fail(f'{name}: {exc.reason} ({url})')
    except (OSError, http.client.HTTPException) as exc:
        raise Fail(f'{name}: {exc or type(exc).__name__} ({url})')


def manifest(version):
    return {
        'name': 'ComfoSense Touch',
        'version': version,
        'builds': [{
            'chipFamily': CHIP,
            'parts': [{'path': FACTORY, 'offset': 0}],
        }],
    }


def write_out(out, files):
    """Writes files {name: bytes} to a temporary folder next to out, then
    puts that folder in place of out. On any error out is unchanged."""
    out = os.path.abspath(out)
    parent = os.path.dirname(out)
    os.makedirs(parent, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix='.' + os.path.basename(out) + '-new-', dir=parent)
    old = None
    try:
        for name, data in files.items():
            with open(os.path.join(tmp, name), 'wb') as fh:
                fh.write(data)
        os.chmod(tmp, 0o755)
        if os.path.lexists(out):
            old = tempfile.mkdtemp(prefix='.' + os.path.basename(out) + '-old-', dir=parent)
            os.rmdir(old)
            os.rename(out, old)
        os.rename(tmp, out)
        tmp = None
    except OSError as exc:
        if old and not os.path.lexists(out):
            os.rename(old, out)
            old = None
        raise Fail(f'cannot write {out}: {exc}')
    finally:
        if tmp:
            shutil.rmtree(tmp, ignore_errors=True)
        if old:
            shutil.rmtree(old, ignore_errors=True)


def run(args):
    if args.from_dir:
        source = args.from_dir
        get = lambda name, limit: read_dir(args.from_dir, name, limit)
    else:
        base = args.base_url if args.base_url.endswith('/') else args.base_url + '/'
        source = base
        get = lambda name, limit: read_url(base, name, limit, args.timeout)

    raw = get('firmware.json', MAX_JSON)
    try:
        meta = json.loads(raw.decode('utf-8'))
    except (UnicodeDecodeError, ValueError) as exc:
        raise Fail(f'firmware.json: not valid JSON ({exc})')
    version = validate(meta)

    files = {}
    for part in ('factory', 'update'):
        entry = meta[part]
        data = get(entry['file'], MAX_SIZE)
        if len(data) != entry['size']:
            raise Fail(f'{entry["file"]}: {len(data)} bytes, firmware.json says {entry["size"]}')
        if hashlib.sha256(data).hexdigest() != entry['sha256'].lower():
            raise Fail(f'{entry["file"]}: sha256 differs from firmware.json')
        files[entry['file']] = data
    files['firmware.json'] = raw
    files['manifest.json'] = (json.dumps(manifest(version), indent=2) + '\n').encode('utf-8')

    write_out(args.out, files)
    print(f'fetch_firmware: {version} from {source} written to {args.out} '
          f'({meta["factory"]["size"]} + {meta["update"]["size"]} bytes)')


def main(argv):
    parser = argparse.ArgumentParser(description='Get the firmware files for install/.')
    parser.add_argument('--out', required=True, help='folder to write (e.g. _site/firmware)')
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--from-dir', help='folder with firmware.json and the two .bin files')
    source.add_argument('--from-release', action='store_true',
                        help='download from the latest GitHub release')
    parser.add_argument('--base-url', default=RELEASE_URL,
                        help='address of the release files (default: latest release)')
    parser.add_argument('--timeout', type=float, default=30,
                        help='seconds without data before a download stops (default 30)')
    args = parser.parse_args(argv)
    try:
        run(args)
    except Fail as exc:
        print(f'fetch_firmware: {exc}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
