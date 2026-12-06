# RotaİST 🚇 — Kent İçi Rota ve Hat Planlayıcı

Veri Yapıları dersi final projesi · **Konu 1:** Kent İçi Rota ve Hat Planlayıcı (Graf + Kuyruk + Arama)

İstanbul-esinli **46 duraklı, 9 hatlı** demo ağ üzerinde en hızlı rota (**Dijkstra**),
en az aktarma (**BFS**), en az durak ve çok kriterli (dengeli/konfor) rota üretir.
Segment kapatma, canlı yoğunluk, **undo/redo**, sefer saati sorgusu ve toplu sorgu
kuyruğu vardır. Tüm veri yapıları (AVL, Trie, min-heap, queue, stack, dinamik dizi,
hash tablosu, sıralama, binary search) **%100 elle yazılmıştır**; çekirdek veri yapıları projede yazılmıştır; GUI, harita ve testler standart kütüphane container’ları da kullanır.

![Demo ağı](docs/figures/ag-haritasi.png)

> **Coğrafi harita:** GUI varsayılan olarak gerçek OSM raster karolarını gösterir. Rota sonuçları hâlâ **şematik demo ağınındır**; OSM üzerine gerçek rota veya hat geometrisi çizilmez. Mor Metro kaynak noktaları doğrulanmamış, geçici kayıt işaretleridir. [Faz 1 teslim raporu](docs/FAZ1_OSM_TESLIM.md) ve [Windows kurulumu](docs/KURULUM_WINDOWS.md).

## Faz 2 durumu

**Kısmi çalışma:** Gerçek İstanbul grafı, aktarmalar, geometri ve gerçek rotalar henüz entegre değil. Kaynak denetimi prototipi eklendi; [Faz 2 kısmi raporu](docs/FAZ2_KISMI_RAPOR.md). Lisansı bu uç noktaya özgü doğrulanmamış Metro kaynak snapshotı kısmi teslim ZIP’ine dahil değildir; GUI demo verisini kullanır.

## Durum

- [x] **Faz 0:** Tasarım planı + veri seti + şemalar
- [x] **Faz 1:** DS kütüphanesi (9 yapı) + birim testler — **24 test, 193.325 assertion**
- [x] **Faz 2:** Model + I/O + CLI iskeleti — **8 test, 54 assertion**
- [x] **Faz 3:** Rota algoritmaları + altın testler — **16 test, 222 assertion**
- [x] **Faz 4:** Dinamik ağ (kapat/aç, undo/redo, yoğunluk, sefer, toplu sorgu) — **7 test, 44 assertion**
- [x] **Faz 5:** GUI (SFML + Dear ImGui) — harita, paneller, düzenleme, bildirimler
- [x] **Faz 6:** CMake + benchmark + karmaşıklık tablosu + cila

**Arama ve seçim testleri:** `test_search` kapsamında 19 test case ve 115 assertion; Linux GUI etkin CTest toplam 7 test programı çalıştırır. GUI etkileşimlerinin doğrulama kapsamı ve kalan eksikler için [teslim raporuna](docs/ARAMA_TESLIM_RAPORU.md) bakın.

## Özellikler

**CLI (`rotaist-cli`)** — betik bayrakları + 8 seçenekli Türkçe etkileşimli menü:
- `--from/--to`, `--mode` (fast/balanced/comfort/fewest_transfers/fewest_stops), `--hour`, `--depart`, `--alts`
- `--json` / `--csv` dışa aktarım, `--batch` toplu sorgu, `--list-stops`, `--line`, `--next-depart`, `--stats`, `--bench`
- ANSI truecolor rozet/rota/tablo (TTY + `NO_COLOR` duyarlı)

**GUI (`rotaist-gui`)** — SFML + Dear ImGui:
- Gerçek OSM karoları: çevrimiçi, görünür alan; zoom, pan, koordinata git ve atıf. Şematik moda geçiş.
- Şematik İstanbul haritası: zoom/pan, Boğaz/Haliç/Marmara, hat renkleri, akan kesikli rota animasyonu
- Durak otomatik tamamlama (ortak arama servisi, Trie/AVL), 5 mod çipi, ağırlık kaydırıcıları, alternatif sekmeleri
- Saat profili + seferli mod, **düzenleme modu** (segment kapat/aç, yoğunluk), undo/redo (Ctrl+Z/Y)
- Toplu sorgu, kapalı segment rozetleri, bildirim (toast) sistemi, `--demo` ve `--screenshot`

## Derleme

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
ctest --test-dir build --output-on-failure     # GUI etkin Linux/Xvfb: 7 test programı
```

Gerekenler: C++17 derleyici, CMake ≥ 3.16. GUI için SFML **2.6**, OpenGL ve libcurl (TLS desteği) gerekir; SFML 3 uyumlu değildir.
SFML yoksa GUI otomatik atlanır; CLI ve testler etkilenmez (`-DROTAIST_BUILD_GUI=OFF`).
Üçüncü parti başlıklar (`third_party/`) depoya gömülüdür: nlohmann/json, doctest, Dear ImGui, imgui-sfml.

**Windows (cmd) için sıfırdan kurulum:** [docs/KURULUM_WINDOWS.md](docs/KURULUM_WINDOWS.md) — derleyici + CMake + SFML adımları ve hazır komutlar.

## Kullanım

```bash
# CLI — Levent → Kadıköy, 08:00 yoğunluk profili
./build/rotaist-cli --from Levent --to Kadıköy --hour 08:00

# En az aktarma + JSON çıktı
./build/rotaist-cli --from Hacıosman --to "Sabiha Gökçen Havalimanı" --mode fewest_transfers --json sonuc.json

# Toplu sorgu (data/requests.json) + benchmark
./build/rotaist-cli --batch data/requests.json --out results.json
./build/rotaist-cli --bench          # bench.csv + bench.md

# GUI — demo rotasıyla aç / ekran görüntüsü al
./build/rotaist-gui --demo
./build/rotaist-gui --demo --screenshot ekran.png --frames 40
```

## Ekran Görüntüleri

| Demo rotası (Levent → Kadıköy, 08:00) | Genel ağ görünümü |
|---|---|
| ![GUI demo](docs/figures/gui-demo.png) | ![GUI genel](docs/figures/gui-genel.png) |

## Belgeler

| Belge | İçerik |
|---|---|
| [docs/TASARIM_PLANI.md](docs/TASARIM_PLANI.md) | Mimari, algoritmalar, test planı, yol haritası |
| [docs/tasarim-plani.html](docs/tasarim-plani.html) | Planın gömülü şemalı, çevrimdışı görsel sürümü |
| [docs/KARMASIKLIK.md](docs/KARMASIKLIK.md) | **Karmaşıklık tablosu** + ölçülen performans + hedef karşılaştırması |
| [bench.md](bench.md) / [bench.csv](bench.csv) | Ham benchmark sonuçları (işleme göre 3 veya 5 tekrar medyanı) |
| [data/](data/) | `stops.csv`, `lines.json`, `config.json`, `requests.json` |

## Performans (özet)

| Ölçüm | Sonuç | Hedef |
|---|---|---|
| Demo rota sorgusu | **2.79 µs** | < 1 ms ✅ |
| 10.000 duraklı sentetik ağ sorgusu | **1.57 ms** | < 50 ms ✅ |
| AVL insert (100k) | **34.2 ms** | < 300 ms ✅ |
| Quicksort / Mergesort / Heapsort (100k) | **5.7 / 9.2 / 9.3 ms** | < 20/30/40 ms ✅ |

Ayrıntı: [docs/KARMASIKLIK.md](docs/KARMASIKLIK.md).

## Teknik

- **Dil:** C++17 (tek dil) · CMake · tek çekirdek kütüphane (`rotaist_core`) + iki çalıştırılabilir (`rotaist-cli`, `rotaist-gui`)
- **Üçüncü parti (yalnızca çevre):** nlohmann/json (I/O), SFML + Dear ImGui (GUI), doctest (test) — çekirdek DS/algoritmalar %100 elle
- **Veri:** JSON/CSV giriş-çıkış · süreler temsilîdir, resmî tarife değildir
- **Ağ:** 46 durak, 9 hat, 57 segment, 66 durum, 162 kenar (48 aktarma), 16 aktarma durağı, tek bileşen

> Ekip: 2 kişi · Kod: Arena asistanı tarafından fazlar halinde · Rapor/blog/sunum: ekip

### Faz 2 devamı
`docs/FAZ2_DEVAM_RAPOR.md` ve `data/istanbul/SCHEMA.md`: yerel veri hazırlama ve validator; lisans teyidi eksik türevler kaynak ZIP'ine alınmaz. Grafik üretimi etkin değildir.

### Faz 3: sınırlı gerçek rota MVP
GUI: `./build/rotaist-gui --real` (demo korunur); hazır örnek: `--real --demo`. OSM atfı, veri ve kısıtlar `data/transit/README.md`; sonuçlar, test ve eksikler `docs/FAZ3_MVP.md`. Yalnız Esenler–Yenikapı–Marmaray–M4 koridoru; gerçek süre veya canlı tarife içermez.
