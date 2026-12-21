#!/usr/bin/env python3
"""Design mock of the setup portal: index.src.html + i18n.json + time zones
of this machine's tzdata -> index.html (one file, nothing loaded from elsewhere)."""
import json, os
HERE = os.path.dirname(os.path.abspath(__file__))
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
zones = []
for name in ZONES:
    path = "/usr/share/zoneinfo/" + name
    if not os.path.exists(path):
        print("no", name); continue
    posix = open(path, "rb").read().rstrip(b"\n").rsplit(b"\n", 1)[-1].decode()
    zones.append([name, posix])
src = open(os.path.join(HERE, "index.src.html"), encoding="utf-8").read()
i18n = json.load(open(os.path.join(HERE, "i18n.json"), encoding="utf-8"))
for k, v in i18n.items():
    assert len(v) == 6, k
out = src.replace("/*I18N*/{}/*END*/", json.dumps(i18n, ensure_ascii=False, separators=(",", ":")))
out = out.replace("/*ZONES*/[]/*END*/", json.dumps(zones, separators=(",", ":")))
open(os.path.join(HERE, "index.html"), "w", encoding="utf-8").write(out)
import gzip
print(len(zones), "zones,", len(i18n), "texts,", len(out.encode()), "bytes,", len(gzip.compress(out.encode(), 9)), "gzip")
print([z for z in zones if z[0] in ("Europe/Zurich","Europe/London","Europe/Dublin","America/New_York","Asia/Kolkata","Australia/Sydney")])
