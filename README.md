# RotaİST 🚇 — Kent İçi Rota ve Hat Planlayıcı

Veri Yapıları dersi final projesi · **Konu 1:** Kent İçi Rota ve Hat Planlayıcı
(Graf + Kuyruk + Arama)

RotaİST artık **tek bir C++17 uygulamasıdır**: aynı GUI, aynı olay döngüsü ve
aynı `RouteResult` modeli içinde iki veri profili çalışır.

- **Gerçek MVP (varsayılan):** M1B / Marmaray B1 / M4 koridoru; OSM raster
  harita; 18 servis noktası, 14 sürüş kenarı, 2 açık aktarma.
- **Akademik demo:** 46 durak / 9 hat; şematik harita; temsilî süreler;
  editör, undo/redo, toplu sorgu ve benchmark.

Gerçek profilde süre, ücret, canlı sefer, erişilebilirlik ve aktarma yürüme
geometrisi **bilinmiyorsa boş/null kalır**; tahmin üretilmez. Demo ağındaki
süreler temsilîdir, resmî tarife değildir.

> Güncel durum ve test kanıtları: [`docs/PROJECT_STATUS.md`](docs/PROJECT_STATUS.md) ·
> Tek güncel mimari belgesi: [`docs/MIMARI.md`](docs/MIMARI.md)

## Ekran Görüntüleri

| Gerçek MVP — Esenler → Göztepe | Demo — Levent → Kadıköy, 08:00 |
|---|---|
| ![Gerçek MVP](docs/figures/gui-gercek-mvp.png) | ![Demo](docs/figures/gui-demo-guncel.png) |

Görüntüler otomatik GUI koşusundan alınmıştır; fiziksel masaüstünde insan
tarafından manuel tıklama testi yapılmamıştır.

## Özellikler

**Tek GUI (`rotaist-gui`)** — SFML 2.6 + Dear ImGui:

- Tek `RenderWindow`, tek ImGui bağlamı, tek ana döngü ve tek `GuiState`.
- Profil düğmeleriyle gerçek MVP ↔ demo geçişi; seçim ve sonuç indeksleri
  profile göre izole edilir.
- Ortak Türkçe arama: büyük/küçük harf, noktalama, ad/ilçe/hat/alias ve
  sınırlı yazım hatası toleransı.
- Gerçek profilde OSM raster harita: pan/zoom, istasyon markerları, ağ
  çizgileri, rota geometrisi, başlangıç/varış/aktarma markerları, seçili bacak,
  otomatik `fit_route` ve görünür OSM atfı.
- Demo profilde şematik İstanbul haritası, akan kesikli rota animasyonu,
  segment kapatma/açma, yoğunluk, undo/redo (Ctrl+Z/Y), toplu sorgu.
- Tam genişlikli, yeniden boyutlandırılabilir, daraltılabilir ve kaydırılabilir
  güzergâh paneli. Harita ve panel aynı `RouteResult`'tan üretilir.
- Alternatif rota sekmeleri; gerçek profilde bunlar **kenar dışlama
  adaylarıdır**, K-shortest paths değildir.

**CLI:**

- `rotaist-cli`: eski demo CLI'si — `--from/--to`, modlar, saat, JSON/CSV,
  batch, `--list-stops`, `--line`, `--next-depart`, `--stats`, `--bench`.
- `rotaist-transit`: dar gerçek ağ CLI'si; servis noktası kimlikleriyle rota
  üretir ve sayaçları yazdırır.

## Derleme

### Windows — MSYS2 UCRT64 (doğrulanmış)

Gerekenler: C++17 derleyici, CMake ≥ 3.16, Ninja, SFML **2.6.2**, OpenGL,
libcurl (TLS). SFML 3 uyumlu değildir.

```powershell
$env:Path = 'C:\msys64\ucrt64\bin;C:\msys64\usr\bin;' + $env:Path
$env:MSYSTEM = 'UCRT64'
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH='C:/msys64/ucrt64'
cmake --build build -j 4
ctest --test-dir build --output-on-failure
```

Son doğrulama: CMake 4.5.1, Ninja 1.13.2, g++ 16.2.0, SFML 2.6.2;
**12/12 CTest geçti**. Ayrıntılı kurulum:
[`docs/KURULUM_WINDOWS.md`](docs/KURULUM_WINDOWS.md).

### Linux / macOS

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

SFML yoksa GUI otomatik atlanır; CLI ve testler etkilenmez
(`-DROTAIST_BUILD_GUI=OFF`). Üçüncü parti başlıklar `third_party/` altındadır:
nlohmann/json, doctest, Dear ImGui, imgui-sfml.

## Kullanım

```powershell
# Varsayılan: gerçek MVP (veri geçerliyse), OSM harita
.\build\rotaist-gui.exe

# Açık profil seçimi
.\build\rotaist-gui.exe --real
.\build\rotaist-gui.exe --demo
.\build\rotaist-gui.exe --schematic

# Gerçek MVP + önceden seçilmiş Esenler → Göztepe örneği
.\build\rotaist-gui.exe --real --demo

# Çevrimdışı / otomatik ekran görüntüsü
.\build\rotaist-gui.exe --real --demo --offline --screenshot ekran.png --frames 30
```

```powershell
# Gerçek MVP CLI doğrulaması
.\build\rotaist-transit.exe data/transit M1B:910860019 M4:7706814160

# Demo CLI — Levent → Kadıköy, 08:00 yoğunluk profili
.\build\rotaist-cli.exe --from Levent --to Kadıköy --hour 08:00

# Toplu sorgu + benchmark (demo)
.\build\rotaist-cli.exe --batch data/requests.json --out results.json
.\build\rotaist-cli.exe --bench
```

Gerçek CLI çıktısı:

```text
Kısıtlı ağ: 14 sürüş segmenti, 2 aktarma, 17 servis noktası ziyareti,
15 farklı ad (yaklaşık); süre ve tarife bilinmiyor.
```

## Veri kapsamı

**Gerçek MVP (`data/transit/`):**

- 18 servis noktası: M1B 9, B1 4, M4 4, M7 1 izole.
- 14 sürüş kenarı, 2 açık aktarma kenarı.
- 14 OSM LineString, 294 koordinat.
- Esenler → M4 Göztepe: **14 sürüş segmenti, 2 aktarma, 17 servis noktası
  ziyareti, 15 farklı ad (yaklaşık)**. “14 durak” değildir.
- M1A/M1B ortak koridoru yalnız meta veridir; M1A rotalanmaz.
- `Göztepe` (M4) ile `Göztepe Mahallesi` (M7) ayrı istasyonlardır; M7 grafın
  geri kalanına bağlı değildir.

Kaynak, lisans ve veri sınırları: [`data/transit/README.md`](data/transit/README.md).
`data/istanbul/` Faz 2 katalog prototipidir ve **runtime rota kaynağı değildir**.
`data/geodata/metro_station_records.json` kod tarafından okunmaz; `.gitignore`
ile dağıtım dışında tutulur.

**Demo (`data/stops.csv`, `data/lines.json`):** 46 durak, 9 hat, 57 segment,
66 durum, 162 kenar (48 aktarma), 16 aktarma durağı, tek bağlı bileşen.
Süreler temsilîdir.

## Testler

Son doğrulama: **12/12 CTest**, **102 doctest test case** ve
**195.312 assertion**.

- `test_transit`: gerçek graf, sıra, sayaçlar, ters rota, aktarma kanıtı,
  M7 izolasyonu, geometri fit ve kenar dışlama adayları.
- `test_app`: iki sağlayıcı, ortak `RouteResult`, Esenler → Göztepe,
  Göztepe/M7 ayrımı, Türkçe normalizasyon, profil izolasyonu, Deque,
  undo/redo.
- `test_architecture`: tek GUI/tek döngü, `real_gui` panel bileşeni, CMake
  bağlantıları, OSM verisinin opsiyonelliği.
- `cli_transit`: gerçek CLI çıktısında 14/2/17 ifadesi.
- Eski testler (`test_ds`, `test_model`, `test_algo`, `test_service`,
  `test_search`, `test_geo`, `test_tiles`, `test_istanbul_catalog`) korunur.

GUI için otomatik ekran görüntüsü alınmış ve incelenmiştir; **fiziksel
masaüstünde insan tarafından manuel tıklama/sürükleme testi yapılmamıştır**.

## Belgeler

| Belge | İçerik |
|---|---|
| [`docs/PROJECT_STATUS.md`](docs/PROJECT_STATUS.md) | **Güncel durum**, testler, bilinen sınırlar, durum etiketleri |
| [`docs/MIMARI.md`](docs/MIMARI.md) | **Tek güncel mimari**: tek GUI, provider/model, 0-1 BFS, Dijkstra, arama, harita |
| [`docs/FAZ3_MVP.md`](docs/FAZ3_MVP.md) | Gerçek MVP koridorunun ayrıntılı kapsamı |
| [`data/transit/README.md`](data/transit/README.md) | OSM kaynakları, lisans, geometri ve veri sınırları |
| [`docs/KURULUM_WINDOWS.md`](docs/KURULUM_WINDOWS.md) | Windows/MSYS2 UCRT64 kurulumu |
| [`docs/KARMASIKLIK.md`](docs/KARMASIKLIK.md) | Demo ağı veri yapıları/algoritmaları karmaşıklık ve benchmark |
| [`docs/GUZERGAH_PANELI.md`](docs/GUZERGAH_PANELI.md) | Güzergâh paneli durumu |
| [`docs/MAP_ENGINE.md`](docs/MAP_ENGINE.md) | OSM karo motoru teknik ayrıntıları |
| [`docs/FAZ1_OSM_TESLIM.md`](docs/FAZ1_OSM_TESLIM.md), [`docs/FAZ2_DEVAM_RAPOR.md`](docs/FAZ2_DEVAM_RAPOR.md), [`docs/ARAMA_TESLIM_RAPORU.md`](docs/ARAMA_TESLIM_RAPORU.md) | Tarihsel faz raporları |

## Performans (demo ağı)

| Ölçüm | Sonuç | Hedef |
|---|---|---|
| Demo rota sorgusu | **2.79 µs** | < 1 ms ✅ |
| 10.000 duraklı sentetik ağ sorgusu | **1.57 ms** | < 50 ms ✅ |
| AVL insert (100k) | **34.2 ms** | < 300 ms ✅ |
| Quicksort / Mergesort / Heapsort (100k) | **5.7 / 9.2 / 9.3 ms** | < 20/30/40 ms ✅ |

Bu değerler `docs/KARMASIKLIK.md` ve `bench.csv` kaynaklı önceki demo
benchmark'ıdır (g++ 14.2 / Linux). Gerçek MVP için performans iddiası
üretilmemiştir.

## Teknik

- **Dil:** C++17 (tek dil) · CMake · tek `project()`.
- **Kütüphaneler:** `rotaist_core` (demo DS/model/algoritma/I-O),
  `rotaist_transit` (gerçek MVP grafı), `rotaist_app` (ortak provider/model),
  `rotaist-gui`, `rotaist-cli`, `rotaist-transit`.
- **Üçüncü parti (yalnızca çevre):** nlohmann/json, SFML + Dear ImGui,
  doctest. Çekirdek veri yapıları ve algoritmalar elle yazılmıştır.
- **Gerçek rota:** 0-1 BFS (`ds::Deque`) ve leksikografik
  `(aktarma, sürüş segmenti)` Dijkstra (`ds::MinHeap`).
- **Demo rota:** mevcut `Network`, `RoutePlanner`, `StopSearchService`,
  `NetworkEditor` korunur.
- **Bilinmeyen veri:** gerçek profilde süre/ücret/sefer/aktarma geometrisi
  uydurulmaz; null/boş kalır.

## Bilinen sınırlar

- Gerçek ağ yalnız M1B / Marmaray B1 / M4 koridorudur; M2, M3, M5, otobüs ve
  vapur yoktur.
- Süre, bekleme, ücret, canlı sefer, erişilebilirlik ve aktarma yürüme
  geometrisi yoktur.
- Kanonik fiziksel istasyon kataloğu ve ilçe eşlemesi tamamlanmamıştır.
- Alternatif arama K-shortest paths değildir; kenar dışlama adaylarıdır.
- Haritadan tıklanan bacağın panelde seçilmesi henüz yoktur; panelden haritaya
  bacak seçimi vardır.
- OSM raster kullanımı OSM karo politikasına ve ağ erişimine bağlıdır.
- Fiziksel insan GUI testi, erişilebilirlik ve dar pencere uyumluluğu
  doğrulanmamıştır.

> Ekip: 2 kişi · Kod: Arena asistanı tarafından fazlar halinde · Rapor/blog/sunum: ekip
