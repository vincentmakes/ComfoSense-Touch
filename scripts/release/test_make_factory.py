#!/usr/bin/env python3
"""Test of make_factory.py. Plain Python, no PlatformIO, no esptool.

  python3 scripts/release/test_make_factory.py

Builds small parts and a partition table itself, and writes a fake
"esptool" (a tiny Python script) that joins them the way esptool merge_bin
does, or wrongly for the failure cases. Exit code 0 when all checks pass.
"""

from __future__ import annotations

import hashlib
import json
import os
import random
import struct
import subprocess
import sys
import tempfile
from typing import Dict, List, Optional, Sequence, Tuple

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "make_factory.py")

sys.dont_write_bytecode = True  # no __pycache__ in the repository
sys.path.insert(0, HERE)
import make_factory  # noqa: E402

FAKE_ESPTOOL = r'''
import os, sys
args = sys.argv[1:]
mode = os.environ.get("FAKE_MODE", "good")
if mode == "fail":
    print("fake esptool: failing on purpose")
    sys.exit(2)
assert args[0] == "--chip" and args[2] == "merge_bin" and args[3] == "-o", args
out = args[4]
opts = {}
i = 5
while args[i].startswith("--"):
    opts[args[i]] = args[i + 1]
    i += 2
pairs = [(int(args[j], 0), args[j + 1]) for j in range(i, len(args), 2)]
modes = {"qio": 0, "qout": 1, "dio": 2, "dout": 3}
sizes = {"4MB": 0x20, "8MB": 0x30, "16MB": 0x40}
freqs = {"80m": 0xF, "40m": 0x0}
img = bytearray()
for off, path in sorted(pairs):
    data = bytearray(open(path, "rb").read())
    if off == 0 and data[0] == 0xE9 and data[23] != 1:
        # As esptool: flash settings into byte 2 and 3, unless the image is hashed.
        data[2] = modes[opts["--flash_mode"]]
        data[3] = sizes[opts["--flash_size"]] | freqs[opts["--flash_freq"]]
    if mode == "shift" and off == 0xE000:
        off += 0x100
    if mode == "badheader" and off == 0:
        data[2] = 0x03
    if mode == "bootbyte" and off == 0:
        data[5] ^= 0xFF
    img += b"\xff" * (off - len(img))
    img[off:off + len(data)] = data
if mode == "gap":
    img[0x9000] = 0x00
if mode == "tail":
    img += b"\xff" * 16
open(out, "wb").write(bytes(img))
print("fake esptool: wrote %d bytes" % len(img))
'''

checks = 0
failures = 0


def check(cond: bool, what: str) -> None:
    global checks, failures
    checks += 1
    if not cond:
        failures += 1
        print("FAIL: " + what)


def entry(label: str, ptype: int, subtype: int, offset: int, size: int) -> bytes:
    return (struct.pack("<HBBII", 0x50AA, ptype, subtype, offset, size)
            + label.encode("ascii").ljust(16, b"\x00") + struct.pack("<I", 0))


def table(entries: Sequence[Tuple[str, int, int, int, int]], bad_md5: bool = False) -> bytes:
    body = b"".join(entry(*e) for e in entries)
    digest = hashlib.md5(body).digest()
    if bad_md5:
        digest = bytes(16)
    md5 = struct.pack("<H", 0xEBEB) + b"\xff" * 14 + digest
    data = body + md5
    return data + b"\xff" * (0xC00 - len(data))


DEFAULT_TABLE = [
    ("nvs", 1, 0x02, 0x9000, 0x5000),
    ("otadata", 1, 0x00, 0xE000, 0x2000),
    ("app0", 0, 0x10, 0x10000, 0x10000),
    ("app1", 0, 0x11, 0x20000, 0x10000),
]


def image(size: int, seed: int, hashed: bool = False, app: bool = False,
          chip_id: int = 9) -> bytes:
    rnd = random.Random(seed)
    data = bytearray(rnd.getrandbits(8) for _ in range(size))
    data[0] = 0xE9
    data[1] = 3
    data[2] = 0x00  # qio
    data[3] = 0x2F  # 4MB, 80m
    data[12:14] = struct.pack("<H", chip_id)  # chip id (9 = ESP32-S3)
    data[23] = 1 if hashed else 0
    if app:
        # esp_app_desc_t magic after the image and first segment headers
        data[32:36] = struct.pack("<I", 0xABCD5432)
    elif data[32:36] == struct.pack("<I", 0xABCD5432):
        data[32] ^= 0xFF
    return bytes(data)


class Case:
    def __init__(self, root: str, name: str) -> None:
        self.dir = os.path.join(root, name)
        os.makedirs(self.dir)
        self.out = os.path.join(self.dir, "dist")
        self.boot = image(0x1000, 1)
        self.table = table(DEFAULT_TABLE)
        self.app0 = bytes((i * 7) & 0xFF for i in range(0x2000))
        self.app = image(0x8000, 2, app=True)
        self.offsets = {"boot": 0x0, "table": 0x8000, "app0": 0xE000, "app": 0x10000}
        self.size = "16MB"
        self.fake_mode = "good"

    def write(self, name: str, data: bytes) -> str:
        path = os.path.join(self.dir, name)
        with open(path, "wb") as fh:
            fh.write(data)
        return path

    def run(self, extra: Optional[List[str]] = None) -> Tuple[int, str]:
        fake = self.write("fake_esptool.py", FAKE_ESPTOOL.encode("utf-8"))
        args = [
            sys.executable, SCRIPT,
            "--chip", "esp32s3", "--flash-mode", "dio", "--flash-freq", "80m",
            "--flash-size", self.size,
            "--bootloader", "0x%x:%s" % (self.offsets["boot"], self.write("bootloader.bin", self.boot)),
            "--partition-table", "0x%x:%s" % (self.offsets["table"], self.write("partitions.bin", self.table)),
            "--boot-app0", "0x%x:%s" % (self.offsets["app0"], self.write("boot_app0.bin", self.app0)),
            "--app", "0x%x:%s" % (self.offsets["app"], self.write("firmware.bin", self.app)),
            "--esptool", fake, "--python", sys.executable,
            "--out", self.out,
        ] + (extra if extra is not None else ["--version", "2.0.0"])
        env = dict(os.environ, FAKE_MODE=self.fake_mode)
        proc = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              universal_newlines=True, env=env)
        return proc.returncode, proc.stdout

    def outputs(self) -> List[str]:
        if not os.path.isdir(self.out):
            return []
        return sorted(os.listdir(self.out))


def expect_failure(root: str, name: str, needle: str, setup) -> None:
    case = Case(root, name)
    setup(case)
    # Stale files of an earlier run must be gone after a failure too.
    os.makedirs(case.out)
    for stale in ("comfosense-touch-1.9.0-factory.bin", "comfosense-touch-update.bin",
                  "firmware.json"):
        with open(os.path.join(case.out, stale), "wb") as fh:
            fh.write(b"old")
    code, text = case.run()
    check(code == 1, "%s: exit code %d, expected 1\n%s" % (name, code, text))
    check(needle in text, "%s: message %r not in output\n%s" % (name, needle, text))
    check("no release files written" in text, "%s: no 'no release files' line" % name)
    check(case.outputs() == [], "%s: files left behind: %s" % (name, case.outputs()))


def test_good(root: str) -> None:
    case = Case(root, "good")
    code, text = case.run()
    check(code == 0, "good: exit code %d\n%s" % (code, text))
    names = ["comfosense-touch-2.0.0-factory.bin", "comfosense-touch-2.0.0-update.bin",
             "comfosense-touch-factory.bin", "comfosense-touch-update.bin", "firmware.json"]
    check(case.outputs() == sorted(names), "good: outputs %s" % case.outputs())
    if code != 0:
        return

    def read(name: str) -> bytes:
        with open(os.path.join(case.out, name), "rb") as fh:
            return fh.read()

    factory = read("comfosense-touch-factory.bin")
    update = read("comfosense-touch-update.bin")
    check(factory == read("comfosense-touch-2.0.0-factory.bin"), "good: factory files differ")
    check(update == read("comfosense-touch-2.0.0-update.bin"), "good: update files differ")
    check(update == case.app, "good: update file is not firmware.bin")
    check(len(factory) == 0x10000 + len(case.app), "good: factory size %d" % len(factory))
    check(factory[0x10000:] == case.app, "good: application not at 0x10000")
    check(factory[0x8000:0x8C00] == case.table, "good: table not at 0x8000")
    check(factory[0xE000:0x10000] == case.app0, "good: boot_app0 not at 0xe000")
    check(factory[2] == 0x02 and factory[3] == 0x4F, "good: header %s" % factory[:4].hex())
    check(factory[4:0x1000] == case.boot[4:], "good: bootloader body changed")
    check(set(factory[0x1000:0x8000]) == {0xFF}, "good: gap not 0xFF")
    check("byte 2: 0x00 -> 0x02" in text and "byte 3: 0x2f -> 0x4f" in text,
          "good: header change not reported\n" + text)

    doc_text = read("firmware.json").decode("utf-8")
    want = ('{"version":"2.0.0","chip":"ESP32-S3",'
            '"factory":{"file":"comfosense-touch-factory.bin","size":%d,"sha256":"%s"},'
            '"update":{"file":"comfosense-touch-update.bin","size":%d,"sha256":"%s"}}\n'
            % (len(factory), hashlib.sha256(factory).hexdigest(),
               len(update), hashlib.sha256(update).hexdigest()))
    check(doc_text == want, "good: firmware.json is\n%s\nexpected\n%s" % (doc_text, want))
    check(json.loads(doc_text)["version"] == "2.0.0", "good: firmware.json does not parse")

    # A second run with a newer version leaves only the new files.
    code, _ = case.run(["--version", "2.0.1"])
    check(code == 0, "good: second run failed")
    check("comfosense-touch-2.0.0-factory.bin" not in case.outputs()
          and "comfosense-touch-2.0.1-factory.bin" in case.outputs()
          and len(case.outputs()) == 5, "good: second run outputs %s" % case.outputs())


def test_version_header(root: str) -> None:
    case = Case(root, "version_header")
    header = case.write("version.h", b'#ifndef V\n#define FIRMWARE_VERSION "3.1.4"\n#endif\n')
    code, text = case.run(["--version-header", header])
    check(code == 0, "version header: exit %d\n%s" % (code, text))
    check("comfosense-touch-3.1.4-factory.bin" in case.outputs(), "version header: %s" % case.outputs())


def test_parse_table() -> None:
    parts = make_factory.parse_partition_table(table(DEFAULT_TABLE))
    check([p.label for p in parts] == ["nvs", "otadata", "app0", "app1"], "table labels")
    check(parts[2].offset == 0x10000 and parts[2].size == 0x10000 and parts[2].subtype == 0x10,
          "table app0 entry")


def main() -> int:
    test_parse_table()
    with tempfile.TemporaryDirectory(prefix="factory-test-") as root:
        test_good(root)
        test_version_header(root)

        def wrong_app_offset(c: Case) -> None:
            c.offsets["app"] = 0x20000
        expect_failure(root, "wrong_app_offset", "first app partition 'app0' starts at 0x10000",
                       wrong_app_offset)

        def app0_not_otadata(c: Case) -> None:
            c.offsets["app0"] = 0xD000
        expect_failure(root, "app0_not_otadata", "the otadata partition starts at 0xe000",
                       app0_not_otadata)

        def overlap(c: Case) -> None:
            c.app0 = bytes(0x2800)  # 0xe000 + 0x2800 runs into the application
        expect_failure(root, "overlap", "overlaps application", overlap)

        def app_too_big(c: Case) -> None:
            c.app = image(0x10001, 3, app=True)
        expect_failure(root, "app_too_big", "holds only 65536", app_too_big)

        def boot_too_long(c: Case) -> None:
            c.boot = image(0x8001, 4)
        expect_failure(root, "boot_too_long", "after the start of the partition table",
                       boot_too_long)

        def table_not_8000(c: Case) -> None:
            c.offsets["table"] = 0x9000
        expect_failure(root, "table_not_8000", "it must be at 0x8000", table_not_8000)

        def bad_md5(c: Case) -> None:
            c.table = table(DEFAULT_TABLE, bad_md5=True)
        expect_failure(root, "bad_md5", "MD5 entry does not match", bad_md5)

        def app_no_magic(c: Case) -> None:
            c.app = image(0x8000, 6)  # e.g. a bootloader or a factory image
        expect_failure(root, "app_no_magic",
                       "application: the device's update page would refuse this file"
                       " (no application description at offset 32", app_no_magic)

        def app_wrong_chip(c: Case) -> None:
            c.app = image(0x8000, 7, app=True, chip_id=0)  # an ESP32 image
        expect_failure(root, "app_wrong_chip",
                       "application: the device's update page would refuse this file"
                       " (chip id 0, ESP32-S3 is 9)", app_wrong_chip)

        def app_too_short(c: Case) -> None:
            c.app = bytes([0xE9]) + bytes(34)
        expect_failure(root, "app_too_short", "(35 bytes, at least 36 needed)", app_too_short)

        def size_detect(c: Case) -> None:
            c.size = "detect"
        expect_failure(root, "size_detect", "needs the real size", size_detect)

        def joiner_shift(c: Case) -> None:
            c.fake_mode = "shift"
        expect_failure(root, "joiner_shift", "boot_app0 is not at its place", joiner_shift)

        def joiner_gap(c: Case) -> None:
            c.fake_mode = "gap"
        expect_failure(root, "joiner_gap", "byte at 0x9000 (gap before boot_app0) is 0x00",
                       joiner_gap)

        def joiner_header(c: Case) -> None:
            c.fake_mode = "badheader"
        expect_failure(root, "joiner_header", "header byte 2 is 0x03", joiner_header)

        def joiner_boot_byte(c: Case) -> None:
            c.fake_mode = "bootbyte"
        expect_failure(root, "joiner_boot_byte", "bootloader is not at its place: byte 0x5",
                       joiner_boot_byte)

        def joiner_tail(c: Case) -> None:
            c.fake_mode = "tail"
        expect_failure(root, "joiner_tail", "must end where the application ends", joiner_tail)

        def joiner_fails(c: Case) -> None:
            c.fake_mode = "fail"
        expect_failure(root, "joiner_fails", "merge_bin failed", joiner_fails)

        def hashed_boot(c: Case) -> None:
            c.boot = image(0x1000, 5, hashed=True)  # esptool keeps its 4MB / qio header
        expect_failure(root, "hashed_boot", "keeps the header of a hashed image", hashed_boot)

    print("%d checks, %d failed" % (checks, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
