#!/usr/bin/env python3
"""RotaİST demo ağını şematik SVG harita olarak çizer.
Kullanım: python3 tools/make_map.py  (data/ dosyalarından okur, docs/figures/ag-haritasi.svg yazar)
Not: Bu araç yalnızca dokümantasyon içindir; uygulamanın kendisi saf C++'tır.
"""
import json, csv, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Etiket yönleri (şematik yerleşimde çakışmayı önlemek için elle ayarlandı)
SIDES = {1:"L",2:"L",3:"L",4:"L",5:"L",6:"L",7:"L",8:"L",9:"L",10:"B",11:"B",
         12:"T",13:"T",14:"T",15:"B",16:"L",17:"B",18:"B",19:"T",20:"T",21:"B",
         22:"B",23:"R",24:"R",25:"L",26:"L",27:"L",28:"R",29:"L",30:"B",31:"B",
         32:"T",33:"L",34:"T",35:"T",36:"B",37:"L",38:"T",39:"B",40:"T",41:"T",
         42:"R",43:"R",44:"T",45:"T",46:"R"}

def main():
    stops = {}
    with open(f"{ROOT}/data/stops.csv", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            stops[int(row["id"])] = (row["name"], float(row["x"]), float(row["y"]))
    lines = json.load(open(f"{ROOT}/data/lines.json", encoding="utf-8"))["lines"]

    stop_lines = {}
    for ln in lines:
        for s in ln["stops"]:
            stop_lines.setdefault(s, []).append(ln["id"])
    transfer = {s for s, v in stop_lines.items() if len(v) > 1}
    ride_seg = sum(len(l["stops"]) - 1 for l in lines)

    def pts(ids):
        return " ".join(f"{stops[i][1]},{stops[i][2]}" for i in ids)

    out = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1200 720" font-family="Segoe UI, Arial, sans-serif">',
           '<rect width="1200" height="720" fill="#F6F8FA"/>',
           '<path d="M0,662 C260,640 520,672 760,656 C980,642 1090,668 1200,652 L1200,720 L0,720 Z" fill="#D6E6F2"/>',
           '<path d="M774,-10 C758,150 798,300 772,450 C758,545 770,600 764,668" stroke="#D6E6F2" stroke-width="62" fill="none" stroke-linecap="round"/>',
           '<path d="M762,468 C700,468 636,452 552,480" stroke="#D6E6F2" stroke-width="24" fill="none" stroke-linecap="round"/>',
           '<text x="786" y="250" fill="#7FA8C9" font-size="13" transform="rotate(83 786 250)">İstanbul Boğazı</text>',
           '<text x="330" y="700" fill="#7FA8C9" font-size="13">Marmara Denizi</text>',
           '<text x="596" y="462" fill="#7FA8C9" font-size="10">Haliç</text>']

    for lid in ["34", "M1A", "M2", "T1", "B1", "M4", "F1", "V1", "V2"]:
        l = next(x for x in lines if x["id"] == lid)
        if l["mode"] == "vapur":
            out.append(f'<polyline points="{pts(l["stops"])}" fill="none" stroke="{l["color"]}" stroke-width="3.2" stroke-dasharray="7,6" stroke-linecap="round" opacity="0.9"/>')
        else:
            w = 8 if lid == "34" else 4.6
            out.append(f'<polyline points="{pts(l["stops"])}" fill="none" stroke="{l["color"]}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round" opacity="0.92"/>')

    # Durak noktaları + çift katmanlı etiketler (halo alta, yazı üste)
    labels = []
    for i, (name, x, y) in sorted(stops.items()):
        tr = i in transfer
        r, sw, sc = (5.6, 2.2, "#111827") if tr else (3.6, 1.4, "#4B5563")
        out.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="#FFFFFF" stroke="{sc}" stroke-width="{sw}"/>')
        side = SIDES.get(i, "R")
        dx, dy, anchor = 8, 3.5, "start"
        if side == "L": dx, dy, anchor = -8, 3.5, "end"
        if side == "T": dx, dy, anchor = 0, -9, "middle"
        if side == "B": dx, dy, anchor = 0, 14, "middle"
        tx, ty = x + dx, y + dy
        labels.append(f'<text x="{tx}" y="{ty}" font-size="9.5" text-anchor="{anchor}" fill="none" stroke="#F6F8FA" stroke-width="3">{name}</text>')
        labels.append(f'<text x="{tx}" y="{ty}" font-size="9.5" text-anchor="{anchor}" fill="#1F2937">{name}</text>')
    out.extend(labels)

    out.append('<text x="20" y="30" font-size="19" font-weight="700" fill="#111827">RotaİST — Demo Transit Ağı</text>')
    out.append(f'<text x="20" y="48" font-size="11.5" fill="#6B7280">{len(stops)} durak · {len(lines)} hat · {ride_seg} segment · {len(transfer)} aktarma durağı (şematik yerleşim, süreler temsilî)</text>')
    out.append('<rect x="882" y="24" width="296" height="208" rx="10" fill="#FFFFFF" stroke="#E5E7EB"/>')
    out.append('<text x="898" y="46" font-size="12" font-weight="700" fill="#111827">HATLAR</text>')
    for k, lid in enumerate(["M2", "M1A", "T1", "F1", "B1", "M4", "34", "V1", "V2"]):
        l = next(x for x in lines if x["id"] == lid)
        yy = 64 + k * 18
        dash = ' stroke-dasharray="5,4"' if l["mode"] == "vapur" else ""
        out.append(f'<line x1="898" y1="{yy}" x2="930" y2="{yy}" stroke="{l["color"]}" stroke-width="4.5" stroke-linecap="round"{dash}/>')
        out.append(f'<text x="938" y="{yy+3.5}" font-size="10.5" fill="#374151">{l["name"]} · {sum(l["segment_times"])} dk</text>')
    out.append('</svg>')

    dst = f"{ROOT}/docs/figures/ag-haritasi.svg"
    with open(dst, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print(f"yazıldı: {dst}")

if __name__ == "__main__":
    main()
