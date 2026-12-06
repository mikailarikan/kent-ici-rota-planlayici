# RotaİST — Proje Durumu

> **Güncel belge:** 6 Aralık 2026. Kanonik çalışma ağacı:
> `C:\Users\USER\Desktop\Yeni klasör (13)\rota-ist`.
> Mimari ayrıntılar için tek güncel mimari belgesi
> [`MIMARI.md`](MIMARI.md). Faz 1/2 raporları tarihsel kayıtlardır; Faz 3 MVP
> ayrıntısı [`FAZ3_MVP.md`](FAZ3_MVP.md) güncel kapsamı açıklar.

## 1. Kısa özet

RotaİST tek bir C++17 uygulamasıdır. Aynı GUI içinde iki veri profili vardır:

- **Gerçek MVP** (varsayılan, veri geçerliyse): M1B / Marmaray B1 / M4
  koridoru; OSM raster harita; 18 servis noktası; 14 sürüş kenarı;
  2 açık aktarma kenarı.
- **Akademik demo**: 46 durak / 9 hat; şematik harita; temsilî süreler;
  editör, undo/redo, toplu sorgu ve benchmark.

İki profil de aynı `RouteProvider` sözleşmesini, aynı `RouteResult` modelini,
aynı arama normalizasyonunu, aynı harita cephesini ve aynı güzergâh panelini
kullanır. Tek `project()`, tek `RenderWindow`, tek ImGui bağlamı, tek ana
döngü ve tek `GuiState` vardır.

## 2. Durum etiketleri

| Etiket | Anlam |
|---|---|
| `NOT_IMPLEMENTED` | Bu sürümde yok; bilinçli kapsam dışı veya henüz yapılmadı. |
| `PROTOTYPE` | Kod/veri var; üretim rotasına bağlı değil veya insan doğrulaması bekliyor. |
| `IMPLEMENTED` | Kod ve arayüz mevcut. |
| `INTEGRATED` | Uygulama akışına bağlı. |
| `VERIFIED` | Belirtilen otomatik test/CLI/ekran görüntüsü ile sınandı. Fiziksel insan testi anlamına gelmez. |

## 3. Özellik durumu

| Alan | Durum | Kanıt / sınır |
|---|---|---|
| Tek GUI, tek pencere, tek döngü | `INTEGRATED`, `VERIFIED` | `test_architecture`; `main_gui.cpp` |
| `real_gui.cpp` panel bileşeni | `INTEGRATED`, `VERIFIED` | Pencere/init/loop içermez; `test_architecture` |
| Demo ağı ve eski özellikler | `IMPLEMENTED`, `INTEGRATED`, `VERIFIED` | 46 durak/9 hat; editör, undo/redo, batch, benchmark testleri |
| Gerçek MVP grafı | `IMPLEMENTED`, `INTEGRATED`, `VERIFIED` | 18 nokta/14 sürüş/2 aktarma; `test_transit`, `test_app` |
| Esenler → Göztepe örneği | `INTEGRATED`, `VERIFIED` | 14 sürüş segmenti, 2 aktarma, 17 ziyaret, 15 farklı ad |
| Ortak Türkçe arama | `IMPLEMENTED`, `INTEGRATED`, `VERIFIED` | `src/core/text.hpp`; iki profilde test |
| Göztepe / Göztepe Mahallesi ayrımı | `INTEGRATED`, `VERIFIED` | M4 ve M7 ayrı; M7 izole |
| Profil izolasyonu | `INTEGRATED`, `VERIFIED` | `GuiState::switch_profile`; `test_app` |
| 0-1 BFS (en az sürüş segmenti) | `IMPLEMENTED`, `INTEGRATED`, `VERIFIED` | `ds::Deque`; `test_transit` |
| Leksikografik Dijkstra (en az aktarma) | `IMPLEMENTED`, `INTEGRATED`, `VERIFIED` | `ds::MinHeap`; `test_transit` |
| Kenar dışlama alternatif adayları | `IMPLEMENTED`, `INTEGRATED`, `VERIFIED` | K-shortest değil; `test_transit` |
| OSM raster harita + ağ/rota overlay | `IMPLEMENTED`, `INTEGRATED`, `VERIFIED` | Otomatik ekran görüntüsü; çevrimdışı karo modu |
| Başlangıç/varış/aktarma markerları | `INTEGRATED`, `VERIFIED` | Overlay ve görsel inceleme |
| Otomatik `fit_route` ve bacak odağı | `INTEGRATED`, `VERIFIED` | `test_transit` fit; panelden bacak seçimi |
| Güzergâh paneli (geniş, kaydırma, resize) | `IMPLEMENTED`, `INTEGRATED`, `VERIFIED` | Kod + ekran görüntüsü; fiziksel sürükleme testi yok |
| Haritadan bacağa tıklayıp panelde seçme | `NOT_IMPLEMENTED` | Yalnız panel → harita yönü var |
| CLI profil bayrakları | `IMPLEMENTED`, `VERIFIED` | `--real`, `--demo`, `--real --demo`, `--schematic` |
| Gerçek CLI | `IMPLEMENTED`, `VERIFIED` | `cli_transit` CTest; 14/2/17 çıktısı |
| `data/istanbul/` kataloğu | `PROTOTYPE` | `routing_ready=false`; runtime rota kaynağı değil |
| `data/geodata/metro_station_records.json` | `NOT_IMPLEMENTED` (runtime) | Kod okumaz; `.gitignore`'da; dağıtım dışı |
| M2 / M3 / M5 / otobüs / vapur | `NOT_IMPLEMENTED` | Bilinçli kapsam dışı |
| Süre / ücret / canlı sefer | `NOT_IMPLEMENTED` | Bilinmiyorsa null/boş; uydurulmaz |
| Aktarma yürüme geometrisi | `NOT_IMPLEMENTED` | Düz çizgi bile uydurulmaz |
| Kanonik fiziksel istasyon kataloğu | `PROTOTYPE` | İnsan onaylı eşleme tamamlanmadı |
| Fiziksel manuel GUI testi | `NOT VERIFIED` | Otomatik ekran görüntüsü var; insan tıklaması yok |
| Erişilebilirlik | `NOT_IMPLEMENTED` | Kapsam dışı |

## 4. Derleme ve test kanıtı

### 4.1 Ortam

- Windows 11 / MSYS2 **UCRT64**
- CMake **4.5.1**
- Ninja **1.13.2**
- g++ **16.2.0**
- SFML **2.6.2**
- Release yapılandırması

```powershell
$env:Path = 'C:\msys64\ucrt64\bin;C:\msys64\usr\bin;' + $env:Path
$env:MSYSTEM = 'UCRT64'
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH='C:/msys64/ucrt64'
cmake --build build -j 4
ctest --test-dir build --output-on-failure
```

Sonuç: **12/12 CTest geçti** (11 doctest programı + 1 CLI testi).

### 4.2 Test sayıları

| Test | Test case | Assertion |
|---|---:|---:|
| `test_transit` | 5 | 1.402 |
| `test_app` | 7 | 65 |
| `test_architecture` | 4 | 23 |
| `test_ds` | 24 | 193.325 |
| `test_model` | 8 | 54 |
| `test_algo` | 16 | 222 |
| `test_service` | 7 | 44 |
| `test_search` | 19 | 115 |
| `test_geo` | 3 | 19 |
| `test_tiles` | 1 | 8 |
| `test_istanbul_catalog` | 8 | 35 |
| **Toplam** | **102** | **195.312** |

`cli_transit` ayrı bir CTest girdisidir; doctest assertion sayısına dahil
değildir.

### 4.3 CLI doğrulaması

```powershell
.\build\rotaist-transit.exe data/transit M1B:910860019 M4:7706814160
```

Çıktı:

```text
Kısıtlı ağ: 14 sürüş segmenti, 2 aktarma, 17 servis noktası ziyareti,
15 farklı ad (yaklaşık); süre ve tarife bilinmiyor.
```

Bu çıktı “14 durak” demez; sayaç sözlüğü `PROJECT_STATUS` ve `MIMARI` ile
aynıdır.

### 4.4 GUI otomasyonu

Windows'ta gerçek pencere açılarak otomatik ekran görüntüleri alındı:

```powershell
.\build\rotaist-gui.exe --real --demo --offline --screenshot gui-smoke-real2.png --frames 25
.\build\rotaist-gui.exe --demo --offline --screenshot gui-smoke-demo.png --frames 30
```

Ayrıca bayraksız başlangıç (gerçek profil) ve `--schematic` (demo/şematik)
kısa duman testleriyle açıldı. Görüntüler incelendi: gerçek profilde Esenler →
Göztepe rotası, sayaç özeti, OSM atfı ve güzergâh paneli; demo profilinde
Levent → Kadıköy, 08:00 profili, şematik harita ve editör alt çubuğu görünür.
Kanıt görselleri
[`figures/gui-gercek-mvp.png`](figures/gui-gercek-mvp.png) ve
[`figures/gui-demo-guncel.png`](figures/gui-demo-guncel.png) altındadır.

Bu **fiziksel masaüstünde insan tarafından yapılan manuel tıklama testi
değildir**. Fare ile panel sürükleme, tüm klavye kısayolları ve dar pencere
kombinasyonları insan tarafından ayrıca denenmelidir.

## 5. Profil ve CLI davranışı

| Komut | Profil | Başlangıç |
|---|---|---|
| `rotaist-gui` | Gerçek (geçerliyse) | OSM; örnek rota yok |
| `rotaist-gui --real` | Gerçek | OSM; örnek rota yok |
| `rotaist-gui --demo` | Demo | Şematik; Levent → Kadıköy, 08:00 |
| `rotaist-gui --real --demo` | Gerçek | OSM; Esenler → Göztepe örneği |
| `rotaist-gui --schematic` | Demo | Şematik |
| `rotaist-gui --offline` | Aktif profil | Karo ağı kullanılmaz |

Gerçek veri yüklenemezse `--real` isteği uyarıyla demo profiline düşer.
İki veri de yoksa uygulama açılmaz ve hata döndürür.

## 6. Gerçek MVP verisi

- 18 servis noktası: M1B 9, B1 4, M4 4, M7 1 izole.
- 14 sürüş kenarı; her biri doğrulanmış OSM LineString geometrisine sahip.
- 2 açık aktarma kenarı: Yenikapı (M1B → B1) ve Ayrılık Çeşmesi (B1 → M4).
- 14 OSM LineString, 294 koordinat.
- M1A/M1B ortak koridoru yalnız meta veridir; M1A rotalanmaz.
- M7 Göztepe Mahallesi grafın geri kalanına bağlı değildir.

Esenler → M4 Göztepe:

- 14 sürüş segmenti,
- 2 aktarma,
- 17 servis noktası ziyareti,
- 15 farklı ad (yaklaşık),
- 5 panel bacağı (3 sürüş + 2 aktarma),
- süre/ücret/canlı sefer: bilinmiyor.

## 7. Arama ve sayaçlar

Ortak arama `src/core/text.hpp` üzerinden Türkçe katlama, noktalama/boşluk
toleransı, token ve sınırlı Levenshtein uygular. Ad, ilçe, hat, tür ve alias
taranır. Aynı adlı farklı servis noktaları birleştirilmez.

Sayaçlar bilinçli olarak ayrıdır:

- `ride_segments`: kullanılan sürüş kenarı; **durak sayısı değil**.
- `service_point_visits`: başlangıç + her varış; aktarma uçları dahil.
- `transfers`: kullanılan aktarma kenarı.
- `unique_named_stations`: yalnız ad eşitliğine göre farklı ad; kanonik
  fiziksel istasyon sayısı değil.

Bu nedenle “14 sürüş segmenti” ile “14 durak” aynı şey değildir ve arayüzde
karıştırılmaz.

## 8. Bilinen sınırlar

- Gerçek ağ yalnız dar bir koridordur; İstanbul geneli değildir.
- M2, M3, M5, otobüs ve vapur yoktur.
- Süre, bekleme, ücret, canlı sefer, erişilebilirlik ve aktarma yürüme
  geometrisi yoktur; bilinmeyen değerler null/boş kalır.
- Alternatif arama K-shortest paths değildir; seçilmiş rotanın kenarlarını
  dışlayan aday aramasıdır.
- `data/istanbul/` katalog prototipi runtime ulaşım grafı değildir.
- `data/geodata/metro_station_records.json` kod tarafından okunmaz ve
  `.gitignore` ile dağıtım dışında tutulur.
- Haritadan bacağa tıklayıp panelde seçme henüz yoktur.
- Fiziksel insan GUI testi, erişilebilirlik ve dar pencere uyumluluğu
  doğrulanmamıştır.
- OSM karo kullanımı ağ erişimine ve OSM karo politikasına bağlıdır.

## 9. Paketleme notu

Bu çalışma ağacında yeni proje kopyası, faz klasörü veya ZIP üretilmedi.
Dağıtım paketi hazırlanırsa `data/geodata/metro_station_records.json`,
`build/`, `tile-cache/`, `imgui.ini`, `results.json` ve ekran görüntüsü
geçici dosyaları dışarıda bırakılmalıdır. Kanonik kaynak ağacı Git ile
izlenen dosyalardır.
