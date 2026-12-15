#!/usr/bin/env python3
"""make_map.py - builds src/mapdata.cpp, the real world map of GENSEK, from Natural Earth borders.

    npm pack world-atlas@2 && tar xzf world-atlas-*.tgz      (Natural Earth 1:50m, as TopoJSON; public domain)
    pip install shapely mapbox_earcut numpy
    python3 tools/make_map.py package/countries-50m.json

The world is cut into "pieces": a modern country, a few merged (Yugoslavia, French West Africa), or one cut in two
along a historical line (the inner German border, the 17th parallel in Vietnam). A game country owns a list of
pieces and can gain or lose them. Borders are simplified arc by arc, so neighbouring pieces share their edges exactly.
The projection is Robinson, centred on 10 degrees east so that the Soviet Union is whole from Brest to the Bering Strait.
"""
import json, math, sys, os
import numpy as np
import mapbox_earcut as earcut
from shapely.geometry import Polygon, MultiPolygon, LineString, box
from shapely.ops import unary_union, polylabel
from shapely.validation import make_valid

SRC = sys.argv[1] if len(sys.argv) > 1 else "package/countries-50m.json"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "mapdata.cpp")
TOL = 0.09          # simplification, degrees
LON0 = 10.0
LAT_MIN, LAT_MAX = -56.0, 84.0

PIECES = {
    # the Union
    "RUS": ["Russia"], "UKR": ["Ukraine"], "BLR": ["Belarus"], "GEO": ["Georgia"], "ARM": ["Armenia"], "AZE": ["Azerbaijan"],
    "KAZ": ["Kazakhstan"], "UZB": ["Uzbekistan"], "TKM": ["Turkmenistan"], "KGZ": ["Kyrgyzstan"], "TJK": ["Tajikistan"], "MDA": ["Moldova"],
    # Europe
    "EST": ["Estonia"], "LAT": ["Latvia"], "LIT": ["Lithuania"], "FIN": ["Finland", "Åland"], "POL": ["Poland"], "ROM": ["Romania"],
    "GER": ["Germany"], "UK": ["United Kingdom", "Isle of Man", "Guernsey", "Jersey"], "IRL": ["Ireland"],
    "FRA": ["France", "Monaco", "Andorra"], "ESP": ["Spain"], "POR": ["Portugal"], "ITA": ["Italy", "San Marino", "Vatican", "Malta"],
    "NOR": ["Norway"], "SWE": ["Sweden"], "DEN": ["Denmark", "Faeroe Is."], "GRL": ["Greenland"], "ISL": ["Iceland"],
    "BEL": ["Belgium", "Luxembourg"], "NLD": ["Netherlands"], "CHE": ["Switzerland", "Liechtenstein"], "AUT": ["Austria"],
    "CZE": ["Czechia", "Slovakia"], "HUN": ["Hungary"], "YUG": ["Serbia", "Croatia", "Slovenia", "Bosnia and Herz.", "Montenegro", "Macedonia", "Kosovo"],
    "BUL": ["Bulgaria"], "ALB": ["Albania"], "GRC": ["Greece"], "CYP": ["Cyprus", "N. Cyprus"],
    # Asia
    "MNG": ["Mongolia"], "TUR": ["Turkey"], "IRN": ["Iran"], "AFG": ["Afghanistan"], "CHN": ["China", "Hong Kong", "Macao", "Siachen Glacier"],
    "TWN": ["Taiwan"], "JPN": ["Japan"], "KOR": ["South Korea"], "PRK": ["North Korea"], "IND": ["India"], "PAK": ["Pakistan"],
    "BGD": ["Bangladesh"], "MMR": ["Myanmar"], "LKA": ["Sri Lanka"], "VNM": ["Vietnam"], "LAO": ["Laos"], "KHM": ["Cambodia"],
    "THA": ["Thailand"], "MYS": ["Malaysia", "Singapore", "Brunei"], "IDN": ["Indonesia", "Timor-Leste"], "PHL": ["Philippines"],
    "PNG": ["Papua New Guinea"], "NPL": ["Nepal", "Bhutan"],
    # the Middle East and Africa
    "EGY": ["Egypt"], "SYR": ["Syria", "Lebanon"], "IRQ": ["Iraq"], "PAL": ["Israel", "Palestine", "Jordan"],
    "ARB": ["Saudi Arabia", "Yemen", "Oman", "United Arab Emirates", "Qatar", "Kuwait", "Bahrain"],
    "ETH": ["Ethiopia"], "SOM": ["Eritrea", "Somalia", "Somaliland", "Djibouti"], "MAR": ["Morocco"], "WSH": ["W. Sahara"],
    "ALG": ["Algeria"], "TUN": ["Tunisia"], "LBY": ["Libya"], "SDN": ["Sudan", "S. Sudan"], "NGA": ["Nigeria"],
    "GHA": ["Ghana", "Sierra Leone", "Gambia"], "LBR": ["Liberia"],
    "FWA": ["Senegal", "Mali", "Mauritania", "Guinea", "Côte d'Ivoire", "Burkina Faso", "Niger", "Benin", "Togo", "Guinea-Bissau"],
    "FEA": ["Chad", "Central African Rep.", "Congo", "Gabon", "Cameroon", "Eq. Guinea"],
    "COD": ["Dem. Rep. Congo", "Rwanda", "Burundi"], "KEN": ["Kenya", "Uganda", "Tanzania"],
    "ZAF": ["South Africa", "Namibia", "Lesotho", "eSwatini", "Botswana"], "RHO": ["Zimbabwe", "Zambia", "Malawi"],
    "ANG": ["Angola"], "MOZ": ["Mozambique"], "MDG": ["Madagascar"],
    # the Americas and Oceania
    "USA": ["United States of America", "Puerto Rico"], "CAN": ["Canada"], "MEX": ["Mexico"], "CUB": ["Cuba"], "NIC": ["Nicaragua"],
    "GTM": ["Guatemala"], "CAM": ["Honduras", "El Salvador", "Costa Rica", "Panama", "Belize"],
    "HIS": ["Haiti", "Dominican Rep.", "Jamaica"], "BRA": ["Brazil"], "CHL": ["Chile"], "ARG": ["Argentina"], "COL": ["Colombia"],
    "VEN": ["Venezuela"], "PER": ["Peru"], "BOL": ["Bolivia"], "ECU": ["Ecuador"], "PRY": ["Paraguay"], "URY": ["Uruguay"],
    "GUY": ["Guyana", "Suriname"], "AUS": ["Australia"], "NZL": ["New Zealand"],
}
# cuts: piece -> (new piece, the part that goes to it, given as a lon/lat polygon)
INNER_GERMAN = [(10.9, 56), (10.9, 54.0), (10.75, 53.55), (11.15, 53.35), (11.55, 53.05), (10.95, 52.85), (10.8, 52.4), (11.05, 52.15),
                (10.55, 51.75), (10.2, 51.45), (9.95, 51.35), (10.2, 51.0), (10.05, 50.6), (10.45, 50.4), (11.2, 50.35), (11.95, 50.3),
                (12.15, 50.25), (12.3, 49.0), (25, 49.0), (25, 56)]
CUTS = {
    "GER": ("GDR", Polygon(INNER_GERMAN)),
    "VNM": ("NVN", box(100, 17.0, 115, 25)),
}
# a few links across narrow seas, besides the land borders found by distance
SEA_LINKS = [("UK", "FRA"), ("UK", "BEL"), ("UK", "NLD"), ("JPN", "KOR"), ("CUB", "USA"), ("TWN", "CHN"), ("ITA", "ALB"), ("MDG", "MOZ"),
             ("LKA", "IND"), ("CYP", "TUR"), ("DEN", "NOR"), ("ISL", "GRL"), ("JPN", "RUS"), ("IDN", "MYS"), ("PHL", "MYS"), ("ARB", "EGY"),
             ("TUN", "ITA"), ("SWE", "EST"), ("FIN", "EST"), ("ESP", "MAR")]

# ---------------------------------------------------------------------------- read the TopoJSON
topo = json.load(open(SRC, encoding="utf-8"))
sx, sy = topo["transform"]["scale"]; tx, ty = topo["transform"]["translate"]
arcs = []
for a in topo["arcs"]:
    x = y = 0; pts = []
    for dx, dy in a:
        x += dx; y += dy; pts.append((x * sx + tx, y * sy + ty))
    if len(pts) >= 3:
        s = LineString(pts).simplify(TOL, preserve_topology=False)
        pts = list(s.coords) if len(s.coords) >= 2 else [pts[0], pts[-1]]
    arcs.append(pts)

def ring(idx):
    out = []
    for i in idx:
        pts = arcs[i] if i >= 0 else arcs[~i][::-1]
        out.extend(pts if not out else pts[1:])
    return out

def shift(r):
    """Move the far east of Russia (west of 169 W) to the right-hand edge, beyond 180 E."""
    lo = [p for p in r if p[0] < -169]
    if not lo: return r
    if len(lo) == len(r) or any(p[0] > 150 for p in r): return [(p[0] + 360 if p[0] < -169 else p[0], p[1]) for p in r]
    return r

geoms = {}
for g in topo["objects"]["countries"]["geometries"]:
    name = g["properties"]["name"]
    polys = []
    if g["type"] == "Polygon": parts = [g["arcs"]]
    elif g["type"] == "MultiPolygon": parts = g["arcs"]
    else: continue
    for p in parts:
        rings = [shift(ring(r)) for r in p]
        rings = [r for r in rings if len(r) >= 4]
        if not rings: continue
        poly = make_valid(Polygon(rings[0], rings[1:]))
        if not poly.is_empty: polys.append(poly)
    if polys:
        u = unary_union(polys)
        geoms[name] = geoms[name].union(u) if name in geoms else u

clipbox = box(-200, LAT_MIN, 200, LAT_MAX)
pieces = {}
for pid, names in PIECES.items():
    gs = [geoms[n] for n in names if n in geoms]
    missing = [n for n in names if n not in geoms]
    if missing: print("missing", pid, missing)
    pieces[pid] = unary_union(gs).intersection(clipbox)
for pid, (nid, cut) in CUTS.items():
    g = pieces[pid]
    pieces[nid] = g.intersection(cut)
    pieces[pid] = g.difference(cut)
# what no game country holds is still drawn, as land outside the game
used = {n for ns in PIECES.values() for n in ns}
fill = [g for n, g in geoms.items() if n not in used and n != "Antarctica"]
filler = unary_union(fill).intersection(clipbox)

# ---------------------------------------------------------------------------- Robinson
RX = [1.0000, 0.9986, 0.9954, 0.9900, 0.9822, 0.9730, 0.9600, 0.9427, 0.9216, 0.8962, 0.8679, 0.8350, 0.7986, 0.7597, 0.7186, 0.6732, 0.6213, 0.5722, 0.5322]
RY = [0.0000, 0.0620, 0.1240, 0.1860, 0.2480, 0.3100, 0.3720, 0.4340, 0.4958, 0.5571, 0.6176, 0.6769, 0.7346, 0.7903, 0.8435, 0.8936, 0.9394, 0.9761, 1.0000]
def rob(lon, lat):
    a = min(abs(lat), 90) / 5.0; i = min(int(a), 17); f = a - i
    X = RX[i] + (RX[i + 1] - RX[i]) * f; Y = RY[i] + (RY[i + 1] - RY[i]) * f
    return 0.8487 * X * math.radians(lon - LON0), -1.3523 * Y * math.copysign(1, lat)   # y grows downwards
x0, _ = rob(LON0 - 180, 0); x1, _ = rob(LON0 + 181.5, 0)
_, y0 = rob(0, LAT_MAX); _, y1 = rob(0, LAT_MIN)
W = 1.0; H = (y1 - y0) / (x1 - x0)
def P(lon, lat):
    x, y = rob(lon, lat); return ((x - x0) / (x1 - x0), (y - y0) / (x1 - x0))
def project(g):
    import shapely
    return shapely.transform(g, lambda c: np.array([P(a, b) for a, b in c]))

def polys_of(g):
    if g.is_empty: return []
    if isinstance(g, Polygon): return [g]
    if isinstance(g, MultiPolygon): return list(g.geoms)
    return [x for x in getattr(g, "geoms", []) if isinstance(x, (Polygon, MultiPolygon)) for x in polys_of(x)]

# ---------------------------------------------------------------------------- triangulate and write
VX, IDX, RINGS, OUTP = [], [], [], []
def emit(pid, name, g_ll, playable):
    g = project(g_ll)
    ps = [p for p in polys_of(g) if p.area > 2e-7]
    if not ps: print("empty", pid); return
    v0, i0, r0 = len(VX) // 2, len(IDX), len(RINGS) // 2
    local = 0
    for p in ps:
        rs = [list(p.exterior.coords)[:-1]] + [list(r.coords)[:-1] for r in p.interiors]
        rs = [r for r in rs if len(r) >= 3]
        flat, ends = [], []
        for r in rs:
            RINGS.extend([v0 + local + len(flat), len(r)])
            flat.extend(r); ends.append(len(flat))
        tris = earcut.triangulate_float64(np.array(flat, dtype=np.float64), np.array(ends, dtype=np.uint32))
        for (x, y) in flat: VX.extend([x, y])
        IDX.extend(v0 + local + int(t) for t in tris)
        local += len(flat)
    big = max(ps, key=lambda p: p.area)
    lab = polylabel(big, tolerance=0.0005)
    if pid == "RUS": lab = project(Polygon([(85, 62), (86, 62), (86, 63)])).centroid
    OUTP.append((pid, name, lab.x, lab.y, sum(p.area for p in ps), big.area, v0, len(VX) // 2 - v0, i0, len(IDX) - i0, r0, len(RINGS) // 2 - r0, playable))

for pid, g in pieces.items(): emit(pid, ", ".join(PIECES.get(pid, [pid])), g, 1)
for i, p in enumerate(polys_of(filler)):
    if p.area > 1.0: emit("_%d" % i, "", p, 0)

# neighbours: within a third of a degree, plus the sea links
ids = list(pieces)
adj = set()
buf = {k: pieces[k].buffer(0.33) for k in ids}
for i, a in enumerate(ids):
    for b in ids[i + 1:]:
        if buf[a].intersects(pieces[b]): adj.add(tuple(sorted((a, b))))
for a, b in SEA_LINKS: adj.add(tuple(sorted((a, b))))
adj.discard(("RUS", "USA"))

q = lambda v, m: max(0, min(65535, int(round(v / m * 65535))))
with open(OUT, "w", encoding="utf-8") as f:
    f.write("// mapdata.cpp - generated by tools/make_map.py from Natural Earth (public domain). Do not edit by hand.\n")
    f.write('#include "mapdata.h"\n\nnamespace gs { namespace geo {\n\n')
    f.write("const float MAP_W = %.6ff, MAP_H = %.6ff;\n" % (W, H))
    f.write("const int NPIECES = %d;\n" % len(OUTP))
    f.write("const Piece PIECES[] = {\n")
    for (pid, name, lx, ly, area, bigA, v0, nv, i0, ni, r0, nr, pl) in OUTP:
        f.write('    {"%s", "%s", %.5ff, %.5ff, %.7ff, %.7ff, %d, %d, %d, %d, %d, %d, %d},\n' % (pid, name.replace('"', ''), lx, ly, area, bigA, v0, nv, i0, ni, r0, nr, pl))
    f.write("};\n")
    def arr(name, typ, data, per=24):
        f.write("const %s %s[] = {\n" % (typ, name))
        for i in range(0, len(data), per): f.write("    " + ",".join(str(x) for x in data[i:i + per]) + ",\n")
        f.write("};\n")
    arr("VX", "unsigned short", [q(v, W if i % 2 == 0 else H) for i, v in enumerate(VX)])
    arr("IDX", "unsigned int", IDX)
    arr("RINGS", "int", RINGS)
    f.write("const char* const ADJ[] = {\n")
    for a, b in sorted(adj): f.write('    "%s", "%s",\n' % (a, b))
    f.write("    nullptr\n};\n\n}}  // namespace gs::geo\n")
print("pieces %d, vertices %d, triangles %d, links %d -> %s" % (len(OUTP), len(VX) // 2, len(IDX) // 3, len(adj), OUT))
