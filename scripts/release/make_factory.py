#!/usr/bin/env python3
"""Make the release files of the firmware.

Joins bootloader, partition table, boot_app0 and application into one
factory image (written at 0x0) with "esptool merge_bin", checks the result
byte for byte, and writes five files into the output folder:

  comfosense-touch-<version>-factory.bin  all parts, for an empty device
  comfosense-touch-<version>-update.bin   the application alone (firmware.bin)
  comfosense-touch-factory.bin            same as the first, fixed name
  comfosense-touch-update.bin             same as the second, fixed name
  firmware.json                           version, chip, size and sha256

Everything comes in as arguments (PlatformIO's target "factory" in
pio_factory.py passes what its own upload command uses):

  python3 scripts/release/make_factory.py \\
      --chip esp32s3 --flash-mode dio --flash-freq 80m --flash-size 16MB \\
      --bootloader 0x0:bootloader.bin --partition-table 0x8000:partitions.bin \\
      --boot-app0 0xe000:boot_app0.bin --app 0x10000:firmware.bin \\
      --esptool esptool.py --version-header src/version.h --out dist

Any failed check: exit code 1, a clear message, and none of the five files
left in the output folder.

Standard library only. Also importable (make_release(), main()).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from typing import Dict, List, Optional, Sequence, Tuple

NAME = "comfosense-touch"
VERSION_RE = re.compile(r"^[0-9]+(\.[0-9]+)*$")

# Partition table, binary format (ESP-IDF gen_esp32part.py).
TABLE_OFFSET = 0x8000
TABLE_MAX_LEN = 0xC00
ENTRY_LEN = 32
ENTRY_MAGIC = 0x50AA  # bytes AA 50, read as little-endian u16
MD5_MAGIC = 0xEBEB
TYPE_APP = 0x00
TYPE_DATA = 0x01
SUBTYPE_OTA_0 = 0x10
SUBTYPE_OTADATA = 0x00

IMAGE_MAGIC = 0xE9

# The device's update page (/update) takes only an application image:
# src/ota/update_image.h, updateImageIsApp(). Same rule here, so a release
# never has an update file that devices refuse. Change both together.
# Chip id: esp_image_header_t.chip_id, u16 little-endian at offset 12
# (ESP-IDF esp_app_format.h). esp_app_desc_t right after the image header
# (24 bytes) and the first segment's header (8 bytes), first word
# ESP_APP_DESC_MAGIC_WORD (esp_ota_get_partition_description()).
CHIP_ID_OFFSET = 12
APP_DESC_OFFSET = 24 + 8
APP_DESC_MAGIC = 0xABCD5432

# What esptool writes into byte 2 and 3 of the bootloader's image header
# (esptool 4.5.1: cmds.py FLASH_MODES, targets/esp32.py FLASH_SIZES and
# FLASH_FREQUENCY, used as they are by targets/esp32s3.py).
FLASH_MODES: Dict[str, int] = {"qio": 0, "qout": 1, "dio": 2, "dout": 3}


@dataclass(frozen=True)
class ChipInfo:
    title: str  # name in firmware.json
    bootloader_offset: int
    flash_sizes: Dict[str, int]
    flash_freqs: Dict[str, int]
    chip_id: int  # esp_image_header_t.chip_id (ESP_CHIP_ID_...)


_ESP32_SIZES = {
    "1MB": 0x00, "2MB": 0x10, "4MB": 0x20, "8MB": 0x30,
    "16MB": 0x40, "32MB": 0x50, "64MB": 0x60, "128MB": 0x70,
}
_ESP32_FREQS = {"80m": 0xF, "40m": 0x0, "26m": 0x1, "20m": 0x2}

CHIPS: Dict[str, ChipInfo] = {
    "esp32s3": ChipInfo("ESP32-S3", 0x0, _ESP32_SIZES, _ESP32_FREQS, 0x0009),
}


class ReleaseError(Exception):
    """A check failed. The message says which and why."""


@dataclass(frozen=True)
class Part:
    role: str
    offset: int
    path: str
    data: bytes

    @property
    def end(self) -> int:
        return self.offset + len(self.data)


@dataclass(frozen=True)
class Partition:
    label: str
    ptype: int
    subtype: int
    offset: int
    size: int


@dataclass
class Result:
    files: Dict[str, str]  # file name -> path in the output folder
    table: List[Tuple[str, int, int, str]]  # role, offset, size, sha256
    header_changes: List[str]


# ---------------------------------------------------------------- helpers


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def parse_offset(text: str) -> int:
    try:
        value = int(text, 0)
    except ValueError:
        raise ReleaseError("not an offset: %r (use 0x... or a number)" % text)
    if value < 0:
        raise ReleaseError("offset below zero: %r" % text)
    return value


def parse_pair(text: str) -> Tuple[int, str]:
    """'0x10000:path' -> (0x10000, 'path')."""
    if ":" not in text:
        raise ReleaseError("expected OFFSET:PATH, got %r" % text)
    offset, path = text.split(":", 1)
    if not path:
        raise ReleaseError("no path in %r" % text)
    return parse_offset(offset), path


def read_version_header(path: str) -> str:
    try:
        with open(path, encoding="utf-8") as fh:
            text = fh.read()
    except OSError as exc:
        raise ReleaseError("cannot read %s: %s" % (path, exc))
    match = re.search(r'^#define\s+FIRMWARE_VERSION\s+"([^"]*)"', text, re.M)
    if not match:
        raise ReleaseError("FIRMWARE_VERSION not found in %s" % path)
    return match.group(1)


def read_part(role: str, pair: Tuple[int, str]) -> Part:
    offset, path = pair
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except OSError as exc:
        raise ReleaseError("%s: cannot read %s: %s" % (role, path, exc))
    if not data:
        raise ReleaseError("%s: %s is empty" % (role, path))
    return Part(role, offset, path, data)


def parse_partition_table(data: bytes) -> List[Partition]:
    """Parse partitions.bin. Checks magic, the MD5 entry (if any) and the end."""
    if len(data) > TABLE_MAX_LEN:
        raise ReleaseError(
            "partition table is %d bytes, at most %d fit" % (len(data), TABLE_MAX_LEN))
    parts: List[Partition] = []
    md5_seen = False
    pos = 0
    while pos + ENTRY_LEN <= len(data):
        entry = data[pos:pos + ENTRY_LEN]
        (magic,) = struct.unpack_from("<H", entry, 0)
        if entry == b"\xff" * ENTRY_LEN:
            break
        if magic == MD5_MAGIC:
            want = hashlib.md5(data[:pos]).digest()
            if entry[16:32] != want:
                raise ReleaseError("partition table: MD5 entry does not match the entries")
            md5_seen = True
            pos += ENTRY_LEN
            continue
        if magic != ENTRY_MAGIC:
            raise ReleaseError(
                "partition table: entry %d has magic 0x%04x, not 0x%04x"
                % (pos // ENTRY_LEN, magic, ENTRY_MAGIC))
        if md5_seen:
            raise ReleaseError("partition table: entry after the MD5 entry")
        ptype, subtype, offset, size = struct.unpack_from("<BBII", entry, 2)
        label = entry[12:28].rstrip(b"\x00").decode("ascii", "replace")
        parts.append(Partition(label, ptype, subtype, offset, size))
        pos += ENTRY_LEN
    else:
        raise ReleaseError("partition table: no end marker (32 bytes of 0xFF)")
    if not parts:
        raise ReleaseError("partition table: no partition")
    return parts


# ---------------------------------------------------------------- checks


def app_image_problem(chip: ChipInfo, data: bytes) -> str:
    """Why the update page would refuse this application ('' = it takes it)."""
    end = APP_DESC_OFFSET + 4
    if len(data) < end:
        return "%d bytes, at least %d needed" % (len(data), end)
    if data[0] != IMAGE_MAGIC:
        return "first byte 0x%02x, not 0x%02x" % (data[0], IMAGE_MAGIC)
    (chip_id,) = struct.unpack_from("<H", data, CHIP_ID_OFFSET)
    if chip_id != chip.chip_id:
        return "chip id %d, %s is %d" % (chip_id, chip.title, chip.chip_id)
    (magic,) = struct.unpack_from("<I", data, APP_DESC_OFFSET)
    if magic != APP_DESC_MAGIC:
        return ("no application description at offset %d (0x%08x, not 0x%08x)"
                % (APP_DESC_OFFSET, magic, APP_DESC_MAGIC))
    return ""


def check_before(chip: ChipInfo, parts: List[Part],
                 table: List[Partition]) -> None:
    by_role = {p.role: p for p in parts}
    boot = by_role["bootloader"]
    ptab = by_role["partition table"]
    otad = by_role["boot_app0"]
    app = by_role["application"]

    for p in (boot, app):
        if p.data[0] != IMAGE_MAGIC:
            raise ReleaseError(
                "%s: %s does not start with the image magic byte 0x%02x"
                % (p.role, p.path, IMAGE_MAGIC))

    why = app_image_problem(chip, app.data)
    if why:
        raise ReleaseError(
            "application: the device's update page would refuse this file (%s)" % why)

    if boot.offset != chip.bootloader_offset:
        raise ReleaseError(
            "bootloader is at 0x%x, this chip starts it from 0x%x"
            % (boot.offset, chip.bootloader_offset))
    if ptab.offset != TABLE_OFFSET:
        raise ReleaseError(
            "partition table is at 0x%x, it must be at 0x%x"
            % (ptab.offset, TABLE_OFFSET))
    if boot.end > TABLE_OFFSET:
        raise ReleaseError(
            "bootloader ends at 0x%x, after the start of the partition table (0x%x)"
            % (boot.end, TABLE_OFFSET))

    ordered = sorted(parts, key=lambda p: p.offset)
    for a, b in zip(ordered, ordered[1:]):
        if a.end > b.offset:
            raise ReleaseError(
                "%s (0x%x-0x%x) overlaps %s (starts 0x%x)"
                % (a.role, a.offset, a.end, b.role, b.offset))

    apps = sorted((t for t in table if t.ptype == TYPE_APP), key=lambda t: t.offset)
    if not apps:
        raise ReleaseError("partition table has no app partition")
    first_app = apps[0]
    if first_app.subtype != SUBTYPE_OTA_0:
        raise ReleaseError(
            "first app partition %r is not ota_0 (subtype 0x%02x): boot_app0 would not start it"
            % (first_app.label, first_app.subtype))
    if app.offset != first_app.offset:
        raise ReleaseError(
            "application is at 0x%x, the first app partition %r starts at 0x%x"
            % (app.offset, first_app.label, first_app.offset))
    if len(app.data) > first_app.size:
        raise ReleaseError(
            "application is %d bytes, partition %r holds only %d"
            % (len(app.data), first_app.label, first_app.size))

    otadata = [t for t in table if t.ptype == TYPE_DATA and t.subtype == SUBTYPE_OTADATA]
    if not otadata:
        raise ReleaseError("partition table has no otadata partition")
    if otad.offset != otadata[0].offset:
        raise ReleaseError(
            "boot_app0 is at 0x%x, the otadata partition starts at 0x%x"
            % (otad.offset, otadata[0].offset))
    if len(otad.data) > otadata[0].size:
        raise ReleaseError(
            "boot_app0 is %d bytes, otadata holds only %d"
            % (len(otad.data), otadata[0].size))

    if ordered[-1] is not app:
        raise ReleaseError(
            "%s at 0x%x comes after the application: the image must end with the application"
            % (ordered[-1].role, ordered[-1].offset))


def expected_header(chip: ChipInfo, mode: str, freq: str, size: str) -> Tuple[int, int]:
    """Byte 2 and 3 of the bootloader header for these flash settings."""
    return FLASH_MODES[mode], chip.flash_sizes[size] | chip.flash_freqs[freq]


def check_after(merged: bytes, parts: List[Part], header: Tuple[int, int]) -> List[str]:
    """Check the joined image. Returns what changed in the bootloader header."""
    ordered = sorted(parts, key=lambda p: p.offset)
    app = ordered[-1]
    if len(merged) != app.end:
        raise ReleaseError(
            "joined image is %d bytes, it must end where the application ends (%d)"
            % (len(merged), app.end))

    changes: List[str] = []
    pos = 0
    for p in ordered:
        gap = merged[pos:p.offset]
        if gap.count(0xFF) != len(gap):
            first = pos + next(i for i, b in enumerate(gap) if b != 0xFF)
            raise ReleaseError(
                "byte at 0x%x (gap before %s) is 0x%02x, not 0xFF"
                % (first, p.role, merged[first]))
        got = merged[p.offset:p.end]
        # Only byte 2 and 3 of the bootloader may differ: esptool writes the
        # flash settings there (_update_image_flash_params). Nothing else.
        skip = (2, 4) if p.role == "bootloader" else (0, 0)
        for lo, hi in ((0, skip[0]), (skip[1], len(p.data))):
            if got[lo:hi] != p.data[lo:hi]:
                i = lo + next(k for k in range(hi - lo) if got[lo + k] != p.data[lo + k])
                raise ReleaseError(
                    "%s is not at its place: byte 0x%x of the image is 0x%02x, the file has 0x%02x"
                    % (p.role, p.offset + i, got[i], p.data[i]))
        if p.role == "bootloader":
            for i, want in zip((2, 3), header):
                if got[i] != want:
                    raise ReleaseError(
                        "bootloader header byte %d is 0x%02x, the flash settings need 0x%02x"
                        " (esptool keeps the header of a hashed image)"
                        % (i, got[i], want))
                if got[i] != p.data[i]:
                    changes.append("byte %d: 0x%02x -> 0x%02x" % (i, p.data[i], got[i]))
        pos = p.end
    return changes


# ---------------------------------------------------------------- main work


def output_names(version: str) -> Dict[str, str]:
    return {
        "factory_v": "%s-%s-factory.bin" % (NAME, version),
        "update_v": "%s-%s-update.bin" % (NAME, version),
        "factory": "%s-factory.bin" % NAME,
        "update": "%s-update.bin" % NAME,
        "json": "firmware.json",
    }


def firmware_json(version: str, chip: ChipInfo, names: Dict[str, str],
                  factory: bytes, update: bytes) -> str:
    doc = {
        "version": version,
        "chip": chip.title,
        "factory": {"file": names["factory"], "size": len(factory), "sha256": sha256(factory)},
        "update": {"file": names["update"], "size": len(update), "sha256": sha256(update)},
    }
    return json.dumps(doc, separators=(",", ":")) + "\n"


def run_merge(esptool: Sequence[str], chip: str, mode: str, freq: str, size: str,
              parts: List[Part], out_path: str) -> None:
    cmd = list(esptool) + [
        "--chip", chip, "merge_bin", "-o", out_path,
        "--flash_mode", mode, "--flash_freq", freq, "--flash_size", size,
    ]
    for p in sorted(parts, key=lambda p: p.offset):
        cmd += ["0x%x" % p.offset, p.path]
    print("Running: " + " ".join(cmd))
    try:
        proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              universal_newlines=True)
    except OSError as exc:
        raise ReleaseError("cannot run esptool (%s): %s" % (cmd[0], exc))
    sys.stdout.write(proc.stdout)
    if proc.returncode != 0:
        raise ReleaseError("esptool merge_bin failed (exit code %d)" % proc.returncode)
    if not os.path.isfile(out_path):
        raise ReleaseError("esptool merge_bin wrote no file")


OUTPUT_RE = re.compile(r"^(%s(-[0-9.]+)?-(factory|update)\.bin|firmware\.json)$" % NAME)


def remove_outputs(out_dir: str) -> None:
    """Remove release files of any version from the output folder."""
    if not os.path.isdir(out_dir):
        return
    for name in os.listdir(out_dir):
        path = os.path.join(out_dir, name)
        if OUTPUT_RE.match(name) and (os.path.isfile(path) or os.path.islink(path)):
            os.remove(path)


def make_release(*, chip: str, flash_mode: str, flash_freq: str, flash_size: str,
                 bootloader: Tuple[int, str], partition_table: Tuple[int, str],
                 boot_app0: Tuple[int, str], app: Tuple[int, str],
                 esptool: Sequence[str], out_dir: str, version: str) -> Result:
    """Check, join, check again, write the five files. Raises ReleaseError."""
    out_dir = os.path.abspath(out_dir)
    # Old files from an earlier run go first: a failure leaves none behind,
    # and the folder never holds two versions.
    remove_outputs(out_dir)
    if not VERSION_RE.match(version):
        raise ReleaseError("version %r is not of the form 1.2.3" % version)
    names = output_names(version)
    os.makedirs(out_dir, exist_ok=True)

    info = CHIPS.get(chip)
    if info is None:
        raise ReleaseError("chip %r not known (known: %s)" % (chip, ", ".join(sorted(CHIPS))))
    if flash_size in ("detect", "keep"):
        raise ReleaseError(
            "flash size is %r: a joined image needs the real size (e.g. 16MB)" % flash_size)
    if flash_mode not in FLASH_MODES:
        raise ReleaseError("flash mode %r not known (%s)" % (flash_mode, ", ".join(FLASH_MODES)))
    if flash_freq not in info.flash_freqs:
        raise ReleaseError("flash frequency %r not known for %s" % (flash_freq, chip))
    if flash_size not in info.flash_sizes:
        raise ReleaseError("flash size %r not known for %s" % (flash_size, chip))

    parts = [
        read_part("bootloader", bootloader),
        read_part("partition table", partition_table),
        read_part("boot_app0", boot_app0),
        read_part("application", app),
    ]
    table = parse_partition_table(parts[1].data)
    check_before(info, parts, table)

    header = expected_header(info, flash_mode, flash_freq, flash_size)
    tmp = tempfile.mkdtemp(prefix=".factory-", dir=out_dir)
    try:
        merged_path = os.path.join(tmp, "merged.bin")
        run_merge(esptool, chip, flash_mode, flash_freq, flash_size, parts, merged_path)
        with open(merged_path, "rb") as fh:
            merged = fh.read()
        changes = check_after(merged, parts, header)

        update = parts[3].data
        files = {
            names["factory_v"]: merged,
            names["update_v"]: update,
            names["factory"]: merged,
            names["update"]: update,
            names["json"]: firmware_json(version, info, names, merged, update).encode("utf-8"),
        }
        for name, data in files.items():
            with open(os.path.join(tmp, name), "wb") as fh:
                fh.write(data)
        written: Dict[str, str] = {}
        try:
            for name in files:
                dest = os.path.join(out_dir, name)
                os.replace(os.path.join(tmp, name), dest)
                written[name] = dest
        except OSError:
            remove_outputs(out_dir)
            raise
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    rows = [(p.role, p.offset, len(p.data), sha256(p.data)) for p in parts]
    rows.append(("factory image", 0, len(merged), sha256(merged)))
    return Result(written, rows, changes)


def print_report(result: Result, chip: str, mode: str, freq: str, size: str) -> None:
    print("")
    print("%-16s %-9s %9s  %s" % ("part", "offset", "size", "sha256"))
    for role, offset, length, digest in result.table:
        print("%-16s 0x%-7x %9d  %s" % (role, offset, length, digest))
    print("")
    print("Flash settings: chip %s, mode %s, frequency %s, size %s" % (chip, mode, freq, size))
    if result.header_changes:
        print("esptool changed the bootloader header: " + ", ".join(result.header_changes))
    else:
        print("esptool changed no byte of the bootloader header (it already had these settings)")
    print("")
    print("Written:")
    for name, path in result.files.items():
        print("  %s (%d bytes)" % (path, os.path.getsize(path)))


def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        description="Join the firmware parts into a factory image and write the release files.")
    ap.add_argument("--chip", required=True, help="e.g. esp32s3")
    ap.add_argument("--flash-mode", required=True, help="e.g. dio")
    ap.add_argument("--flash-freq", required=True, help="e.g. 80m")
    ap.add_argument("--flash-size", required=True, help="e.g. 16MB")
    ap.add_argument("--bootloader", required=True, metavar="OFFSET:PATH")
    ap.add_argument("--partition-table", required=True, metavar="OFFSET:PATH",
                    help="partitions.bin and its offset")
    ap.add_argument("--boot-app0", required=True, metavar="OFFSET:PATH")
    ap.add_argument("--app", required=True, metavar="OFFSET:PATH", help="firmware.bin")
    ap.add_argument("--esptool", required=True, help="path of esptool.py")
    ap.add_argument("--python", default=sys.executable,
                    help="Python that runs esptool.py (default: this one)")
    ap.add_argument("--out", required=True, help="output folder, e.g. dist")
    group = ap.add_mutually_exclusive_group(required=True)
    group.add_argument("--version", help="firmware version, e.g. 2.0.0")
    group.add_argument("--version-header", help="read FIRMWARE_VERSION from this file")
    return ap


def main(argv: Optional[Sequence[str]] = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        remove_outputs(os.path.abspath(args.out))
        version = args.version if args.version is not None else read_version_header(args.version_header)
        result = make_release(
            chip=args.chip, flash_mode=args.flash_mode, flash_freq=args.flash_freq,
            flash_size=args.flash_size,
            bootloader=parse_pair(args.bootloader),
            partition_table=parse_pair(args.partition_table),
            boot_app0=parse_pair(args.boot_app0),
            app=parse_pair(args.app),
            esptool=[args.python, args.esptool], out_dir=args.out, version=version)
    except ReleaseError as exc:
        print("make_factory: ERROR: %s" % exc, file=sys.stderr)
        print("make_factory: no release files written", file=sys.stderr)
        return 1
    print_report(result, args.chip, args.flash_mode, args.flash_freq, args.flash_size)
    return 0


if __name__ == "__main__":
    sys.exit(main())
