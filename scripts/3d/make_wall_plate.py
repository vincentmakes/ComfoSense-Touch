#!/usr/bin/env python3
"""Make the universal wall plate: the wall plate of the print file, changed
for wall boxes with two screws on a horizontal line.

Usage: python3 scripts/3d/make_wall_plate.py [OUT_DIR]

Reads the wall plate (part "GarminFemale") from
docs/3d models/WallMount/Wall Mount Waveshare LCD 4in.3mf, changes both side
tabs and writes, next to that file (or into OUT_DIR):

  Wall plate universal 60mm.3mf   plain 3MF, one object, no printer profile
  Wall plate universal 60mm.stl   binary STL

The part keeps the place and orientation it has in the print file (cup down).
The print file itself is only read.  The Fusion file is not changed: to make
the same changes there, use the dimensions below.

Boxes: two screws on a horizontal line,
  60.0 mm apart   Germany, Netherlands, France (screws about 3.2 mm)
  60.3 mm apart   UK single gang (M3.5)
The four Swiss slots (81 mm across, on the diagonals) stay as they are.

All dimensions from the axis of the cup (the centre the plate turns on), the
side tabs along x.  The second tab is the first turned by 180 degrees.

1. Slot, one per side tab, through the plate:
     inner radius    SLOT_R_IN   28.00 mm
     outer radius    SLOT_R_OUT  32.15 mm   (width 4.15 mm)
     length          +/- SLOT_HALF_ANGLE (3 degrees) on the middle arc, then
                     a round end: levelling as with the Swiss slots

2. Room for the box's screw dome or lug, behind each side tab (wall side).
   In the print file the tab has a rounded root there, from the cup out to
   about 29.7 mm: right where a 60 mm box has its screw.  Removed:
     everything behind the plate from x = RELIEF_X (24.4 mm) to RELIEF_X_END,
     RELIEF_HALF_W (7.5 mm) to each side of the axis, over the whole depth of
     the cup: the root is gone and the cup has a flat 1 mm deep (2.2 mm of
     its wall left), so the box has 48.8 mm between the two flats
     a round corner of RELIEF_FILLET (0.8 mm) stays between flat and plate

Screw heads: at most 2.5 mm above the plate (the height of the ribs at the
tab ends; the display half turns just above them), up to HEAD_D across.

Checked before anything is written (any failure: exit 1, no file changed):
the print file's plate is as measured (cup radius, plate thickness), the
result is one closed solid with exactly two more holes, its bounding box is
unchanged, every vertex of the original away from the two tab roots is still
there, nothing was added, MARGIN of plate is left all around each slot,
WALL_MIN of cup wall is left at the flats, nothing is left behind the plate
where the box's dome or lug sits, and nothing stands above the plate where a
screw head can be.

Needs Python 3 with numpy and manifold3d (pip install manifold3d; made with
4.0.0).  Not run in CI.  The 3MF reader is the one of
website/tools/convert_models.py.
"""
import math
import os
import struct
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "website", "tools"))
import convert_models as cm  # noqa: E402  (the repository's 3MF reader)

SOURCE = cm.DEFAULT_WALL
PART = "GarminFemale"
NAME = "Wall plate universal 60mm"

# --- the slots (mm, degrees) -------------------------------------------------
SLOT_R_IN = 28.0
SLOT_R_OUT = 32.15
SLOT_HALF_ANGLE = 3.0
SCREW_SPACINGS = (60.0, 60.3)   # DE / NL / FR, UK
SCREW_D_MAX = 3.5               # M3.5 (UK); 3.2 mm for the 60 mm boxes
HEAD_D = 7.5                    # widest screw head allowed for
MARGIN = 2.0                    # plate left around a slot, at least

# --- room for the box's screw dome or lug, behind each side tab --------------
RELIEF_X = 24.4                 # flat on the cup (its wall is at CUP_R)
RELIEF_X_END = 31.0             # the rounded root ends before this
RELIEF_HALF_W = 7.5             # to each side of the axis (the tab is 14 mm wide)
RELIEF_FILLET = 0.8             # round corner left between flat and plate
WALL_MIN = 2.0                  # cup wall left at the flat, at least

# --- what the print file's plate must look like ------------------------------
CUP_R = 25.4                    # outer radius of the cup
CUP_R_IN = 22.2                 # inner radius of the cup at the side tabs
PLATE_T = 1.3                   # thickness of the plate
TOL = 0.1


class Failure(Exception):
    pass


def need(ok, text):
    if not ok:
        raise Failure(text)


def read_plate():
    """Vertices and triangles of the plate, in print file coordinates."""
    need(os.path.isfile(SOURCE), "%s not found" % SOURCE)
    pkg = cm.Package(SOURCE)
    names = pkg.names()
    root = "3D/3dmodel.model"
    found = []
    for item in pkg.doc(root).find("m:build", cm.NS):
        if names.get(item.get("objectid")) != PART:
            continue
        verts, tris = [], []
        pkg.collect(root, item.get("objectid"), cm.parse_transform(item.get("transform")), verts, tris)
        found.append((verts, tris))
    need(len(found) == 1, "%d parts named %s in the print file, expected 1" % (len(found), PART))
    return found[0]


def slot_outline(cx, cy, turn):
    """One slot as a counter-clockwise polygon; turn 0 = right tab, 180 = left."""
    rm = (SLOT_R_IN + SLOT_R_OUT) / 2
    half = (SLOT_R_OUT - SLOT_R_IN) / 2
    a = math.radians(SLOT_HALF_ANGLE)
    t0 = math.radians(turn)
    pts = []

    def arc(radius, start, end, steps):
        for i in range(steps):
            t = start + (end - start) * i / steps
            pts.append((radius * math.cos(t), radius * math.sin(t)))

    def cap(at, start, steps):
        mx, my = rm * math.cos(at), rm * math.sin(at)
        for i in range(steps):
            t = at + start + math.pi * i / steps
            pts.append((mx + half * math.cos(t), my + half * math.sin(t)))

    arc(SLOT_R_OUT, -a, a, 24)       # outer edge, upwards
    cap(a, 0.0, 32)                  # round end
    arc(SLOT_R_IN, a, -a, 24)        # inner edge, downwards
    cap(-a, math.pi, 32)             # round end
    c, s = math.cos(t0), math.sin(t0)
    return [(cx + x * c - y * s, cy + x * s + y * c) for x, y in pts]


def relief_cutter(mf, cx, cy, z_from, z_plate):
    """What is removed behind the two side tabs (see 2. at the top)."""
    f = RELIEF_FILLET
    prof = [(RELIEF_X, z_from), (RELIEF_X_END, z_from), (RELIEF_X_END, z_plate)]
    for i in range(17):                      # the round corner, from the plate down to the flat
        t = math.pi / 2 + (math.pi / 2) * i / 16
        prof.append((RELIEF_X + f + f * math.cos(t), z_plate - f + f * math.sin(t)))
    # profile in (x, z), pushed along y: extrude along z, then turn z into -y
    one = (mf.Manifold.extrude(mf.CrossSection([prof]), 2 * RELIEF_HALF_W)
           .rotate([90.0, 0.0, 0.0]).translate([0.0, RELIEF_HALF_W, 0.0]))
    both = one + one.rotate([0.0, 0.0, 180.0])
    return both.translate([cx, cy, 0.0])


def z_crossings(V, T, x, y):
    """Heights at which the vertical line through (x, y) crosses the surface."""
    import numpy as np
    A, B, C = V[T[:, 0]], V[T[:, 1]], V[T[:, 2]]
    d = (B[:, 1] - C[:, 1]) * (A[:, 0] - C[:, 0]) + (C[:, 0] - B[:, 0]) * (A[:, 1] - C[:, 1])
    ok = np.abs(d) > 1e-12
    d = np.where(ok, d, 1.0)
    l1 = ((B[:, 1] - C[:, 1]) * (x - C[:, 0]) + (C[:, 0] - B[:, 0]) * (y - C[:, 1])) / d
    l2 = ((C[:, 1] - A[:, 1]) * (x - C[:, 0]) + (A[:, 0] - C[:, 0]) * (y - C[:, 1])) / d
    l3 = 1 - l1 - l2
    hit = ok & (l1 >= 0) & (l2 >= 0) & (l3 >= 0)
    z = l1 * A[:, 2] + l2 * B[:, 2] + l3 * C[:, 2]
    out = []
    for v in sorted(z[hit]):
        if not out or v - out[-1] > 1e-6:
            out.append(float(v))
    return out


def cup_axis(V):
    """Centre of the cup's outer wall (least squares circle through its vertices)."""
    import numpy as np
    mid = (V.min(0) + V.max(0)) / 2
    r = np.hypot(V[:, 0] - mid[0], V[:, 1] - mid[1])
    ring = V[np.abs(r - CUP_R) < 0.5]
    need(len(ring) >= 40, "cup wall not found (radius %.1f mm around the middle)" % CUP_R)
    M = np.column_stack((2 * ring[:, 0], 2 * ring[:, 1], np.ones(len(ring))))
    sol, *_ = np.linalg.lstsq(M, ring[:, 0] ** 2 + ring[:, 1] ** 2, rcond=None)
    cx, cy = float(sol[0]), float(sol[1])
    radius = math.sqrt(float(sol[2]) + cx * cx + cy * cy)
    need(abs(radius - CUP_R) < TOL, "cup radius %.2f mm, expected %.2f" % (radius, CUP_R))
    need(math.hypot(cx - mid[0], cy - mid[1]) < 0.5, "cup is not in the middle of the plate")
    return cx, cy


def make():
    import numpy as np
    import manifold3d as mf

    verts, tris = read_plate()
    V = np.array(verts, dtype=np.float64)
    T = np.array(tris, dtype=np.uint32)
    original = mf.Manifold(mf.Mesh64(vert_properties=V, tri_verts=T))
    need(original.status() == mf.Error.NoError, "the print file's plate is not a closed solid")
    lo, hi = V.min(0), V.max(0)
    need(hi[0] - lo[0] > hi[1] - lo[1], "the side tabs are expected along x in the print file")

    cx, cy = cup_axis(V)
    r_screw = [s / 2 for s in SCREW_SPACINGS]
    need(min(r_screw) - SCREW_D_MAX / 2 >= SLOT_R_IN and max(r_screw) + SCREW_D_MAX / 2 <= SLOT_R_OUT,
         "the slot is too narrow for the screws")

    # the plate on both tabs, outside the rounded root: one flat layer
    spans = []
    for side in (1, -1):
        for r in (RELIEF_X_END, SLOT_R_OUT + 0.9, SLOT_R_OUT + 3.0):
            z = z_crossings(V, T, cx + side * (r + 0.013), cy + 0.011)
            need(len(z) == 2, "no single plate layer %.1f mm from the centre (found %s)" % (r, z))
            spans.append(z)
    z_lo, z_hi = spans[0]
    for z in spans:
        need(abs(z[0] - z_lo) < 1e-3 and abs(z[1] - z_hi) < 1e-3, "the side tabs are not one flat layer")
    need(abs((z_hi - z_lo) - PLATE_T) < TOL, "plate %.2f mm thick, expected %.2f" % (z_hi - z_lo, PLATE_T))

    slots = mf.CrossSection([slot_outline(cx, cy, 0), slot_outline(cx, cy, 180)])
    need(slots.num_contour() == 2, "slot outline is wrong")

    # MARGIN of plate all around each slot (section through the middle of the plate)
    section = original.slice((z_lo + z_hi) / 2)
    grown = slots.offset(MARGIN, mf.JoinType.Round, 2.0, 64)
    need((grown - section).area() < 1e-6, "less than %.1f mm of plate around a slot" % MARGIN)

    # nothing above the plate where a screw head can be
    head_zone = slots.offset((HEAD_D - 3.0) / 2, mf.JoinType.Round, 2.0, 64)
    above = mf.Manifold.extrude(head_zone, 6.0).translate([0, 0, z_hi + 0.02])
    need((original ^ above).volume() < 1e-6, "something stands above the plate where a screw head goes")

    # the cup wall at the flats: plain ring in the print file, WALL_MIN left
    for side in (1, -1):
        for zz in (z_lo - 0.3, z_lo - 2.0, z_lo - 3.0):   # above the cup floor
            for dy in (0.0, 4.0, -4.0):
                ring = original.slice(zz) ^ mf.CrossSection.square([12.0, 0.02]).translate(
                    [cx + side * 20.0 - (12.0 if side < 0 else 0.0), cy + dy - 0.01])
                x0 = min(abs(v[0] - cx) for poly in ring.to_polygons() for v in poly)
                inner = math.sqrt(CUP_R_IN ** 2 - dy ** 2)
                need(abs(x0 - inner) < TOL, "cup wall starts at %.2f mm, expected %.2f" % (x0, inner))
    need(RELIEF_X - CUP_R_IN >= WALL_MIN, "the flat leaves less than %.1f mm of cup wall" % WALL_MIN)

    through = mf.Manifold.extrude(slots, (hi[2] - lo[2]) + 2.0).translate([0, 0, lo[2] - 1.0])
    relief = relief_cutter(mf, cx, cy, lo[2] - 1.0, z_lo)
    cutter = through + relief
    result = original - cutter
    need(result.status() == mf.Error.NoError, "the cut failed")
    need(len(result.decompose()) == 1, "the result is not one piece")
    need(result.genus() == original.genus() + 2, "expected exactly two new holes")

    removed = (original ^ cutter).volume()
    need(abs(original.volume() - result.volume() - removed) < 1e-6, "more than planned was removed")
    need((result - original).volume() < 1e-9, "material was added")
    need(removed >= slots.area() * (z_hi - z_lo) - 1e-3, "the slots are not through the plate")

    out = result.to_mesh64()
    RV = np.asarray(out.vert_properties, dtype=np.float64)[:, :3]
    RT = np.asarray(out.tri_verts, dtype=np.uint32)
    need(np.allclose(RV.min(0), lo, atol=1e-6) and np.allclose(RV.max(0), hi, atol=1e-6), "bounding box changed")

    # every original vertex away from the two tab roots is still there, unmoved
    ax, ay = np.abs(V[:, 0] - cx), np.abs(V[:, 1] - cy)
    far = (ax < RELIEF_X - 0.5) | (ax > SLOT_R_OUT + 0.5) | (ay > RELIEF_HALF_W + 0.5)
    kept = {tuple(np.round(p, 6)) for p in RV}
    missing = sum(1 for p in V[far] if tuple(np.round(p, 6)) not in kept)
    need(missing == 0, "%d vertices away from the tab roots moved or disappeared" % missing)

    # closed: every edge once in each direction
    edges = {}
    for a, b, c in RT.tolist():
        for e in ((a, b), (b, c), (c, a)):
            edges[e] = edges.get(e, 0) + 1
    need(all(n == 1 for n in edges.values()) and all((b, a) in edges for a, b in edges),
         "the result is not a closed surface")

    # screws go through, the plate holds beside them
    for side in (1, -1):
        for rs in r_screw:
            need(z_crossings(RV, RT, cx + side * rs, cy) == [], "no hole at %.2f mm" % rs)
        beside = z_crossings(RV, RT, cx + side * (SLOT_R_OUT + 1.0), cy + 0.011)
        need(len(beside) == 2 and abs(beside[0] - z_lo) < 1e-3, "no plate beside the slot")

    # behind each tab: nothing left where the box's dome or lug sits, out to the tab's end
    room = mf.Manifold.cube([hi[0] - cx - RELIEF_X - RELIEF_FILLET, 2 * RELIEF_HALF_W - 1.0, z_lo - lo[2] - 0.02])
    room = room.translate([RELIEF_X + RELIEF_FILLET, -(RELIEF_HALF_W - 0.5), lo[2]])
    room = (room + room.rotate([0.0, 0.0, 180.0])).translate([cx, cy, 0.0])
    need((result ^ room).volume() < 1e-6, "something is left behind a side tab")

    info = {
        "axis": (cx, cy), "plate": (z_lo, z_hi), "size": tuple(float(x) for x in hi - lo),
        "removed": removed, "verts": len(RV), "tris": len(RT),
        "to_cup": SLOT_R_IN - CUP_R, "wall": RELIEF_X - CUP_R_IN,
    }
    return RV, RT, info


def num(v):
    s = ("%.6f" % v).rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def bytes_3mf(V, T):
    model = ['<?xml version="1.0" encoding="UTF-8"?>\n',
             '<model unit="millimeter" xml:lang="en-US" '
             'xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">\n',
             ' <metadata name="Title">ComfoSense Touch: %s</metadata>\n' % NAME,
             ' <metadata name="Designer">Vincent Verdet</metadata>\n',
             ' <metadata name="Description">Wall plate of the ComfoSense Touch wall mount with two more slots '
             'for wall boxes with screws 60 mm (DE, NL, FR) or 60.3 mm (UK) apart. '
             'Made by scripts/3d/make_wall_plate.py from the print file. '
             'github.com/vincentmakes/ComfoSense-Touch</metadata>\n',
             ' <metadata name="Application">make_wall_plate.py</metadata>\n',
             ' <resources>\n',
             '  <object id="1" type="model" name="%s">\n' % NAME,
             '   <mesh>\n    <vertices>\n']
    model += ['     <vertex x="%s" y="%s" z="%s"/>\n' % (num(x), num(y), num(z)) for x, y, z in V.tolist()]
    model.append('    </vertices>\n    <triangles>\n')
    model += ['     <triangle v1="%d" v2="%d" v3="%d"/>\n' % (a, b, c) for a, b, c in T.tolist()]
    model.append('    </triangles>\n   </mesh>\n  </object>\n </resources>\n'
                 ' <build>\n  <item objectid="1"/>\n </build>\n</model>\n')
    files = [
        ("[Content_Types].xml",
         '<?xml version="1.0" encoding="UTF-8"?>\n'
         '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">\n'
         ' <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>\n'
         ' <Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/>\n'
         '</Types>\n'),
        ("_rels/.rels",
         '<?xml version="1.0" encoding="UTF-8"?>\n'
         '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'
         ' <Relationship Target="/3D/3dmodel.model" Id="rel-1" '
         'Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/>\n'
         '</Relationships>\n'),
        ("3D/3dmodel.model", "".join(model)),
    ]
    import io
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as z:
        for name, text in files:
            zi = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))   # fixed: same bytes every run
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            z.writestr(zi, text.encode("utf-8"), compresslevel=9)
    return buf.getvalue()


def bytes_stl(V, T):
    import numpy as np
    header = ("ComfoSense Touch %s - Vincent Verdet" % NAME).encode("ascii").ljust(80, b" ")
    A, B, C = V[T[:, 0]], V[T[:, 1]], V[T[:, 2]]
    n = np.cross(B - A, C - A)
    length = np.linalg.norm(n, axis=1)
    n = n / np.where(length > 0, length, 1.0)[:, None]
    out = [header, struct.pack("<I", len(T))]
    for i in range(len(T)):
        out.append(struct.pack("<12fH", *n[i], *A[i], *B[i], *C[i], 0))
    return b"".join(out)


def main(argv):
    args = argv[1:]
    if len(args) > 1 or any(a in ("-h", "--help") for a in args):
        print(__doc__)
        return 2
    out_dir = args[0] if args else os.path.dirname(SOURCE)
    try:
        import numpy  # noqa: F401
        import manifold3d  # noqa: F401
    except ImportError as e:
        print("make_wall_plate: %s (pip install numpy manifold3d)" % e, file=sys.stderr)
        return 1
    try:
        V, T, info = make()
        need(os.path.isdir(out_dir), "%s is not a folder" % out_dir)
        files = [(os.path.join(out_dir, NAME + ".3mf"), bytes_3mf(V, T)),
                 (os.path.join(out_dir, NAME + ".stl"), bytes_stl(V, T))]
    except Failure as e:
        print("make_wall_plate: %s" % e, file=sys.stderr)
        return 1
    for path, data in files:
        with open(path + ".tmp", "wb") as f:
            f.write(data)
    for path, data in files:
        os.replace(path + ".tmp", path)
        print("%s (%d bytes)" % (os.path.relpath(path, ROOT), len(data)))
    print("  size %.2f x %.2f x %.2f mm, %d vertices, %d triangles" % (*info["size"], info["verts"], info["tris"]))
    print("  cup axis at x %.3f, y %.3f; plate layer z %.2f to %.2f" % (*info["axis"], *info["plate"]))
    print("  slots: radius %.2f to %.2f mm, +/- %.1f degrees" % (SLOT_R_IN, SLOT_R_OUT, SLOT_HALF_ANGLE))
    print("  behind the tabs: flat at %.1f mm, %.1f mm of cup wall left; %.1f mm3 removed in all"
          % (RELIEF_X, info["wall"], info["removed"]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
