#!/usr/bin/env python3
"""Writes portal/web/zones.json: the time zones of the setup page, each with
its POSIX text, read from this machine's tzdata (/usr/share/zoneinfo).

Run once when the list changes and commit the result: the page build reads
the committed file, so it does not depend on the build machine's tzdata.
Standard library only."""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "portal", "web", "zones.json")
ZONEINFO = "/usr/share/zoneinfo"

# Same selection as the approved design (design/network-setup/portal/build.py)
ZONES = """Europe/Amsterdam Europe/Athens Europe/Belgrade Europe/Berlin Europe/Bratislava Europe/Brussels Europe/Bucharest
Europe/Budapest Europe/Copenhagen Europe/Dublin Europe/Helsinki Europe/Istanbul Europe/Kyiv Europe/Lisbon Europe/Ljubljana
Europe/London Europe/Luxembourg Europe/Madrid Europe/Moscow Europe/Oslo Europe/Paris Europe/Prague Europe/Riga Europe/Rome
Europe/Sofia Europe/Stockholm Europe/Tallinn Europe/Vienna Europe/Vilnius Europe/Warsaw Europe/Zagreb Europe/Zurich
Atlantic/Canary Atlantic/Reykjavik
America/St_Johns America/Halifax America/Toronto America/New_York America/Chicago America/Denver America/Phoenix
America/Los_Angeles America/Vancouver America/Anchorage Pacific/Honolulu America/Mexico_City America/Bogota America/Sao_Paulo
America/Argentina/Buenos_Aires America/Santiago
Africa/Casablanca Africa/Cairo Africa/Johannesburg Africa/Lagos Africa/Nairobi
Asia/Jerusalem Asia/Dubai Asia/Tehran Asia/Karachi Asia/Kolkata Asia/Dhaka Asia/Bangkok Asia/Singapore Asia/Hong_Kong
Asia/Shanghai Asia/Seoul Asia/Tokyo
Australia/Perth Australia/Adelaide Australia/Brisbane Australia/Sydney Pacific/Auckland UTC""".split()


def posix_text(name):
    # A TZif file (version 2 or later) ends with the POSIX text on its own line
    with open(os.path.join(ZONEINFO, name), "rb") as f:
        data = f.read()
    if not data.startswith(b"TZif") or data[4:5] < b"2":
        raise SystemExit(name + ": not a TZif file of version 2 or later")
    text = data.rstrip(b"\n").rsplit(b"\n", 1)[-1].decode("ascii")
    if not text or len(text) > 47 or any(c <= " " or c > "~" for c in text):
        raise SystemExit(name + ": unusable POSIX text " + repr(text))
    return text


def main():
    zones = []
    missing = []
    for name in ZONES:
        if not os.path.exists(os.path.join(ZONEINFO, name)):
            missing.append(name)
            continue
        zones.append([name, posix_text(name)])
    if missing:
        print("not in this machine's tzdata:", " ".join(missing), file=sys.stderr)
        return 1
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("[\n" + ",\n".join(json.dumps(z) for z in zones) + "\n]\n")
    print(len(zones), "zones written to", os.path.relpath(OUT, ROOT))
    return 0


if __name__ == "__main__":
    sys.exit(main())
