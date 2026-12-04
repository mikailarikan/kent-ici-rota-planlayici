#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
MOOVIT-IST — İstanbul çok modlu yolculuk planlayıcı
====================================================
Motor    : RAPTOR (Round-bAsed Public Transit Optimized Router) + yürüme grafiği
Alternatif: (varış saati, aktarma sayısı) Pareto kümesi
Veri     : ist_network.py (çekirdek)  +  GTFS (tam ağ, otobüsler dahil)
Arayüz   : CLI + Flask/Leaflet web

KULLANIM
  python moovit_ist.py stats
  python moovit_ist.py plan "Yenikapı" "Sabiha Gökçen" --time 08:30
  python moovit_ist.py board "Taksim" --time 09:00
  python moovit_ist.py line M2
  python moovit_ist.py stop "Yenikapı"
  python moovit_ist.py index --out durak_hat_indeksi.csv
  python moovit_ist.py export --format graphml --out ag.graphml
  python moovit_ist.py web --port 8000
  python moovit_ist.py web --gtfs iett_gtfs.zip --date 2026-11-24
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import os
import re
import sys
import zipfile
from bisect import bisect_left
from collections import defaultdict
from dataclasses import dataclass, field
from datetime import date, datetime, timedelta

import ist_network as D

INF = float("inf")
WALK_SPEED = 1.2          # m/s
MAX_TRANSFER_M = 400      # GTFS otomatik aktarma yarıçapı


# ══════════════════════════════════════════════════════════ YARDIMCILAR
_TR = {"ı": "i", "İ": "i", "ş": "s", "Ş": "s", "ğ": "g", "Ğ": "g",
       "ü": "u", "Ü": "u", "ö": "o", "Ö": "o", "ç": "c", "Ç": "c",
       "â": "a", "î": "i", "û": "u"}


def norm(s: str) -> str:
    s = "".join(_TR.get(c, c) for c in str(s)).lower()
    return re.sub(r"[^a-z0-9]+", " ", s).strip()


def t2s(s: str) -> int:
    """'08:30' -> 30600 sn"""
    s = str(s).strip()
    p = s.split(":")
    h, m = int(p[0]), int(p[1]) if len(p) > 1 else 0
    sec = int(p[2]) if len(p) > 2 else 0
    return h * 3600 + m * 60 + sec


def s2t(x: float) -> str:
    if x is None or x == INF:
        return "--:--"
    x = int(round(x))
    return f"{(x // 3600) % 24:02d}:{(x % 3600) // 60:02d}"


def dur(dk: float) -> str:
    dk = int(round(dk / 60.0))
    if dk < 60:
        return f"{dk} dk"
    return f"{dk // 60} sa {dk % 60:02d} dk"


def hav(a1, o1, a2, o2) -> float:
    """Haversine metre"""
    R, p = 6371000.0, math.pi / 180
    dlat, dlon = (a2 - a1) * p, (o2 - o1) * p
    h = math.sin(dlat / 2) ** 2 + math.cos(a1 * p) * math.cos(a2 * p) * math.sin(dlon / 2) ** 2
    return 2 * R * math.asin(min(1.0, math.sqrt(h)))


# ══════════════════════════════════════════════════════════ VERİ MODELİ
@dataclass
class Stop:
    id: str
    name: str
    lat: float | None = None
    lon: float | None = None
    change: int = D.DEFAULT_CHANGE
    routes: list = field(default_factory=list)   # [(route_idx, pos)]
    lines: set = field(default_factory=set)
    modes: set = field(default_factory=set)

    @property
    def pt(self):
        return [self.lat, self.lon] if self.lat is not None else None


@dataclass
class Trip:
    id: str
    arr: list
    dep: list


@dataclass
class Route:
    idx: int
    line: str
    dir: int
    name: str
    mode: str
    color: str
    op: str
    stops: list
    trips: list = field(default_factory=list)
    _cache: dict = field(default_factory=dict, repr=False)
    _keys: dict = field(default_factory=dict, repr=False)

    def trip_from(self, pos: int, t: float):
        """pos durağında t anından sonra kalkan en erken sefer"""
        if pos not in self._cache:
            pairs = sorted((tr.dep[pos], i) for i, tr in enumerate(self.trips))
            self._cache[pos] = pairs
            self._keys[pos] = [x[0] for x in pairs]
        j = bisect_left(self._keys[pos], t)
        if j >= len(self._cache[pos]):
            return None
        return self.trips[self._cache[pos][j][1]]


@dataclass
class Label:
    stop: str
    arr: float
    ntrips: int
    parent: object
    kind: str          # source | transit | walk
    payload: dict


# ══════════════════════════════════════════════════════════ AĞ
class Network:
    def __init__(self):
        self.stops: dict[str, Stop] = {}
        self.routes: list[Route] = []
        self.transfers: dict[str, list] = defaultdict(list)
        self.line_meta: dict[str, dict] = {}
        self.warnings: list[str] = []
        self.day = "weekday"

    # ---------- durak ----------
    def add_stop(self, sid, name=None, lat=None, lon=None):
        if sid in self.stops:
            s = self.stops[sid]
            if lat is not None and s.lat is None:
                s.lat, s.lon = lat, lon
            return s
        s = Stop(sid, name or sid.replace("_", " ").title(), lat, lon)
        s.change = D.HUB_PENALTY.get(sid, D.DEFAULT_CHANGE)
        self.stops[sid] = s
        return s

    # ---------- hat ----------
    def add_line(self, ln, day="weekday"):
        mode = ln["mode"]
        md = D.MODES.get(mode, D.MODES["otobus"])
        ids = ln["stops"]
        n = len(ids)
        if n < 2:
            return
        segs = list(ln.get("min", []))
        want = n - 1
        if len(segs) != want:
            self.warnings.append(
                f"{ln['id']}: {n} durak ama {len(segs)} segment -> eksikler {md['seg']} dk ile dolduruldu")
            segs = (segs + [md["seg"]] * want)[:want]
        segs = [int(round(float(x) * 60)) for x in segs]
        dwell = int(ln.get("dwell", md["dwell"]))

        for sid in ids:
            meta = D.STOPS.get(sid)
            if meta:
                self.add_stop(sid, meta[0], meta[1], meta[2])
            else:
                self.add_stop(sid)
                self.warnings.append(f"{ln['id']}: '{sid}' STOPS'ta yok, koordinatsız eklendi")

        self.line_meta[ln["id"]] = {
            "id": ln["id"], "ad": ln["ad"], "mode": mode, "color": ln["color"],
            "op": ln.get("op", ""), "stops": ids, "notu": ln.get("notu", ""),
            "hw": ln.get("hw", (10, 15, 20)), "span": ln.get("span", ("06:00", "23:00")),
            "segs": segs, "dwell": dwell,
        }

        dirs = [(0, ids, segs)]
        if ln.get("rev", True) and not ln.get("loop", False):
            dirs.append((1, list(reversed(ids)), list(reversed(segs))))

        for di, sids, sg in dirs:
            r = Route(len(self.routes), ln["id"], di,
                      f"{ln['id']} → {self.stops[sids[-1]].name}",
                      mode, ln["color"], ln.get("op", ""), sids)
            r.trips = self._gen_trips(ln, sids, sg, dwell, di, day)
            self.routes.append(r)

    def _gen_trips(self, ln, sids, segs, dwell, di, day):
        n = len(sids)
        first, last = ln.get("span", ("06:00", "23:00"))
        t, end = t2s(first), t2s(last)
        if end <= t:
            end += 24 * 3600
        hw = ln.get("hw", (10, 15, 20))
        out, k = [], 0
        while t <= end and k < 4000:
            arr = [0] * n
            dep = [0] * n
            arr[0] = dep[0] = t
            for i in range(1, n):
                arr[i] = dep[i - 1] + segs[i - 1]
                dep[i] = arr[i] + dwell
            out.append(Trip(f"{ln['id']}_{di}_{k}", arr, dep))
            t += int(round(self._hw(hw, t, day) * 60))
            k += 1
        return out

    @staticmethod
    def _hw(hw, t, day):
        peak, off, night = hw
        h = (t % 86400) / 3600.0
        if h < 6.5 or h >= 23:
            return night
        if day != "weekday":
            return off
        if 7 <= h < 10 or 16.5 <= h < 20:
            return peak
        return off

    # ---------- aktarma ----------
    def add_transfer(self, a, b, sec):
        if a == b or a not in self.stops or b not in self.stops:
            return
        if all(x[0] != b for x in self.transfers[a]):
            self.transfers[a].append((b, int(sec)))
        if all(x[0] != a for x in self.transfers[b]):
            self.transfers[b].append((a, int(sec)))

    def build_transfers_from_table(self):
        for a, b, m, mn, *_ in D.TRANSFERS:
            if a not in self.stops or b not in self.stops:
                self.warnings.append(f"Aktarma atlandı (durak yok): {a} ↔ {b}")
                continue
            self.add_transfer(a, b, int(mn * 60))

    def build_transfers_spatial(self, radius=MAX_TRANSFER_M, max_per_stop=12):
        """GTFS sonrası: ızgara + haversine + isim benzerliği"""
        cell = 0.005
        grid = defaultdict(list)
        for s in self.stops.values():
            if s.lat is None:
                continue
            grid[(int(s.lat / cell), int(s.lon / cell))].append(s)
        for (gx, gy), items in grid.items():
            cand = list(items)
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    if dx or dy:
                        cand += grid.get((gx + dx, gy + dy), [])
            for s in items:
                near = []
                for o in cand:
                    if o.id == s.id:
                        continue
                    d = hav(s.lat, s.lon, o.lat, o.lon)
                    if d <= radius:
                        na, nb = set(norm(s.name).split()), set(norm(o.name).split())
                        bonus = 0 if (na & nb) else 120   # isim benzemiyorsa ceza
                        near.append((d, o.id, int(d / WALK_SPEED) + bonus))
                near.sort()
                for d, oid, sec in near[:max_per_stop]:
                    self.add_transfer(s.id, oid, sec)

    # ---------- indeks ----------
    def finalize(self):
        for s in self.stops.values():
            s.routes, s.lines, s.modes = [], set(), set()
        for r in self.routes:
            for i, sid in enumerate(r.stops):
                s = self.stops[sid]
                s.routes.append((r.idx, i))
                s.lines.add(r.line)
                s.modes.add(r.mode)
        for s in self.stops.values():
            s.routes.sort(key=lambda x: x[1])

    # ---------- arama ----------
    def search(self, q, limit=12):
        nq = norm(q)
        if not nq:
            return []
        toks = nq.split()
        res = []
        for s in self.stops.values():
            ns = norm(s.name)
            if nq == ns:
                sc = 1000
            elif ns.startswith(nq):
                sc = 700
            elif nq in ns:
                sc = 500
            elif all(t in ns for t in toks):
                sc = 350
            else:
                hit = sum(1 for t in toks if t in ns)
                if not hit:
                    continue
                sc = 100 * hit / len(toks)
            sc += min(len(s.lines), 12) * 3      # büyük hub'lar öne
            res.append((sc, s))
        res.sort(key=lambda x: (-x[0], x[1].name))
        return [s for _, s in res[:limit]]

    def resolve(self, text, radius=1200, max_access=1800):
        """'Taksim' veya '41.03,28.98' -> (etiket, nokta, {durak: erişim_sn})"""
        text = text.strip()
        m = re.match(r"^\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)\s*$", text)
        if m:
            la, lo = float(m.group(1)), float(m.group(2))
            acc = {}
            for s in self.stops.values():
                if s.lat is None:
                    continue
                d = hav(la, lo, s.lat, s.lon)
                if d <= radius:
                    sec = int(d / WALK_SPEED)
                    if sec <= max_access:
                        acc[s.id] = sec
            if not acc:
                raise ValueError(f"{radius} m içinde durak yok: {text}")
            best = sorted(acc.items(), key=lambda x: x[1])[:25]
            return (f"({la:.4f}, {lo:.4f})", [la, lo], dict(best))
        hits = self.search(text, 1)
        if not hits:
            raise ValueError(f"Durak bulunamadı: {text}")
        s = hits[0]
        return (s.name, s.pt, {s.id: 0})

    # ---------- istatistik ----------
    def stats(self):
        bymode = defaultdict(int)
        for lm in self.line_meta.values():
            bymode[lm["mode"]] += 1
        ntrip = sum(len(r.trips) for r in self.routes)
        nconn = sum(len(r.trips) * (len(r.stops) - 1) for r in self.routes)
        ntr = sum(len(v) for v in self.transfers.values()) // 2
        multi = [s for s in self.stops.values() if len(s.lines) > 1]
        return {
            "durak": len(self.stops), "hat": len(self.line_meta),
            "yonlu_rota": len(self.routes), "sefer": ntrip, "baglanti": nconn,
            "aktarma_kenari": ntr, "cok_hatli_durak": len(multi),
            "modlar": dict(bymode), "uyarilar": self.warnings,
        }


# ══════════════════════════════════════════════════════════ RAPTOR
def raptor(net: Network, sources: dict, targets: dict, depart: int, max_rounds=6):
    best, labels = {}, {}
    for sid, w in sources.items():
        t = depart + w
        lab = Label(sid, t, 0, None, "source", {"walk": w})
        if t < best.get(sid, INF):
            best[sid], labels[sid] = t, lab

    target_best = INF
    snaps = []
    for q, eg in targets.items():
        if q in best and best[q] + eg < target_best:
            target_best = best[q] + eg
            snaps.append((0, q, labels[q], target_best))

    marked = set(sources)
    for k in range(1, max_rounds + 1):
        prev_t, prev_l = dict(best), dict(labels)

        # 1) Taranacak rotalar
        Q = {}
        for p in marked:
            for ri, pos in net.stops[p].routes:
                if ri not in Q or pos < Q[ri]:
                    Q[ri] = pos

        improved = {}
        # 2) Rota taraması
        for ri, pos0 in Q.items():
            r = net.routes[ri]
            cur, cur_lab, cur_pos = None, None, -1
            for pos in range(pos0, len(r.stops)):
                p = r.stops[pos]
                if cur is not None:
                    a = cur.arr[pos]
                    if a < best.get(p, INF) and a + targets.get(p, 0) < target_best:
                        lab = Label(p, a, k, cur_lab, "transit",
                                    {"route": ri, "trip": cur, "bpos": cur_pos, "apos": pos})
                        best[p], labels[p], improved[p] = a, lab, lab
                        if p in targets:
                            target_best = min(target_best, a + targets[p])
                tp = prev_t.get(p, INF)
                if tp < INF:
                    ready = tp + net.stops[p].change
                    if cur is None or ready < cur.dep[pos]:
                        cand = r.trip_from(pos, ready)
                        if cand is not None and (cur is None or cand.dep[pos] < cur.dep[pos]):
                            cur, cur_pos, cur_lab = cand, pos, prev_l[p]

        # 3) Yürüme aktarmaları
        queue = list(improved.items())
        while queue:
            p, _ = queue.pop()
            for q, w in net.transfers.get(p, ()):
                a = best[p] + w
                if a < best.get(q, INF) and a + targets.get(q, 0) < target_best:
                    wl = Label(q, a, k, labels[p], "walk", {"sec": w, "from": p})
                    best[q], labels[q], improved[q] = a, wl, wl
                    queue.append((q, wl))
                    if q in targets:
                        target_best = min(target_best, a + targets[q])

        if not improved:
            break
        marked = set(improved)

        bq, bt, bl = None, INF, None
        for q, eg in targets.items():
            if q in labels and labels[q].arr + eg < bt:
                bt, bq, bl = labels[q].arr + eg, q, labels[q]
        if bl is not None and (not snaps or bt < snaps[-1][3] - 1):
            snaps.append((k, bq, bl, bt))

    return snaps


# ══════════════════════════════════════════════════════════ YOLCULUK
def fare_calc(legs):
    tl = [l for l in legs if l["type"] == "transit"]
    total, mult = 0.0, D.FARE["aktarma_carpan"]
    for i, l in enumerate(tl):
        base = D.FARE["taban"].get(l["mode"], 27.0)
        f = mult[i] if i < len(mult) else mult[-1]
        if l["mode"] == "havaist":
            f = 1.0
        total += base * f
    return round(total, 2)


def build_journey(net, snap, targets, origin, dest, depart):
    k, q, lab, total = snap
    chain = []
    x = lab
    while x:
        chain.append(x)
        x = x.parent
    chain.reverse()

    legs = []
    for L in chain:
        if L.kind == "source":
            w = L.payload["walk"]
            if w > 0:
                legs.append({"type": "walk", "from": origin[0],
                             "to": net.stops[L.stop].name, "sec": w,
                             "path": [origin[1], net.stops[L.stop].pt]})
        elif L.kind == "walk":
            p = L.payload["from"]
            legs.append({"type": "walk", "from": net.stops[p].name,
                         "to": net.stops[L.stop].name, "sec": L.payload["sec"],
                         "path": [net.stops[p].pt, net.stops[L.stop].pt]})
        else:
            r = net.routes[L.payload["route"]]
            tr = L.payload["trip"]
            b, a = L.payload["bpos"], L.payload["apos"]
            sids = r.stops[b:a + 1]
            legs.append({
                "type": "transit", "line": r.line, "mode": r.mode, "color": r.color,
                "op": r.op, "headsign": r.name,
                "from": net.stops[sids[0]].name, "to": net.stops[sids[-1]].name,
                "from_id": sids[0], "to_id": sids[-1],
                "dep": tr.dep[b], "arr": tr.arr[a], "trip_id": tr.id,
                "nstops": a - b,
                "stops": [{"id": s, "ad": net.stops[s].name,
                           "arr": tr.arr[i + b], "dep": tr.dep[i + b],
                           "pt": net.stops[s].pt} for i, s in enumerate(sids)],
                "path": [net.stops[s].pt for s in sids],
            })
    eg = targets[q]
    if eg > 0:
        legs.append({"type": "walk", "from": net.stops[q].name, "to": dest[0],
                     "sec": eg, "path": [net.stops[q].pt, dest[1]]})

    walk = sum(l["sec"] for l in legs if l["type"] == "walk")
    wait, cur = 0, depart
    for l in legs:
        if l["type"] == "walk":
            cur += l["sec"]
            l["start"], l["end"] = cur - l["sec"], cur
        else:
            wait += max(0, l["dep"] - cur)
            cur = l["arr"]
            l["start"], l["end"] = l["dep"], l["arr"]
    nt = sum(1 for l in legs if l["type"] == "transit")
    return {
        "legs": legs, "depart": depart, "arrive": cur,
        "duration": cur - depart, "transfers": max(0, nt - 1), "rides": nt,
        "walk_sec": walk, "wait_sec": wait, "fare": fare_calc(legs),
        "modes": sorted({l["mode"] for l in legs if l["type"] == "transit"}),
        "signature": "|".join(f"{l.get('line')}:{l.get('from_id')}>{l.get('to_id')}"
                              for l in legs if l["type"] == "transit"),
    }


def plan(net, frm, to, depart="08:30", max_rounds=6, max_walk=1800,
         radius=1200, profile="fastest"):
    t0 = t2s(depart)
    o = net.resolve(frm, radius, max_walk)
    d = net.resolve(to, radius, max_walk)
    snaps = raptor(net, o[2], d[2], t0, max_rounds)
    js, seen = [], set()
    for sn in snaps:
        j = build_journey(net, sn, d[2], o, d, t0)
        if j["signature"] in seen or j["walk_sec"] > max_walk:
            continue
        seen.add(j["signature"])
        js.append(j)
    # sadece yürüme
    if o[1] and d[1]:
        dm = hav(o[1][0], o[1][1], d[1][0], d[1][1])
        if dm / WALK_SPEED <= max_walk:
            js.append({"legs": [{"type": "walk", "from": o[0], "to": d[0],
                                 "sec": int(dm / WALK_SPEED), "path": [o[1], d[1]],
                                 "start": t0, "end": t0 + dm / WALK_SPEED}],
                       "depart": t0, "arrive": t0 + dm / WALK_SPEED,
                       "duration": int(dm / WALK_SPEED), "transfers": 0, "rides": 0,
                       "walk_sec": int(dm / WALK_SPEED), "wait_sec": 0, "fare": 0.0,
                       "modes": [], "signature": "WALK"})
    if profile == "fastest":
        js.sort(key=lambda j: (j["duration"], j["transfers"], j["walk_sec"]))
    elif profile == "transfers":
        js.sort(key=lambda j: (j["transfers"], j["duration"], j["walk_sec"]))
    elif profile == "walking":
        js.sort(key=lambda j: (j["walk_sec"], j["duration"]))
    elif profile == "cheap":
        js.sort(key=lambda j: (j["fare"], j["duration"]))
    return {"origin": o[0], "dest": d[0], "requested": t0, "journeys": js}


# ══════════════════════════════════════════════════════════ KALKIŞ PANOSU
def departures(net, stop_q, at="08:30", limit=25):
    hits = net.search(stop_q, 1)
    if not hits:
        raise ValueError("Durak yok: " + stop_q)
    s = hits[0]
    t = t2s(at)
    out = []
    for ri, pos in s.routes:
        r = net.routes[ri]
        if pos >= len(r.stops) - 1:
            continue
        for _ in range(4):
            tr = r.trip_from(pos, t)
            if tr is None:
                break
            out.append({"line": r.line, "mode": r.mode, "color": r.color,
                        "headsign": r.stops[-1] and net.stops[r.stops[-1]].name,
                        "dep": tr.dep[pos], "in": tr.dep[pos] - t, "trip": tr.id})
            t = tr.dep[pos] + 1
        t = t2s(at)
    out.sort(key=lambda x: x["dep"])
    return {"stop": s.name, "id": s.id, "lines": sorted(s.lines),
            "at": t2s(at), "board": out[:limit]}


# ══════════════════════════════════════════════════════════ GTFS YÜKLEYİCİ
def load_gtfs(net: Network, path: str, service_date: str | None = None,
              mode_map: dict | None = None, spatial=True, verbose=True):
    """
    İETT / Metro İstanbul GTFS zip'ini yükle.
    Otobüs hatlarının TAMAMI buradan gelir — elle yazılmaz.
    """
    if not os.path.exists(path):
        raise FileNotFoundError(path)
    Z = zipfile.ZipFile(path)
    names = set(Z.namelist())

    def rd(n):
        if n not in names:
            return []
        import io
        raw = Z.open(n).read().decode("utf-8-sig", "replace")
        return list(csv.DictReader(io.StringIO(raw)))

    stops_r = rd("stops.txt")
    routes_r = rd("routes.txt")
    trips_r = rd("trips.txt")
    st_r = rd("stop_times.txt")
    cal = rd("calendar.txt")
    cald = rd("calendar_dates.txt")
    tr_r = rd("transfers.txt")
    if not st_r:
        raise ValueError("stop_times.txt boş — geçersiz GTFS")

    d = datetime.strptime(service_date, "%Y-%m-%d").date() if service_date else date.today()
    ds = d.strftime("%Y%m%d")
    wd = ["monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"][d.weekday()]
    active = set()
    for c in cal:
        if c.get("start_date", "00000000") <= ds <= c.get("end_date", "99999999") and c.get(wd) == "1":
            active.add(c["service_id"])
    for c in cald:
        if c.get("date") == ds:
            if c.get("exception_type") == "1":
                active.add(c["service_id"])
            else:
                active.discard(c["service_id"])
    if not active and cal:
        active = {c["service_id"] for c in cal}
        if verbose:
            print("⚠️  Takvim eşleşmedi, tüm servisler alındı.")

    rmeta = {r["route_id"]: r for r in routes_r}
    GT = {"0": "tramvay", "1": "metro", "2": "marmaray", "3": "otobus",
          "4": "vapur", "5": "teleferik", "6": "teleferik", "7": "funikuler",
          "11": "otobus", "12": "otobus"}

    for s in stops_r:
        if s.get("location_type", "0") not in ("0", "", None):
            continue
        sid = "g:" + s["stop_id"]
        try:
            la = float(s["stop_lat"]) if s.get("stop_lat") else None
            lo = float(s["stop_lon"]) if s.get("stop_lon") else None
        except ValueError:
            la = lo = None
        net.add_stop(sid, s.get("stop_name") or sid, la, lo)

    valid = {t["trip_id"]: t for t in trips_r if t.get("service_id") in active}
    bytrip = defaultdict(list)
    for row in st_r:
        if row["trip_id"] in valid:
            bytrip[row["trip_id"]].append(row)

    groups = defaultdict(list)
    for tid, rows in bytrip.items():
        rows.sort(key=lambda x: int(x["stop_sequence"]))
        t = valid[tid]
        key = (t["route_id"], t.get("direction_id", "0"), tuple(r["stop_id"] for r in rows))
        groups[key].append((tid, rows))

    added = 0
    for (rid, dirid, seq), trips in groups.items():
        rm = rmeta.get(rid, {})
        rt = str(rm.get("route_type", "3"))
        mode = (mode_map or {}).get(rid) or GT.get(rt, "otobus")
        short = rm.get("route_short_name") or rm.get("route_long_name") or rid
        color = "#" + (rm.get("route_color") or "888888").strip("#")
        sids = ["g:" + x for x in seq]
        r = Route(len(net.routes), str(short), int(dirid or 0),
                  f"{short} → {net.stops[sids[-1]].name}", mode, color,
                  rm.get("agency_id", "GTFS"), sids)
        for tid, rows in trips:
            arr, dep = [], []
            ok = True
            for x in rows:
                a = x.get("arrival_time") or x.get("departure_time")
                b = x.get("departure_time") or a
                if not a or not b:
                    ok = False
                    break
                arr.append(t2s(a))
                dep.append(t2s(b))
            if ok and len(arr) == len(sids):
                r.trips.append(Trip(tid, arr, dep))
        if r.trips:
            r.trips.sort(key=lambda t: t.dep[0])
            net.routes.append(r)
            net.line_meta.setdefault(str(short), {
                "id": str(short), "ad": rm.get("route_long_name", short), "mode": mode,
                "color": color, "op": rm.get("agency_id", "GTFS"), "stops": sids,
                "notu": "GTFS", "hw": (0, 0, 0), "span": ("", ""), "segs": [], "dwell": 0})
            added += 1

    for t in tr_r:
        a, b = "g:" + t["from_stop_id"], "g:" + t["to_stop_id"]
        if a in net.stops and b in net.stops:
            sec = int(t.get("min_transfer_time") or 120)
            net.add_transfer(a, b, sec)

    net.finalize()
    if spatial:
        net.build_transfers_spatial()
    net.finalize()
    if verbose:
        print(f"✔ GTFS: {added} yönlü rota, {len(stops_r)} durak, tarih={d} ({wd})")
    return net


def build_network(gtfs=None, service_date=None, day="weekday", spatial=True):
    net = Network()
    net.day = day
    for ln in D.LINES:
        net.add_line(ln, day)
    net.build_transfers_from_table()
    net.finalize()
    if gtfs:
        load_gtfs(net, gtfs, service_date, spatial=spatial)
    net.finalize()
    return net


# ══════════════════════════════════════════════════════════ ÇIKTI / DIŞA AKTARIM
def print_journey(j, i=None):
    head = f"\n{'─' * 72}\n"
    if i is not None:
        head += f"SEÇENEK {i}  "
    print(head + f"⏱ {dur(j['duration'])}  |  {s2t(j['depart'])} → {s2t(j['arrive'])}  |  "
                 f"{j['transfers']} aktarma  |  yürüme {dur(j['walk_sec'])}  |  "
                 f"bekleme {dur(j['wait_sec'])}  |  ~{j['fare']} ₺")
    for l in j["legs"]:
        if l["type"] == "walk":
            print(f"   🚶 {s2t(l.get('start'))}  {dur(l['sec']):>9}  {l['from']} → {l['to']}")
        else:
            print(f"   🚆 {s2t(l['dep'])}  {l['line']:<12} {l['from']} → {l['to']}")
            print(f"      {s2t(l['arr'])}  {dur(l['arr'] - l['dep']):>9}  "
                  f"{l['nstops']} durak  [{l['mode']}]  {l['headsign']}")
            ara = [s["ad"] for s in l["stops"][1:-1]]
            if ara:
                print("      ↳ " + " · ".join(ara))


def export_index(net, out):
    rows = []
    for s in net.stops.values():
        rows.append({"stop_id": s.id, "durak": s.name,
                     "hat_sayisi": len(s.lines),
                     "hatlar": ", ".join(sorted(s.lines)),
                     "modlar": ", ".join(sorted(s.modes)),
                     "lat": s.lat, "lon": s.lon,
                     "aktarma": ", ".join(net.stops[q].name for q, _ in net.transfers.get(s.id, []))})
    rows.sort(key=lambda r: (-r["hat_sayisi"], r["durak"]))
    with open(out, "w", newline="", encoding="utf-8-sig") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader()
        w.writerows(rows)
    print(f"✔ {len(rows)} durak → {out}")
    print("\nEn çok hatlı 20 durak:")
    for r in rows[:20]:
        print(f"  {r['hat_sayisi']:>2}  {r['durak']:<34} {r['hatlar']}")


def export_graph(net, out, fmt="json"):
    nodes, edges = [], []
    for s in net.stops.values():
        nodes.append({"id": s.id, "name": s.name, "lat": s.lat, "lon": s.lon,
                      "lines": sorted(s.lines), "modes": sorted(s.modes),
                      "change": s.change})
    for r in net.routes:
        for a, b in zip(r.stops, r.stops[1:]):
            edges.append({"source": a, "target": b, "type": "ride",
                          "line": r.line, "mode": r.mode, "weight": 120})
    for a, lst in net.transfers.items():
        for b, w in lst:
            edges.append({"source": a, "target": b, "type": "transfer", "weight": w})
    if fmt == "json":
        json.dump({"nodes": nodes, "edges": edges, "stats": net.stats()},
                  open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    elif fmt == "graphml":
        try:
            import networkx as nx
        except ImportError:
            sys.exit("pip install networkx")
        G = nx.DiGraph()
        for n in nodes:
            G.add_node(n["id"], **{k: str(v) for k, v in n.items()})
        for e in edges:
            G.add_edge(e["source"], e["target"], **{k: str(v) for k, v in e.items() if k not in ("source", "target")})
        nx.write_graphml(G, out)
    elif fmt == "csv":
        with open(out, "w", newline="", encoding="utf-8-sig") as f:
            w = csv.DictWriter(f, fieldnames=["source", "target", "type", "line", "mode", "weight"])
            w.writeheader()
            for e in edges:
                w.writerow({k: e.get(k, "") for k in w.fieldnames})
    print(f"✔ {len(nodes)} düğüm / {len(edges)} kenar → {out}")


# ══════════════════════════════════════════════════════════ WEB ARAYÜZÜ
PAGE = r"""<!doctype html><html lang="tr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Moovit-IST · İstanbul Rota Planlayıcı</title>
<link rel="stylesheet" href="https://unpkg.com/leaflet@1.9.4/dist/leaflet.css"/>
<script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
<style>
*{box-sizing:border-box}body{margin:0;font:14px/1.5 system-ui,Segoe UI,Roboto,sans-serif;background:#0f1420;color:#e8ecf4}
header{padding:12px 18px;background:#161d2e;border-bottom:1px solid #263149;display:flex;gap:16px;align-items:center;flex-wrap:wrap}
header h1{font-size:17px;margin:0;font-weight:700}header .sub{color:#8fa0bf;font-size:12px}
.tabs{display:flex;gap:6px;margin-left:auto}
.tab{padding:6px 14px;border-radius:8px;background:#1e2740;cursor:pointer;font-size:13px;border:1px solid #2c3959}
.tab.on{background:#2f6df6;border-color:#2f6df6}
main{display:flex;height:calc(100vh - 58px)}
#side{width:430px;min-width:340px;overflow:auto;padding:14px;background:#131a29;border-right:1px solid #263149}
#map{flex:1;background:#0b0f18}
label{display:block;font-size:11px;color:#8fa0bf;margin:9px 0 3px;text-transform:uppercase;letter-spacing:.4px}
input,select{width:100%;padding:9px 11px;border-radius:8px;border:1px solid #2c3959;background:#0f1626;color:#e8ecf4;font-size:14px}
input:focus,select:focus{outline:none;border-color:#2f6df6}
.row{display:flex;gap:8px}.row>*{flex:1}
button{width:100%;margin-top:12px;padding:11px;border:0;border-radius:9px;background:#2f6df6;color:#fff;font-weight:600;font-size:15px;cursor:pointer}
button:hover{background:#2559d0}
.card{background:#182135;border:1px solid #2a3550;border-radius:11px;padding:12px;margin-top:11px;cursor:pointer}
.card:hover{border-color:#2f6df6}.card.sel{border-color:#2f6df6;background:#1b2743}
.ch{display:flex;justify-content:space-between;align-items:baseline;gap:8px}
.big{font-size:20px;font-weight:700}.meta{color:#93a4c4;font-size:12px}
.pill{display:inline-block;padding:2px 8px;border-radius:20px;font-size:11px;font-weight:700;color:#fff;margin:2px 3px 2px 0}
.leg{display:flex;gap:10px;margin-top:9px;font-size:13px}
.tm{width:44px;color:#93a4c4;font-variant-numeric:tabular-nums;flex-shrink:0}
.bar{width:5px;border-radius:3px;flex-shrink:0}
.legs{border-top:1px solid #2a3550;margin-top:10px;padding-top:6px}
.stops{color:#7f90b0;font-size:11.5px;margin-top:3px}
.warn{background:#3a2a12;border:1px solid #6b4a1c;color:#ffce7a;padding:9px;border-radius:8px;font-size:12px;margin-top:10px}
.lst{padding:8px 10px;border-bottom:1px solid #232d47;cursor:pointer;display:flex;justify-content:space-between;gap:8px}
.lst:hover{background:#1a2338}
h3{font-size:13px;color:#93a4c4;text-transform:uppercase;letter-spacing:.5px;margin:16px 0 6px}
.stat{display:flex;justify-content:space-between;padding:6px 0;border-bottom:1px solid #232d47}
.stat b{color:#66d9a8}
small{color:#7f90b0}
</style></head><body>
<header>
 <div><h1>🚇 Moovit-IST</h1><div class="sub">RAPTOR motoru · çok modlu rota</div></div>
 <div class="tabs">
  <div class="tab on" data-t="plan">Rota</div>
  <div class="tab" data-t="board">Kalkışlar</div>
  <div class="tab" data-t="lines">Hatlar</div>
  <div class="tab" data-t="net">Ağ</div>
 </div>
</header>
<main><div id="side"></div><div id="map"></div></main>
<script>
const map=L.map('map').setView([41.03,28.98],11);
L.tileLayer('https://{s}.basemaps.cartocdn.com/dark_all/{z}/{x}/{y}{r}.png',
 {attribution:'© OpenStreetMap · © CARTO',maxZoom:19}).addTo(map);
let layer=L.layerGroup().addTo(map), SEL=null, DATA=null;
const $=s=>document.querySelector(s), esc=s=>String(s??'').replace(/[<>&]/g,c=>({'<':'&lt;','>':'&gt;','&':'&amp;'}[c]));
const hm=s=>s==null?'--:--':String(Math.floor(s/3600)%24).padStart(2,'0')+':'+String(Math.floor(s%3600/60)).padStart(2,'0');
const dk=s=>{s=Math.round(s/60);return s<60?s+' dk':Math.floor(s/60)+' sa '+String(s%60).padStart(2,'0')+' dk'};
const api=async(u)=>{const r=await fetch(u);if(!r.ok)throw new Error((await r.json()).error||r.statusText);return r.json()};

function draw(j){
 layer.clearLayers(); const pts=[];
 j.legs.forEach(l=>{
  const p=(l.path||[]).filter(x=>x&&x[0]!=null);
  if(p.length<1)return;
  p.forEach(x=>pts.push(x));
  if(l.type==='walk'){L.polyline(p,{color:'#8fa0bf',weight:3,dashArray:'5,7',opacity:.8}).addTo(layer);}
  else{L.polyline(p,{color:l.color||'#2f6df6',weight:6,opacity:.92}).addTo(layer);
   L.circleMarker(p[0],{radius:6,color:'#fff',weight:2,fillColor:l.color,fillOpacity:1}).bindPopup('<b>Biniş</b><br>'+esc(l.from)+'<br>'+hm(l.dep)).addTo(layer);
   L.circleMarker(p[p.length-1],{radius:6,color:'#fff',weight:2,fillColor:'#111',fillOpacity:1}).bindPopup('<b>İniş</b><br>'+esc(l.to)+'<br>'+hm(l.arr)).addTo(layer);
   (l.stops||[]).slice(1,-1).forEach(s=>{if(s.pt)L.circleMarker(s.pt,{radius:3,color:l.color,weight:1,fillOpacity:.9}).bindPopup(esc(s.ad)).addTo(layer)});}
 });
 if(pts.length)map.fitBounds(pts,{padding:[50,50]});
}
function legHTML(l){
 if(l.type==='walk')return `<div class="leg"><div class="tm">${hm(l.start)}</div><div class="bar" style="background:#8fa0bf"></div><div>🚶 <b>${dk(l.sec)}</b> yürüme<br><small>${esc(l.from)} → ${esc(l.to)}</small></div></div>`;
 const ara=(l.stops||[]).slice(1,-1).map(s=>esc(s.ad)).join(' · ');
 return `<div class="leg"><div class="tm">${hm(l.dep)}<br>${hm(l.arr)}</div><div class="bar" style="background:${l.color}"></div>
 <div><span class="pill" style="background:${l.color}">${esc(l.line)}</span> <b>${esc(l.from)}</b> → <b>${esc(l.to)}</b>
 <div class="meta">${dk(l.arr-l.dep)} · ${l.nstops} durak · ${esc(l.headsign)}</div>
 ${ara?`<div class="stops">↳ ${ara}</div>`:''}</div></div>`;
}
function card(j,i){
 const pills=j.legs.filter(l=>l.type==='transit').map(l=>`<span class="pill" style="background:${l.color}">${esc(l.line)}</span>`).join('');
 return `<div class="card" data-i="${i}"><div class="ch"><span class="big">${dk(j.duration)}</span>
 <span class="meta">${hm(j.depart)} → ${hm(j.arrive)}</span></div>
 <div class="meta">${j.transfers} aktarma · 🚶 ${dk(j.walk_sec)} · ⏳ ${dk(j.wait_sec)} · ~${j.fare}₺</div>
 <div>${pills||'<span class="pill" style="background:#8fa0bf">YÜRÜME</span>'}</div>
 <div class="legs" style="display:none">${j.legs.map(legHTML).join('')}</div></div>`;
}
function bind(){
 document.querySelectorAll('.card').forEach(c=>c.onclick=()=>{
  const i=+c.dataset.i, open=c.querySelector('.legs').style.display==='block';
  document.querySelectorAll('.card').forEach(x=>{x.classList.remove('sel');x.querySelector('.legs').style.display='none'});
  if(!open){c.classList.add('sel');c.querySelector('.legs').style.display='block';draw(DATA.journeys[i]);}
  else layer.clearLayers();
 });
}
async function ac(inp,list){
 inp.oninput=async()=>{const q=inp.value.trim();if(q.length<2){list.innerHTML='';return}
  const r=await api('/api/search?q='+encodeURIComponent(q));
  list.innerHTML=r.map(s=>`<option value="${esc(s.name)}">${s.lines.join(', ')}</option>`).join('')};
}
function viewPlan(){
 $('#side').innerHTML=`
 <label>Nereden</label><input id="f" list="lf" placeholder="Yenikapı  veya  41.0056,28.9509"><datalist id="lf"></datalist>
 <label>Nereye</label><input id="t" list="lt" placeholder="Sabiha Gökçen Havalimanı"><datalist id="lt"></datalist>
 <div class="row"><div><label>Saat</label><input id="h" type="time" value="08:30"></div>
 <div><label>Tarih</label><input id="d" type="date" value="${new Date().toISOString().slice(0,10)}"></div></div>
 <div class="row"><div><label>Profil</label><select id="p">
  <option value="fastest">En hızlı</option><option value="transfers">En az aktarma</option>
  <option value="walking">En az yürüme</option><option value="cheap">En ucuz</option></select></div>
 <div><label>Maks. yürüme (dk)</label><input id="w" type="number" value="30" min="5" max="90"></div></div>
 <button id="go">Rota Bul</button>
 <div class="warn">⚠️ Çekirdek veri: süreler tahmini, koordinatlar yaklaşık. Otobüsler için GTFS yükle.</div>
 <div id="out"></div>`;
 ac($('#f'),$('#lf')); ac($('#t'),$('#lt'));
 $('#go').onclick=async()=>{
  $('#out').innerHTML='<div class="meta" style="margin-top:14px">Hesaplanıyor…</div>';
  try{
   const u=`/api/plan?from=${encodeURIComponent($('#f').value)}&to=${encodeURIComponent($('#t').value)}&time=${$('#h').value}&date=${$('#d').value}&profile=${$('#p').value}&maxwalk=${+$('#w').value*60}`;
   DATA=await api(u);
   if(!DATA.journeys.length){$('#out').innerHTML='<div class="warn">Rota bulunamadı. Saat/yürüme limitini değiştir.</div>';return}
   $('#out').innerHTML=`<h3>${esc(DATA.origin)} → ${esc(DATA.dest)} · ${DATA.journeys.length} seçenek</h3>`+DATA.journeys.map(card).join('');
   bind();
  }catch(e){$('#out').innerHTML='<div class="warn">'+esc(e.message)+'</div>'}
 };
}
async function viewBoard(){
 $('#side').innerHTML=`<label>Durak</label><input id="s" list="ls" placeholder="Taksim"><datalist id="ls"></datalist>
 <label>Saat</label><input id="h" type="time" value="08:30"><button id="go">Kalkışları Göster</button><div id="out"></div>`;
 ac($('#s'),$('#ls'));
 $('#go').onclick=async()=>{try{
  const r=await api(`/api/board?stop=${encodeURIComponent($('#s').value)}&time=${$('#h').value}`);
  $('#out').innerHTML=`<h3>${esc(r.stop)} · ${r.lines.length} hat</h3><div class="meta">${r.lines.join(', ')}</div>`+
   r.board.map(b=>`<div class="lst"><span><span class="pill" style="background:${b.color}">${esc(b.line)}</span> ${esc(b.headsign)}</span>
   <span><b>${hm(b.dep)}</b> <small>${dk(b.in)}</small></span></div>`).join('');
 }catch(e){$('#out').innerHTML='<div class="warn">'+esc(e.message)+'</div>'}};
}
async function viewLines(){
 const r=await api('/api/network');
 $('#side').innerHTML='<h3>Hatlar ('+r.lines.length+')</h3>'+r.lines.map(l=>
  `<div class="lst" data-id="${esc(l.id)}"><span><span class="pill" style="background:${l.color}">${esc(l.id)}</span> ${esc(l.ad)}</span><small>${l.stops.length}</small></div>`).join('');
 document.querySelectorAll('.lst').forEach(e=>e.onclick=async()=>{
  const d=await api('/api/line?id='+encodeURIComponent(e.dataset.id));
  layer.clearLayers(); const pts=[];
  d.stops.forEach(s=>{if(s.pt){pts.push(s.pt);L.circleMarker(s.pt,{radius:5,color:d.color,weight:2,fillOpacity:.9}).bindPopup('<b>'+esc(s.name)+'</b><br>'+s.lines.join(', ')).addTo(layer)}});
  if(pts.length>1){L.polyline(pts,{color:d.color,weight:5}).addTo(layer);map.fitBounds(pts,{padding:[40,40]})}
  $('#side').innerHTML=`<button onclick="viewLines()" style="background:#2a3550">← Geri</button>
   <h3><span class="pill" style="background:${d.color}">${esc(d.id)}</span> ${esc(d.ad)}</h3>
   <div class="meta">${d.stops.length} durak · ${esc(d.op)} · ${esc(d.mode)}</div>
   ${d.notu?`<div class="warn">${esc(d.notu)}</div>`:''}`+
   d.stops.map((s,i)=>`<div class="lst"><span><b>${i+1}.</b> ${esc(s.name)}<br><small>${s.lines.filter(x=>x!==d.id).join(', ')||'—'}</small></span><small>+${s.cum} dk</small></div>`).join('');
 });
}
async function viewNet(){
 const r=await api('/api/network'); const s=r.stats;
 $('#side').innerHTML='<h3>Ağ İstatistikleri</h3>'+
  [['Durak',s.durak],['Hat',s.hat],['Yönlü rota',s.yonlu_rota],['Sefer',s.sefer],
   ['Bağlantı (kenar)',s.baglanti],['Aktarma kenarı',s.aktarma_kenari],['Çok hatlı durak',s.cok_hatli_durak]]
  .map(([k,v])=>`<div class="stat"><span>${k}</span><b>${v.toLocaleString('tr')}</b></div>`).join('')+
  '<h3>Modlar</h3>'+Object.entries(s.modlar).map(([k,v])=>`<div class="stat"><span>${k}</span><b>${v}</b></div>`).join('')+
  '<h3>Dışa Aktarım</h3><div class="meta"><a style="color:#66d9a8" href="/api/index">durak_hat_indeksi.csv</a> · <a style="color:#66d9a8" href="/api/graph">ag.json</a></div>'+
  (s.uyarilar.length?'<h3>Uyarılar ('+s.uyarilar.length+')</h3><div class="warn">'+s.uyarilar.slice(0,25).map(esc).join('<br>')+'</div>':'');
 layer.clearLayers();
 const r2=await api('/api/stops');
 r2.forEach(p=>{if(p.pt)L.circleMarker(p.pt,{radius:2.5,color:'#2f6df6',weight:0,fillOpacity:.55}).bindPopup(esc(p.name)).addTo(layer)});
}
document.querySelectorAll('.tab').forEach(t=>t.onclick=()=>{
 document.querySelectorAll('.tab').forEach(x=>x.classList.remove('on'));t.classList.add('on');
 ({plan:viewPlan,board:viewBoard,lines:viewLines,net:viewNet})[t.dataset.t]();
});
viewPlan();
</script></body></html>"""


def run_web(net, host="127.0.0.1", port=8000):
    try:
        from flask import Flask, request, jsonify, Response
    except ImportError:
        sys.exit("Flask gerekli:  pip install flask")
    app = Flask(__name__)

    def err(e, code=400):
        return jsonify({"error": str(e)}), code

    @app.get("/")
    def home():
        return Response(PAGE, mimetype="text/html")

    @app.get("/api/search")
    def a_search():
        return jsonify([{"id": s.id, "name": s.name, "lines": sorted(s.lines), "pt": s.pt}
                        for s in net.search(request.args.get("q", ""), 15)])

    @app.get("/api/stops")
    def a_stops():
        return jsonify([{"id": s.id, "name": s.name, "pt": s.pt} for s in net.stops.values()])

    @app.get("/api/plan")
    def a_plan():
        try:
            return jsonify(plan(net, request.args["from"], request.args["to"],
                                request.args.get("time", "08:30"),
                                int(request.args.get("rounds", 6)),
                                int(request.args.get("maxwalk", 1800)),
                                profile=request.args.get("profile", "fastest")))
        except Exception as e:
            return err(e)

    @app.get("/api/board")
    def a_board():
        try:
            return jsonify(departures(net, request.args["stop"], request.args.get("time", "08:30")))
        except Exception as e:
            return err(e)

    @app.get("/api/line")
    def a_line():
        lid = request.args.get("id", "")
        lm = net.line_meta.get(lid)
        if not lm:
            return err("Hat yok: " + lid)
        cum, out = 0, []
        for i, sid in enumerate(lm["stops"]):
            if i:
                cum += round(lm["segs"][i - 1] / 60 + lm["dwell"] / 60, 1)
            s = net.stops[sid]
            out.append({"id": sid, "name": s.name, "pt": s.pt,
                        "lines": sorted(s.lines), "cum": round(cum, 1)})
        return jsonify({**{k: lm[k] for k in ("id", "ad", "mode", "color", "op", "notu")}, "stops": out})

    @app.get("/api/network")
    def a_net():
        return jsonify({"stats": net.stats(),
                        "lines": [{"id": m["id"], "ad": m["ad"], "color": m["color"],
                                   "mode": m["mode"], "stops": m["stops"]}
                                  for m in sorted(net.line_meta.values(), key=lambda x: x["id"])]})

    @app.get("/api/index")
    def a_index():
        import io
        buf = io.StringIO()
        w = csv.writer(buf)
        w.writerow(["stop_id", "durak", "hat_sayisi", "hatlar", "modlar", "lat", "lon"])
        for s in sorted(net.stops.values(), key=lambda x: (-len(x.lines), x.name)):
            w.writerow([s.id, s.name, len(s.lines), ", ".join(sorted(s.lines)),
                        ", ".join(sorted(s.modes)), s.lat, s.lon])
        return Response(buf.getvalue(), mimetype="text/csv",
                        headers={"Content-Disposition": "attachment;filename=durak_hat_indeksi.csv"})

    @app.get("/api/graph")
    def a_graph():
        nodes = [{"id": s.id, "name": s.name, "lat": s.lat, "lon": s.lon,
                  "lines": sorted(s.lines)} for s in net.stops.values()]
        edges = []
        for r in net.routes:
            for a, b in zip(r.stops, r.stops[1:]):
                edges.append({"s": a, "t": b, "type": "ride", "line": r.line})
        for a, lst in net.transfers.items():
            for b, w in lst:
                edges.append({"s": a, "t": b, "type": "transfer", "w": w})
        return jsonify({"nodes": nodes, "edges": edges})

    print(f"\n🌐 http://{host}:{port}\n")
    app.run(host=host, port=port, debug=False, threaded=True)


# ══════════════════════════════════════════════════════════ CLI
def main():
    p = argparse.ArgumentParser(description="Moovit-IST — İstanbul rota planlayıcı")
    p.add_argument("--gtfs", help="GTFS zip (otobüsler dahil tam ağ)")
    p.add_argument("--date", help="YYYY-MM-DD (GTFS servis günü)")
    p.add_argument("--day", default="weekday", choices=["weekday", "saturday", "sunday"])
    sub = p.add_subparsers(dest="cmd", required=True)

    q = sub.add_parser("plan", help="Rota bul")
    q.add_argument("frm"); q.add_argument("to")
    q.add_argument("--time", default="08:30")
    q.add_argument("--profile", default="fastest",
                   choices=["fastest", "transfers", "walking", "cheap"])
    q.add_argument("--maxwalk", type=int, default=1800)
    q.add_argument("--rounds", type=int, default=6)
    q.add_argument("--json", action="store_true")

    b = sub.add_parser("board", help="Kalkış panosu")
    b.add_argument("stop"); b.add_argument("--time", default="08:30")

    l = sub.add_parser("line", help="Hat detayı"); l.add_argument("id")
    s = sub.add_parser("stop", help="Durak detayı"); s.add_argument("name")
    sub.add_parser("stats", help="Ağ istatistikleri")

    i = sub.add_parser("index", help="Durak→hat indeksi CSV")
    i.add_argument("--out", default="durak_hat_indeksi.csv")

    e = sub.add_parser("export", help="Graph dışa aktar")
    e.add_argument("--format", default="json", choices=["json", "graphml", "csv"])
    e.add_argument("--out", default="ag.json")

    w = sub.add_parser("web", help="Web arayüzü")
    w.add_argument("--host", default="127.0.0.1"); w.add_argument("--port", type=int, default=8000)

    sub.add_parser("demo", help="Örnek sorgular")

    a = p.parse_args()
    net = build_network(a.gtfs, a.date, a.day)

    if a.cmd == "plan":
        r = plan(net, a.frm, a.to, a.time, a.rounds, a.maxwalk, profile=a.profile)
        if a.json:
            print(json.dumps(r, ensure_ascii=False, indent=1)); return
        print(f"\n🧭 {r['origin']} → {r['dest']}   (kalkış {a.time})")
        if not r["journeys"]:
            print("Rota bulunamadı."); return
        for i, j in enumerate(r["journeys"], 1):
            print_journey(j, i)
        print()

    elif a.cmd == "board":
        r = departures(net, a.stop, a.time)
        print(f"\n🕒 {r['stop']} — {a.time} sonrası\n{'─' * 64}")
        for x in r["board"]:
            print(f"  {s2t(x['dep'])}  {x['line']:<12} → {x['headsign']:<32} ({dur(x['in'])})")

    elif a.cmd == "line":
        lm = net.line_meta.get(a.id)
        if not lm:
            sys.exit("Hat yok. Mevcut: " + ", ".join(sorted(net.line_meta)[:60]))
        print(f"\n{lm['ad']}\n{lm['op']} · {lm['mode']} · {len(lm['stops'])} durak")
        if lm["notu"]:
            print("NOT: " + lm["notu"])
        print("─" * 72)
        cum = 0
        for i, sid in enumerate(lm["stops"]):
            if i:
                cum += lm["segs"][i - 1] / 60 + lm["dwell"] / 60
            s = net.stops[sid]
            other = sorted(s.lines - {lm["id"]})
            print(f" {i + 1:>2}. {s.name:<34} +{cum:5.1f} dk   {'↔ ' + ', '.join(other) if other else ''}")

    elif a.cmd == "stop":
        hits = net.search(a.name, 5)
        for s in hits:
            print(f"\n📍 {s.name}  [{s.id}]")
            print(f"   Hatlar ({len(s.lines)}): {', '.join(sorted(s.lines))}")
            print(f"   Modlar: {', '.join(sorted(s.modes))}")
            tr = net.transfers.get(s.id, [])
            if tr:
                print("   Yürüme aktarmaları:")
                for q, w in sorted(tr, key=lambda x: x[1]):
                    print(f"     → {net.stops[q].name:<34} {dur(w)}")

    elif a.cmd == "stats":
        st = net.stats()
        print("\n📊 AĞ")
        for k in ("durak", "hat", "yonlu_rota", "sefer", "baglanti", "aktarma_kenari", "cok_hatli_durak"):
            print(f"  {k:<20} {st[k]:>10,}".replace(",", "."))
        print("  modlar:", st["modlar"])
        if st["uyarilar"]:
            print(f"\n⚠️  {len(st['uyarilar'])} uyarı (ilk 15):")
            for w in st["uyarilar"][:15]:
                print("   -", w)

    elif a.cmd == "index":
        export_index(net, a.out)
    elif a.cmd == "export":
        export_graph(net, a.out, a.format)
    elif a.cmd == "web":
        run_web(net, a.host, a.port)
    elif a.cmd == "demo":
        for f, t, h in [("Yenikapı", "Sabiha Gökçen Havalimanı", "08:30"),
                        ("Taksim", "Kadıköy", "09:00"),
                        ("Halkalı", "Gebze", "07:45"),
                        ("Beylikdüzü Sondurak", "Söğütlüçeşme", "17:30"),
                        ("Levent", "Üsküdar", "12:00"),
                        ("Kadıköy", "İstanbul Havalimanı", "05:00")]:
            print(f"\n\n{'█' * 72}\n█ {f} → {t}  ({h})\n{'█' * 72}")
            try:
                r = plan(net, f, t, h)
                for i, j in enumerate(r["journeys"][:2], 1):
                    print_journey(j, i)
            except Exception as ex:
                print("HATA:", ex)


if __name__ == "__main__":
    main()