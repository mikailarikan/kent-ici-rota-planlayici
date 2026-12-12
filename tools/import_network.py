#!/usr/bin/env python3
# ============================================================================
# RotaİST — tools/import_network.py
# Deterministik İstanbul çok modlu ağ içe aktarıcısı.
#
# Girdi: ham GTFS/GeoJSON/XLSX/JSON dosyaları (varsayılan: %TEMP%/rotaist_gtfs)
# Çıktı: data/network/network.json + data/network/manifest.json
#
# Bu betik ÇALIŞMA ZAMANINDA indirme yapmaz. Ham veri önceden indirilmelidir.
# Aynı girdiler + aynı dosya zaman damgaları aynı çıktıyı üretir.
# ============================================================================
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import os
import re
import sqlite3
import sys
from collections import Counter, defaultdict
from datetime import datetime, timezone
from pathlib import Path

try:
    import ijson
except Exception as exc:  # pragma: no cover
    ijson = None
    _IJSON_IMPORT_ERROR = exc
else:
    _IJSON_IMPORT_ERROR = None

try:
    from openpyxl import load_workbook
except Exception:  # pragma: no cover
    load_workbook = None

# ---------------------------------------------------------------------------
# Sabitler / kaynak tanımları
# ---------------------------------------------------------------------------
SCHEMA = "rotaist.transit.network.v2"
MANIFEST_SCHEMA = "rotaist.transit.manifest.v2"

METROBUS_CODES = {"34", "34A", "34AS", "34B", "34BZ", "34C", "34G", "34T", "34U", "34Z"}
AIRPORT_PREFIXES = ("H-", "İST-", "IST-", "SG-", "AVR1", "TH-1", "YH-1")

SOURCE_DEFS = {
    "iett_gtfs_2026": {
        "name": "İETT GTFS 2026",
        "provider": "İstanbul Büyükşehir Belediyesi / İETT",
        "url": "https://data.ibb.gov.tr/dataset/iett-gtfs-verisi",
        "license": "İstanbul Büyükşehir Belediyesi Açık Veri Lisansı",
        "license_url": "https://data.ibb.gov.tr/license",
        "published_at": "2026-04-21",
        "effective_date": "2026-03-16/2026-12-31",
        "validation_status": "parsed_full_stop_times_service_checked",
        "notes": (
            "Semicolon-delimited UTF-8 GTFS published as separate CSVs: agency, routes, trips, "
            "stops, calendar and stop_times. The feed contains no shapes.txt, calendar_dates.txt "
            "or frequencies.txt, so route geometry comes from the separate official GeoJSON "
            "dataset and headways are derived from trip departure times. Non-timepoint stop "
            "times are interpolated between timepoints. 299 route_short_name values have route "
            "records but zero trips and are therefore not routable."
        ),
    },
    "iett_route_geometry_2026": {
        "name": "İETT Hat Güzergâhları GeoJSON 2026",
        "provider": "İstanbul Büyükşehir Belediyesi / İETT",
        "url": "https://data.ibb.gov.tr/dataset/b48d2095-851c-413c-8d36-87d2310a22b5",
        "license": "İstanbul Büyükşehir Belediyesi Açık Veri Lisansı",
        "license_url": "https://data.ibb.gov.tr/license",
        "effective_date": "2026",
        "validation_status": "matched_route_code_geometry",
        "notes": "Matched by GUZERGAH_KODU to GTFS route_code; simplified for display.",
    },
    "iett_stops_2026": {
        "name": "İETT Otobüs Durakları GeoJSON 2026",
        "provider": "İstanbul Büyükşehir Belediyesi / İETT",
        "url": "https://data.ibb.gov.tr/dataset/af3c70e8-82d6-44e2-84cf-2e364c242227",
        "license": "İstanbul Büyükşehir Belediyesi Açık Veri Lisansı",
        "license_url": "https://data.ibb.gov.tr/license",
        "effective_date": "2026",
        "validation_status": "matched_stop_code",
        "notes": "Current stop coordinates; fallback to normalized GTFS coordinates.",
    },
    "metro_api_2026": {
        "name": "Metro İstanbul GetStations 2026",
        "provider": "Metro İstanbul / İBB",
        "url": "https://api.ibb.gov.tr/MetroIstanbul/api/MetroMobile/V2/GetStations",
        "license": "İstanbul Büyükşehir Belediyesi Açık Veri Lisansı",
        "license_url": "https://data.ibb.gov.tr/license",
        "effective_date": "2026-12-07",
        "validation_status": "source_order_only_not_topology",
        "notes": "248 station-line records; same-named stations are kept separate.",
    },
    "metro_lines_api_2026": {
        "name": "Metro İstanbul GetLines 2026",
        "provider": "Metro İstanbul / İBB",
        "url": "https://api.ibb.gov.tr/MetroIstanbul/api/MetroMobile/V2/GetLines",
        "license": "İstanbul Büyükşehir Belediyesi Açık Veri Lisansı",
        "license_url": "https://data.ibb.gov.tr/license",
        "effective_date": "2026-12-07",
        "validation_status": "official_line_colors_and_descriptions",
        "notes": "Official RGB colors and line descriptions.",
    },
    "public_transport_gtfs_2024": {
        "name": "İBB Public Transport GTFS 2024",
        "provider": "İstanbul Büyükşehir Belediyesi",
        "url": "https://data.ibb.gov.tr/dataset/public-transport-gtfs-data",
        "license": "İstanbul Büyükşehir Belediyesi Açık Veri Lisansı",
        "license_url": "https://data.ibb.gov.tr/license",
        "effective_date": "2024-12-31",
        "validation_status": "parsed_2024_snapshot",
        "notes": "Used for Marmaray, ferries, F2/F3 and dated rail edge times. Not current.",
    },
    "rail_transfers_xlsx": {
        "name": "Raylı Sistem Aktarma Bilgileri",
        "provider": "İstanbul Büyükşehir Belediyesi",
        "url": "https://data.ibb.gov.tr/dataset/366f381b-479f-44e2-9c1e-b48f1e096e44",
        "license": "İstanbul Büyükşehir Belediyesi Açık Veri Lisansı",
        "license_url": "https://data.ibb.gov.tr/license",
        "effective_date": "2026",
        "validation_status": "official_transfer_list",
        "notes": "Official rail/metrobus/ferry transfer pairs; mapped to stop IDs by station name.",
    },
    "curated_lines_2026": {
        "name": "Küratörlü M11 / T2 / T6 hatları",
        "provider": "RotaİST küratörlü veri",
        "url": "https://tr.wikipedia.org/wiki/M11_(%C4%B0stanbul_Metrosu)",
        "license": "Kaynak sayfalarının lisansları; OSM koordinatları ODbL",
        "license_url": "https://www.openstreetmap.org/copyright",
        "effective_date": "2026-12-07",
        "validation_status": "curated_station_list_and_coordinates",
        "notes": "M11 station list includes the 20 June 2026 Halkalı extension. Coordinates are OSM Nominatim geocodes, not platform geometry.",
    },
}

MODE_LABELS = {
    "metro": "Metro",
    "marmaray": "Marmaray",
    "tram": "Tramvay",
    "metrobus": "Metrobüs",
    "bus": "Otobüs",
    "ferry": "Vapur",
    "funicular": "Füniküler",
    "cable_car": "Teleferik",
    "airport_bus": "Havalimanı otobüsü",
    "unknown": "Bilinmeyen",
}


# ---------------------------------------------------------------------------
# Yardımcılar
# ---------------------------------------------------------------------------
def utc_from_mtime(path: Path) -> str:
    return datetime.fromtimestamp(path.stat().st_mtime, tz=timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def stable_hash(text: str, n: int = 10) -> str:
    return hashlib.sha1(text.encode("utf-8")).hexdigest()[:n]


TR_FOLD = str.maketrans(
    "ÇĞİÖŞÜçğıöşüÂÎÛâîû",
    "CGIOSUcgiosuAIUaiu",
)


def fix_mojibake(s: str) -> str:
    """Repair UTF-8 bytes that were decoded as Windows-1252/Latin-1 in some İETT fields.

    Some rows mix cp1252 punctuation (e.g. en dash for 0x96) with Latin-1
    control bytes (e.g. 0x9E). Neither codec alone can encode both, so recover
    each character to its original single byte before decoding UTF-8.
    """
    if not s:
        return s

    def recover_bytes(text: str) -> bytes | None:
        out = bytearray()
        for ch in text:
            cp = ord(ch)
            if cp <= 0xFF:
                out.append(cp)
                continue
            try:
                out.extend(ch.encode("cp1252"))
                continue
            except UnicodeEncodeError:
                pass
            try:
                out.extend(ch.encode("latin1"))
            except UnicodeEncodeError:
                return None
        return bytes(out)

    for _ in range(2):
        if not any(ch in s for ch in ("Ã", "Ä", "Å")):
            break
        raw = recover_bytes(s)
        if raw is None:
            break
        try:
            repaired = raw.decode("utf-8")
        except UnicodeDecodeError:
            break
        if repaired == s:
            break
        s = repaired
    return s


def norm_text(s: str) -> str:
    if s is None:
        return ""
    s = str(s).replace("\xa0", " ").replace("\u200b", "")
    s = s.translate(TR_FOLD)
    s = re.sub(r"[^A-Za-z0-9]+", " ", s)
    return " ".join(s.upper().split())


SUFFIX_RE = re.compile(
    r"\b(METROBUS|METRO|TRAMVAY|DURAK|DURAGI|ISTASYON|ISTASYONU|ISKELE|ISKELESI|"
    r"TERMINAL|TERMINALI|PIER|STATION|SH|IDO|YHT)\b"
)


def base_name(s: str) -> str:
    n = norm_text(s)
    n = SUFFIX_RE.sub(" ", n)
    return " ".join(n.split())


def token_set(s: str) -> set[str]:
    return {t for t in base_name(s).split() if len(t) > 1}


def edit_distance(a: str, b: str, limit: int = 3) -> int:
    if abs(len(a) - len(b)) > limit:
        return limit + 1
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        cur = [i] + [0] * len(b)
        for j, cb in enumerate(b, 1):
            cur[j] = min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (ca != cb))
        prev = cur
    return prev[-1]


def name_score(stop_name: str, target: str) -> int:
    a = base_name(stop_name)
    b = base_name(target)
    if not a or not b:
        return 0
    if a == b:
        return 100
    ta, tb = token_set(a), token_set(b)
    # Whole-token containment only. Plain substring matching would incorrectly
    # equate "İncirli" with "Zincirlikuyu".
    if ta and tb and (ta.issubset(tb) or tb.issubset(ta)):
        return 80
    # Abbreviations such as "Sanayi Mah." / "Sanayi Mahallesi" and
    # "Eyüp" / "Eyüpsultan" share a token prefix but not a whole token.
    # Every token in the target must be covered, so "Sanayi Mah." does not
    # match "Atatürk Oto Sanayi" and "Karadeniz Mah." does not match "Mahmutbey".
    if ta and tb:
        def covered(target_tokens: set[str], source_tokens: set[str]) -> bool:
            for t in target_tokens:
                if not any(
                    t == s or (len(t) >= 3 and len(s) >= 3 and (t.startswith(s) or s.startswith(t)))
                    for s in source_tokens
                ):
                    return False
            return True

        shared = ta & tb
        if covered(tb, ta):
            for x in ta:
                for y in tb:
                    if len(x) >= 3 and len(y) >= 3 and (x.startswith(y) or y.startswith(x)):
                        if shared or len(x) >= 5 or len(y) >= 5:
                            return 60
    ac = a.replace(" ", "")
    bc = b.replace(" ", "")
    if ac and bc:
        if ac == bc:
            return 95
        if min(len(ac), len(bc)) >= 6 and edit_distance(ac, bc, 2) <= 2:
            return 65
    if ta and tb:
        inter = len(ta & tb)
        union = len(ta | tb)
        j = inter / union if union else 0.0
        if j >= 0.75:
            return 70
        if j >= 0.5:
            return 55
        if inter >= 1 and (len(ta) <= 2 or len(tb) <= 2):
            return 45
    return 0


def parse_gtfs_time(s: str | None) -> int | None:
    if s is None:
        return None
    s = s.strip()
    if not s:
        return None
    parts = s.split(":")
    if len(parts) != 3:
        return None
    try:
        h, m, sec = (int(p) for p in parts)
    except ValueError:
        return None
    if h < 0 or m < 0 or sec < 0:
        return None
    return h * 3600 + m * 60 + sec


def haversine_m(lat1: float, lon1: float, lat2: float, lon2: float) -> float:
    r = 6371000.0
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dp = math.radians(lat2 - lat1)
    dl = math.radians(lon2 - lon1)
    a = math.sin(dp / 2) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl / 2) ** 2
    return 2 * r * math.asin(min(1.0, math.sqrt(a)))


def median_int(values: list[int]) -> int | None:
    if not values:
        return None
    values = sorted(values)
    return values[len(values) // 2]


def parse_gtfs_latlon(s: str | None) -> float | None:
    if s is None:
        return None
    s = str(s).strip()
    if not s:
        return None
    # IETT GTFS stores malformed coordinates such as 410.191.700.005.564.
    if s.count(".") >= 3:
        digits = re.sub(r"\D", "", s)
        if len(digits) >= 5:
            return float(digits[:2] + "." + digits[2:])
    try:
        return float(s.replace(",", "."))
    except ValueError:
        return None


def hex_from_rgb(r: int, g: int, b: int) -> str:
    return f"#{max(0, min(255, r)):02X}{max(0, min(255, g)):02X}{max(0, min(255, b)):02X}"


def hsl_to_hex(h: float, s: float, l: float) -> str:
    h = (h % 360.0) / 360.0
    if s == 0:
        v = round(l * 255)
        return hex_from_rgb(v, v, v)
    q = l * (1 + s) if l < 0.5 else l + s - l * s
    p = 2 * l - q

    def hue(t: float) -> float:
        t = t % 1.0
        if t < 1 / 6:
            return p + (q - p) * 6 * t
        if t < 1 / 2:
            return q
        if t < 2 / 3:
            return p + (q - p) * (2 / 3 - t) * 6
        return p

    return hex_from_rgb(round(hue(h + 1 / 3) * 255), round(hue(h) * 255), round(hue(h - 1 / 3) * 255))


def stable_line_color(code: str, mode: str) -> str:
    if mode == "metrobus":
        return "#C0392B"
    if mode == "airport_bus":
        return "#6A1B9A"
    if mode == "ferry":
        h = int(stable_hash("FERRY:" + code, 8), 16) % 360
        return hsl_to_hex(h, 0.55, 0.38)
    if mode == "bus":
        h = int(stable_hash("BUS:" + code, 8), 16) % 360
        return hsl_to_hex(h, 0.62, 0.40)
    if mode == "marmaray":
        return "#0066A1"
    if mode == "tram":
        return "#D71920"
    if mode == "funicular":
        return "#7C7358"
    if mode == "cable_car":
        return "#68BCB0"
    return "#5A7896"


def classify_bus_mode(code: str, long_name: str) -> str:
    n = norm_text(long_name)
    # Only the dedicated 34* metrobus corridors are metrobus. Many regular
    # IETT routes have "METROBÜS" in their destination name because they feed
    # a metrobus station; they must stay in the bus mode.
    if code in METROBUS_CODES:
        return "metrobus"
    if ("HAVALIMANI" in n or "AIRPORT" in n) and (code.startswith(AIRPORT_PREFIXES) or code in {"122H", "130H", "131C", "132H", "16S", "E-3", "E-9", "E-10", "E-11", "MR60", "UM73"}):
        return "airport_bus"
    return "bus"


def classify_rail_mode(code: str) -> str:
    if code.startswith("TF"):
        return "cable_car"
    if code.startswith("M"):
        return "metro"
    if code.startswith("T"):
        return "tram"
    if code.startswith("F"):
        return "funicular"
    return "metro"


# ---------------------------------------------------------------------------
# Douglas-Peucker sadeleştirme (küçük, bağımlılıksız)
# ---------------------------------------------------------------------------
def _perp_dist(p, a, b) -> float:
    if a == b:
        return math.hypot(p[0] - a[0], p[1] - a[1])
    # Use approximate metric degrees; sufficient for line simplification.
    x0, y0 = p
    x1, y1 = a
    x2, y2 = b
    dx, dy = x2 - x1, y2 - y1
    t = ((x0 - x1) * dx + (y0 - y1) * dy) / (dx * dx + dy * dy)
    t = max(0.0, min(1.0, t))
    return math.hypot(x0 - (x1 + t * dx), y0 - (y1 + t * dy))


def simplify_line(points: list[tuple[float, float]], tolerance: float = 0.00018) -> list[tuple[float, float]]:
    if len(points) <= 2:
        return points
    # Iterative Douglas-Peucker to avoid recursion depth issues.
    keep = [False] * len(points)
    keep[0] = keep[-1] = True
    stack = [(0, len(points) - 1)]
    while stack:
        i0, i1 = stack.pop()
        if i1 <= i0 + 1:
            continue
        best_d = -1.0
        best_i = -1
        for i in range(i0 + 1, i1):
            d = _perp_dist(points[i], points[i0], points[i1])
            if d > best_d:
                best_d = d
                best_i = i
        if best_d > tolerance and best_i >= 0:
            keep[best_i] = True
            stack.append((i0, best_i))
            stack.append((best_i, i1))
    return [p for p, k in zip(points, keep) if k]


def polyline_length_m(points: list[tuple[float, float]]) -> float:
    if len(points) < 2:
        return 0.0
    return sum(haversine_m(points[i - 1][0], points[i - 1][1], points[i][0], points[i][1])
               for i in range(1, len(points)))


# Parçalar arası en büyük güvenli bağlantı boşluğu. Daha uzak parçalar
# birbirine bağlı değildir; aralarına düz çizgi çizmek sahte geometri olur.
MAX_JOIN_GAP_M = 150.0


def join_line_parts(parts: list[list[tuple[float, float]]]) -> list[tuple[float, float]] | None:
    """MultiLineString parçalarını yalnız gerçekten bitişikse birleştirir.

    Yalnız en uzun parçayı seçmek gerçek yol parçalarını sessizce siler. Burada
    parçalar sırayla eklenir; sonraki parçanın başı ya da sonu mevcut yolun
    sonuna daha yakınsa o parça ters çevrilerek eklenir. Bağlantı boşluğu
    MAX_JOIN_GAP_M'yi aşarsa hiçbir parça bağlanmaz ve None döner: çağıran
    özelliği atlar, durak polylinesi yedeğine düşer. Kopuk parçalar arasına
    düz çizgi (sahte geometri) çizilmez.
    """
    remaining = [list(p) for p in parts if len(p) >= 2]
    if not remaining:
        return []
    remaining.sort(key=lambda p: (-polyline_length_m(p), p[0]))
    merged = remaining.pop(0)
    while remaining:
        end = merged[-1]
        best_i, best_d, best_rev = -1, float("inf"), False
        for i, p in enumerate(remaining):
            d0 = haversine_m(end[0], end[1], p[0][0], p[0][1])
            d1 = haversine_m(end[0], end[1], p[-1][0], p[-1][1])
            if d0 < best_d:
                best_i, best_d, best_rev = i, d0, False
            if d1 < best_d:
                best_i, best_d, best_rev = i, d1, True
        if best_d > MAX_JOIN_GAP_M:
            return None
        nxt = remaining.pop(best_i)
        if best_rev:
            nxt = list(reversed(nxt))
        merged.extend(nxt)
    return merged


# ---------------------------------------------------------------------------
# CSV okuma
# ---------------------------------------------------------------------------
def read_csv_rows(path: Path, encoding: str = "utf-8-sig", delimiter: str = ";"):
    with path.open("r", encoding=encoding, newline="") as f:
        reader = csv.DictReader(f, delimiter=delimiter)
        for row in reader:
            if row and any(v not in (None, "") for v in row.values()):
                yield row


# ---------------------------------------------------------------------------
# Ağ kurucu
# ---------------------------------------------------------------------------
class NetworkBuilder:
    def __init__(self, raw: Path, repo: Path, generated_at: str | None = None,
                 reference_date: str | None = None):
        self.raw = raw
        self.repo = repo
        self.generated_at = generated_at
        # Tarih, hizmet geçerliliğini değerlendirmek için kullanılır; çıktıda
        # açıkça yazılır. Varsayılan bugündür, böylece süresi geçmiş servis
        # güncel servis gibi sunulmaz.
        self.reference_date = reference_date or datetime.now(timezone.utc).strftime("%Y-%m-%d")
        self.service_calendar: dict[str, dict] = {}
        self.service_active_by_id: dict[str, bool] = {}
        self.route_trip_counts: dict[str, int] = defaultdict(int)
        self.route_ids_by_code: dict[str, list[str]] = defaultdict(list)
        self.iett_routes_meta: dict[str, dict] = {}
        self.gtfs_stats: dict[str, int] = defaultdict(int)
        self.expired_patterns: list[dict] = []
        self.no_pattern_audit: list[dict] = []
        self.stops: dict[str, dict] = {}
        self.lines: dict[str, dict] = {}
        self.patterns: list[dict] = []
        self.transfers: dict[tuple[str, str], dict] = {}
        self.candidate_transfers: list[dict] = []
        self.sources_used: set[str] = set()
        self.warnings: list[str] = []
        self.edge_time_lookup: dict[tuple[str, str, str], int] = {}
        self.line_stops: dict[str, list[str]] = defaultdict(list)
        self.line_ids_by_code: dict[str, list[str]] = defaultdict(list)
        self.bus_stop_map: dict[str, str] = {}
        self.raw_paths: dict[str, Path] = {}

    # ---- genel kayıtlar -------------------------------------------------
    def add_stop(self, stop_id: str, name: str, lat: float | None, lon: float | None,
                 code: str = "", district: str = "", source_id: str = "",
                 source_url: str = "", modes: list[str] | None = None,
                 lines: list[str] | None = None, accessible=None) -> None:
        if lat is None or lon is None or not (-90 <= lat <= 90 and -180 <= lon <= 180):
            return
        cur = self.stops.get(stop_id)
        if cur is None:
            cur = {
                "id": stop_id,
                "name": name or stop_id,
                "code": code,
                "district": district or "",
                "lat": round(float(lat), 7),
                "lon": round(float(lon), 7),
                "source_id": source_id,
                "source_url": source_url,
                "modes": set(modes or []),
                "lines": set(lines or []),
                "accessible": accessible,
            }
            self.stops[stop_id] = cur
        else:
            # Prefer non-empty names and source-backed coordinates.
            if name and (not cur["name"] or len(name) > len(cur["name"])):
                cur["name"] = name
            if source_id and not cur["source_id"]:
                cur["source_id"] = source_id
            if source_url and not cur["source_url"]:
                cur["source_url"] = source_url
            if modes:
                cur["modes"].update(modes)
            if lines:
                cur["lines"].update(lines)
            if accessible is not None and cur.get("accessible") is None:
                cur["accessible"] = accessible

    def add_line(self, line_id: str, code: str, name: str, mode: str, agency: str,
                 color: str, source_id: str, source_url: str, effective_date: str,
                 route_type: int = 3, headway_sec: int | None = None,
                 travel_time_sec: int | None = None, time_basis: str = "",
                 geometry_kind: str = "") -> None:
        if line_id not in self.lines:
            self.lines[line_id] = {
                "id": line_id,
                "code": code or line_id,
                "name": name or code or line_id,
                "mode": mode,
                "agency": agency,
                "color": color,
                "source_id": source_id,
                "source_url": source_url,
                "effective_date": effective_date,
                "route_type": route_type,
                "headway_sec": headway_sec,
                "travel_time_sec": travel_time_sec,
                "time_basis": time_basis,
                "geometry_kind": geometry_kind,
            }
        else:
            cur = self.lines[line_id]
            if headway_sec and not cur.get("headway_sec"):
                cur["headway_sec"] = headway_sec
            if travel_time_sec and not cur.get("travel_time_sec"):
                cur["travel_time_sec"] = travel_time_sec
            if time_basis and not cur.get("time_basis"):
                cur["time_basis"] = time_basis
            if geometry_kind and not cur.get("geometry_kind"):
                cur["geometry_kind"] = geometry_kind
        key = norm_text(code or line_id)
        if line_id not in self.line_ids_by_code[key]:
            self.line_ids_by_code[key].append(line_id)
        self.sources_used.add(source_id)

    # ---- servis takvimi -------------------------------------------------
    def load_service_calendar(self) -> None:
        path = self.raw / "calendar1.csv"
        if not path.exists():
            self.warnings.append("IETT calendar1.csv missing; service validity left unknown.")
            return
        self.raw_paths["calendar1.csv"] = path
        for row in read_csv_rows(path, "utf-8-sig", ";"):
            sid = str(row.get("service_id") or "").strip()
            if not sid:
                continue
            self.service_calendar[sid] = {
                "name": str(row.get("service_name") or "").strip(),
                "start": str(row.get("start_date") or "").strip(),
                "end": str(row.get("end_date") or "").strip(),
                "weekdays": [str(row.get(d) or "").strip() for d in
                             ("monday", "tuesday", "wednesday", "thursday", "friday",
                              "saturday", "sunday")],
            }
        for sid in self.service_calendar:
            self.service_active_by_id[sid] = self.service_active(sid)
        active = sorted(s for s, v in self.service_active_by_id.items() if v)
        self.warnings.append(
            "IETT calendar: " + str(len(self.service_calendar)) + " service_id; active on "
            + self.reference_date + ": " + (", ".join(active) if active else "none")
        )

    def service_in_range(self, service_id: str, on_date: str | None = None) -> bool:
        """Servisin tarih aralığı referans tarihi kapsıyor mu (gün tipinden bağımsız)?"""
        c = self.service_calendar.get(service_id)
        if not c:
            return False
        day = on_date or self.reference_date
        if not day:
            return True
        key = day.replace("-", "")
        return bool(c["start"] and c["end"] and c["start"] <= key <= c["end"])

    def service_active(self, service_id: str, on_date: str | None = None) -> bool:
        """Servis referans tarihte fiilen çalışıyor mu (gün tipi dahil)?"""
        if not self.service_in_range(service_id, on_date):
            return False
        c = self.service_calendar[service_id]
        day = on_date or self.reference_date
        if not day:
            return True
        try:
            weekday = datetime.strptime(day, "%Y-%m-%d").weekday()
        except ValueError:
            return True
        return c["weekdays"][weekday] == "1"

    def add_pattern(self, pattern: dict) -> None:
        pattern.setdefault("source_id", "")
        self.patterns.append(pattern)
        line_id = pattern.get("line")
        if line_id:
            for sid in pattern.get("stops", []):
                self.line_stops[line_id].append(sid)
                st = self.stops.get(sid)
                if st:
                    st["lines"].add(line_id)
                    st["modes"].add(self.lines[line_id]["mode"])

    def add_transfer(self, from_id: str, to_id: str, kind: str, walk_m: int,
                     duration_sec: int, source_url: str, source_id: str,
                     verified: bool = True, note: str = "") -> None:
        if from_id == to_id:
            return
        a, b = self.stops.get(from_id), self.stops.get(to_id)
        if not a or not b:
            return
        key = (from_id, to_id)
        if key in self.transfers:
            cur = self.transfers[key]
            cur["verified"] = cur.get("verified", False) or verified
            if source_url and source_url not in cur.get("source_url", ""):
                cur["source_url"] = (cur.get("source_url", "") + " | " + source_url).strip(" |")
            return
        self.transfers[key] = {
            "from": from_id,
            "to": to_id,
            "kind": kind,
            "walk_m": int(max(0, walk_m)),
            "duration_sec": int(max(0, duration_sec)),
            "source_url": source_url,
            "source_id": source_id,
            "verified": bool(verified),
            "note": note,
        }
        self.sources_used.add(source_id)

    def add_transfer_pair(self, a: str, b: str, source_url: str, source_id: str,
                          kind_hint: str = "same_station", note: str = "") -> None:
        sa, sb = self.stops.get(a), self.stops.get(b)
        if not sa or not sb:
            return
        d = haversine_m(sa["lat"], sa["lon"], sb["lat"], sb["lon"])
        if d > 2000:
            self.warnings.append(f"Transfer candidate too far, skipped: {sa['name']} <-> {sb['name']} ({d:.0f} m)")
            return
        walk_m = int(round(d * 1.15))
        # Same-station transfer includes a modest in-station walking allowance.
        duration = int(round(walk_m / 1.2)) + (120 if d <= 350 else 60)
        kind = "same_station" if d <= 350 else "walking"
        if kind_hint and kind_hint != "same_station":
            kind = kind_hint
        self.add_transfer(a, b, kind, walk_m, duration, source_url, source_id, True, note)
        self.add_transfer(b, a, kind, walk_m, duration, source_url, source_id, True, note)

    # ---- 1) İETT durakları ---------------------------------------------
    def load_iett_stops(self) -> None:
        stops_path = self.raw / "stops1.csv"
        geo_path = self.raw / "iett_stops.geojson"
        self.raw_paths["stops1.csv"] = stops_path
        geo_by_code: dict[str, dict] = {}
        if geo_path.exists():
            self.raw_paths["iett_stops.geojson"] = geo_path
            with geo_path.open("r", encoding="utf-8") as f:
                geo = json.load(f)
            for feat in geo.get("features", []):
                props = feat.get("properties") or {}
                code = str(props.get("DURAK_KODU") or "").strip()
                geom = feat.get("geometry") or {}
                coords = geom.get("coordinates") or []
                if code and len(coords) >= 2:
                    geo_by_code[code] = {
                        "name": str(props.get("ADI") or "").strip(),
                        "lat": float(coords[1]),
                        "lon": float(coords[0]),
                        "source_url": SOURCE_DEFS["iett_stops_2026"]["url"],
                    }
        matched = 0
        fallback = 0
        for row in read_csv_rows(stops_path, "utf-8-sig", ";"):
            stop_id = str(row.get("stop_id") or "").strip()
            code = str(row.get("stop_code") or "").strip()
            if not stop_id:
                continue
            canonical = f"IETT:{code}" if code else f"IETT:{stop_id}"
            lat = parse_gtfs_latlon(row.get("stop_lat"))
            lon = parse_gtfs_latlon(row.get("stop_lon"))
            name = fix_mojibake(str(row.get("stop_name") or "").strip())
            source_id = "iett_gtfs_2026"
            source_url = SOURCE_DEFS["iett_gtfs_2026"]["url"]
            g = geo_by_code.get(code)
            if g:
                lat, lon = g["lat"], g["lon"]
                name = g["name"] or name
                source_id = "iett_stops_2026"
                source_url = g["source_url"]
                matched += 1
            else:
                fallback += 1
            if lat is None or lon is None:
                continue
            self.bus_stop_map[stop_id] = canonical
            self.add_stop(canonical, name, lat, lon, code=code, source_id=source_id,
                          source_url=source_url, modes=["bus"], accessible=None)
        self.warnings.append(f"IETT stops: {matched} matched to current stop GeoJSON, {fallback} used GTFS coordinates.")
        self.sources_used.add("iett_stops_2026")
        self.sources_used.add("iett_gtfs_2026")

    # ---- 2) İETT hatları / yolculukları --------------------------------
    def load_iett_routes(self) -> None:
        self.load_service_calendar()
        routes_path = self.raw / "routes1.csv"
        trips_path = self.raw / "trips1.csv"
        self.raw_paths["routes1.csv"] = routes_path
        self.raw_paths["trips1.csv"] = trips_path
        if (self.raw / "agency1.csv").exists():
            self.raw_paths["agency1.csv"] = self.raw / "agency1.csv"
        routes: dict[str, dict] = {}
        long_names: dict[str, Counter] = defaultdict(Counter)
        for row in read_csv_rows(routes_path, "utf-8-sig", ";"):
            rid = str(row.get("route_id") or "").strip()
            code = fix_mojibake(str(row.get("route_short_name") or "").strip())
            if not rid or not code:
                continue
            long_name = fix_mojibake(str(row.get("route_long_name") or "").strip())
            routes[rid] = {
                "route_id": rid,
                "code": code,
                "long_name": long_name,
                # route_code alanı da mojibake içerebiliyor (ör. "Ã‡M42_D_D0").
                # Düzeltilmezse resmî geometri eşleşmesi sessizce düşer.
                "route_code": fix_mojibake(str(row.get("route_code") or "").strip()),
                "agency_id": str(row.get("agency_id") or "").strip(),
                "route_type": int(row.get("route_type") or 3),
            }
            long_names[code][long_name] += 1
            self.route_ids_by_code[code].append(rid)
        for code, cnt in long_names.items():
            name = cnt.most_common(1)[0][0] if cnt else code
            mode = classify_bus_mode(code, name)
            self.add_line(
                line_id=f"IETT:{code}", code=code, name=name, mode=mode, agency="İETT",
                color=stable_line_color(code, mode),
                source_id="iett_gtfs_2026",
                source_url=SOURCE_DEFS["iett_gtfs_2026"]["url"],
                effective_date=SOURCE_DEFS["iett_gtfs_2026"]["effective_date"],
                route_type=3, geometry_kind="mixed",
            )
        # Trip metadata.
        trips: dict[str, dict] = {}
        for row in read_csv_rows(trips_path, "utf-8-sig", ";"):
            tid = str(row.get("trip_id") or "").strip()
            if not tid:
                continue
            rid = str(row.get("route_id") or "").strip()
            if rid not in routes:
                continue
            trips[tid] = {
                "route_id": rid,
                "direction": str(row.get("direction_id") or "").strip(),
                "headsign": fix_mojibake(str(row.get("trip_headsign") or "").strip()),
                "service_id": str(row.get("service_id") or "").strip(),
            }
            self.route_trip_counts[rid] += 1
        self.iett_routes_meta = routes
        no_trips = sum(1 for rid in routes if self.route_trip_counts.get(rid, 0) == 0)
        self.gtfs_stats["routes"] = len(routes)
        self.gtfs_stats["routes_without_trips"] = no_trips
        self.gtfs_stats["trips"] = len(trips)
        self.gtfs_stats["line_codes"] = len(long_names)
        self.warnings.append(
            f"IETT routes: {len(routes)} route variants ({no_trips} without any trip), "
            f"{len(trips)} trips, {len(long_names)} line codes."
        )
        self._build_bus_patterns(trips, routes)

    def _build_bus_patterns(self, trips: dict[str, dict], routes: dict[str, dict]) -> None:
        db_path = Path(os.environ.get("TEMP", ".")) / "opencode" / "rotaist_stop_times.db"
        db_path.parent.mkdir(parents=True, exist_ok=True)
        full_path = self.raw / "stop_times1_full" / "stop_times.txt"
        self.raw_paths["stop_times1_full/stop_times.txt"] = full_path
        if not full_path.exists():
            raise FileNotFoundError(f"IETT full stop_times not found: {full_path}")

        con = sqlite3.connect(str(db_path))
        con.execute("PRAGMA journal_mode=OFF")
        con.execute("PRAGMA synchronous=OFF")
        con.execute("PRAGMA temp_store=MEMORY")
        row_count = con.execute("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='stop_times'").fetchone()[0]
        need_rebuild = True
        if row_count:
            try:
                n = con.execute("SELECT COUNT(*) FROM stop_times").fetchone()[0]
                need_rebuild = n < 5_000_000
                if not need_rebuild:
                    self.warnings.append(f"Reusing SQLite stop_times cache ({n} rows).")
            except sqlite3.DatabaseError:
                need_rebuild = True
        if need_rebuild:
            con.execute("DROP TABLE IF EXISTS stop_times")
            con.execute("CREATE TABLE stop_times (trip_id TEXT, stop_id TEXT, seq INTEGER, arr INTEGER, dep INTEGER)")
            batch = []
            total = 0
            with full_path.open("r", encoding="utf-8-sig", newline="") as f:
                reader = csv.DictReader(f, delimiter=",")
                for row in reader:
                    tid = (row.get("trip_id") or "").strip()
                    sid = (row.get("stop_id") or "").strip()
                    if not tid or not sid:
                        continue
                    try:
                        seq = int(row.get("stop_sequence") or 0)
                    except ValueError:
                        continue
                    arr = parse_gtfs_time(row.get("arrival_time"))
                    dep = parse_gtfs_time(row.get("departure_time"))
                    batch.append((tid, sid, seq, arr, dep))
                    if len(batch) >= 50000:
                        con.executemany("INSERT INTO stop_times VALUES (?,?,?,?,?)", batch)
                        total += len(batch)
                        batch.clear()
                        if total % 500000 == 0:
                            print(f"  stop_times yüklendi: {total:,}", file=sys.stderr)
                if batch:
                    con.executemany("INSERT INTO stop_times VALUES (?,?,?,?,?)", batch)
                    total += len(batch)
            con.commit()
            con.execute("CREATE INDEX IF NOT EXISTS idx_stop_times_trip ON stop_times(trip_id, seq)")
            con.commit()
            self.warnings.append(f"Imported {total:,} stop_times rows into SQLite cache.")
        else:
            con.execute("CREATE INDEX IF NOT EXISTS idx_stop_times_trip ON stop_times(trip_id, seq)")
            con.commit()

        # Accumulators per pattern key.
        acc: dict[tuple, dict] = {}
        cur_tid = None
        rows: list[tuple] = []

        def flush() -> None:
            nonlocal cur_tid, rows
            if not rows:
                return
            meta = trips.get(cur_tid)
            if not meta:
                rows = []
                return
            route = routes.get(meta["route_id"])
            if not route:
                rows = []
                return
            rows.sort(key=lambda x: x[0])
            stop_ids: list[str] = []
            arrs: list[int | None] = []
            deps: list[int | None] = []
            prev_seq = None
            for seq, sid, arr, dep in rows:
                if prev_seq is not None and seq == prev_seq:
                    self.gtfs_stats["duplicate_stop_sequence"] += 1
                prev_seq = seq
                canonical = self.bus_stop_map.get(sid)
                if not canonical or canonical not in self.stops:
                    self.gtfs_stats["stop_times_unknown_stop"] += 1
                    continue
                stop_ids.append(canonical)
                arrs.append(arr)
                deps.append(dep)
            if len(stop_ids) < 2:
                self.gtfs_stats["trips_unusable_stop_sequence"] += 1
                rows = []
                return
            # Fill missing times by linear interpolation between known timepoints.
            known = [i for i, (a, d) in enumerate(zip(arrs, deps)) if a is not None or d is not None]
            times: list[int | None] = [None] * len(stop_ids)
            for i in known:
                times[i] = deps[i] if deps[i] is not None else arrs[i]
            if known:
                # Interpolate within brackets using cumulative straight-line distance.
                cum = [0.0]
                for i in range(1, len(stop_ids)):
                    a = self.stops[stop_ids[i - 1]]
                    b = self.stops[stop_ids[i]]
                    cum.append(cum[-1] + haversine_m(a["lat"], a["lon"], b["lat"], b["lon"]))
                for k in range(len(known) - 1):
                    p, q = known[k], known[k + 1]
                    if q <= p + 1:
                        continue
                    tp = times[p]
                    tq = times[q]
                    if tp is None or tq is None:
                        continue
                    span = cum[q] - cum[p]
                    if span <= 0:
                        step = (tq - tp) / max(1, q - p)
                        for i in range(p + 1, q):
                            times[i] = int(round(tp + step * (i - p)))
                    else:
                        for i in range(p + 1, q):
                            frac = (cum[i] - cum[p]) / span
                            times[i] = int(round(tp + (tq - tp) * frac))
            edge_sec = []
            for i in range(len(stop_ids) - 1):
                if times[i] is not None and times[i + 1] is not None:
                    dt = times[i + 1] - times[i]
                    if dt < 0:
                        self.gtfs_stats["negative_edge_time"] += 1
                        edge_sec.append(None)
                    else:
                        edge_sec.append(dt if dt <= 6 * 3600 else None)
                else:
                    edge_sec.append(None)
            first_dep = next((t for t in times if t is not None), None)
            last_arr = next((t for t in reversed(times) if t is not None), None)
            key = (route["route_id"], meta["direction"], meta["headsign"], tuple(stop_ids))
            item = acc.get(key)
            if item is None:
                item = {
                    "route_id": route["route_id"],
                    "code": route["code"],
                    "direction": meta["direction"] or ("D" if meta["headsign"] else ""),
                    "headsign": meta["headsign"],
                    "stops": stop_ids,
                    "count": 0,
                    "first_deps": [],
                    "last_arrs": [],
                    "edge_samples": [],
                    # Servis kimliği trip bazında tutulur; desen birleştirme
                    # sırasında service_id kaybedilmez.
                    "services": Counter(),
                    "first_deps_by_service": defaultdict(list),
                    "last_arrs_by_service": defaultdict(list),
                }
                acc[key] = item
            svc = meta["service_id"]
            item["count"] += 1
            item["services"][svc] += 1
            if first_dep is not None and len(item["first_deps"]) < 40:
                item["first_deps"].append(first_dep)
            if first_dep is not None and len(item["first_deps_by_service"][svc]) < 40:
                item["first_deps_by_service"][svc].append(first_dep)
            if last_arr is not None and len(item["last_arrs"]) < 40:
                item["last_arrs"].append(last_arr)
            if last_arr is not None and len(item["last_arrs_by_service"][svc]) < 40:
                item["last_arrs_by_service"][svc].append(last_arr)
            if len(item["edge_samples"]) < 20:
                item["edge_samples"].append(edge_sec)
            rows = []

        print("IETT stop_times taranıyor...", file=sys.stderr)
        cur = con.execute("SELECT trip_id, stop_id, seq, arr, dep FROM stop_times ORDER BY trip_id, seq")
        for tid, sid, seq, arr, dep in cur:
            if tid != cur_tid:
                flush()
                cur_tid = tid
            rows.append((int(seq), str(sid), arr, dep))
        flush()
        con.close()

        # Build pattern records.
        route_geom = self._load_route_geometry()
        for key, item in acc.items():
            route = routes.get(item["route_id"], {})
            code = item["code"]
            bus_line_id = f"IETT:{code}"
            line = self.lines.get(bus_line_id)
            if not line:
                continue
            edge_med: list[int | None] = []
            n_edges = len(item["stops"]) - 1
            for i in range(n_edges):
                vals = [s[i] for s in item["edge_samples"] if i < len(s) and s[i] is not None]
                edge_med.append(median_int(vals))
            services = sorted(item["services"])
            active = [s for s in services if self.service_active(s)]
            # Geçerlilik tarih aralığına bağlıdır. Hafta sonu servisi bugün
            # çalışmıyor diye "süresi geçmiş" sayılmaz; yalnız aralığı geçmiş
            # servis güncel servis gibi sunulmaz.
            service_valid = any(self.service_in_range(s) for s in services) if self.service_calendar else True
            headway_by_service: dict[str, int] = {}
            for svc, ds in item["first_deps_by_service"].items():
                ds = sorted(ds)
                if len(ds) >= 3:
                    diffs = [b - a for a, b in zip(ds, ds[1:]) if 0 < b - a < 4 * 3600]
                    hw = median_int(diffs)
                    if hw:
                        headway_by_service[svc] = hw
            # Referans tarihte geçerli servis varsa sıklık ve sefer penceresi
            # yalnız o servisten türetilir; hafta içi tarifesi hafta sonuyla
            # karıştırılmaz. Geçerli servisi olmayan desen rotalanabilir sayılmaz.
            scope = active or services
            headway = None
            headway_basis = ""
            if headway_by_service:
                ranked = [s for s in scope if s in headway_by_service] or list(headway_by_service)
                ranked.sort(key=lambda s: (-item["services"][s], s))
                headway = headway_by_service[ranked[0]]
                headway_basis = "reference_date_service" if active and ranked[0] in active else "all_services"
            if headway is None:
                # Referans tarihte üçten az sefer varsa sıklık uydurulmaz; tüm
                # servislerin medyanı yedek olarak kullanılır ve öyle etiketlenir.
                deps = sorted(item["first_deps"])
                if len(deps) >= 3:
                    diffs = [b - a for a, b in zip(deps, deps[1:]) if 0 < b - a < 4 * 3600]
                    headway = median_int(diffs)
                    if headway:
                        headway_basis = "all_services"
            scoped_first = [t for s in scope for t in item["first_deps_by_service"].get(s, [])]
            scoped_last = [t for s in scope for t in item["last_arrs_by_service"].get(s, [])]
            first_dep = min(scoped_first) if scoped_first else None
            last_arr = max(scoped_last) if scoped_last else None
            starts = [self.service_calendar[s]["start"] for s in services
                      if s in self.service_calendar and self.service_calendar[s]["start"]]
            ends = [self.service_calendar[s]["end"] for s in services
                    if s in self.service_calendar and self.service_calendar[s]["end"]]

            def iso_day(v: str) -> str:
                return f"{v[0:4]}-{v[4:6]}-{v[6:8]}" if len(v) == 8 and v.isdigit() else v

            service_range = {"start": iso_day(min(starts)), "end": iso_day(max(ends))} if starts and ends else None
            if not service_valid:
                self.expired_patterns.append({
                    "route_id": item["route_id"], "code": code, "services": services,
                    "trips": item["count"],
                })
                continue
            route_code = route.get("route_code", "")
            shape = route_geom.get(route_code)
            shape_kind = "official_route_geometry"
            shape_match = "route_code"
            if not shape:
                shape = [[self.stops[s]["lat"], self.stops[s]["lon"]] for s in item["stops"] if s in self.stops]
                shape_kind = "stop_polyline"
                shape_match = "none"
            self.gtfs_stats["patterns_official_geometry" if shape_match == "route_code"
                            else "patterns_stop_polyline"] += 1
            pattern_id = f"BUS:{route_code or item['route_id']}:{item['direction'] or 'X'}:{stable_hash('|'.join(item['stops']), 8)}"
            self.add_pattern({
                "id": pattern_id,
                "line": bus_line_id,
                "direction": item["direction"] or "",
                "headsign": item["headsign"],
                "stops": item["stops"],
                "shape": shape,
                "shape_kind": shape_kind,
                "shape_match": shape_match,
                "route_id": route.get("route_id") or item["route_id"],
                "route_code": route_code,
                "agency_id": route.get("agency_id", ""),
                "mode": line["mode"],
                "service_ids": services,
                "trips_by_service": {s: item["services"][s] for s in services},
                "service_valid": service_valid,
                "service_range": service_range,
                "headway_by_service": {s: headway_by_service[s] for s in sorted(headway_by_service)},
                "headway_basis": headway_basis,
                "trips": item["count"],
                "first_dep": first_dep,
                "last_dep": last_arr,
                "headway_sec": headway,
                "edge_sec": edge_med,
                "time_known": any(x is not None for x in edge_med),
                "time_basis": "gtfs_stop_times_interpolated" if any(x is None for x in edge_med) else "gtfs_stop_times",
                "source_id": "iett_gtfs_2026",
            })
            if headway and not line.get("headway_sec"):
                line["headway_sec"] = headway
            if not line.get("time_basis"):
                line["time_basis"] = "gtfs_stop_times_interpolated" if any(x is None for x in edge_med) else "gtfs_stop_times"
        self.warnings.append(f"IETT patterns: {len(acc)} unique stop sequences.")

    def _load_route_geometry(self) -> dict[str, list[list[float]]]:
        path = self.raw / "iett_routes.geojson"
        if not path.exists():
            self.warnings.append("IETT route geometry missing; using stop polylines.")
            return {}
        self.raw_paths["iett_routes.geojson"] = path
        if ijson is None:
            raise RuntimeError(f"ijson required for route geometry: {_IJSON_IMPORT_ERROR}")
        best: dict[str, tuple[float, list[list[float]]]] = {}
        count = 0
        print("IETT hat geometrisi taranıyor...", file=sys.stderr)
        with path.open("rb") as f:
            for feat in ijson.items(f, "features.item"):
                count += 1
                props = feat.get("properties") or {}
                code = str(props.get("GUZERGAH_KODU") or "").strip()
                geom = feat.get("geometry") or {}
                if not code or not geom:
                    continue
                typ = geom.get("type")
                coords = geom.get("coordinates") or []
                self.gtfs_stats[f"geometry_type_{typ}"] += 1
                part: list[tuple[float, float]]
                if typ == "LineString":
                    part = [(float(x), float(y)) for x, y, *rest in coords if len((x, y)) == 2]  # type: ignore
                elif typ == "MultiLineString":
                    # Hiçbir parça atılmaz; parçalar uç uca birleştirilir.
                    pieces = [[(float(x), float(y)) for x, y, *rest in seg if len((x, y)) == 2]
                              for seg in coords]  # type: ignore
                    self.gtfs_stats["geometry_multiline_features"] += 1
                    self.gtfs_stats["geometry_multiline_parts"] += len(pieces)
                    part = join_line_parts(pieces)
                    if part is None:
                        self.gtfs_stats["geometry_multiline_disconnected"] += 1
                        continue
                else:
                    continue
                if len(part) < 2:
                    continue
                length = polyline_length_m(part)
                if code not in best or length > best[code][0]:
                    simp = simplify_line(part, 0.00018)
                    best[code] = (length, [[round(y, 6), round(x, 6)] for x, y in simp])
                if count % 20000 == 0:
                    print(f"  geometry features: {count:,}", file=sys.stderr)
        print(f"IETT geometry features: {count:,}; matched route codes: {len(best):,}", file=sys.stderr)
        # MultiLineString sayacı hiç artmadıysa 0 olarak kaydedilir; raporun
        # "parça kaybı yok" ifadesi bu sayaca dayanır.
        self.gtfs_stats["geometry_multiline_features"] += 0
        self.gtfs_stats["geometry_multiline_parts"] += 0
        self.warnings.append(f"IETT geometry: {count} features, {len(best)} route codes.")
        return {k: v[1] for k, v in best.items()}

    # ---- 3) Metro İstanbul API ------------------------------------------
    def load_metro_api(self) -> None:
        stations_path = self.repo / "data" / "geodata" / "metro_station_records.json"
        lines_path = self.raw / "metro_lines.json"
        if not stations_path.exists():
            self.warnings.append("Metro API station records missing; rail lines from Metro API skipped.")
            return
        self.raw_paths["data/geodata/metro_station_records.json"] = stations_path
        if lines_path.exists():
            self.raw_paths["metro_lines.json"] = lines_path
            with lines_path.open("r", encoding="utf-8") as f:
                lines_data = json.load(f).get("Data", [])
        else:
            lines_data = []
        line_meta: dict[str, dict] = {}
        for item in lines_data:
            code = fix_mojibake(str(item.get("Name") or "").strip())
            if not code:
                continue
            color = item.get("Color") or {}
            try:
                hex_color = hex_from_rgb(int(color.get("Color_R", 90)), int(color.get("Color_G", 120)), int(color.get("Color_B", 150)))
            except Exception:
                hex_color = stable_line_color(code, classify_rail_mode(code))
            content = re.sub(r"<[^>]+>", " ", str(item.get("Content") or ""))
            content = content.replace("&nbsp;", " ")
            travel = None
            headway = None
            m = re.search(r"Sefer\s+S[^:]{0,30}:\s*([0-9.,]+)\s*Dakika", content, re.I)
            if m:
                try:
                    travel = int(round(float(m.group(1).replace(",", ".")) * 60))
                except ValueError:
                    travel = None
            m = re.search(r"Sefer\s+S[^:]{0,30}kl[^:]{0,10}:\s*([0-9.,]+)\s*Dakika", content, re.I)
            if m:
                try:
                    headway = int(round(float(m.group(1).replace(",", ".")) * 60))
                except ValueError:
                    headway = None
            line_meta[code] = {
                "color": hex_color,
                "travel_time_sec": travel,
                "headway_sec": headway,
                "first_time": str(item.get("FirstTime") or ""),
                "last_time": str(item.get("LastTime") or ""),
            }
        with stations_path.open("r", encoding="utf-8") as f:
            records = json.load(f).get("records", [])
        by_line: dict[str, list[dict]] = defaultdict(list)
        for r in records:
            code = fix_mojibake(str(r.get("line_code") or "").strip())
            if not code:
                continue
            by_line[code].append(r)
        for code, recs in sorted(by_line.items()):
            recs.sort(key=lambda x: (int(x.get("order") or 0), str(x.get("name") or "")))
            # De-duplicate exact repeats.
            seen = set()
            uniq = []
            for r in recs:
                key = (str(r.get("functional_code") or ""), str(r.get("name") or ""))
                if key in seen:
                    continue
                seen.add(key)
                uniq.append(r)
            if not uniq:
                continue
            mode = classify_rail_mode(code)
            first_name = str(uniq[0].get("name") or code)
            last_name = str(uniq[-1].get("name") or code)
            meta = line_meta.get(code, {})
            line_name = f"{first_name} - {last_name}"
            self.add_line(
                line_id=f"METRO:{code}", code=code, name=line_name, mode=mode, agency="Metro İstanbul",
                color=meta.get("color") or stable_line_color(code, mode),
                source_id="metro_api_2026",
                source_url=SOURCE_DEFS["metro_api_2026"]["url"],
                effective_date=SOURCE_DEFS["metro_api_2026"]["effective_date"],
                route_type=1 if mode == "metro" else 0,
                headway_sec=meta.get("headway_sec"),
                travel_time_sec=meta.get("travel_time_sec"),
                time_basis="official_line_duration_proportional" if meta.get("travel_time_sec") else "",
                geometry_kind="stop_polyline",
            )
            stop_ids = []
            for r in uniq:
                sid = f"METRO:{r.get('functional_code') or r.get('source_id') or stable_hash(code + str(r.get('name')), 8)}"
                stop_ids.append(sid)
                self.add_stop(
                    sid, str(r.get("name") or "").strip(),
                    float(r.get("latitude")) if r.get("latitude") is not None else None,
                    float(r.get("longitude")) if r.get("longitude") is not None else None,
                    code=str(r.get("functional_code") or ""),
                    source_id="metro_api_2026",
                    source_url=SOURCE_DEFS["metro_api_2026"]["url"],
                    modes=[mode], accessible=None,
                )
            def edge_times_for(seq: list[str], total_duration: int | None) -> tuple[list[int | None], str]:
                dists = []
                for i in range(len(seq) - 1):
                    a, b = self.stops[seq[i]], self.stops[seq[i + 1]]
                    dists.append(haversine_m(a["lat"], a["lon"], b["lat"], b["lon"]))
                total_dist = sum(dists)
                et: list[int | None] = [None] * max(0, len(seq) - 1)
                for i in range(len(seq) - 1):
                    key = (code, base_name(self.stops[seq[i]]["name"]),
                           base_name(self.stops[seq[i + 1]]["name"]))
                    t = self.edge_time_lookup.get(key)
                    if t is None:
                        t = self.edge_time_lookup.get(
                            (code, base_name(self.stops[seq[i + 1]]["name"]),
                             base_name(self.stops[seq[i]]["name"])))
                    if t is not None:
                        et[i] = t
                known_any = any(t is not None for t in et)
                had_missing = any(t is None for t in et)
                if total_duration and total_dist > 0:
                    known_time = sum(t for t in et if t is not None)
                    unknown_dist = sum(d for i, d in enumerate(dists) if et[i] is None)
                    if unknown_dist > 0 and total_duration > known_time:
                        per_m = (total_duration - known_time) / unknown_dist
                        for i, d in enumerate(dists):
                            if et[i] is None:
                                et[i] = max(1, int(round(per_m * d)))
                    elif not known_any:
                        for i, d in enumerate(dists):
                            et[i] = max(1, int(round(total_duration * d / total_dist)))
                if known_any and had_missing:
                    basis = "public_transport_gtfs_2024 + official_line_duration_proportional"
                elif known_any:
                    basis = "public_transport_gtfs_2024"
                elif total_duration:
                    basis = "official_line_duration_proportional"
                else:
                    basis = "unknown"
                return et, basis

            # The Metro API order interleaves the M2 Seyrantepe branch with the
            # main line. Split it so the main line does not run through Seyrantepe.
            pattern_defs: list[tuple[str, list[str], str, int | None]] = []
            if code == "M2":
                main = [sid for sid in stop_ids
                        if base_name(self.stops[sid]["name"]) != "SEYRANTEPE"]
                branch = [sid for sid in stop_ids
                          if base_name(self.stops[sid]["name"]) in {"SANAYI MAHALLESI", "SEYRANTEPE"}]
                if len(main) >= 2 and len(branch) == 2:
                    pattern_defs = [
                        ("D", main, "main", meta.get("travel_time_sec")),
                        ("G", list(reversed(main)), "main", meta.get("travel_time_sec")),
                        ("B", branch, "branch", None),
                        ("B-G", list(reversed(branch)), "branch", None),
                    ]
                else:
                    pattern_defs = [
                        ("D", stop_ids, "main", meta.get("travel_time_sec")),
                        ("G", list(reversed(stop_ids)), "main", meta.get("travel_time_sec")),
                    ]
            else:
                pattern_defs = [
                    ("D", stop_ids, "main", meta.get("travel_time_sec")),
                    ("G", list(reversed(stop_ids)), "main", meta.get("travel_time_sec")),
                ]
            for direction, seq, _kind, duration in pattern_defs:
                et, time_basis = edge_times_for(seq, duration)
                self.add_pattern({
                    "id": f"METRO:{code}:{direction}",
                    "line": f"METRO:{code}",
                    "direction": direction,
                    "headsign": self.stops[seq[-1]]["name"],
                    "stops": seq,
                    "shape": [[self.stops[s]["lat"], self.stops[s]["lon"]] for s in seq],
                    "shape_kind": "stop_polyline",
                    "trips": 0,
                    "first_dep": None,
                    "last_dep": None,
                    "headway_sec": meta.get("headway_sec"),
                    "edge_sec": et,
                    "time_known": any(t is not None for t in et),
                    "time_basis": time_basis,
                    "source_id": "metro_api_2026",
                })
        self.warnings.append(f"Metro API: {len(records)} records, {len(by_line)} lines.")

    # ---- 4) 2024 GTFS: Marmaray, ferries, F2/F3 ------------------------
    def load_public_gtfs_2024(self) -> None:
        base = self.raw
        routes_path = base / "routes2.csv"
        stops_path = base / "stops2.csv"
        trips_path = base / "trips2.csv"
        stop_times_path = base / "stop_times2.csv"
        shapes_path = base / "shapes2.csv"
        for name in ("routes2.csv", "stops2.csv", "trips2.csv", "stop_times2.csv", "shapes2.csv", "agency2.csv", "calendar2.csv"):
            p = base / name
            if p.exists():
                self.raw_paths[name] = p
        if not all(p.exists() for p in (routes_path, stops_path, trips_path, stop_times_path)):
            self.warnings.append("2024 public transport GTFS missing; Marmaray/ferry/F2/F3 skipped.")
            return
        agencies = {str(r.get("agency_id")): str(r.get("agency_name") or "").strip()
                    for r in read_csv_rows(base / "agency2.csv", "cp1254", ",")} if (base / "agency2.csv").exists() else {}
        routes: dict[str, dict] = {}
        for row in read_csv_rows(routes_path, "cp1254", ","):
            rid = str(row.get("route_id") or "").strip()
            if not rid:
                continue
            routes[rid] = {
                "route_id": rid,
                "agency_id": str(row.get("agency_id") or "").strip(),
                "code": fix_mojibake(str(row.get("route_short_name") or "").strip()),
                "long_name": str(row.get("route_long_name") or "").strip(),
                "route_type": int(row.get("route_type") or 3),
            }
        # Stops.
        pt_stops: dict[str, str] = {}
        for row in read_csv_rows(stops_path, "cp1254", ","):
            sid = str(row.get("stop_id") or "").strip()
            if not sid:
                continue
            canonical = f"PT:{sid}"
            pt_stops[sid] = canonical
            try:
                lat = float(row.get("stop_lat"))
                lon = float(row.get("stop_lon"))
            except (TypeError, ValueError):
                continue
            wb = str(row.get("wheelchair_boarding") or "0").strip()
            accessible = True if wb == "1" else (False if wb == "2" else None)
            self.add_stop(
                canonical, str(row.get("stop_name") or "").strip(), lat, lon,
                code=str(row.get("stop_code") or "").strip(),
                source_id="public_transport_gtfs_2024",
                source_url=SOURCE_DEFS["public_transport_gtfs_2024"]["url"],
                modes=[], accessible=accessible,
            )
        # Trips.
        trips: dict[str, dict] = {}
        for row in read_csv_rows(trips_path, "cp1254", ","):
            tid = str(row.get("trip_id") or "").strip()
            rid = str(row.get("route_id") or "").strip()
            if not tid or rid not in routes:
                continue
            trips[tid] = {
                "route_id": rid,
                "direction": str(row.get("direction_id") or "").strip(),
                "headsign": str(row.get("trip_headsign") or "").strip(),
                "shape_id": str(row.get("shape_id") or "").strip(),
            }
        # Shapes.
        shapes: dict[str, list[tuple[int, float, float]]] = defaultdict(list)
        if shapes_path.exists():
            for row in read_csv_rows(shapes_path, "cp1254", ","):
                sid = str(row.get("shape_id") or "").strip()
                if not sid:
                    continue
                try:
                    seq = int(row.get("shape_pt_sequence") or 0)
                    lat = float(row.get("shape_pt_lat"))
                    lon = float(row.get("shape_pt_lon"))
                except (TypeError, ValueError):
                    continue
                shapes[sid].append((seq, lat, lon))
        shape_coords: dict[str, list[list[float]]] = {}
        for sid, pts in shapes.items():
            pts.sort()
            coords = [(lon, lat) for _, lat, lon in pts]
            simp = simplify_line(coords, 0.00018)
            shape_coords[sid] = [[round(lat, 6), round(lon, 6)] for lon, lat in simp]
        # Stop times by trip.
        by_trip: dict[str, list[tuple[int, str, int | None, int | None]]] = defaultdict(list)
        for row in read_csv_rows(stop_times_path, "cp1254", ","):
            tid = str(row.get("trip_id") or "").strip()
            sid = str(row.get("stop_id") or "").strip()
            if not tid or not sid:
                continue
            try:
                seq = int(row.get("stop_sequence") or 0)
            except ValueError:
                continue
            by_trip[tid].append((seq, sid, parse_gtfs_time(row.get("arrival_time")), parse_gtfs_time(row.get("departure_time"))))
        # Select routes.
        selected: dict[str, str] = {}  # route_id -> line_id
        for rid, r in routes.items():
            aid = r["agency_id"]
            code = r["code"]
            name = r["long_name"]
            n = norm_text(name)
            if aid == "4" and "MARMARAY" in norm_text(code + " " + name):
                selected[rid] = "MAR:B2" if "MARMARAY2" in norm_text(code) else "MAR:B1"
            elif aid == "11" and code in {"F2", "F3"}:
                selected[rid] = f"METRO:{code}"
            elif aid == "11" and code in {"M2", "M2A"}:
                # Used only to derive 2024 edge times for the M2 main line and
                # Seyrantepe branch; current topology comes from the Metro API.
                selected[rid] = "__LOOKUP__:M2"
            elif aid in {"6", "20", "48", "33"} and r["route_type"] == 4:
                if any(k in n for k in ("TUR", "TURU", "BOGAZ", "GEZI", "FESTIVAL", "LALE")):
                    continue
                if "ARABALI" in n:
                    # Scheduled car ferry; keep but mark in the name.
                    pass
                selected[rid] = f"FER:{rid}"
        # Line metadata.
        for rid, line_id in selected.items():
            if line_id.startswith("__LOOKUP__:"):
                continue
            r = routes[rid]
            aid = r["agency_id"]
            code = r["code"]
            name = r["long_name"]
            if line_id.startswith("MAR:"):
                mode = "marmaray"
                agency = "TCDD Taşımacılık"
                color = "#0066A1" if line_id == "MAR:B1" else "#3A7CA5"
                display_name = "Marmaray Gebze - Halkalı" if line_id == "MAR:B1" else "Marmaray Halkalı - Bahçeşehir"
                code = line_id.split(":", 1)[1]
            elif line_id.startswith("FER:"):
                mode = "ferry"
                agency = agencies.get(aid, f"Agency {aid}")
                color = stable_line_color(line_id, mode)
                display_name = name
            else:
                mode = "funicular"
                agency = "Metro İstanbul"
                color = "#7C7358" if line_id == "METRO:F2" else "#68BCB0"
                display_name = name
                code = line_id.split(":", 1)[1]
            self.add_line(
                line_id=line_id, code=code or line_id, name=display_name, mode=mode,
                agency=agency, color=color, source_id="public_transport_gtfs_2024",
                source_url=SOURCE_DEFS["public_transport_gtfs_2024"]["url"],
                effective_date=SOURCE_DEFS["public_transport_gtfs_2024"]["effective_date"],
                route_type=r["route_type"], geometry_kind="gtfs_shape_2024",
            )
        # Patterns.
        acc: dict[tuple, dict] = {}
        for tid, meta in trips.items():
            rid = meta["route_id"]
            line_id = selected.get(rid)
            if not line_id:
                continue
            rows = sorted(by_trip.get(tid, []), key=lambda x: x[0])
            if len(rows) < 2:
                continue
            stop_ids = []
            times = []
            for seq, sid, arr, dep in rows:
                canonical = pt_stops.get(sid)
                if not canonical or canonical not in self.stops:
                    continue
                stop_ids.append(canonical)
                times.append(dep if dep is not None else arr)
            if len(stop_ids) < 2:
                continue
            edge_sec = []
            for i in range(len(stop_ids) - 1):
                if times[i] is not None and times[i + 1] is not None:
                    dt = times[i + 1] - times[i]
                    edge_sec.append(dt if 0 <= dt <= 6 * 3600 else None)
                else:
                    edge_sec.append(None)
            first_dep = next((t for t in times if t is not None), None)
            last_arr = next((t for t in reversed(times) if t is not None), None)
            key = (rid, meta["direction"], meta["headsign"], tuple(stop_ids))
            item = acc.get(key)
            if item is None:
                item = {
                    "line": line_id, "direction": meta["direction"], "headsign": meta["headsign"],
                    "stops": stop_ids, "count": 0, "first_deps": [], "last_arrs": [],
                    "edge_samples": [], "shape_id": meta.get("shape_id", ""),
                }
                acc[key] = item
            item["count"] += 1
            if first_dep is not None and len(item["first_deps"]) < 40:
                item["first_deps"].append(first_dep)
            if last_arr is not None and len(item["last_arrs"]) < 40:
                item["last_arrs"].append(last_arr)
            if len(item["edge_samples"]) < 20:
                item["edge_samples"].append(edge_sec)
        for key, item in acc.items():
            line = self.lines.get(item["line"])
            if not line:
                continue
            edge_med = []
            for i in range(len(item["stops"]) - 1):
                vals = [s[i] for s in item["edge_samples"] if i < len(s) and s[i] is not None]
                edge_med.append(median_int(vals))
            deps = sorted(item["first_deps"])
            headway = None
            if len(deps) >= 3:
                diffs = [b - a for a, b in zip(deps, deps[1:]) if 0 < b - a < 4 * 3600]
                headway = median_int(diffs)
            first_dep = min(item["first_deps"]) if item["first_deps"] else None
            last_arr = max(item["last_arrs"]) if item["last_arrs"] else None
            shape = shape_coords.get(item.get("shape_id", ""))
            shape_kind = "gtfs_shape_2024"
            if not shape:
                shape = [[self.stops[s]["lat"], self.stops[s]["lon"]] for s in item["stops"]]
                shape_kind = "stop_polyline"
            pattern_id = f"PT:{item['line']}:{item['direction'] or 'X'}:{stable_hash('|'.join(item['stops']), 8)}"
            self.add_pattern({
                "id": pattern_id,
                "line": item["line"],
                "direction": item["direction"] or "",
                "headsign": item["headsign"],
                "stops": item["stops"],
                "shape": shape,
                "shape_kind": shape_kind,
                "trips": item["count"],
                "first_dep": first_dep,
                "last_dep": last_arr,
                "headway_sec": headway,
                "edge_sec": edge_med,
                "time_known": any(x is not None for x in edge_med),
                "time_basis": "public_transport_gtfs_2024",
                "source_id": "public_transport_gtfs_2024",
            })
            if headway and not line.get("headway_sec"):
                line["headway_sec"] = headway
            if not line.get("time_basis"):
                line["time_basis"] = "public_transport_gtfs_2024"
        real_selected = sum(1 for lid in selected.values() if not lid.startswith("__LOOKUP__:"))
        self.warnings.append(f"2024 GTFS: {real_selected} selected routes, {len(acc)} patterns (plus M2 lookup).")
        # Edge-time lookup for Metro API lines (2024 schedules).
        for key, item in acc.items():
            line = self.lines.get(item["line"])
            if line:
                code = line["code"]
            elif item["line"].startswith("__LOOKUP__:"):
                code = item["line"].split(":", 1)[1]
            else:
                continue
            if not code:
                continue
            edge_med = []
            for i in range(len(item["stops"]) - 1):
                vals = [s[i] for s in item["edge_samples"] if i < len(s) and s[i] is not None]
                edge_med.append(median_int(vals))
            for i, t in enumerate(edge_med):
                if t is None:
                    continue
                a = self.stops[item["stops"][i]]["name"]
                b = self.stops[item["stops"][i + 1]]["name"]
                self.edge_time_lookup.setdefault((code, base_name(a), base_name(b)), t)

    # ---- 5) Küratörlü M11 / T2 / T6 -----------------------------------
    def load_curated_lines(self) -> None:
        path = self.repo / "data" / "network" / "curated_lines.json"
        if not path.exists():
            self.warnings.append("Curated lines file missing; M11/T2/T6 skipped.")
            return
        self.raw_paths["data/network/curated_lines.json"] = path
        with path.open("r", encoding="utf-8") as f:
            data = json.load(f)
        for line in data.get("lines", []):
            line_code = str(line.get("id") or "").strip()
            if not line_code:
                continue
            line_id = f"CUR:{line_code}"
            mode = str(line.get("mode") or "metro")
            self.add_line(
                line_id=line_id, code=str(line.get("code") or line_code),
                name=str(line.get("name") or line_code), mode=mode,
                agency=str(line.get("agency") or ""),
                color=str(line.get("color") or stable_line_color(line_code, mode)),
                source_id="curated_lines_2026",
                source_url=str(line.get("source_url") or ""),
                effective_date=str(line.get("effective_date") or ""),
                route_type=int(line.get("route_type") or 1),
                headway_sec=int(line["headway_min"] * 60) if line.get("headway_min") else None,
                travel_time_sec=int(line["travel_time_min"] * 60) if line.get("travel_time_min") else None,
                time_basis="official_total_duration_proportional" if line.get("travel_time_min") else "",
                geometry_kind="stop_polyline",
            )
            stop_ids = []
            for st in line.get("stops", []):
                sid = str(st.get("id") or "").strip()
                if not sid:
                    sid = f"CUR:{line_code}:{stable_hash(str(st.get('name')), 8)}"
                stop_ids.append(sid)
                self.add_stop(
                    sid, str(st.get("name") or ""), float(st.get("lat")), float(st.get("lon")),
                    code=str(st.get("code") or ""), source_id="curated_lines_2026",
                    source_url=str(st.get("source_url") or line.get("source_url") or ""),
                    modes=[mode], accessible=None,
                )
            if len(stop_ids) < 2:
                continue
            dists = []
            for i in range(len(stop_ids) - 1):
                a, b = self.stops[stop_ids[i]], self.stops[stop_ids[i + 1]]
                dists.append(haversine_m(a["lat"], a["lon"], b["lat"], b["lon"]))
            total = sum(dists)
            edge_times = [None] * (len(stop_ids) - 1)
            if line.get("travel_time_min") and total > 0:
                for i, d in enumerate(dists):
                    edge_times[i] = int(round(float(line["travel_time_min"]) * 60 * d / total))
            for direction, seq in (("D", stop_ids), ("G", list(reversed(stop_ids)))):
                et = edge_times if direction == "D" else list(reversed(edge_times))
                self.add_pattern({
                    "id": f"CUR:{line_code}:{direction}",
                    "line": line_id,
                    "direction": direction,
                    "headsign": self.stops[seq[-1]]["name"],
                    "stops": seq,
                    "shape": [[self.stops[s]["lat"], self.stops[s]["lon"]] for s in seq],
                    "shape_kind": "stop_polyline_schematic",
                    "trips": 0,
                    "first_dep": None,
                    "last_dep": None,
                    "headway_sec": int(line["headway_min"] * 60) if line.get("headway_min") else None,
                    "edge_sec": et,
                    "time_known": any(t is not None for t in et),
                    "time_basis": "official_total_duration_proportional",
                    "source_id": "curated_lines_2026",
                })
        self.warnings.append(f"Curated lines: {len(data.get('lines', []))}.")

    # ---- 5c) 2024 GTFS raylı tarifeleri -------------------------------
    # Metro İstanbul API 2026 güncel topolojiyi verir ancak makine-okunur
    # sefer tarifesi vermez (GetTimeTable boş döner). İBB Açık Veri
    # Lisanslı 2024 GTFS ise gerçek trips/stop_times/calendar içerir.
    # Tarife YALNIZCA durak dizisi birebir eşleşen desenlere atanır; hat
    # uzatılmış/kısaltılmışsa (M3, M4, M5, M9, T3 gibi) zorla atanmaz.
    # Veri eskidir: time_basis ile açıkça etiketlenir.
    def enrich_rail_schedules_from_gtfs_2024(self) -> None:
        base = self.raw
        needed = ("routes2.csv", "trips2.csv", "stop_times2.csv", "stops2.csv", "calendar2.csv")
        if not all((base / n).exists() for n in needed):
            self.warnings.append("2024 GTFS rail schedules missing; rail patterns left without timetable.")
            return

        calendar: dict[str, dict] = {}
        for row in read_csv_rows(base / "calendar2.csv", "cp1254", ","):
            sid = str(row.get("service_id") or "").strip()
            if not sid:
                continue
            calendar[sid] = {
                "start": str(row.get("start_date") or "").strip(),
                "end": str(row.get("end_date") or "").strip(),
                "weekdays": [str(row.get(d) or "").strip() for d in
                             ("monday", "tuesday", "wednesday", "thursday", "friday",
                              "saturday", "sunday")],
            }

        routes_by_code: dict[str, list[str]] = defaultdict(list)
        for row in read_csv_rows(base / "routes2.csv", "cp1254", ","):
            rid = str(row.get("route_id") or "").strip()
            code = fix_mojibake(str(row.get("route_short_name") or "").strip())
            rtype = str(row.get("route_type") or "").strip()
            if rid and code and rtype in {"0", "1", "6", "7"}:
                routes_by_code[code].append(rid)

        stop_name: dict[str, str] = {}
        for row in read_csv_rows(base / "stops2.csv", "cp1254", ","):
            sid = str(row.get("stop_id") or "").strip()
            if sid:
                stop_name[sid] = str(row.get("stop_name") or "").strip()

        by_trip: dict[str, list[tuple[int, str, int | None]]] = defaultdict(list)
        for row in read_csv_rows(base / "stop_times2.csv", "cp1254", ","):
            tid = str(row.get("trip_id") or "").strip()
            sid = str(row.get("stop_id") or "").strip()
            if not tid or not sid:
                continue
            try:
                seq = int(row.get("stop_sequence") or 0)
            except ValueError:
                continue
            dep = parse_gtfs_time(row.get("departure_time"))
            arr = parse_gtfs_time(row.get("arrival_time"))
            by_trip[tid].append((seq, sid, dep if dep is not None else arr))

        trips_by_route_dir: dict[tuple[str, str], list[tuple[str, str]]] = defaultdict(list)
        for row in read_csv_rows(base / "trips2.csv", "cp1254", ","):
            rid = str(row.get("route_id") or "").strip()
            tid = str(row.get("trip_id") or "").strip()
            svc = str(row.get("service_id") or "").strip()
            d = str(row.get("direction_id") or "0").strip()
            if rid and tid:
                trips_by_route_dir[(rid, d)].append((tid, svc))

        def iso_day(v: str) -> str:
            return f"{v[0:4]}-{v[4:6]}-{v[6:8]}" if len(v) == 8 and v.isdigit() else v

        agg_cache: dict[tuple[str, str], dict | None] = {}

        def aggregate(rid: str, d: str) -> dict | None:
            key = (rid, d)
            if key in agg_cache:
                return agg_cache[key]
            per_service: dict[str, list[tuple[int, int]]] = defaultdict(list)
            total = 0
            for tid, svc in trips_by_route_dir.get(key, []):
                rows = sorted(by_trip.get(tid, []), key=lambda x: x[0])
                times = [r[2] for r in rows if r[2] is not None]
                if len(times) < 2:
                    continue
                per_service[svc].append((times[0], times[-1]))
                total += 1
            if not per_service:
                agg_cache[key] = None
                return None
            counts = {s: len(v) for s, v in per_service.items()}
            firsts: dict[str, int] = {}
            lasts: dict[str, int] = {}
            headways: dict[str, int] = {}
            for svc, vals in per_service.items():
                deps = sorted(v[0] for v in vals)
                firsts[svc] = deps[0]
                lasts[svc] = max(v[1] for v in vals)
                if len(deps) >= 3:
                    diffs = [b - a for a, b in zip(deps, deps[1:]) if 0 < b - a < 4 * 3600]
                    hw = median_int(diffs)
                    if hw:
                        headways[svc] = hw
            ref = max(counts, key=lambda s: (counts[s], s))
            starts = [calendar[s]["start"] for s in counts if s in calendar and calendar[s]["start"]]
            ends = [calendar[s]["end"] for s in counts if s in calendar and calendar[s]["end"]]
            result = {
                "total": total,
                "counts": counts,
                "headways": headways,
                "firsts": firsts,
                "lasts": lasts,
                "ref": ref,
                "start": min(starts) if starts else "",
                "end": max(ends) if ends else "",
            }
            agg_cache[key] = result
            return result

        reference_key = self.reference_date.replace("-", "")
        enriched_patterns = 0
        enriched_lines: set[str] = set()
        skipped_lines: set[str] = set()
        for line_id, line in self.lines.items():
            if line.get("mode") not in {"metro", "tram", "funicular"}:
                continue
            if line.get("source_id") != "metro_api_2026":
                continue
            code = str(line.get("code") or "")
            if not code:
                continue
            # Aynı kod + tek harfli varyant (M2 -> M2A, M3 -> M3A).
            candidate_routes: list[str] = []
            for gcode, rids in routes_by_code.items():
                if gcode == code or (gcode.startswith(code) and len(gcode) == len(code) + 1
                                     and gcode[-1].isalpha()):
                    candidate_routes.extend(rids)
            if not candidate_routes:
                continue
            for p in self.patterns:
                if p.get("line") != line_id or int(p.get("trips") or 0) != 0:
                    continue
                net_seq = [base_name(self.stops[s]["name"]) for s in p["stops"]]
                if len(net_seq) < 2:
                    continue
                best: tuple[float, str, str] | None = None
                for rid in candidate_routes:
                    for d in ("0", "1"):
                        entries = trips_by_route_dir.get((rid, d))
                        if not entries:
                            continue
                        rows = sorted(by_trip.get(entries[0][0], []), key=lambda x: x[0])
                        if len(rows) != len(net_seq):
                            continue
                        same = sum(1 for a, b in zip(net_seq, [base_name(stop_name.get(r[1], "")) for r in rows])
                                   if a and a == b)
                        score = same / len(net_seq)
                        if score >= 0.8 and (best is None or score > best[0]):
                            best = (score, rid, d)
                if best is None:
                    skipped_lines.add(code)
                    continue
                agg = aggregate(best[1], best[2])
                if not agg or agg["total"] < 10 or agg["ref"] not in agg["headways"]:
                    skipped_lines.add(code)
                    continue
                ref = agg["ref"]
                p.update({
                    "trips": agg["total"],
                    "service_ids": sorted(agg["counts"]),
                    "trips_by_service": {s: agg["counts"][s] for s in sorted(agg["counts"])},
                    "headway_by_service": {s: agg["headways"][s] for s in sorted(agg["headways"])},
                    "service_range": ({"start": iso_day(agg["start"]), "end": iso_day(agg["end"])}
                                      if agg["start"] and agg["end"] else None),
                    "service_valid": bool(agg["start"] and agg["end"]
                                          and agg["start"] <= reference_key <= agg["end"]),
                    "first_dep": agg["firsts"].get(ref),
                    "last_dep": agg["lasts"].get(ref),
                    "headway_sec": agg["headways"].get(ref),
                    "headway_basis": "weekday_service_2024",
                    "time_basis": "public_transport_gtfs_2024_rail_schedule",
                })
                enriched_patterns += 1
                enriched_lines.add(code)
                # 2024 servis kimlikleri manifest takvimine eklenir; aksi
                # halde C++ gün bazlı headway türetemez ve desen takvimsiz kalır.
                for sid in agg["counts"]:
                    if sid in self.service_calendar or sid not in calendar:
                        continue
                    entry = calendar[sid]
                    self.service_calendar[sid] = {
                        "name": f"GTFS 2024 service {sid}",
                        "start": entry["start"],
                        "end": entry["end"],
                        "weekdays": entry["weekdays"],
                    }
                    self.service_active_by_id[sid] = self.service_active(sid)
        self.warnings.append(
            f"2024 GTFS rail schedules: {enriched_patterns} patterns on "
            f"{len(enriched_lines)} lines ({', '.join(sorted(enriched_lines)) or 'none'}); "
            f"topology-mismatched lines left without timetable: "
            f"{', '.join(sorted(skipped_lines - enriched_lines)) or 'none'}."
        )

    # ---- 6) Aktarmalar -------------------------------------------------
    def _stops_on_line(self, line_id: str) -> list[str]:
        return self.line_stops.get(line_id, [])

    def _line_ids_for_code(self, line_code: str) -> list[str]:
        lc = norm_text(line_code)
        rail_modes = {"metro", "marmaray", "tram", "funicular", "cable_car", "ferry", "metrobus"}
        if lc == "M1":
            return [lid for lid in ("METRO:M1A", "METRO:M1B") if lid in self.lines]
        if lc.startswith("MARMARAY"):
            return [lid for lid in ("MAR:B1", "MAR:B2") if lid in self.lines]
        if lc == "METROBUS":
            return [lid for lid, line in self.lines.items() if line["mode"] == "metrobus"]
        if lc in {"NOSTALJIK TRAMVAY", "TARIHI TUNEL"}:
            return [lid for lid in ("CUR:T2",) if lid in self.lines]
        if lc in {"SEHIR HATLARI", "DENIZ OTOBUSLERI"}:
            return [lid for lid, line in self.lines.items() if line["mode"] == "ferry"]
        if lc in {"GEZI TEKNELERI"}:
            return []
        ids = []
        for lid in self.line_ids_by_code.get(lc, []):
            line = self.lines.get(lid)
            if line and line["mode"] in rail_modes:
                ids.append(lid)
        return ids

    def _resolve_line_station(self, line_code: str, station: str,
                              ref_stop: str | None = None) -> list[str]:
        codes = self._line_ids_for_code(line_code)
        out: list[str] = []
        target = station
        if not target:
            return out
        ref = self.stops.get(ref_stop) if ref_stop else None
        for code in codes:
            line = self.lines.get(code)
            if not line:
                continue
            is_ferry = line["mode"] == "ferry"
            candidates = []
            for sid in set(self._stops_on_line(code)):
                st = self.stops.get(sid)
                if not st:
                    continue
                score = name_score(st["name"], target)
                if score < 45:
                    continue
                dist = 0.0
                if is_ferry and ref:
                    dist = haversine_m(ref["lat"], ref["lon"], st["lat"], st["lon"])
                    if dist > 1500:
                        continue
                candidates.append((score, -dist, -len(st["name"]), sid))
            if candidates:
                candidates.sort(reverse=True)
                best_score = candidates[0][0]
                if is_ferry:
                    # Ferry stop names often contain route names; pick the
                    # nearest best-scoring pier rather than every name match.
                    out.append(candidates[0][3])
                else:
                    for score, _, _, sid in candidates:
                        if score == best_score:
                            out.append(sid)
        return out

    def _resolve_label(self, label: str, hint: str = "",
                       ref_stop: str | None = None) -> list[str]:
        raw = str(label or "").strip()
        if not raw:
            return []
        raw = raw.replace("\xa0", " ").strip()
        # Split comma-separated alternatives, but keep station names with commas? None here.
        parts = [p.strip() for p in raw.split(",") if p.strip()]
        out: list[str] = []
        ref = self.stops.get(ref_stop) if ref_stop else None
        for part in parts:
            p = part.strip()
            if not p:
                continue
            # Normalize line prefix, including forms like M1Yenikapı.
            m = re.match(r"^(M11|M1A|M1B|M1|M2|M3|M4|M5|M6|M7|M8|M9|TF1|TF2|T1|T2|T3|T4|T5|T6|F1|F2|F3|F4|Marmaray\d?|Metrobüs|Nostaljik Tramvay|Tarihi Tünel|Şehir Hatları|Şehirhatları|Deniz Otobüsleri|Gezi Tekneleri)\s*(.*)$",
                         p, re.I)
            if m:
                line_code = m.group(1).strip()
                station = m.group(2).strip()
                lc = norm_text(line_code)
                if lc in {"SEHIR HATLARI", "SEHIRHATLARI", "DENIZ OTOBUSLERI", "GEZI TEKNELERI"}:
                    # Match ferry stops at the hint pier, not by operator code.
                    target = station or hint
                    if target:
                        out.extend(self._resolve_line_station("Şehir Hatları", target, ref_stop))
                    continue
                if lc == "TARIHI TUNEL":
                    targets = [station or "Tünel"]
                elif lc == "NOSTALJIK TRAMVAY":
                    targets = [station or hint]
                    if not station and "Tünel" not in targets:
                        targets.append("Tünel")
                else:
                    targets = [station or hint]
                for target in targets:
                    if not target:
                        continue
                    ids = self._resolve_line_station(line_code, target, ref_stop)
                    if ids:
                        out.extend(ids)
                        break
                continue
            # No recognized prefix: try a station-name match across rail/ferry/metrobus.
            if hint:
                out.extend(self._resolve_line_station("Şehir Hatları", p, ref_stop))
            for code, line in self.lines.items():
                if line["mode"] not in {"metro", "marmaray", "tram", "funicular", "cable_car", "ferry", "metrobus"}:
                    continue
                for sid in set(self._stops_on_line(code)):
                    st = self.stops.get(sid)
                    if not st or name_score(st["name"], p) < 70:
                        continue
                    if line["mode"] == "ferry" and ref:
                        d = haversine_m(ref["lat"], ref["lon"], st["lat"], st["lon"])
                        if d > 1500:
                            continue
                    out.append(sid)
        # Deduplicate.
        return list(dict.fromkeys(out))

    def load_official_transfers(self) -> None:
        path = self.raw / "rail_transfers.xlsx"
        if not path.exists() or load_workbook is None:
            self.warnings.append("Official rail transfer XLSX missing or openpyxl unavailable.")
            return
        self.raw_paths["rail_transfers.xlsx"] = path
        wb = load_workbook(path, read_only=True, data_only=True)
        ws = wb.active
        rows = list(ws.iter_rows(values_only=True))
        source_url = SOURCE_DEFS["rail_transfers_xlsx"]["url"]
        pairs = 0
        for row in rows[1:]:
            if not row or len(row) < 3:
                continue
            from_label = str(row[1] or "").strip()
            to_label = str(row[2] or "").strip()
            if not from_label or not to_label:
                continue
            # Derive a station hint from the from label for generic ferry targets.
            m = re.match(r"^(M11|M1A|M1B|M1|M2|M3|M4|M5|M6|M7|M8|M9|TF1|TF2|T1|T2|T3|T4|T5|T6|F1|F2|F3|F4|Marmaray\d?|Metrobüs)\s*(.*)$",
                         from_label, re.I)
            hint = m.group(2).strip() if m else from_label
            from_ids = self._resolve_label(from_label, hint)
            if not from_ids:
                self.warnings.append(f"Unresolved official transfer (from): {from_label!r} -> {to_label!r}")
                continue
            resolved_any = False
            for a in from_ids:
                to_ids = self._resolve_label(to_label, hint, ref_stop=a)
                for b in to_ids:
                    if a != b:
                        self.add_transfer_pair(a, b, source_url, "rail_transfers_xlsx",
                                               note="Resmî raylı sistem aktarma listesi")
                        pairs += 1
                        resolved_any = True
            if not resolved_any:
                self.warnings.append(f"Unresolved official transfer (to): {from_label!r} -> {to_label!r}")
        self.warnings.append(f"Official transfers: {pairs} directed pairs.")
        wb.close()

    def load_curated_bus_rail(self) -> None:
        path = self.repo / "data" / "network" / "curated_bus_rail.json"
        if not path.exists():
            return
        self.raw_paths["data/network/curated_bus_rail.json"] = path
        with path.open("r", encoding="utf-8") as f:
            data = json.load(f)
        for item in data.get("transfers", []):
            rail_line = str(item.get("rail_line") or "").strip()
            rail_station = str(item.get("rail_station") or "").strip()
            bus_name = str(item.get("bus_name") or "").strip()
            source_url = str(item.get("source_url") or "").strip()
            note = str(item.get("note") or "Küratörlü otobüs-raylı sistem aktarması")
            rail_ids = self._resolve_line_station(rail_line, rail_station)
            if not rail_ids:
                self.warnings.append(f"Curated bus-rail: rail stop not found {rail_line} {rail_station}")
                continue
            # Resolve bus stops by name, within 700 m of the rail stop.
            rail = self.stops.get(rail_ids[0])
            if not rail:
                continue
            bus_ids = []
            for sid, st in self.stops.items():
                if not sid.startswith("IETT:"):
                    continue
                if name_score(st["name"], bus_name) < 70:
                    continue
                d = haversine_m(rail["lat"], rail["lon"], st["lat"], st["lon"])
                if d <= 700:
                    bus_ids.append((d, sid))
            bus_ids.sort()
            for d, sid in bus_ids[:4]:
                for rid in rail_ids:
                    self.add_transfer_pair(sid, rid, source_url, "curated_bus_rail",
                                           note=note)
        self.warnings.append(f"Curated bus-rail transfers: {len(data.get('transfers', []))} hubs.")

    def generate_candidate_transfers(self) -> None:
        # Name+proximity candidates are written for human review only; never used in routing.
        rail_stops = [sid for sid, st in self.stops.items() if any(m in {"metro", "marmaray", "tram", "funicular", "cable_car"} for m in st["modes"])]
        bus_stops = [sid for sid in self.stops if sid.startswith("IETT:")]
        for rid in rail_stops:
            rail = self.stops[rid]
            for bid in bus_stops:
                bus = self.stops[bid]
                if name_score(bus["name"], rail["name"]) < 70:
                    continue
                d = haversine_m(rail["lat"], rail["lon"], bus["lat"], bus["lon"])
                if d <= 450:
                    self.candidate_transfers.append({
                        "rail_stop": rid, "rail_name": rail["name"],
                        "bus_stop": bid, "bus_name": bus["name"],
                        "distance_m": round(d, 1),
                        "reason": "name_and_proximity_only_not_verified",
                    })
        # Deduplicate and cap.
        seen = set()
        uniq = []
        for c in self.candidate_transfers:
            key = (c["rail_stop"], c["bus_stop"])
            if key in seen:
                continue
            seen.add(key)
            uniq.append(c)
        self.candidate_transfers = uniq[:5000]
        self.warnings.append(f"Unverified bus-rail candidates: {len(self.candidate_transfers)} (not used in routing).")

    # ---- 7) Desensiz hatların sınıflandırılması -------------------------
    def build_no_pattern_audit(self) -> None:
        """Desen üretilemeyen İETT hatlarını veri kaynaklı nedene göre ayırır.

        Bir GTFS route kaydının varlığı hattın aktif olduğunu kanıtlamaz; burada
        trips.txt ve stop_times gerçekten kontrol edilir.
        """
        used = {p["line"] for p in self.patterns}
        audit = []
        for line_id in sorted(self.lines):
            if line_id in used:
                continue
            line = self.lines[line_id]
            if line.get("source_id") != "iett_gtfs_2026":
                continue
            code = line["code"]
            rids = self.route_ids_by_code.get(code, [])
            trips = sum(self.route_trip_counts.get(rid, 0) for rid in rids)
            if not rids:
                reason = "no_gtfs_route_record"
            elif trips == 0:
                reason = "route_record_without_any_trip"
            else:
                reason = "trips_without_usable_stop_sequence"
            audit.append({
                "line": line_id,
                "code": code,
                "name": line.get("name", ""),
                "mode": line.get("mode", ""),
                "reason": reason,
                "gtfs_routes": len(rids),
                "gtfs_trips": trips,
                "routable": False,
                "source_id": "iett_gtfs_2026",
            })
        self.no_pattern_audit = audit
        reasons = Counter(a["reason"] for a in audit)
        self.warnings.append(
            "Lines without a service pattern: " + str(len(audit)) + " " + str(dict(sorted(reasons.items())))
        )

    # ---- 8) Çıktı ------------------------------------------------------
    def build(self, out_dir: Path) -> None:
        self.load_iett_stops()
        self.load_iett_routes()
        # 2024 GTFS must be loaded before Metro API so edge-time lookup is ready.
        self.load_public_gtfs_2024()
        self.load_metro_api()
        self.load_curated_lines()
        self.enrich_rail_schedules_from_gtfs_2024()
        self.load_official_transfers()
        self.load_curated_bus_rail()
        self.generate_candidate_transfers()
        self.build_no_pattern_audit()
        self.write_outputs(out_dir)

    def write_outputs(self, out_dir: Path) -> None:
        out_dir.mkdir(parents=True, exist_ok=True)
        # Sort and index.
        stop_ids = sorted(self.stops)
        stop_index = {sid: i for i, sid in enumerate(stop_ids)}
        line_ids = sorted(self.lines)
        line_index = {lid: i for i, lid in enumerate(line_ids)}
        # Remove patterns referencing unknown lines/stops.
        clean_patterns = []
        for p in self.patterns:
            if p.get("line") not in line_index:
                continue
            if any(s not in stop_index for s in p.get("stops", [])):
                continue
            clean_patterns.append(p)
        clean_patterns.sort(key=lambda p: p["id"])
        # Transfers.
        transfers = []
        for key, t in self.transfers.items():
            if t["from"] not in stop_index or t["to"] not in stop_index:
                continue
            if not t.get("verified", False):
                continue
            transfers.append(t)
        transfers.sort(key=lambda t: (t["from"], t["to"], t["kind"]))
        # Coverage.
        mode_counts = Counter(self.lines[lid]["mode"] for lid in line_ids)
        stop_modes = Counter()
        for sid in stop_ids:
            for m in self.stops[sid]["modes"]:
                stop_modes[m] += 1
        audit_reasons = Counter(a["reason"] for a in self.no_pattern_audit)
        rail_schedule_lines = sorted({
            self.lines[p["line"]]["code"] for p in clean_patterns
            if "rail_schedule" in str(p.get("time_basis") or "")
        })
        coverage = {
            "lines": len(line_ids),
            "stops": len(stop_ids),
            "patterns": len(clean_patterns),
            "transfers": len(transfers),
            "verified_transfers": len(transfers),
            "candidate_transfers_not_used": len(self.candidate_transfers),
            "lines_by_mode": dict(sorted(mode_counts.items())),
            "stops_by_mode": dict(sorted(stop_modes.items())),
            "sources": sorted(self.sources_used),
            "lines_without_pattern": len(self.no_pattern_audit),
            "lines_without_pattern_by_reason": dict(sorted(audit_reasons.items())),
            "patterns_service_valid": sum(1 for p in clean_patterns if p.get("service_valid", True)),
            "stops_in_patterns": len({s for p in clean_patterns for s in p.get("stops", [])}),
            "service_reference_date": self.reference_date,
            "rail_schedule_lines": rail_schedule_lines,
            "rail_schedule_patterns": sum(
                1 for p in clean_patterns if "rail_schedule" in str(p.get("time_basis") or "")
            ),
        }
        limitations = [
            "IETT GTFS 2026 covers bus and metrobus. Non-timepoint stop times are interpolated from timepoints using straight-line distances; these are estimates.",
            "M1A, M1B, M2 (main line and Seyrantepe shuttle), T1, T4 and F1 rail timetables (trips, first/last departure, weekday/weekend headways) come from the licensed 2024 public transport GTFS snapshot. They are dated, not 2026, and are marked Gtfs2024Stale. Lines whose 2026 topology no longer matches the 2024 stop sequence or service level (M3, M4, M5, M7, M9, T3), whose stop names cannot be matched unambiguously (M6), or that have fewer than 10 trips in the snapshot (M8) are left without a timetable rather than approximated.",
            "Metro İstanbul API station order is source order, not independently validated topology. Same-named stations are kept as separate stop records.",
            "M11, T2 and T6 station lists and coordinates are curated from Wikipedia/OSM Nominatim; M11 includes the 20 June 2026 Halkalı extension. Coordinates are not platform geometry.",
            "Marmaray and ferry schedules/geometry come from the 2024 public transport GTFS snapshot; they are dated and not current.",
            "Regular bus–rail transfers are not inferred from name or proximity. Only the official rail/metrobus/ferry transfer list and a small curated bus-rail hub list are used in routing. Candidate bus-rail pairs are written separately for review.",
            "Walking distances are straight-line estimates multiplied by 1.15; no street-network walking routing is implemented.",
            "Accessibility data is insufficient for accessible routing; the mode is disabled rather than guessed.",
            "No live status, real-time arrivals, fares, or vehicle positions are included.",
            "Bus geometry uses official IETT route geometry where the GTFS route_code matches GUZERGAH_KODU; otherwise stop-to-stop polylines are used and labelled stop_polyline.",
            "The İETT GTFS feed has no shapes.txt; official bus geometry comes only from the separate İETT Hat Güzergâhları GeoJSON dataset, matched by route_code == GUZERGAH_KODU.",
            "The geometry dataset contains only LineString features (no MultiLineString), so no geometry part is discarded; the importer joins MultiLineString parts end-to-end if a future release introduces them.",
            "299 İETT route_short_name values have route records but zero trips in trips.txt and therefore no service pattern; they are listed in no_pattern_lines.json and are not routable.",
            "The GTFS feed has no calendar_dates.txt, so service validity is the weekly calendar only: service_id 0/6/7 valid 2026-03-16..2026-12-31.",
            "OSM raster tiles and OSM-derived coordinates require OpenStreetMap/ODbL attribution.",
        ]
        generated_at = self.generated_at or max(
            (utc_from_mtime(p) for p in self.raw_paths.values() if p.exists()), default="1970-01-01T00:00:00Z"
        )
        network = {
            "schema": SCHEMA,
            "generated_at": generated_at,
            "attribution": "İBB Açık Veri Lisansı · Metro İstanbul · İETT · TCDD · Şehir Hatları · © OpenStreetMap contributors (ODbL)",
            "coverage": coverage,
            "limitations": limitations,
            "lines": [
                {
                    **{k: v for k, v in self.lines[lid].items() if k not in {"headway_sec", "travel_time_sec"}},
                    "headway_sec": self.lines[lid].get("headway_sec"),
                    "travel_time_sec": self.lines[lid].get("travel_time_sec"),
                }
                for lid in line_ids
            ],
            "stops": [
                {
                    "id": sid,
                    "name": self.stops[sid]["name"],
                    "code": self.stops[sid]["code"],
                    "district": self.stops[sid]["district"],
                    "lat": self.stops[sid]["lat"],
                    "lon": self.stops[sid]["lon"],
                    "modes": sorted(self.stops[sid]["modes"]),
                    "lines": sorted(line_index[l] for l in self.stops[sid]["lines"] if l in line_index),
                    "source_id": self.stops[sid]["source_id"],
                    "source_url": self.stops[sid]["source_url"],
                    "accessible": self.stops[sid].get("accessible"),
                }
                for sid in stop_ids
            ],
            "patterns": [
                {
                    **p,
                    "line": line_index[p["line"]],
                    "stops": [stop_index[s] for s in p["stops"]],
                    "shape": p.get("shape", []),
                    "edge_sec": p.get("edge_sec", []),
                }
                for p in clean_patterns
            ],
            "transfers": [
                {
                    **t,
                    "from": stop_index[t["from"]],
                    "to": stop_index[t["to"]],
                }
                for t in transfers
            ],
        }
        network_path = out_dir / "network.json"
        with network_path.open("w", encoding="utf-8", newline="\n") as f:
            json.dump(network, f, ensure_ascii=False, separators=(",", ":"), sort_keys=True)
            f.write("\n")
        # Candidate transfers for human review.
        cand_path = out_dir / "candidate_transfers.json"
        with cand_path.open("w", encoding="utf-8", newline="\n") as f:
            json.dump({
                "schema": "rotaist.transit.candidate_transfers.v1",
                "generated_at": generated_at,
                "note": "Name+proximity candidates only. NOT verified and NOT used by the router.",
                "candidates": self.candidate_transfers,
            }, f, ensure_ascii=False, indent=2, sort_keys=True)
            f.write("\n")
        # Desen üretilemeyen hatlar (denetim kaydı, rotalamada kullanılmaz).
        audit_path = out_dir / "no_pattern_lines.json"
        with audit_path.open("w", encoding="utf-8", newline="\n") as f:
            json.dump({
                "schema": "rotaist.transit.no_pattern_lines.v1",
                "generated_at": generated_at,
                "source_id": "iett_gtfs_2026",
                "reference_date": self.reference_date,
                "note": ("GTFS route kaydı bulunan ancak geçerli trips/stop_times üretmeyen "
                         "hatlar. Rotalanabilir değildir; zorla doldurulmaz."),
                "count": len(self.no_pattern_audit),
                "lines": self.no_pattern_audit,
            }, f, ensure_ascii=False, indent=2, sort_keys=True)
            f.write("\n")
        # Manifest.
        source_records = []
        for sid in sorted(self.sources_used):
            src = dict(SOURCE_DEFS.get(sid, {"name": sid, "provider": "", "url": "", "license": "", "license_url": ""}))
            files = []
            for rel, p in sorted(self.raw_paths.items()):
                if not p.exists():
                    continue
                # Attach files to the source that owns them; keep the manifest simple by listing all under each relevant source.
                if sid in {"iett_gtfs_2026", "iett_route_geometry_2026", "iett_stops_2026"} and rel in {
                    "agency1.csv", "stops1.csv", "routes1.csv", "trips1.csv", "calendar1.csv",
                    "stop_times1_full/stop_times.txt", "iett_stops.geojson", "iett_routes.geojson",
                }:
                    files.append({"path": rel, "bytes": p.stat().st_size, "sha256": sha256_file(p)})
                elif sid == "metro_api_2026" and rel in {"data/geodata/metro_station_records.json"}:
                    files.append({"path": rel, "bytes": p.stat().st_size, "sha256": sha256_file(p)})
                elif sid == "metro_lines_api_2026" and rel in {"metro_lines.json"}:
                    files.append({"path": rel, "bytes": p.stat().st_size, "sha256": sha256_file(p)})
                elif sid == "public_transport_gtfs_2024" and rel in {
                    "routes2.csv", "stops2.csv", "trips2.csv", "stop_times2.csv", "shapes2.csv", "agency2.csv", "calendar2.csv",
                }:
                    files.append({"path": rel, "bytes": p.stat().st_size, "sha256": sha256_file(p)})
                elif sid == "rail_transfers_xlsx" and rel == "rail_transfers.xlsx":
                    files.append({"path": rel, "bytes": p.stat().st_size, "sha256": sha256_file(p)})
                elif sid == "curated_lines_2026" and rel == "data/network/curated_lines.json":
                    files.append({"path": rel, "bytes": p.stat().st_size, "sha256": sha256_file(p)})
            src["files"] = files
            src["retrieved_at"] = max((utc_from_mtime(p) for p in self.raw_paths.values() if p.exists()), default="1970-01-01T00:00:00Z")
            source_records.append(src)
        manifest = {
            "schema": MANIFEST_SCHEMA,
            "generated_at": generated_at,
            "network_file": "network.json",
            "network_bytes": network_path.stat().st_size,
            "network_sha256": sha256_file(network_path),
            "sources": source_records,
            "coverage": coverage,
            "service_reference_date": self.reference_date,
            "service_calendar": {
                sid: {**c, "active_on_reference_date": self.service_active_by_id.get(sid, False)}
                for sid, c in sorted(self.service_calendar.items())
            },
            "gtfs_validation": dict(sorted(self.gtfs_stats.items())),
            "expired_patterns_not_routable": self.expired_patterns,
            "limitations": limitations,
            "warnings": self.warnings,
        }
        manifest_path = out_dir / "manifest.json"
        with manifest_path.open("w", encoding="utf-8", newline="\n") as f:
            json.dump(manifest, f, ensure_ascii=False, indent=2, sort_keys=True)
            f.write("\n")
        print(f"Wrote {network_path} ({network_path.stat().st_size:,} bytes)", file=sys.stderr)
        print(f"Wrote {manifest_path} ({manifest_path.stat().st_size:,} bytes)", file=sys.stderr)
        print(json.dumps(coverage, ensure_ascii=False, indent=2), file=sys.stderr)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--raw-dir", default=os.path.join(os.environ.get("TEMP", "."), "rotaist_gtfs"))
    ap.add_argument("--repo", default=str(Path(__file__).resolve().parents[1]))
    ap.add_argument("--out-dir", default=None)
    ap.add_argument("--generated-at", default=None)
    ap.add_argument("--reference-date", default=None,
                    help="Servis geçerliliğinin değerlendirildiği tarih (YYYY-MM-DD). Varsayılan: bugün.")
    args = ap.parse_args()
    raw = Path(args.raw_dir)
    repo = Path(args.repo)
    out = Path(args.out_dir) if args.out_dir else repo / "data" / "network"
    if ijson is None:
        print(f"ijson required: {_IJSON_IMPORT_ERROR}", file=sys.stderr)
        return 2
    builder = NetworkBuilder(raw, repo, args.generated_at, args.reference_date)
    try:
        builder.build(out)
    except Exception as exc:
        print(f"IMPORT FAILED: {exc}", file=sys.stderr)
        raise
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
