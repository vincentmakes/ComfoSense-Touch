#!/usr/bin/env python3
"""Tests of tools/fetch_firmware.py.

Usage:
  python3 tools/test_fetch_firmware.py                     run the tests
  python3 tools/test_fetch_firmware.py --make-sample DIR   write a sample
      firmware folder (firmware.json and two small made-up .bin files) to DIR

The tests build made-up firmware folders in a temporary folder and run
fetch_firmware.py on them: a good folder gives the eight files and the two
manifests as specified (the three cut parts equal their slices of the
factory image); every rule of firmware.json broken in turn, a wrong size,
a wrong sha256, a missing file and every rule of the flash layout broken
in turn (rest of the image not the update file, settings area not empty,
image too short, bad partition table magic or MD5, nvs, otadata or the
first app elsewhere, a partition in the settings area, an application too
large for ota_0, bootloader not starting with 0xE9) each give exit code 1,
one line on stderr and no output folder; unknown keys are accepted. --from-release is run against a local web
server started here (good case, 404, a redirect, a timeout).
The sample files are not a real firmware: they only exercise the page. Their
factory image has the real layout (bootloader, partition table of
default_8MB.csv with its MD5, empty settings area, boot_app0, application),
so it passes the layout checks.
Exit 0 when all pass. Python 3, standard library only.
"""

import copy
import hashlib
import struct
import http.server
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
FETCH = os.path.join(HERE, 'fetch_firmware.py')
FACTORY = 'comfosense-touch-factory.bin'
UPDATE = 'comfosense-touch-update.bin'
BOOTLOADER = 'comfosense-touch-bootloader.bin'
PARTITIONS = 'comfosense-touch-partitions.bin'
BOOT_APP0 = 'comfosense-touch-boot_app0.bin'
ALL_FILES = sorted([FACTORY, UPDATE, BOOTLOADER, PARTITIONS, BOOT_APP0,
                    'firmware.json', 'manifest.json', 'manifest-update.json'])
# default_8MB.csv: (type, subtype, offset, size, label)
TABLE = [(1, 0x02, 0x9000, 0x5000, 'nvs'), (1, 0x00, 0xe000, 0x2000, 'otadata'),
         (0, 0x10, 0x10000, 0x330000, 'app0'), (0, 0x11, 0x340000, 0x330000, 'app1'),
         (1, 0x82, 0x670000, 0x180000, 'spiffs'), (1, 0x03, 0x7f0000, 0x10000, 'coredump')]

passed = 0
failed = []


def check(name, ok, detail=''):
    global passed
    if ok:
        passed += 1
    else:
        failed.append(f'{name}: {detail}')


def sample_meta(factory, update, version='2.0.0'):
    return {
        'version': version,
        'chip': 'ESP32-S3',
        'factory': {'file': FACTORY, 'size': len(factory),
                    'sha256': hashlib.sha256(factory).hexdigest()},
        'update': {'file': UPDATE, 'size': len(update),
                   'sha256': hashlib.sha256(update).hexdigest()},
    }


def partition_table(entries=TABLE, magic=b'\xaa\x50', md5_ok=True):
    """An ESP-IDF partition table of 0x1000 bytes: the entries, the MD5
    entry, 0xFF."""
    table = b''
    for kind, sub, offset, size, label in entries:
        table += magic + struct.pack('<BBII', kind, sub, offset, size)
        table += label.encode('ascii').ljust(16, b'\0') + b'\0' * 4
    digest = hashlib.md5(table).digest()
    if not md5_ok:
        digest = bytes(16)
    table += b'\xeb\xeb' + b'\xff' * 14 + digest
    return table.ljust(0x1000, b'\xff')


def make_factory(update, entries=TABLE, magic=b'\xaa\x50', md5_ok=True,
                 first=0xe9, settings=0xff):
    """Bootloader 0x0, partition table 0x8000, settings area 0x9000 (empty),
    boot_app0 0xe000, application 0x10000, as make_factory.py joins them."""
    bootloader = (bytes([first]) + bytes((i * 7 + 3) % 256 for i in range(1, 0x6000))).ljust(0x8000, b'\xff')
    boot_app0 = (b'\x01\x00\x00\x00' + b'\xff' * 24 + b'\x9a\x98\x43\x47').ljust(0x2000, b'\xff')
    return (bootloader + partition_table(entries, magic, md5_ok) + bytes([settings]) * 0x5000
            + boot_app0 + update)


def sample_bytes():
    # Made-up content, the same on every run
    update = b'\xe9' + bytes((i * 13 + 5) % 256 for i in range(1, 40 * 1024))
    return make_factory(update), update


def write_folder(folder, meta, factory, update, raw=None):
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, 'firmware.json'), 'w', encoding='utf-8') as fh:
        fh.write(raw if raw is not None else json.dumps(meta))
    if factory is not None:
        with open(os.path.join(folder, FACTORY), 'wb') as fh:
            fh.write(factory)
    if update is not None:
        with open(os.path.join(folder, UPDATE), 'wb') as fh:
            fh.write(update)


def make_sample(folder):
    factory, update = sample_bytes()
    write_folder(folder, sample_meta(factory, update), factory, update)


def run(args):
    env = dict(os.environ)
    # The local test server must not go through a proxy
    for key in ('NO_PROXY', 'no_proxy'):
        env[key] = ','.join(filter(None, [env.get(key), '127.0.0.1', 'localhost']))
    return subprocess.run([sys.executable, FETCH] + args, capture_output=True, text=True,
                          env=env, timeout=120)


def expect_fail(name, args, out):
    r = run(args + ['--out', out])
    lines = r.stderr.strip().splitlines()
    check(name + ' exit 1', r.returncode == 1, f'exit {r.returncode}, stderr {r.stderr!r}')
    check(name + ' one line', len(lines) == 1, f'stderr {r.stderr!r}')
    check(name + ' no output folder', not os.path.exists(out), f'{out} exists')
    parent = os.path.dirname(out)
    left = [n for n in (os.listdir(parent) if os.path.isdir(parent) else [])
            if n.startswith('.' + os.path.basename(out))]
    check(name + ' no temporary folder left', not left, f'{left}')


def expect_good(name, args, out, meta, factory, update):
    r = run(args + ['--out', out])
    check(name + ' exit 0', r.returncode == 0, f'exit {r.returncode}, stderr {r.stderr!r}')
    if r.returncode != 0:
        return
    names = sorted(os.listdir(out))
    check(name + ' eight files', names == ALL_FILES, f'{names}')
    with open(os.path.join(out, 'manifest.json'), encoding='utf-8') as fh:
        got = json.load(fh)
    check(name + ' manifest', got == {
        'name': 'ComfoSense Touch', 'version': meta['version'],
        'builds': [{'chipFamily': 'ESP32-S3', 'parts': [{'path': FACTORY, 'offset': 0}]}],
    }, f'{got}')
    with open(os.path.join(out, 'manifest-update.json'), encoding='utf-8') as fh:
        got = json.load(fh)
    check(name + ' manifest-update', got == {
        'name': 'ComfoSense Touch', 'version': meta['version'],
        'new_install_prompt_erase': True,
        'builds': [{'chipFamily': 'ESP32-S3', 'parts': [
            {'path': BOOTLOADER, 'offset': 0}, {'path': PARTITIONS, 'offset': 32768},
            {'path': BOOT_APP0, 'offset': 57344}, {'path': UPDATE, 'offset': 65536}]}],
    }, f'{got}')
    with open(os.path.join(out, 'firmware.json'), encoding='utf-8') as fh:
        check(name + ' firmware.json kept', json.load(fh) == meta)
    for fname, data in ((FACTORY, factory), (UPDATE, update),
                        (BOOTLOADER, factory[0:0x8000]), (PARTITIONS, factory[0x8000:0x9000]),
                        (BOOT_APP0, factory[0xe000:0x10000])):
        with open(os.path.join(out, fname), 'rb') as fh:
            check(name + ' ' + fname, fh.read() == data)
    # Joined again (0xFF in the settings area) = the factory image
    joined = (factory[0:0x8000] + factory[0x8000:0x9000] + b'\xff' * 0x5000
              + factory[0xe000:0x10000] + update)
    check(name + ' parts join to the factory image', joined == factory)


def broken_metas(meta):
    """(name, changed firmware.json) for every rule of the shape."""
    cases = []

    def case(name, change):
        m = copy.deepcopy(meta)
        change(m)
        cases.append((name, m))

    case('not an object', lambda m: m.clear() or m.update({'list': True}))
    case('missing version', lambda m: m.pop('version'))
    case('missing update', lambda m: m.pop('update'))
    case('version with letters', lambda m: m.update({'version': '2.0.0-beta'}))
    case('version with v', lambda m: m.update({'version': 'v2.0.0'}))
    case('version ends with dot', lambda m: m.update({'version': '2.0.'}))
    case('version number', lambda m: m.update({'version': 2}))
    case('chip ESP32', lambda m: m.update({'chip': 'ESP32'}))
    case('chip lower case', lambda m: m.update({'chip': 'esp32-s3'}))
    case('factory name', lambda m: m['factory'].update({'file': 'factory.bin'}))
    case('update name', lambda m: m['update'].update({'file': FACTORY}))
    case('factory with a folder', lambda m: m['factory'].update({'file': '../' + FACTORY}))
    case('size 0', lambda m: m['factory'].update({'size': 0}))
    case('size negative', lambda m: m['update'].update({'size': -5}))
    case('size 16 MiB', lambda m: m['factory'].update({'size': 16 * 1024 * 1024}))
    case('size text', lambda m: m['factory'].update({'size': '65536'}))
    case('size float', lambda m: m['factory'].update({'size': 65536.0}))
    case('size true', lambda m: m['update'].update({'size': True}))
    case('sha256 short', lambda m: m['factory'].update({'sha256': 'ab' * 31}))
    case('sha256 not hex', lambda m: m['update'].update({'sha256': 'g' * 64}))
    case('sha256 missing', lambda m: m['update'].pop('sha256'))
    case('missing chip', lambda m: m.pop('chip'))
    case('missing factory.file', lambda m: m['factory'].pop('file'))
    case('missing update.size', lambda m: m['update'].pop('size'))
    case('factory not an object', lambda m: m.update({'factory': FACTORY}))
    return cases


class Handler(http.server.SimpleHTTPRequestHandler):
    """Serves the test folder under /good/; /moved/<name> redirects to
    /good/<name>; /slow/<name> waits longer than the client's timeout."""

    def do_GET(self):
        if self.path.startswith('/moved/'):
            self.send_response(302)
            self.send_header('Location', '/good/' + self.path[len('/moved/'):])
            self.send_header('Content-Length', '0')
            self.end_headers()
            return
        if self.path.startswith('/slow/'):
            time.sleep(3)
            self.send_error(404)
            return
        if self.path.startswith('/good/'):
            self.path = self.path[len('/good'):]
            return super().do_GET()
        self.send_error(404)

    def log_message(self, *args):
        pass


def test_release(tmp, meta, factory, update):
    served = os.path.join(tmp, 'served')
    write_folder(served, meta, factory, update)
    handler = lambda *a, **k: Handler(*a, directory=served, **k)
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    base = f'http://127.0.0.1:{server.server_address[1]}'
    try:
        expect_good('release', ['--from-release', '--base-url', base + '/good/'],
                    os.path.join(tmp, 'rel-good', 'firmware'), meta, factory, update)
        expect_good('release redirect', ['--from-release', '--base-url', base + '/moved'],
                    os.path.join(tmp, 'rel-moved', 'firmware'), meta, factory, update)
        expect_fail('release 404', ['--from-release', '--base-url', base + '/none/'],
                    os.path.join(tmp, 'rel-404', 'firmware'))
        os.remove(os.path.join(served, UPDATE))
        expect_fail('release one file 404', ['--from-release', '--base-url', base + '/good/'],
                    os.path.join(tmp, 'rel-404b', 'firmware'))
        expect_fail('release timeout', ['--from-release', '--base-url', base + '/slow/',
                                        '--timeout', '1'],
                    os.path.join(tmp, 'rel-slow', 'firmware'))
    finally:
        server.shutdown()
        server.server_close()


def main(argv):
    if len(argv) == 3 and argv[1] == '--make-sample':
        make_sample(argv[2])
        print(f'test_fetch_firmware: sample firmware folder written to {argv[2]} '
              '(made-up files, not a real firmware)')
        return 0
    if len(argv) != 1:
        print('usage: test_fetch_firmware.py [--make-sample DIR]', file=sys.stderr)
        return 2

    factory, update = sample_bytes()
    meta = sample_meta(factory, update)
    tmp = tempfile.mkdtemp(prefix='test-fetch-firmware-')
    try:
        n = 0

        def folder():
            nonlocal n
            n += 1
            return os.path.join(tmp, f'src{n}'), os.path.join(tmp, f'out{n}', 'firmware')

        src, out = folder()
        write_folder(src, meta, factory, update)
        expect_good('good folder', ['--from-dir', src], out, meta, factory, update)

        # A second run replaces the folder; a failed run leaves it as it was
        meta2 = sample_meta(factory, update, '2.0.1')
        src2, _ = folder()
        write_folder(src2, meta2, factory, update)
        expect_good('replace', ['--from-dir', src2], out, meta2, factory, update)
        src3, _ = folder()
        write_folder(src3, meta, factory[:-1], update)
        r = run(['--from-dir', src3, '--out', out])
        with open(os.path.join(out, 'manifest.json'), encoding='utf-8') as fh:
            check('failed run keeps the old folder', r.returncode == 1
                  and json.load(fh)['version'] == '2.0.1', r.stderr)

        # Unknown keys (a field a later release adds) are accepted
        extra = copy.deepcopy(meta)
        extra['date'] = '2026-12-21'
        extra['factory']['offset'] = 0
        extra['update']['note'] = 'app only'
        src, out = folder()
        write_folder(src, extra, factory, update)
        expect_good('extra keys accepted', ['--from-dir', src], out, extra, factory, update)

        for name, broken in broken_metas(meta):
            src, out = folder()
            write_folder(src, broken, factory, update)
            expect_fail('rule: ' + name, ['--from-dir', src], out)

        src, out = folder()
        write_folder(src, meta, factory, update, raw='{"version": "2.0.0",')
        expect_fail('bad JSON', ['--from-dir', src], out)

        src, out = folder()
        write_folder(src, meta, factory + b'\0', update)
        expect_fail('wrong size', ['--from-dir', src], out)

        src, out = folder()
        changed = bytearray(update)
        changed[100] ^= 1
        write_folder(src, meta, factory, bytes(changed))
        expect_fail('wrong sha256', ['--from-dir', src], out)

        src, out = folder()
        write_folder(src, meta, factory, None)
        expect_fail('missing file', ['--from-dir', src], out)

        src, out = folder()
        os.makedirs(src)
        expect_fail('missing firmware.json', ['--from-dir', src], out)

        # Flash layout: each rule broken in turn, firmware.json matching the
        # files (so only the layout check can fail)
        other = bytearray(update)
        other[-1] ^= 1
        def table_with(index, offset=None, size=None, sub=None):
            rows = [list(e) for e in TABLE]
            if offset is not None:
                rows[index][2] = offset
            if size is not None:
                rows[index][3] = size
            if sub is not None:
                rows[index][1] = sub
            return [tuple(r) for r in rows]
        layout = [
            ('rest differs from the update file', make_factory(update), bytes(other)),
            ('settings area not empty', make_factory(update, settings=0x00), update),
            ('factory image too short', make_factory(update)[:0x10000], update),
            ('bad partition table magic', make_factory(update, magic=b'\xaa\x51'), update),
            ('partition table MD5 wrong', make_factory(update, md5_ok=False), update),
            ('nvs elsewhere', make_factory(update, entries=table_with(0, offset=0xa000, size=0x4000)), update),
            ('nvs size', make_factory(update, entries=table_with(0, size=0x6000)), update),
            ('otadata elsewhere', make_factory(update, entries=table_with(1, offset=0xd000)), update),
            ('first app elsewhere', make_factory(update, entries=table_with(2, offset=0x20000)), update),
            ('first app not ota_0', make_factory(update, entries=table_with(2, sub=0x00)), update),
            ('partition in the settings area', make_factory(update, entries=TABLE + [
                (1, 0x81, 0xc000, 0x1000, 'extra')]), update),
            ('application larger than ota_0', make_factory(update, entries=table_with(2, size=0x8000)), update),
            ('bootloader not 0xE9', make_factory(update, first=0x00), update),
        ]
        for name, bad_factory, bad_update in layout:
            src, out = folder()
            write_folder(src, sample_meta(bad_factory, bad_update), bad_factory, bad_update)
            expect_fail('layout: ' + name, ['--from-dir', src], out)

        # A layout failure leaves an existing folder as it was
        src, out = folder()
        write_folder(src, meta, factory, update)
        expect_good('before layout failure', ['--from-dir', src], out, meta, factory, update)
        bad = make_factory(update, settings=0x00)
        src, _ = folder()
        write_folder(src, sample_meta(bad, update, '2.0.9'), bad, update)
        r = run(['--from-dir', src, '--out', out])
        with open(os.path.join(out, 'manifest-update.json'), encoding='utf-8') as fh:
            check('layout failure keeps the old folder', r.returncode == 1
                  and json.load(fh)['version'] == '2.0.0'
                  and sorted(os.listdir(out)) == ALL_FILES, r.stderr)

        expect_fail('missing folder', ['--from-dir', os.path.join(tmp, 'nothing')],
                    os.path.join(tmp, 'out-nothing', 'firmware'))

        test_release(tmp, meta, factory, update)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    if failed:
        print(f'test_fetch_firmware: {len(failed)} of {passed + len(failed)} checks failed:',
              file=sys.stderr)
        for line in failed:
            print('  ' + line, file=sys.stderr)
        return 1
    print(f'test_fetch_firmware: ok, {passed} checks passed')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
