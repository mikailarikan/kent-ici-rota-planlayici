# RotaİST — Çevrimdışı Yer ve Adres Paketi

Bu klasör, OSM'den üretilen yerel arama verisini tutar. Çalışma zamanında
Nominatim, Photon veya başka bir genel API'ye istek gönderilmez. İnternet
bağlantısı yokken durak, yer, cadde ve adres araması çalışır.

## Kaynak ve lisans

| Alan | Değer |
|---|---|
| Kaynak | BBBike Istanbul OSM extract |
| URL | https://download.bbbike.org/osm/bbbike/Istanbul/Istanbul.osm.pbf |
| Lisans | ODbL 1.0 |
| Atıf | © OpenStreetMap contributors |
| İndirme tarihi | 2026-12-09 |
| PBF SHA-256 | `d4ade9838ea9c42c890c12ed2daf48c1d037680595fad194839290a70c6079bd` |

OSM verisi ODbL 1.0 altındadır. Türetilmiş bu paket dağıtılırken atıf korunur
ve türetilmiş veritabanı aynı lisansla paylaşılır. Ayrıntı:
https://www.openstreetmap.org/copyright

## Dosyalar

| Dosya | İçerik |
|---|---|
| `places.tsv` | 160.415 kayıt: 34.907 adres, 891 yer (34 ilçe, 781 semt, 726 mahalle poligonu ayrı), 72.607 POI/kurum, 52.010 cadde/sokak |
| `stop_districts.tsv` | 18.053 durağın ilçe ve mahalle eşlemesi (22.737 durağın içinde) |
| `districts.json` | 34 ilçe ve 726 mahalle idari sınır poligonu |
| `manifest.json` | Kaynak, lisans, sayılar ve üretim bilgisi |

`places.tsv` sütunları: `tür, kategori, ad, enlem, boylam, ilçe, mahalle,
cadde, kapı no`. Türkçe karakterler UTF-8'dir.

## Yeniden üretim

```bash
py -3 tools/import_places.py --pbf /path/to/Istanbul.osm.pbf
```

Araç PBF dosyasını üç geçişte okur, adres/POI/cadde kayıtlarını ve idari
sınırları üretir. Genel API kullanmaz. İlçe bilgisi yalnız point-in-polygon
eşleşmesinden gelir; eşleşmeyen durakta ilçe boş kalır, uydurulmaz.

## Sınırlar

- BBBike extract 34 ilçe içerir; İstanbul'un 39 ilçesinin tamamı yoktur.
- 4.684 durağa güvenilir ilçe atanamadı.
- Adres kapsamı OSM'deki `addr:*` etiketleri kadardır; her bina yoktur.
- Bu paket ulaşım ağından ayrıdır; `network.json` değiştirilmez.
