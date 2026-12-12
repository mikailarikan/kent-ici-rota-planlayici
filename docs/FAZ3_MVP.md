# Faz 3 — Esenler → M4 Göztepe, dar kapsamlı gerçek ağ MVP

**Durum:** `INTEGRATED`, otomatik testlerle `VERIFIED`; fiziksel insan GUI
testi `NOT VERIFIED`. Bu belge gerçek MVP koridorunun ayrıntılı kapsamıdır;
güncel genel durum için [`PROJECT_STATUS.md`](PROJECT_STATUS.md), mimari için
[`MIMARI.md`](MIMARI.md) esas alınır.

## Çalıştırma

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH='C:/msys64/ucrt64'
cmake --build build -j 4
ctest --test-dir build --output-on-failure

# Varsayılan: Tüm İstanbul (veri geçerliyse), OSM harita
.\build\rotaist-gui.exe

# Açık profil
.\build\rotaist-gui.exe --real
.\build\rotaist-gui.exe --demo
.\build\rotaist-gui.exe --schematic

# Önceden seçilmiş Esenler → Göztepe örneği
.\build\rotaist-gui.exe --real --demo

# Çevrimdışı / otomatik ekran görüntüsü
.\build\rotaist-gui.exe --real --demo --offline --screenshot ekran.png --frames 30

# CLI doğrulama
.\build\rotaist-transit.exe data/transit M1B:910860019 M4:7706814160
```

Linux'ta aynı komutlar `./build/...` biçimindedir. Ayrıntılı Windows kurulumu
[`KURULUM_WINDOWS.md`](KURULUM_WINDOWS.md).

## Kaynak, kapsam ve doğruluk

`data/transit/README.md` ve `data/transit/source_manifest.json` kaynak/lisansı
açıklar. Metro İstanbul'un M1B sayfası Yenikapı–Otogar ortak M1A/M1B işletmesi
ve Yenikapı Marmaray aktarmasını; M4 sayfası Ayrılık Çeşmesi Marmaray
aktarmasını belirtir. TCDD sayfasındaki ters sıradan Yenikapı–Sirkeci–Üsküdar–
Ayrılıkçeşmesi dizisi doğrulandı. Bunlar güncel sefer çalışacağına garanti
değildir.

Bu örnek **18 servis noktası, 14 sürüş kenarı, 2 açık aktarma kenarı, 14 OSM
şekli ve 294 koordinat** içerir. Sıra:

- M1B: Esenler → Otogar → Kocatepe → Sağmalcılar → Bayrampaşa-Maltepe →
  Topkapı-Ulubatlı → Emniyet-Fatih → Aksaray → Yenikapı,
- Marmaray B1: Yenikapı → Sirkeci → Üsküdar → Ayrılık Çeşmesi,
- M4: Ayrılık Çeşmesi → Acıbadem → Ünalan → Göztepe.

Esenler → M4 Göztepe sonucu:

- **14 sürüş segmenti** (14 durak değil),
- **2 aktarma**,
- **17 servis noktası ziyareti**,
- **15 farklı ad (yaklaşık)**,
- 5 panel bacağı (3 sürüş + 2 aktarma).

“14 durak” ifadesi kullanılmaz. Sayaç sözlüğü `MIMARI.md` ve
`PROJECT_STATUS.md` ile aynıdır.

Ayrı `TransitGraph` servis noktalarını ve açık sürüş/aktarma kenarlarını
yükler; aynı isim veya koordinat otomatik aktarma oluşturmaz. M1A/M1B ortak
koridoru meta veride ayrı gösterilir; M1A rotası eklenmedi ve her durakta
aktarma yok. M2, M3, M5, otobüs ve vapur grafın kapsamı dışındadır. Aktarma
yolları, erişilebilirlik ve bekleme/sürüş süreleri null; gösterilen zaman,
ücret veya canlı saat yok. OSM yol ilişkilerinde çıkarılan tek yön ray
geometrisi ters yönde yaklaşık çizim olarak etiketlenmiştir. Durak
koordinatları OSM `stop_position` proxy'sidir, tek bir fiziksel merkez noktası
olduğuna dair iddia değildir. Kullanıcı bağlantılar için güncel işletme
bilgilerini ayrıca kontrol etmelidir.

## Ortak uygulama entegrasyonu

- `TransitGraph` artık `TransitRouteProvider` üzerinden ortak
  `RouteProvider`/`RouteResult` sözleşmesine bağlıdır.
- Demo ve gerçek profiller aynı GUI, aynı `GuiState`, aynı `UnifiedMap` ve
  aynı güzergâh panelini kullanır.
- Arama üç profilde de `src/core/text.hpp` normalizasyonunu kullanır;
  `Göztepe` (M4) ile `Göztepe Mahallesi` (M7) ayrı sonuçlardır.
- En az sürüş segmenti gerçek 0-1 BFS (`ds::Deque`), en az aktarma
  leksikografik `(aktarma, sürüş segmenti)` Dijkstra (`ds::MinHeap`) ile
  hesaplanır.
- Alternatifler seçilmiş rotanın kenarlarını tek tek dışlayan **aday
  aramasıdır**; K-shortest paths değildir. “İstanbul genelinde alternatif yok”
  sonucu üretilmez.
- `Network::build()` ve demo ağı bozulmadan korunmuştur; demo editör,
  undo/redo ve toplu sorgu aynı GUI'de çalışır.

## GUI davranışı

- Varsayılan profil Tüm İstanbul'dur; tam ağ yoksa Gerçek MVP, o da yoksa Demo açılır.
- `--real --demo` Esenler → Göztepe örneğini seçer ve rotayı hesaplar.
- `--demo` Levent → Kadıköy, 08:00 demo örneğini açar.
- `--schematic` demo/şematik görünümü açar.
- Harita: pan/zoom, istasyon markerları, ağ çizgileri, rota geometrisi,
  başlangıç/varış/aktarma markerları, seçili bacak, otomatik `fit_route`,
  OSM atfı.
- Güzergâh paneli: tam genişlik, sürükleyerek yeniden boyutlandırma,
  daralt/aç, kaydırma, bacak satırları ve seçili bacak vurgusu.
- Panelden seçilen bacak haritada vurgulanır ve kadrajlanır. Haritadan
  tıklanan bacak da panelde seçilir; seçim çift yönlüdür (`INTEGRATED`).

## Test ve sınırlar

- Windows/MSYS2 UCRT64 Release derlemesi başarılı; CTest **17/17** geçti.
- `test_transit`, `test_app`, `test_architecture`, `test_network`,
  `test_data_quality`, `test_routing`, `test_geometry`, `test_ui_model` ve
  `cli_transit` regresyonları kapsar; eski testler korunur.
- Windows'ta gerçek pencere açılarak `--real --demo --offline` ve `--demo
  --offline` otomatik ekran görüntüleri alındı ve incelendi. Kanıt:
  `docs/figures/gui-gercek-mvp.png`, `docs/figures/gui-demo-guncel.png`.
- Bu **fiziksel masaüstünde insan tarafından manuel test değildir**. Elle
  tıklama akışı, panel sürükleme, dar pencere, erişilebilirlik, Windows/macOS
  dışı platformlar, gerçek zamanlı arıza ve bağımsız saha doğrulaması
  yapılmadı.
- OSM sunucusuna toplu pan/zoom testi yapılmadı; çevrimdışı mod kullanıldı.
- `data/istanbul/` katalog prototipi runtime rota kaynağı değildir.
- `data/geodata/metro_station_records.json` kod tarafından okunmaz ve
  `.gitignore` ile dağıtım dışında tutulur.
