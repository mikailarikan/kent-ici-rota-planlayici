#!/usr/bin/env python3
# ============================================================================
# RotaİST — tools/import_places.py
# OpenStreetMap PBF -> çevrimdışı yer/adres arama paketi (data/places/).
#
# Kaynak: BBBike Istanbul OSM extract (.osm.pbf), ODbL.
#   https://download.bbbike.org/osm/bbbike/Istanbul/Istanbul.osm.pbf
# Bu betik Nominatim veya başka bir genel API kullanmaz; veriyi yerel PBF
# dosyasından okur. Ağ erişimi yalnız dosya indirilirken gerekir.
#
# Üretilen dosyalar:
#   data/places/places.tsv          kind, kategori, ad, lat, lon, ilçe, mahalle, cadde, kapı
#   data/places/stop_districts.tsv  durak kimliği, ilçe, mahalle (OSM idari sınırları)
#   data/places/districts.json      ilçe/mahalle sınır poligonları (denetim için)
#   data/places/manifest.json       kaynak URL, lisans, tarih, SHA-256, sayımlar
#
# Kullanım:
#   py -3 tools/import_places.py --pbf /tmp/Istanbul.osm.pbf
# ============================================================================
import argparse
import array
import bisect
import datetime
import hashlib
import json
import math
import os
import struct
import sys
import zlib

# ------------------------------------------------------------------ PBF okuyucu
def _varint(buf, i):
    shift = 0
    val = 0
    while True:
        b = buf[i]
        i += 1
        val |= (b & 0x7F) << shift
        if not (b & 0x80):
            return val, i
        shift += 7


def _signed(v):
    return (v >> 1) ^ -(v & 1)


def _fields(buf):
    """Protobuf alanlarını (alan_no, wire_type, değer) olarak döndürür."""
    i = 0
    n = len(buf)
    while i < n:
        key, i = _varint(buf, i)
        field, wt = key >> 3, key & 7
        if wt == 0:
            v, i = _varint(buf, i)
            yield field, wt, v
        elif wt == 2:
            ln, i = _varint(buf, i)
            yield field, wt, buf[i:i + ln]
            i += ln
        elif wt == 5:
            yield field, wt, buf[i:i + 4]
            i += 4
        elif wt == 1:
            yield field, wt, buf[i:i + 8]
            i += 8
        else:
            raise ValueError("bilinmeyen wire type %d" % wt)


def _packed_varints(buf):
    i = 0
    out = []
    while i < len(buf):
        v, i = _varint(buf, i)
        out.append(v)
    return out


def iter_blocks(path):
    with open(path, "rb") as f:
        while True:
            head = f.read(4)
            if len(head) < 4:
                return
            hlen = struct.unpack(">I", head)[0]
            hdr = f.read(hlen)
            btype, dsize = "", 0
            for field, wt, val in _fields(hdr):
                if field == 1:
                    btype = val.decode("utf-8")
                elif field == 3:
                    dsize = val
            blob = f.read(dsize)
            raw = None
            for field, wt, val in _fields(blob):
                if field == 1:
                    raw = val
                elif field == 3:
                    raw = zlib.decompress(val)
            if raw is not None:
                yield btype, raw


def iter_primitive_blocks(path):
    for btype, raw in iter_blocks(path):
        if btype != "OSMData":
            continue
        strings = []
        groups = []
        gran, lat_off, lon_off = 100, 0, 0
        for field, wt, val in _fields(raw):
            if field == 1:
                for f2, w2, v2 in _fields(val):
                    if f2 == 1:
                        strings.append(v2.decode("utf-8", "replace"))
            elif field == 2:
                groups.append(val)
            elif field == 17:
                gran = val
            elif field == 19:
                lat_off = val
            elif field == 20:
                lon_off = val
        yield strings, groups, gran, lat_off, lon_off


def decode_group(strings, group):
    """(düğümler, yoğun düğümler, yollar, ilişkiler) döndürür."""
    nodes, dense, ways, rels = [], [], [], []
    for field, wt, val in _fields(group):
        if field == 1:
            tags, lat, lon, nid = [], None, None, 0
            for f2, w2, v2 in _fields(val):
                if f2 == 1:
                    nid = _signed(v2)
                elif f2 == 2:
                    tags.append(("k", _packed_varints(v2)))
                elif f2 == 3:
                    tags.append(("v", _packed_varints(v2)))
                elif f2 == 8:
                    lat = _signed(v2)
                elif f2 == 9:
                    lon = _signed(v2)
            keys = [t[1] for t in tags if t[0] == "k"]
            vals = [t[1] for t in tags if t[0] == "v"]
            kv = {}
            if keys and vals:
                kk = [k for part in keys for k in part]
                vv = [v for part in vals for v in part]
                for a, b in zip(kk, vv):
                    if a < len(strings) and b < len(strings):
                        kv[strings[a]] = strings[b]
            nodes.append((nid, lat, lon, kv))
        elif field == 2:
            ids, lats, lons, kvs = [], [], [], []
            for f2, w2, v2 in _fields(val):
                if f2 == 1:
                    acc, last = [], 0
                    for v in _packed_varints(v2):
                        last += _signed(v)
                        acc.append(last)
                    ids = acc
                elif f2 == 8:
                    acc, last = [], 0
                    for v in _packed_varints(v2):
                        last += _signed(v)
                        acc.append(last)
                    lats = acc
                elif f2 == 9:
                    acc, last = [], 0
                    for v in _packed_varints(v2):
                        last += _signed(v)
                        acc.append(last)
                    lons = acc
                elif f2 == 10:
                    kvs = _packed_varints(v2)
            # Anahtar/değer indekslerini string tablosundan çöz.
            kvlist = []
            ki = 0
            for _ in ids:
                kv = {}
                while ki + 1 < len(kvs) and kvs[ki] != 0:
                    a, b = kvs[ki], kvs[ki + 1]
                    if a < len(strings) and b < len(strings):
                        kv[strings[a]] = strings[b]
                    ki += 2
                ki += 1
                kvlist.append(kv)
            dense.append((ids, lats, lons, kvlist))
        elif field == 3:
            wid, refs, kv = 0, [], {}
            keys, vals = [], []
            for f2, w2, v2 in _fields(val):
                if f2 == 1:
                    wid = v2          # Way.id: int64 (zigzag değil)
                elif f2 == 2:
                    keys = _packed_varints(v2)
                elif f2 == 3:
                    vals = _packed_varints(v2)
                elif f2 == 8:
                    last = 0
                    for v in _packed_varints(v2):
                        last += _signed(v)
                        refs.append(last)
            for a, b in zip(keys, vals):
                if a < len(strings) and b < len(strings):
                    kv[strings[a]] = strings[b]
            ways.append((wid, refs, kv))
        elif field == 4:
            rid, kv, roles, memids, types = 0, {}, [], [], []
            keys, vals = [], []
            for f2, w2, v2 in _fields(val):
                if f2 == 1:
                    rid = v2          # Relation.id: int64 (zigzag değil)
                elif f2 == 2:
                    keys = _packed_varints(v2)
                elif f2 == 3:
                    vals = _packed_varints(v2)
                elif f2 == 8:
                    roles = _packed_varints(v2)
                elif f2 == 9:
                    last = 0
                    for v in _packed_varints(v2):
                        last += _signed(v)
                        memids.append(last)
                elif f2 == 10:
                    types = _packed_varints(v2)
            for a, b in zip(keys, vals):
                if a < len(strings) and b < len(strings):
                    kv[strings[a]] = strings[b]
            rels.append((rid, kv, roles, memids, types))
    return nodes, dense, ways, rels


def scan(path):
    for strings, groups, gran, lat_off, lon_off in iter_primitive_blocks(path):
        for g in groups:
            nodes, dense, ways, rels = decode_group(strings, g)
            yield gran, lat_off, lon_off, nodes, dense, ways, rels


# ------------------------------------------------------------------ kategoriler
AMENITY = {
    "university": "Üniversite", "college": "Üniversite", "school": "Okul",
    "kindergarten": "Okul", "hospital": "Hastane", "clinic": "Sağlık kuruluşu",
    "doctors": "Sağlık kuruluşu", "dentist": "Sağlık kuruluşu",
    "pharmacy": "Eczane", "townhall": "Belediye", "government": "Kamu kurumu",
    "courthouse": "Adliye", "police": "Polis", "fire_station": "İtfaiye",
    "post_office": "Postane", "library": "Kütüphane", "museum": "Müze",
    "restaurant": "Restoran", "fast_food": "Restoran", "cafe": "Kafe",
    "bank": "Banka", "atm": "ATM", "fuel": "Benzinlik", "parking": "Otopark",
    "bus_station": "Otogar", "ferry_terminal": "İskele", "taxi": "Taksi durağı",
    "marketplace": "Pazar", "cinema": "Sinema", "theatre": "Tiyatro",
    "place_of_worship": "İbadet yeri", "community_centre": "Toplum merkezi",
    "arts_centre": "Kültür merkezi", "sports_centre": "Spor merkezi",
    "conference_centre": "Kongre merkezi", "embassy": "Büyükelçilik",
    "police_station": "Polis",
}
TOURISM = {
    "hotel": "Otel", "hostel": "Otel", "museum": "Müze", "attraction": "Turistik yer",
    "viewpoint": "Seyir noktası", "gallery": "Galeri", "theme_park": "Eğlence parkı",
    "zoo": "Hayvanat bahçesi", "aquarium": "Akvaryum", "artwork": "Sanat eseri",
    "information": "Turistik yer", "picnic_site": "Piknik alanı",
}
LEISURE = {
    "park": "Park", "garden": "Park", "stadium": "Stadyum",
    "sports_centre": "Spor merkezi", "playground": "Oyun alanı",
    "fitness_centre": "Spor salonu", "water_park": "Su parkı",
    "marina": "Marina", "pitch": "Spor alanı",
}
SHOP_CATEGORY = {"mall": "AVM", "department_store": "AVM",
                 "supermarket": "Market", "convenience": "Market"}
PLACE_CATEGORY = {"suburb": "Semt", "quarter": "Semt", "neighbourhood": "Mahalle",
                  "town": "Kasaba", "village": "Köy", "city": "Şehir",
                  "borough": "İlçe", "district": "İlçe"}


def category_of(kv):
    """OSM etiketlerinden tek kategori + tür kodu üretir. Yoksa None."""
    if kv.get("amenity") in AMENITY:
        return "poi", AMENITY[kv["amenity"]]
    if kv.get("aeroway") == "aerodrome":
        return "poi", "Havalimanı"
    if kv.get("aeroway") == "terminal":
        return "poi", "Terminal"
    if kv.get("tourism") in TOURISM:
        return "poi", TOURISM[kv["tourism"]]
    if kv.get("leisure") in LEISURE:
        return "poi", LEISURE[kv["leisure"]]
    if kv.get("shop"):
        return "poi", SHOP_CATEGORY.get(kv["shop"], "Mağaza")
    if kv.get("office") == "government":
        return "poi", "Kamu kurumu"
    if kv.get("office"):
        return "poi", "Ofis"
    if kv.get("historic"):
        return "poi", "Tarihî yer"
    if kv.get("railway") in ("station", "halt") and kv.get("name"):
        return "poi", "İstasyon"
    if kv.get("man_made") in ("lighthouse", "tower", "bridge") and kv.get("name"):
        return "poi", "Yapı"
    if kv.get("place") in PLACE_CATEGORY:
        return "place", PLACE_CATEGORY[kv["place"]]
    if kv.get("highway") and kv.get("name"):
        return "street", "Cadde/Sokak"
    if kv.get("boundary") == "administrative" and kv.get("name"):
        return "place", "İdari sınır"
    return None


def clean_name(s):
    s = (s or "").strip()
    if not s or len(s) > 120:
        return ""
    if s.replace(" ", "").isdigit():
        return ""
    return s


# ------------------------------------------------------------------ geometri
def assemble_rings(way_ids, way_nodes, node_xy, closed):
    """Way parçalarını uç uca ekleyip kapalı halkalar üretir."""
    segs = []
    for wid in way_ids:
        refs = way_nodes.get(wid)
        if refs and len(refs) >= 2:
            segs.append(list(refs))
    rings = []
    used = [False] * len(segs)
    for i, seg in enumerate(segs):
        if used[i]:
            continue
        used[i] = True
        ring = list(seg)
        changed = True
        while changed and ring[0] != ring[-1]:
            changed = False
            for j, s in enumerate(segs):
                if used[j]:
                    continue
                if s[0] == ring[-1]:
                    ring.extend(s[1:]); used[j] = True; changed = True
                elif s[-1] == ring[-1]:
                    ring.extend(reversed(s[:-1])); used[j] = True; changed = True
                elif s[-1] == ring[0]:
                    ring[:0] = s[:-1]; used[j] = True; changed = True
                elif s[0] == ring[0]:
                    ring[:0] = list(reversed(s[1:])); used[j] = True; changed = True
                if changed:
                    break
        if ring[0] != ring[-1]:
            if not closed:
                continue
            ring.append(ring[0])
        pts = []
        for nid in ring:
            xy = node_xy(nid)
            if xy is not None:
                pts.append(xy)
        if len(pts) >= 4 and pts[0] != pts[-1] and closed:
            pts.append(pts[0])
        if len(pts) >= 4:
            rings.append(pts)
    return rings


def bbox_of(ring):
    xs = [p[1] for p in ring]
    ys = [p[0] for p in ring]
    return min(xs), min(ys), max(xs), max(ys)


def point_in_ring(lat, lon, ring):
    inside = False
    j = len(ring) - 1
    for i in range(len(ring)):
        yi, xi = ring[i]
        yj, xj = ring[j]
        if (xi > lon) != (xj > lon):
            t = (lon - xi) / (xj - xi) if xj != xi else 0.0
            y = yi + t * (yj - yi)
            if y > lat:
                inside = not inside
        j = i
    return inside


def point_in_polygon(lat, lon, poly):
    rings = poly["rings"]
    if not rings:
        return False
    if not point_in_ring(lat, lon, rings[0]):
        return False
    for hole in rings[1:]:
        if point_in_ring(lat, lon, hole):
            return False
    return True


def haversine(lat1, lon1, lat2, lon2):
    r = 6371000.0
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dp = p2 - p1
    dl = math.radians(lon2 - lon1)
    a = math.sin(dp / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl / 2) ** 2
    return 2 * r * math.asin(min(1.0, math.sqrt(a)))


def simplify(ring, tol=0.00004):
    """Douglas-Peucker; sınır poligonunu ~4 m toleransla sadeleştirir."""
    if len(ring) < 8:
        return ring
    def dp(points):
        if len(points) < 3:
            return points
        a, b = points[0], points[-1]
        maxd, idx = -1.0, 0
        for i in range(1, len(points) - 1):
            p = points[i]
            dx, dy = b[1] - a[1], b[0] - a[0]
            L = math.hypot(dx, dy)
            if L == 0:
                d = math.hypot(p[1] - a[1], p[0] - a[0])
            else:
                d = abs(dy * (p[1] - a[1]) - dx * (p[0] - a[0])) / L
            if d > maxd:
                maxd, idx = d, i
        if maxd > tol:
            left = dp(points[:idx + 1])
            right = dp(points[idx:])
            return left[:-1] + right
        return [points[0], points[-1]]
    out = dp(ring)
    if out[0] != out[-1]:
        out.append(out[0])
    return out


# ------------------------------------------------------------------ ana akış
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pbf", required=True)
    ap.add_argument("--network", default="data/network/network.json")
    ap.add_argument("--out", default="data/places")
    ap.add_argument("--source-url",
                    default="https://download.bbbike.org/osm/bbbike/Istanbul/Istanbul.osm.pbf")
    args = ap.parse_args()

    if not os.path.isfile(args.pbf):
        print("PBF bulunamadı:", args.pbf); return 1
    os.makedirs(args.out, exist_ok=True)

    print("1/4 idari sınır ilişkileri okunuyor...")
    boundaries = []
    for gran, lat_off, lon_off, nodes, dense, ways, rels in scan(args.pbf):
        for rid, kv, roles, memids, types in rels:
            if kv.get("type") not in ("boundary", "multipolygon"):
                continue
            if kv.get("boundary") != "administrative":
                continue
            try:
                level = int(kv.get("admin_level", "0"))
            except ValueError:
                continue
            name = clean_name(kv.get("name"))
            if not name or level not in (6, 7, 8):
                continue
            outer, inner = [], []
            for role, mid, typ in zip(roles, memids, types):
                if typ != 1:
                    continue
                if role == "inner":
                    inner.append(mid)
                else:
                    outer.append(mid)
            boundaries.append({"id": rid, "name": name, "level": level,
                               "outer": outer, "inner": inner})

    print("   sınır ilişkisi:", len(boundaries))

    print("2/4 düğüm koordinatları okunuyor...")
    node_ids = array.array("q")
    node_lat = array.array("d")
    node_lon = array.array("d")
    node_records = []
    POI_KEYS = ("amenity", "shop", "tourism", "leisure", "office", "place",
                "aeroway", "railway", "historic", "highway", "addr:housenumber")
    for gran, lat_off, lon_off, nodes, dense, ways, rels in scan(args.pbf):
        def coord(raw_lat, raw_lon):
            return (lat_off + gran * raw_lat) * 1e-9, (lon_off + gran * raw_lon) * 1e-9
        for nid, la, lo, kv in nodes:
            if la is None or lo is None:
                continue
            lat, lon = coord(la, lo)
            node_ids.append(nid); node_lat.append(lat); node_lon.append(lon)
            if any(k in kv for k in POI_KEYS):
                node_records.append((nid, lat, lon, kv))
        for ids, lats, lons, kvlist in dense:
            if len(lats) != len(ids) or len(lons) != len(ids):
                continue
            for idx, nid in enumerate(ids):
                lat, lon = coord(lats[idx], lons[idx])
                node_ids.append(nid); node_lat.append(lat); node_lon.append(lon)
                kv = kvlist[idx] if idx < len(kvlist) else {}
                if kv and len(node_records) < 4_000_000:
                    node_records.append((nid, lat, lon, kv))
    print("   düğüm:", len(node_ids), " etiketli düğüm:", len(node_records))
    sorted_ids = all(node_ids[i] < node_ids[i + 1] for i in range(len(node_ids) - 1))

    def node_pos(nid):
        if sorted_ids:
            i = bisect.bisect_left(node_ids, nid)
            return i if i < len(node_ids) and node_ids[i] == nid else -1
        try:
            return node_ids.index(nid)
        except ValueError:
            return -1

    print("3/4 yollar okunuyor...")
    wanted_ways = set()
    for b in boundaries:
        wanted_ways.update(b["outer"]); wanted_ways.update(b["inner"])
    way_nodes, way_records = {}, []
    for gran, lat_off, lon_off, nodes, dense, ways, rels in scan(args.pbf):
        for wid, refs, kv in ways:
            if wid in wanted_ways:
                way_nodes[wid] = refs
            if kv and any(k in kv for k in
                          ("amenity", "shop", "tourism", "leisure", "office", "place",
                           "aeroway", "railway", "historic", "building", "highway",
                           "addr:housenumber")):
                way_records.append((wid, refs, kv))
    print("   sınır yolu:", len(way_nodes), " etiketli yol:", len(way_records))

    def centroid(refs):
        pts = []
        for r in refs[:400]:
            i = node_pos(r)
            if i >= 0:
                pts.append((node_lat[i], node_lon[i]))
        if not pts:
            return None
        return (sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts))

    # ---- İdari sınır poligonları
    def node_xy(nid):
        i = node_pos(nid)
        return (node_lat[i], node_lon[i]) if i >= 0 else None

    districts, neighbourhoods = [], []
    for b in boundaries:
        outer_rings = assemble_rings(b["outer"], way_nodes, node_xy, True)
        if not outer_rings:
            continue
        rings = [simplify(r) for r in outer_rings]
        rings += [simplify(r) for r in assemble_rings(b["inner"], way_nodes, node_xy, True)]
        poly = {"name": b["name"], "admin_level": b["level"],
                "bbox": bbox_of(rings[0]), "rings": rings}
        (districts if b["level"] == 6 else neighbourhoods).append(poly)
    print("   ilçe poligonu:", len(districts), " mahalle poligonu:", len(neighbourhoods))

    # İlçe kayıtları: OSM idari sınırından türetilir, uydurulmaz. Arama
    # sonuçlarında "İlçe" olarak ayrı kategori gösterilir.
    district_records = []
    for p in districts:
        ring = p["rings"][0]
        lat = sum(q[0] for q in ring) / len(ring)
        lon = sum(q[1] for q in ring) / len(ring)
        district_records.append((p["name"], lat, lon))

    def locate(lat, lon):
        d = n = ""
        for p in districts:
            x0, y0, x1, y1 = p["bbox"]
            if x0 <= lon <= x1 and y0 <= lat <= y1 and point_in_polygon(lat, lon, p):
                d = p["name"]; break
        for p in neighbourhoods:
            x0, y0, x1, y1 = p["bbox"]
            if x0 <= lon <= x1 and y0 <= lat <= y1 and point_in_polygon(lat, lon, p):
                n = p["name"]; break
        return d, n

    # ---- Kayıtlar
    records = {}
    stats = {}
    def add(kind, cat, name, lat, lon, kv, street="", house="", district=None):
        dist, neigh = locality if district is None else (district, "")
        if kind == "street":
            # Uzun caddeler onlarca OSM parçasına bölünmüş olabilir; aynı ad +
            # ilçe + mahalle tek kayıt sayılır (gerçek adres değildir).
            key = (kind, name, dist, neigh)
        elif kind == "address":
            key = (kind, name, dist, round(lat, 5), round(lon, 5))
        else:
            key = (kind, name, dist, round(lat, 4), round(lon, 4))
        if key in records:
            return
        records[key] = (kind, cat, name, lat, lon, dist, neigh,
                        street or kv.get("addr:street", ""),
                        house or kv.get("addr:housenumber", ""))
        stats[cat] = stats.get(cat, 0) + 1

    # Bölge eşlemesi: nokta başına bbox ön filtresi (poligon sayısı yüksek).
    locality_cache = {}
    def loc_of(lat, lon):
        key = (round(lat, 4), round(lon, 4))
        if key not in locality_cache:
            locality_cache[key] = locate(lat, lon)
        return locality_cache[key]

    for name, lat, lon in district_records:
        locality = (name, "")
        add("place", "İlçe", name, lat, lon, {}, district=name)

    def add_address(lat, lon, kv):
        st = (kv.get("addr:street") or kv.get("addr:place") or "").strip()
        st = st.lstrip(",; /")
        house = (kv.get("addr:housenumber") or "").strip()
        if not st or not house or house in ("-", "0"):
            return
        add("address", "Adres", (st + " " + house).strip(), lat, lon, kv,
            street=st, house=house)

    for nid, lat, lon, kv in node_records:
        name = clean_name(kv.get("name") or kv.get("addr:housename"))
        locality = loc_of(lat, lon)
        if name:
            c = category_of(kv)
            if c:
                add(c[0], c[1], name, lat, lon, kv)
        add_address(lat, lon, kv)

    for wid, refs, kv in way_records:
        name = clean_name(kv.get("name") or kv.get("addr:housename"))
        c = category_of(kv)
        pt = centroid(refs)
        if not pt:
            continue
        lat, lon = pt
        locality = loc_of(lat, lon)
        if name:
            if c is None and kv.get("building"):
                cat = "Bina"
            else:
                cat = c[1] if c else ""
            if cat:
                add(c[0] if c else "poi", cat, name, lat, lon, kv)
        add_address(lat, lon, kv)

    print("4/4 dosyalar yazılıyor...")
    rows = sorted(records.values(), key=lambda r: (r[0], r[2]))
    places_path = os.path.join(args.out, "places.tsv")
    def esc(s):
        return (s or "").replace("\t", " ").replace("\n", " ")
    with open(places_path, "w", encoding="utf-8", newline="\n") as f:
        for r in rows:
            f.write("\t".join(esc(str(x)) for x in
                              (r[0], r[1], r[2], "%.6f" % r[3], "%.6f" % r[4],
                               r[5], r[6], r[7], r[8]) ) + "\n")

    # ---- Durakların ilçe/mahalle eşlemesi
    stop_rows = []
    try:
        with open(args.network, encoding="utf-8") as f:
            net = json.load(f)
        for s in net.get("stops", []):
            try:
                lat, lon = float(s["lat"]), float(s["lon"])
            except (KeyError, TypeError, ValueError):
                continue
            d, n = locate(lat, lon)
            if d or n:
                stop_rows.append((s.get("id", ""), d, n))
    except FileNotFoundError:
        print("   ağ dosyası yok, durak ilçesi atlandı:", args.network)
    with open(os.path.join(args.out, "stop_districts.tsv"), "w",
              encoding="utf-8", newline="\n") as f:
        for sid, d, n in stop_rows:
            f.write("%s\t%s\t%s\n" % (esc(sid), esc(d), esc(n)))

    # ---- Sınır poligonları (denetim)
    with open(os.path.join(args.out, "districts.json"), "w", encoding="utf-8",
              newline="\n") as f:
        json.dump({"license": "ODbL 1.0 — © OpenStreetMap contributors",
                   "districts": districts,
                   "neighbourhoods": neighbourhoods}, f,
                  ensure_ascii=False, separators=(",", ":"))

    # ---- Manifest
    h = hashlib.sha256()
    with open(args.pbf, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    pbf_sha = h.hexdigest()
    cat_counts = {}
    for r in rows:
        cat_counts[r[1]] = cat_counts.get(r[1], 0) + 1
    kind_counts = {}
    for r in rows:
        kind_counts[r[0]] = kind_counts.get(r[0], 0) + 1
    manifest = {
        "schema": "rotaist.places.v1",
        "generated_at": datetime.date.today().isoformat(),
        "source": {
            "name": "BBBike Istanbul OSM extract",
            "url": args.source_url,
            "license": "ODbL 1.0",
            "attribution": "© OpenStreetMap contributors",
            "pbf_sha256": pbf_sha,
            "download_date": datetime.date.today().isoformat(),
        },
        "method": "Yerel PBF ayrıştırma (tools/import_places.py). Nominatim veya "
                  "başka bir genel API kullanılmadı.",
        "files": {
            "places": {"path": "places.tsv", "records": len(rows)},
            "stop_districts": {"path": "stop_districts.tsv", "records": len(stop_rows)},
            "districts": {"path": "districts.json",
                          "districts": len(districts),
                          "neighbourhoods": len(neighbourhoods)},
        },
        "counts": {"by_kind": kind_counts, "by_category": cat_counts},
        "coverage_note": "Yalnız OSM'de adı veya kapı numarası olan kayıtlar indekslenir. "
                         "OSM'de bulunmayan adres/kurum uydurulmaz. Eksik kapsam "
                         "gerçek eksikliktir; bu dosyalar kaynak anlık görüntüsüdür.",
    }
    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8",
              newline="\n") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)

    for name, path in (("places.tsv", places_path),
                       ("stop_districts.tsv", os.path.join(args.out, "stop_districts.tsv")),
                       ("districts.json", os.path.join(args.out, "districts.json"))):
        print("  %-18s %8.2f MB" % (name, os.path.getsize(path) / 1e6))
    print("kayıtlar:", len(rows), "| tür:", kind_counts)
    print("en çok kategori:", sorted(cat_counts.items(), key=lambda kv: -kv[1])[:12])
    print("durak ilçesi eşleşen:", len(stop_rows), "/", len(net.get("stops", [])))
    return 0


if __name__ == "__main__":
    sys.exit(main())
