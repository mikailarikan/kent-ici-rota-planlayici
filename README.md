# RotaİST 🚇 — Kent İçi Rota ve Hat Planlayıcı

RotaİST, İstanbul için çok modlu bir rota ve hat planlayıcısıdır. Veri Yapıları
dersi final projesi kapsamında C++17, SFML 2.6 ve Dear ImGui ile yazılmıştır.
Tek uygulama, tek pencere, tek ana döngü ve tek `RouteResult` modeli vardır.

> Kanonik proje kökü: `rota-ist/` · Son doğrulama: **8 Aralık 2026**

## 1. Amaç

Kullanıcı iki durak seçer; uygulama gerçek İstanbul ağı üzerinde en hızlı veya
en az aktarmalı rotayı bulur, haritada çizer ve güzergâhı bacaklara ayırır.
Akademik gereksinim olan elle yazılmış veri yapıları ve algoritmalar gerçek
akışta kullanılır. Veri uydurulmaz; bilinmeyen süre, ücret ve yürüme
geometrisi boş kalır.

## 2. Profiller

| Profil | Kapsam | Varsayılan |
|---|---|---|
| **Tüm İstanbul** | 22.737 durak, 1.192 hat, 9 ulaşım türü; OSM harita | **Evet** |
| Gerçek MVP | M1B + Marmaray B1 + M4 koridoru; 18 servis noktası | Hayır (gösterim/test) |
| Demo | 46 durak, 9 hat; şematik harita ve düzenleme araçları | Hayır (gösterim/test) |

Tam ağ yüklenemezse uygulama açık hata gösterir. Sessizce demo ağına geçip
gerçek İstanbul rotası hesaplıyormuş gibi davranmaz. Tam ağ yoksa sırayla
Gerçek MVP ve Demo kullanılabilir; hangi profilin açık olduğu harita bilgi
kutusunda yazar.

Normal kullanıcı arayüzünde profil seçici yoktur: uygulama doğrudan **Tüm
İstanbul** profiliyle açılır. Gerçek MVP ve Demo sağlayıcıları `--real`,
`--demo`, `--schematic` komut satırı bayraklarıyla korunur.

## 3. Özellikler

- Türkçe arama: büyük/küçük harf katlama, noktalama toleransı, ad, ilçe, hat,
  tür ve sınırlı yazım hatası toleransı (Trie + AVL + HashMap).
- Haritadan durak seçme; panelden ve haritadan rota bacağı seçme (çift yönlü).
- OSM raster harita: pan/zoom, önbellek, çevrimdışı mod, görünür atıf.
- 22.737 durağın tamamını her karede çizmez: görünür alan sorgusu, zoom/görünür
  sayı tabanlı kümeleme, seçili uçlara öncelik. Küme sayısı yazılmaz.
- En hızlı rota (0-1 BFS) ve en az aktarmalı rota (leksikografik Dijkstra);
  arayüzde sunulan iki rota modu bunlardır.
- Alternatif rota adayları: kenar dışlama adayları; K-shortest paths değildir.
- Rota geometrisi sınıfları ayrı çizilir: kaynaklı düz, tarihî GTFS/durak
  polylinesi/şematik kesikli, bilinmeyen çizgisiz.
- Rota planlama varsayılan olarak tarihsizdir; süreler yaklaşıktır. Hizmet
günü/kalkış saati arayüzü yoktur. Tarih, takvim ve sefer kodu (ISO tarih
doğrulama, `service_date`, `depart`) test ve CLI için korunur;
`calendar_dates.txt` veri paketinde yoktur.
- Aktarma mesafesi, kaynağı ve "bağımsız doğrulanmadı" durumu panelde görünür.
- Profil değişiminde seçim, arama metni, rota, tarih/saat ve overlay temizlenir.
- Uzun güzergâh listesi dikey kaydırılır; panel yeniden boyutlandırılabilir.

## 4. Veri kapsamı

`data/network/network.json` (şema `rotaist.transit.network.v2`), 13,8 MB:

| Ölçü | Sayı |
|---|---:|
| Durak | 22.737 |
| Hat | 1.192 |
| Desen (pattern) | 3.059 |
| Servis geçerli desen | 3.047 |
| Pozitif kenar süresi olan desen | 3.046 |
| **Rotaya girebilen durak** | **14.408** |
| **Rotaya girebilen hat** | **887** |
| Deseni olmayan hat | 299 |
| Hiçbir rotalanabilir desende olmayan durak | 8.329 |
| Aktarma kaydı | 348 (240 resmî liste + 108 küratörlü) |
| Kullanılmayan aday aktarma | 1.097 |

Ulaşım türleri (9): metro, Marmaray, metrobüs, İETT otobüsü, tramvay, vapur,
füniküler, teleferik, İETT havalimanı otobüsü.

Aktarmaların 240'ı resmî raylı sistem listesinden, 108'i küratörlü otobüs-ray
eşlemesinden gelir. İkisi de bağımsız doğrulanmış değildir; "348 doğrulanmış
aktarma" denmez. Aday aktarmalar rotada kullanılmaz.

## 5. Veri yapıları ve algoritmalar

Ayrıntılı dosya/kullanım/karmaşıklık tablosu:
[`docs/AKADEMIK.md`](docs/AKADEMIK.md).

| Yapı / algoritma | Dosya | Gerçek kullanım |
|---|---|---|
| DynamicArray | `src/ds/dynamic_array.hpp` | Tüm model dizileri, arama, batch |
| AVL | `src/ds/avl_tree.hpp` | Token/ilçe/hat aralık indeksi; CLI sıralı listeleme |
| Trie | `src/ds/trie.hpp` | Ad öneki önerileri, popülerlik |
| HashMap | `src/ds/hash_map.hpp` | Kimlik/ad/alias/hat indeksleri |
| MinHeap | `src/ds/min_heap.hpp` | Tam ağ Dijkstra, benchmark |
| Stack | `src/ds/stack.hpp` | Rota yolu geri kurma, undo/redo |
| Queue | `src/ds/queue.hpp` | Bağlı bileşen BFS'i, batch FIFO |
| Deque | `src/ds/deque.hpp` | 0-1 BFS |
| Binary search | `src/ds/binary_search.hpp` | Durak kimliği, sonraki sefer |
| Quicksort | `src/ds/sorting.hpp` | Arama sonuçları, alternatif rotalar |
| Mergesort | `src/ds/sorting.hpp` | Kararlı batch özeti |
| Heapsort | `src/ds/sorting.hpp` | Benchmark karşılaştırması |
| Dijkstra / 0-1 BFS | `src/algo/`, `src/transit/` | Demo ve tam ağ rota motoru |
| JSON / CSV | `src/io/loader.cpp`, `src/transit/network.cpp` | Veri okuma, sonuç yazma |

## 6. Derleme — Windows / MSYS2 UCRT64

Gerekler: C++17, CMake ≥ 3.16, Ninja, SFML **2.6.2**, OpenGL, libcurl (TLS),
MSYS2 UCRT64. SFML 3 uyumlu değildir.

```bash
export PATH=/c/msys64/ucrt64/bin:/c/msys64/usr/bin:$PATH
cmake -S . -B build-final -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64 -DROTAIST_BUILD_GUI=ON
cmake --build build-final -j 4
ctest --test-dir build-final --output-on-failure
```

Yapılandırma çıktısında `RotaİST: GUI etkin (SFML 2.6.2)` görünmelidir.
Ayrıntılı kurulum: [`docs/KURULUM_WINDOWS.md`](docs/KURULUM_WINDOWS.md).

## 7. Çalıştırma

En kolay yol: proje kökündeki `run_rotaist.cmd`. Betik MSYS2 UCRT64 DLL yolunu
ayarlar, derlenmiş `rotaist-gui.exe` dosyasını bulur ve **Tüm İstanbul** profilini
açar. EXE yoksa anlaşılır hata verir.

```bat
run_rotaist.cmd
```

Elle:

```bash
build-final/rotaist-gui.exe --full                  # Tüm İstanbul (varsayılan)
build-final/rotaist-gui.exe --full --full-example   # Esenler → Göztepe örneği
build-final/rotaist-gui.exe --real                  # Gerçek MVP
build-final/rotaist-gui.exe --demo                  # Demo + Levent → Kadıköy
build-final/rotaist-gui.exe --offline               # Karo ağı kullanılmaz
```

CLI:

```bash
build-final/rotaist-transit.exe data/transit M1B:910860019 M4:7706814160
build-final/rotaist-cli.exe --from Levent --to Kadıköy --hour 08:00
build-final/rotaist-cli.exe --bench
```

## 8. Testler

- **CTest: 17/17** (tüm eski hedefler korunur).
- `test_routing`: 9 vaka / 1.081 assertion; 500T, 34AS, E-3, SG-2, dokuz
  ulaşım türü, çok modlu aktarma, tarih ve 2024 tarife regresyonları.
- `test_ui_model`: 6 vaka / 86 assertion; varsayılan profil, tarih, uzamsal
  katman, profil izolasyonu, geometri/aktarma etiketleri.
- `rotaist-gui --self-test`: **32 kontrol, 0 hata**. Sentetik SFML olayları
  gerçek `OsmMap::handle_event` yolundan geçer. Fiziksel insan faresi testi
  değildir.
- Veri kalite, geometri, mimari, ağ, DS, model, algoritma, servis, arama,
  karo ve katalog testleri korunur.

## 9. Örnek rota senaryoları

| Senaryo | Beklenen |
|---|---|
| Esenler → Göztepe (M1B + M4) | 14 sürüş segmenti, 2 aktarma, 17 ziyaret, 16 farklı ad (yaklaşık) |
| 500T uçtan uca | Doğrudan hat, 0 aktarma |
| 34AS uçtan uca | Metrobüs doğrudan hat |
| E-3 / SG-2 | Havalimanı otobüsü doğrudan hat |
| Dokuz tür testi | Her türün gerçek deseni ve duraklarıyla rota bulunur |
| Çok modlu aktarma | İki farklı türü kullanan rota; yalnız kayıtlı aktarma |

Süreler kesin tarife değildir. Statik sonuçta bekleme, sıklığın yarısıdır;
gerçek kalkış saatleriyle aynı değildir.

## 10. Veri kaynakları ve lisanslar

Manifest: `data/network/manifest.json`.

- İETT GTFS 2026 ve İETT durak GeoJSON 2026 — İBB Açık Veri Lisansı.
- Metro İstanbul GetStations 2026 — İBB Açık Veri Lisansı.
- İBB Public Transport GTFS 2024 — İBB Açık Veri Lisansı (tarihî tarife).
- Raylı sistem aktarma listesi — İBB Açık Veri Lisansı.
- OSM raster karolar ve bazı koordinatlar — © OpenStreetMap contributors, ODbL.
- Küratörlü M11/T2/T6 — kaynak sayfalarının lisansları; bağımsız doğrulanmadı.
- `curated_bus_rail` kaydında URL ve lisans alanı **boştur**; bu sınır bilinir.

## 11. Bilinen sınırlar

- HAVAİST, minibüs, taksi dolmuş ve eksik güncel vapur güzergâhları kapsam
  dışıdır. Uygulama İstanbul'un bütün güncel hizmetlerini kapsamaz.
- Gerçek yaya sokak ağı ve yürüme geometrisi yoktur. Aktarma düz çizgisi
  yürüme rotası gibi sunulmaz.
- `calendar_dates.txt` yoktur; resmî tatil/istisna günleri uygulanamaz.
- M1A/M1B/M2/T1/T4/F1 ve Marmaray/vapur tarifelerinin bir kısmı 2024 GTFS'tir;
  güncel tarife değildir.
- Ortalama bekleme gerçek kalkış saatlerinden değil, sıklıktan türetilir.
- 299 hattın deseni yoktur; 8.329 durak rotalanabilir bir desende değildir.
- 348 aktarmanın hiçbiri bağımsız doğrulanmış değildir.
- MultiLineString: mevcut kaynakta 0 adet vardır. İmporter kopuk parçaları
  birleştirmez; bağlantı 150 m'yi aşarsa geometri atlanır ve durak polylinesi
  yedeğine düşülür. Sahte bağlantı çizilmez.
- Alternatif rota K-shortest paths değildir.
- OSM karo kullanımı ağ erişimine ve OSM karo politikasına bağlıdır.
- Fiziksel insan GUI testi yapılmadı; otomatik olay testi ve ekran görüntüsü
  vardır.

## 12. Belgeler

| Belge | İçerik |
|---|---|
| [`docs/PROJECT_STATUS.md`](docs/PROJECT_STATUS.md) | Güncel durum, testler, sınırlar |
| [`docs/MIMARI.md`](docs/MIMARI.md) | Mimari, profiller, rota ve harita akışı |
| [`docs/AKADEMIK.md`](docs/AKADEMIK.md) | Veri yapıları, gerçek kullanım, karmaşıklık |
| [`docs/KURULUM_WINDOWS.md`](docs/KURULUM_WINDOWS.md) | Windows/MSYS2 kurulumu |
| [`data/network/manifest.json`](data/network/manifest.json) | Kaynak, lisans, hash, sınırlar |
| [`AGENTS.md`](AGENTS.md) | Proje ajan kuralları ve doğrulanmış durum |
| [`data/places/README.md`](data/places/README.md) | OSM yer/adres paketi, lisans ve yeniden üretim |

## 13. Akıllı arama ve konumdan konuma rota

- Başlangıç/varış artık yalnız durak değil: yer, kurum, adres, cadde, ilçe,
  mahalle veya haritadan seçilen koordinat olabilir.
- Arama birleşiktir: durak, OSM yeri, adres ve sokak aynı listede, tür
  etiketiyle görünür. Arayüzde kategori düğmesi yoktur; arama her zaman bütün
  kategorilerde (`SearchCategory::All`) çalışır.
- Türkçe katlama, kelime öneki, bitişik yazım ve Damerau (OSA) yazım hatası
  toleransı vardır. Her tuş vuruşunda tüm veri taranmaz; önce aday üretilir.
- Konum ucu seçilince 1200 m içindeki en fazla 6 durak adayı denenir; çok
  kaynaklı Dijkstra ana grafı kopyalamadan en iyi toplam yolculuğu seçer.
- Yürüme bağlantıları düz çizgi × 1,30 tahminidir ve arayüzde açıkça
  "tahmini, gerçek yaya yolu değil" yazar. Su geçişi adayları elenir.
- Aynı adlı duraklar sunumda gruplanır; graf kayıtları birleştirilmez.
- `data/places/` paketi yoksa durak araması ve rota çalışmaya devam eder;
  yer/adres sonuçları görünmez ve durum yazılır.
- Otomatik görsel doğrulama: `--search "..."`, `--from-point lat,lon`,
  `--to-point lat,lon`, `--from-name`, `--to-name`, `--screenshot`.
- Ekran görüntüleri: `docs/screenshots/`.
