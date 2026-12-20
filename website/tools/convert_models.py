#!/usr/bin/env python3
"""Convert the 3MF print files into compact JSON meshes for the 3D viewer.

Usage: python3 tools/convert_models.py [WALL.3mf BRIDGE.3mf [OUT_DIR]]

With no arguments it reads the print files of the repository
(docs/3d models/, next to the website folder) and writes assets/models/;
paths are taken from the script's own location, so it runs from any folder.

A 3MF file is a zip with 3D/3dmodel.model (build items and components) and,
from slicers such as Bambu Studio, the meshes in 3D/Objects/*.model.  Every
build item is resolved (item transform x component transforms) and written
as one part, in millimetres, centred on its own bounding box: the parts lie
on the print plate, so the assembly is done by the viewer (js/devices.js).
Parts with identical geometry (the four spacers) are written once with a
count.  Part names come from Metadata/model_settings.config when present.
Dependency-free: Python 3 standard library only.
"""
import json
import os
import re
import sys
import zipfile
import xml.etree.ElementTree as ET

NS = {
    "m": "http://schemas.microsoft.com/3dmanufacturing/core/2015/02",
    "p": "http://schemas.microsoft.com/3dmanufacturing/production/2015/06",
}
P_PATH = "{%s}path" % NS["p"]
IDENTITY = [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0]


def parse_transform(text):
    if not text:
        return list(IDENTITY)
    v = [float(x) for x in text.split()]
    if len(v) != 12:
        raise ValueError("bad transform: %r" % text)
    return v


def compose(a, b):
    """Apply a first, then b (3MF row-vector 4x3 matrices)."""
    A = [a[0:3] + [0], a[3:6] + [0], a[6:9] + [0], a[9:12] + [1]]
    B = [b[0:3] + [0], b[3:6] + [0], b[6:9] + [0], b[9:12] + [1]]
    C = [[sum(A[i][k] * B[k][j] for k in range(4)) for j in range(4)] for i in range(4)]
    return C[0][:3] + C[1][:3] + C[2][:3] + C[3][:3]


def apply(m, x, y, z):
    return (m[0] * x + m[3] * y + m[6] * z + m[9],
            m[1] * x + m[4] * y + m[7] * z + m[10],
            m[2] * x + m[5] * y + m[8] * z + m[11])


def det(m):
    return (m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6])
            + m[2] * (m[3] * m[7] - m[4] * m[6]))


class Package:
    def __init__(self, path):
        self.zip = zipfile.ZipFile(path)
        self.docs = {}

    def doc(self, name):
        name = name.lstrip("/")
        if name not in self.docs:
            self.docs[name] = ET.fromstring(self.zip.read(name))
        return self.docs[name]

    def objects(self, name):
        return {o.get("id"): o for o in self.doc(name).iter("{%s}object" % NS["m"])}

    def names(self):
        """object id -> name from Bambu/Prusa model settings, if any."""
        out = {}
        for cfg in ("Metadata/model_settings.config", "Metadata/Slic3r_PE_model.config"):
            try:
                root = ET.fromstring(self.zip.read(cfg))
            except KeyError:
                continue
            for obj in root.iter("object"):
                for md in obj.findall("metadata"):
                    if md.get("key") == "name":
                        out[obj.get("id")] = md.get("value")
                        break
        return out

    def collect(self, model, objid, m, verts, tris):
        obj = self.objects(model)[objid]
        mesh = obj.find("m:mesh", NS)
        if mesh is not None:
            base = len(verts)
            for v in mesh.find("m:vertices", NS):
                verts.append(apply(m, float(v.get("x")), float(v.get("y")), float(v.get("z"))))
            flip = det(m) < 0
            for t in mesh.find("m:triangles", NS):
                a, b, c = int(t.get("v1")), int(t.get("v2")), int(t.get("v3"))
                tris.append((base + a, base + c, base + b) if flip else (base + a, base + b, base + c))
        comps = obj.find("m:components", NS)
        if comps is not None:
            for c in comps:
                sub = c.get(P_PATH) or model
                self.collect(sub, c.get("objectid"), compose(parse_transform(c.get("transform")), m),
                             verts, tris)


def num(v):
    s = "%.2f" % v
    s = s.rstrip("0").rstrip(".")
    return 0 if s in ("-0", "") else float(s) if "." in s else int(s)


def convert(path, out_path):
    pkg = Package(path)
    root_model = "3D/3dmodel.model"
    names = pkg.names()
    build = pkg.doc(root_model).find("m:build", NS)
    parts = []
    for item in build:
        verts, tris = [], []
        pkg.collect(root_model, item.get("objectid"), parse_transform(item.get("transform")), verts, tris)
        if not tris:
            continue
        lo = [min(v[i] for v in verts) for i in range(3)]
        hi = [max(v[i] for v in verts) for i in range(3)]
        ctr = [(lo[i] + hi[i]) / 2 for i in range(3)]
        # weld vertices that round to the same point
        index, pos, remap = {}, [], []
        for v in verts:
            key = tuple(num(v[i] - ctr[i]) for i in range(3))
            if key not in index:
                index[key] = len(pos)
                pos.append(key)
            remap.append(index[key])
        idx = []
        for a, b, c in tris:
            a, b, c = remap[a], remap[b], remap[c]
            if a != b and b != c and a != c:
                idx.extend((a, b, c))
        part = {
            "name": names.get(item.get("objectid"), "object_" + item.get("objectid")),
            "size": [num(hi[i] - lo[i]) for i in range(3)],
            "plate": [num(c) for c in ctr],
            "positions": [c for p in pos for c in p],
            "indices": idx,
        }
        same = next((q for q in parts if q["positions"] == part["positions"]
                     and q["indices"] == part["indices"]), None)
        if same:
            same["count"] = same.get("count", 1) + 1
            same.setdefault("plates", [same["plate"]]).append(part["plate"])
            continue
        parts.append(part)
    data = {"source": os.path.basename(path), "unit": "mm",
            "note": "Each part centred on its bounding box; assembled in js/devices.js.",
            "parts": parts}
    with open(out_path, "w") as f:
        json.dump(data, f, separators=(",", ":"))
    print("%s -> %s (%d bytes)" % (os.path.basename(path), out_path, os.path.getsize(out_path)))
    for p in parts:
        print("  %-14s x%d  size %6.1f x %6.1f x %6.1f mm  %5d verts %5d tris" % (
            p["name"], p.get("count", 1), p["size"][0], p["size"][1], p["size"][2],
            len(p["positions"]) // 3, len(p["indices"]) // 3))


HERE = os.path.dirname(os.path.abspath(__file__))
SITE = os.path.normpath(os.path.join(HERE, ".."))
MODELS = os.path.join(SITE, "..", "docs", "3d models")
DEFAULT_WALL = os.path.normpath(os.path.join(MODELS, "WallMount", "Wall Mount Waveshare LCD 4in.3mf"))
DEFAULT_BRIDGE = os.path.normpath(os.path.join(MODELS, "box_bridge_RS485_CAN v7.3mf"))


def main(argv):
    args = argv[1:]
    if len(args) not in (0, 2, 3) or any(a in ("-h", "--help") for a in args):
        print(__doc__)
        return 2
    wall, bridge = (args[0], args[1]) if args else (DEFAULT_WALL, DEFAULT_BRIDGE)
    out_dir = args[2] if len(args) == 3 else os.path.join(SITE, "assets", "models")
    for f in (wall, bridge):
        if not os.path.isfile(f):
            print("convert_models: %s not found" % f, file=sys.stderr)
            return 1
    os.makedirs(out_dir, exist_ok=True)
    convert(wall, os.path.join(out_dir, "wall.json"))
    convert(bridge, os.path.join(out_dir, "bridge.json"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
