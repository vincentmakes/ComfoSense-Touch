#!/usr/bin/env python3
"""Get the ready-made firmware for the install page (install/).

Usage:
  python3 tools/fetch_firmware.py --out DIR --from-dir FOLDER
  python3 tools/fetch_firmware.py --out DIR --from-release [--base-url URL]

Reads firmware.json from FOLDER or from the latest GitHub release, checks
it, gets the two files it names, checks the size and sha256 of each, and
checks the layout of the factory image (see "Flash layout" below), and
only then writes into DIR:
  comfosense-touch-factory.bin     whole flash image, written at offset 0
  comfosense-touch-update.bin      the application alone (update page)
  comfosense-touch-bootloader.bin  factory[0x0:0x8000]
  comfosense-touch-partitions.bin  factory[0x8000:0x9000], the partition table
  comfosense-touch-boot_app0.bin   factory[0xe000:0x10000], otadata
  firmware.json                    as read
  manifest.json                    ESP Web Tools, "New device": the factory
                                   image at 0, no new_install_prompt_erase,
                                   so the board is always erased
  manifest-update.json             ESP Web Tools, "Update or repair":
                                   new_install_prompt_erase true (the dialog
                                   asks, "Erase device" unticked by default),
                                   bootloader, partition table, boot_app0
                                   and the update file, each at its offset;
                                   the settings (NVS, 0x9000-0xdfff) are
                                   never written

firmware.json must have:
  {"version": "2.0.0", "chip": "ESP32-S3",
   "factory": {"file": "comfosense-touch-factory.bin", "size": N, "sha256": "<hex>"},
   "update":  {"file": "comfosense-touch-update.bin",  "size": N, "sha256": "<hex>"}}
(version: digits and dots; sizes: whole numbers above 0, below 16 MiB;
sha256: 64 hex digits). These keys are required; other keys (a field a later
release adds) are ignored.

Flash layout (ESP32-S3, default_8MB.csv): bootloader 0x0, partition
table 0x8000, NVS = the saved settings 0x9000 (0x5000), otadata 0xe000
(0x2000, boot_app0), first application slot 0x10000. The factory image
is these joined with 0xFF gaps and ends where the application ends.
Checked before anything is written: the image is longer than 0x10000,
factory[0x10000:] equals the update file byte for byte, the settings area
is all 0xFF, the bootloader starts with 0xE9, and the partition table in
the image (32-byte entries, magic 0xAA 0x50, then the MD5 entry or the
end) has nvs at 0x9000 / 0x5000, otadata at 0xe000 / 0x2000, the first
app partition ota_0 at 0x10000 (the application fits in it), no other
partition in the settings area, and no written range reaches into nvs.
The offsets of manifest-update.json are the parsed ones (each asserted
equal to the expected value).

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
import struct
import sys
import tempfile
import time
import urllib.error
import urllib.request

RELEASE_URL = 'https://github.com/vincentmakes/ComfoSense-Touch/releases/latest/download/'
FACTORY = 'comfosense-touch-factory.bin'
UPDATE = 'comfosense-touch-update.bin'
BOOTLOADER = 'comfosense-touch-bootloader.bin'
PARTITIONS = 'comfosense-touch-partitions.bin'
BOOT_APP0 = 'comfosense-touch-boot_app0.bin'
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


# Flash layout of the ESP32-S3 boards (default_8MB.csv). The partition
# table is always read at TABLE_OFFSET (the bootloader looks for it there);
# every other offset is read from that table and asserted equal to these.
TABLE_OFFSET = 0x8000
TABLE_SIZE = 0x1000
EXPECTED = {
    'nvs': (0x9000, 0x5000),       # the saved settings: never written by an update
    'otadata': (0xe000, 0x2000),   # boot_app0
    'ota_0': 0x10000,              # first application slot
}
ENTRY_MAGIC = b'\xaa\x50'
MD5_MAGIC = b'\xeb\xeb'
TYPE_APP, TYPE_DATA = 0x00, 0x01
SUB_OTA_0, SUB_OTADATA, SUB_NVS = 0x10, 0x00, 0x02


def partition_table(table):
    """Parses the ESP-IDF partition table: 32-byte entries (magic 0xAA 0x50,
    type, subtype, offset, size, 16-byte label, flags), then an MD5 entry
    (0xEB 0xEB, its MD5 over the entries before it) or the end (0xFF 0xFF).
    Returns [(type, subtype, offset, size, label)]."""
    entries = []
    for at in range(0, len(table), 32):
        entry = table[at:at + 32]
        if entry[:2] == ENTRY_MAGIC:
            kind, sub, offset, size = struct.unpack('<BBII', entry[2:12])
            label = entry[12:28].split(b'\0', 1)[0].decode('ascii', 'replace')
            entries.append((kind, sub, offset, size, label))
            continue
        if entry[:2] == MD5_MAGIC:
            if hashlib.md5(table[:at]).digest() != entry[16:32]:
                raise Fail('factory image: MD5 of the partition table does not match')
            break
        if entry[:2] == b'\xff\xff' and entries:
            break
        raise Fail(f'factory image: bad partition table entry at 0x{TABLE_OFFSET + at:x} '
                   f'(magic {entry[:2].hex()}, expected aa50)')
    else:
        raise Fail('factory image: partition table has no end')
    if not entries:
        raise Fail('factory image: empty partition table')
    return entries


def update_parts(factory, update):
    """Checks the factory image against the update file and cuts the parts
    of manifest-update.json from it. Returns ({file name: bytes},
    [{"path", "offset"}]). Raises Fail before anything is written."""
    if len(factory) <= EXPECTED['ota_0']:
        raise Fail(f'factory image: {len(factory)} bytes, not longer than 0x{EXPECTED["ota_0"]:x}')
    if factory[:1] != b'\xe9':
        raise Fail('factory image: the bootloader does not start with 0xE9')
    entries = partition_table(factory[TABLE_OFFSET:TABLE_OFFSET + TABLE_SIZE])

    def find(kind, sub, name):
        found = [e for e in entries if e[0] == kind and e[1] == sub]
        if not found:
            raise Fail(f'factory image: no {name} partition')
        return found[0]

    nvs = find(TYPE_DATA, SUB_NVS, 'nvs')
    otadata = find(TYPE_DATA, SUB_OTADATA, 'otadata')
    apps = sorted((e for e in entries if e[0] == TYPE_APP), key=lambda e: e[2])
    if not apps:
        raise Fail('factory image: no app partition')
    app = apps[0]
    if (nvs[2], nvs[3]) != EXPECTED['nvs']:
        raise Fail(f'factory image: nvs at 0x{nvs[2]:x} size 0x{nvs[3]:x}, '
                   f'expected 0x{EXPECTED["nvs"][0]:x} size 0x{EXPECTED["nvs"][1]:x}')
    if (otadata[2], otadata[3]) != EXPECTED['otadata']:
        raise Fail(f'factory image: otadata at 0x{otadata[2]:x} size 0x{otadata[3]:x}, '
                   f'expected 0x{EXPECTED["otadata"][0]:x} size 0x{EXPECTED["otadata"][1]:x}')
    if app[1] != SUB_OTA_0 or app[2] != EXPECTED['ota_0']:
        raise Fail(f'factory image: first app partition {app[4]!r} (subtype 0x{app[1]:02x}) '
                   f'at 0x{app[2]:x}, expected ota_0 at 0x{EXPECTED["ota_0"]:x}')
    if len(update) > app[3]:
        raise Fail(f'factory image: the application ({len(update)} bytes) does not fit '
                   f'in ota_0 (0x{app[3]:x})')
    nvs_start, nvs_end = nvs[2], nvs[2] + nvs[3]
    for e in entries:
        if e is not nvs and e[2] < nvs_end and e[2] + e[3] > nvs_start:
            raise Fail(f'factory image: partition {e[4]!r} lies in the settings area')
    if TABLE_OFFSET + TABLE_SIZE > nvs_start:
        raise Fail('factory image: the partition table reaches into nvs')
    if any(b != 0xff for b in factory[nvs_start:nvs_end]):
        raise Fail(f'factory image: the settings area 0x{nvs_start:x}-0x{nvs_end - 1:x} '
                   'is not empty (0xFF)')
    if factory[app[2]:] != update:
        raise Fail(f'factory image: the part from 0x{app[2]:x} is not the update file')

    # The written ranges: bootloader + partition table (0x0 up to nvs) and
    # otadata + application (from otadata to the end of the application).
    # After an update over Wi-Fi the device runs from the second
    # application slot (ota_1); otadata (boot_app0) puts it back on the
    # first, ota_0, where the new application is written. Without it the
    # device would keep starting the old application.
    cuts = [
        (BOOTLOADER, 0, TABLE_OFFSET),
        (PARTITIONS, TABLE_OFFSET, nvs_start),
        (BOOT_APP0, otadata[2], otadata[2] + otadata[3]),
    ]
    if otadata[2] < nvs_end or otadata[2] + otadata[3] > app[2]:
        raise Fail('factory image: otadata overlaps nvs or the application')
    files, parts = {}, []
    for name, start, end in cuts:
        files[name] = factory[start:end]
        parts.append({'path': name, 'offset': start})
    parts.append({'path': UPDATE, 'offset': app[2]})
    # The expected offsets and sizes, asserted (a guard against a change above)
    if ([p['offset'] for p in parts] != [0, 0x8000, 0xe000, 0x10000]
            or [len(files[n]) for n in (BOOTLOADER, PARTITIONS, BOOT_APP0)] != [0x8000, 0x1000, 0x2000]):
        raise Fail(f'factory image: unexpected update parts {parts}')
    return files, parts


def manifest_update(version, parts):
    return {
        'name': 'ComfoSense Touch',
        'version': version,
        'new_install_prompt_erase': True,
        'builds': [{
            'chipFamily': CHIP,
            'parts': parts,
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
    cut, parts = update_parts(files[FACTORY], files[UPDATE])
    files.update(cut)
    files['firmware.json'] = raw
    files['manifest.json'] = (json.dumps(manifest(version), indent=2) + '\n').encode('utf-8')
    files['manifest-update.json'] = (json.dumps(manifest_update(version, parts), indent=2)
                                     + '\n').encode('utf-8')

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
