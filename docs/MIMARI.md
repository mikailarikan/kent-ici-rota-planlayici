# RotaİST — Güncel Mimari

> Son güncelleme: 8 Aralık 2026. Durum/test: [`PROJECT_STATUS.md`](PROJECT_STATUS.md).
> Veri yapıları: [`AKADEMIK.md`](AKADEMIK.md). Çelişkide gerçek kaynak kod geçerlidir.

## 1. Tek uygulama ilkesi

RotaİST tek bir C++17 uygulamasıdır:

- Tek `project()`, tek `rotaist-gui` hedefi.
- Tek `sf::RenderWindow`, tek ImGui bağlamı, tek ana döngü.
- Tek `gui::GuiState`, tek harita cephesi (`UnifiedMap`), tek `RouteResult`.
- Üç profil aynı `RouteProvider` sözleşmesini kullanır.
- `src/gui/real_gui.cpp` bağımsız uygulama değildir; yalnız panel bileşenidir.
  `test_architecture` pencere/init/döngü içermediğini denetler.

## 2. Katmanlar

```
+---------------------------+
|        rotaist-gui        |
| main_gui  GuiState        |
| UnifiedMap / OsmMap       |
| MapView / real_gui panel  |
+-------------+-------------+
              |
+-------------v-------------+
|        rotaist_app        |
| RouteProvider / Result    |
| Demo / Transit / Full     |
+------+-------------+------+
       |             |
+------v------+  +---v------------------+
| rotaist_core|  | rotaist_transit      |
| DS + demo   |  | TransitGraph (MVP)   |
| model/algo  |  | transit::Network     |
| I/O/servis  |  | (tam İstanbul)       |
+-------------+  +----------------------+
```

- `rotaist_core`: elle yazılmış veri yapıları, demo `Network`,
  `RoutePlanner`, `StopSearchService`, `NetworkEditor`, I/O, benchmark.
- `rotaist_transit`: dar `TransitGraph` (M1B/B1/M4) ve tam İstanbul
  `transit::Network` modeli + rota motoru.
- `rotaist_istanbul_catalog`: çevrimdışı veri denetimi; rota grafı üretmez.
- `rotaist_app`: üç sağlayıcı ve ortak model.
- `rotaist-gui`: yalnız çizim/olay; rota ve arama sağlayıcı üzerinden.

## 3. Başlangıç ve profil izolasyonu

`src/gui/startup.hpp` varsayılan profili seçer:

| Durum | Profil |
|---|---|
| Tam ağ hazır | **Tüm İstanbul** |
| Tam ağ yok, Gerçek MVP hazır | Gerçek MVP |
| Yalnız demo hazır | Demo |
| Hiçbiri yok | Uygulama açılmaz, hata verir |

`--full`, `--real`, `--demo` ve `--schematic` bu seçimi geçersiz kılar. Tam ağ
yüklenemezse panelde kırmızı hata ve başlangıç bildirimi vardır; sessiz demo
düşüşü yoktur.

`GuiState::switch_profile()`:

- `origin`/`dest` = -1, arama metinleri temiz,
- `routes`/`has_result`/`selected_leg` temiz,
- mod profile göre sıfır (`Real` → en az durak, diğerleri → hızlı),
- tarih/saat, demo düzenleme ve bacak odağı kapanır.

`main_gui` ayrıca harita overlay'ini, seçili durakları ve kartı temizler.
Böylece profil indeks uzayları karışmaz.

## 4. Ortak sözleşme

### 4.1 RouteProvider — `src/app/route_api.hpp`

- `profile()`, `title()`, `scope_note()`, `data_note()`, `schedule_note()`
- `ready()`, `error()`, `place_count()`, `place(index)`
- `search(query, limit)`, `routable_place(index)`
- `routes(from, to, options)`, `supports_mode(mode)`, `supports_editing()`

`RouteOptions`: mod, kalkış dakikası, ağırlıklar, alternatif sayısı,
`service_date`, maksimum yürüme.

### 4.2 RouteResult ve sayaçlar

| Alan | Anlam |
|---|---|
| `ride_segments` | Kullanılan sürüş kenarı; durak sayısı değil |
| `service_point_visits` | Başlangıç + her varış; aktarma uçları dahil |
| `transfers` | Kullanılan aktarma kenarı |
| `unique_named_stations` | Yalnız ad eşitliği; kanonik istasyon değil |
| `legs` | Aynı hattaki ardışık sürüşler + ayrı aktarma bacakları |
| `time_known` / `time_estimated` / `time_note` | Bilinmeyen/tahmini süre ayrımı |
| `overlay` | Haritanın tükettiği `MapOverlay` |

Esenler → M4 Göztepe: **14 sürüş segmenti, 2 aktarma, 17 ziyaret, 16 farklı ad
(yaklaşık), 5 panel bacağı**. "14 durak" denmez.

### 4.3 MapOverlay

- `geographic=true`: x=lat, y=lon.
- `route`, `start`, `end`, `transfers`, `legs`.
- Sürüş bacağı `LegGeometry` ve doğrulanmış/kaynaklı noktalar taşır.
- Aktarma bacağı yürüme geometrisi taşımaz; yalnız uçlar ve kayıtlı mesafe.
- `LegGeometry`: `Official`, `Gtfs2024`, `StopPolyline`, `Schematic`, `None`.
  Etiketler "bağımsız doğrulanmadı" der; hiçbiri "kesin doğrulanmış" değildir.

## 5. Tam İstanbul yolu

### 5.1 Veri

`transit::Network::load("data/network/network.json")`:

- şema, durak/hat/desen kimlikleri, koordinatlar ve servis alanlarını doğrular,
- 22.737 durak, 1.192 hat, 3.059 desen yükler,
- 3.046 pozitif süreli deseni rotalanabilir sayar,
- desensiz durağı rotalanamaz işaretler,
- `network.json` yoksa/bozuksa açık hata döndürür.

### 5.2 En hızlı — 0-1 BFS

- Sürüş kenarı 1, aktarma 0.
- Elle yazılmış `ds::Deque`; 0 öne, 1 arkaya.
- Bayat kayıt `du != dist[u]` ile atılır.
- **O(V+E)**.

### 5.3 En az aktarma — leksikografik Dijkstra

- Öncelik `(aktarma, sürüş segmenti)`.
- Elle yazılmış `ds::MinHeap`.
- **O((V+E) log V)**.

### 5.4 Alternatifler

`alternative_candidates()` seçili rotanın kenarlarını sırayla dışlar ve aynı
modda yeniden arar. Sonuçlar imza ile tekilleşir. **K-shortest paths değildir.**

### 5.5 Sonuç dönüşümü

`FullRouteProvider` ham `Step` dizisini panel bacaklarına çevirir:

- aynı hattaki ardışık sürüşler tek bacak,
- her aktarma ayrı bacak,
- sürüş bacağı durak listesi + geometri sınıfı + kaynak notu taşır,
- aktarma bacağı kayıtlı mesafe/kaynak/doğrulama durumu taşır,
- süre notu 2024/tahmini/bilinmeyen ayrımını yazar.

## 6. Demo yolu

- `Network`: 46 durak, 9 hat, 57 segment, 66 durum, 162 kenar.
- `RoutePlanner`: hızlı/dengeli/konfor/az aktarma/az durak, saat profili,
  seferli mod, alternatifler.
- `StopSearchService`: HashMap + AVL aralık indeksleri + Trie + sınırlı
  Levenshtein.
- `NetworkEditor`: segment kapatma/açma, yoğunluk, iki Stack ile undo/redo,
  toplu sorgu.
- `DemoRouteProvider` sonucu ortak `RouteResult`'a çevirir; süreler temsilîdir.

## 7. Arama

- `src/core/text.hpp`: Türkçe katlama, noktalama/boşluk normalizasyonu,
  tokenize, sınırlı Levenshtein.
- Demo sırası: tam ad/alias → Trie öneki → AVL token → alt dize → ilçe/hat →
  fuzzy; eşit puanda popülerlik.
- Tam ağ kendi indeksini kullanır; aynı adlı farklı duraklar birleştirilmez.
- `Göztepe` (M4) ve `Göztepe Mahallesi` (M7) ayrı kayıtlardır.

## 8. Harita

### 8.1 UnifiedMap

- `MapView` (şematik) ve `OsmMap` (raster) üzerinde tek cephe.
- `set_style`, `handle_event`, `set_overlay`, `clear_overlay`, `focus_route`,
  `set_selected_leg`, `focus_leg`, `fit`.
- `set_current(nullptr)` güvenli; başarısız rotada eski işaretçi kalmaz.

### 8.2 OsmMap ve StopLayer

- `src/gui/map/stop_layer.hpp`: ızgara tabanlı görünür alan sorgusu.
- `src/gui/map/full_markers.hpp`: 22.737 durak için hafif marker (isim/hat
  metni kopyalanmaz).
- Kümeleme: `zoom < 12.5` veya görünür durak > 1200.
- Seçili başlangıç/varış küme modunda da çizilir.
- Tıklama önceliği: doğrudan durak ≤5 px → rota çizgisi → yakın durak ≤14 px.
- Şehir ölçeğinde bacak seçimi için zoom gerekir.
- Rota çizgisi küme işaretlerinin üstünde yeniden çizilir.

### 8.3 Geometri çizimi

| Sınıf | Çizim |
|---|---|
| `Official` | Düz |
| `Gtfs2024` | Kesikli |
| `StopPolyline` | Kesikli |
| `Schematic` | Kesikli |
| `None` | Çizgi yok |

Kopuk geometri parçaları arasına çizgi çizilmez. İmporter bir
`MultiLineString` parçasını 150 m'den uzak başka parçaya bağlamaz; geometriyi
atlar ve durak polylinesi yedeğine düşer. Mevcut kaynakta 0 MultiLineString
vardır.

## 9. Güzergâh paneli

- Tam genişlik, üst çizgiden yeniden boyutlandırma, daraltma.
- Dikey kaydırma; uzun adlar ve süre/veri notları sarılır.
- `route_count_summary()` tek dil kaynağı.
- Bacak satırları: hat kodu/rengi, biniş–iniş, sürüş segmenti, süre durumu.
- Panelden bacak seçimi haritayı vurgular; haritadan bacak seçimi paneli
  kaydırır (`INTEGRATED`).

## 10. Veri katmanları

| Yol | Rol | Runtime rota kaynağı |
|---|---|---|
| `data/network/network.json` | Tam İstanbul çok modlu ağ | **Evet (varsayılan)** |
| `data/transit/` | Dar Gerçek MVP (M1B/B1/M4) | Evet (ikincil profil) |
| `data/stops.csv`, `data/lines.json` | 46 duraklı demo | Evet (demo) |
| `data/istanbul/` | Katalog/inceleme, `routing_ready=false` | Hayır |
| `data/geodata/metro_station_records.json` | Lisansı doğrulanmamış yerel snapshot | Hayır; `.gitignore` |
| `data/raw/osm/` | OSM kaynak anlık görüntüleri | Yalnız kanıt |

## 11. CLI

| Komut | Profil |
|---|---|
| `rotaist-gui` | Tüm İstanbul (varsa) |
| `--full` | Tüm İstanbul |
| `--full --full-example` | Tüm İstanbul + Esenler → Göztepe |
| `--real` | Gerçek MVP |
| `--real --demo` | Gerçek MVP + örnek rota |
| `--demo` / `--schematic` | Demo / şematik |
| `--offline` | Karo ağı yok |

Test/otomasyon: `--screenshot`, `--frames`, `--width`, `--height`, `--data`,
`--headless`, `--tile-url`, `--tile-cache`, `--allow-local-http`,
`--self-test`.

## 12. Test mimarisi

- `test_transit`: MVP grafı, 0-1 BFS, Dijkstra, aktarma, geometri.
- `test_network`: tam ağ kimlik, arama, servis, tarih.
- `test_data_quality`: veri sayıları, desensiz durak, aktarma sınıfları.
- `test_routing`: 500T/34AS/E-3/SG-2, dokuz tür, çok modlu, tarih, 2024.
- `test_geometry`: kaynaklı geometri ve durak uyumu.
- `test_ui_model`: varsayılan profil, tarih, uzamsal katman, etiketler.
- `test_architecture`: tek GUI/tek döngü, panel bileşeni, CMake bağları.
- `test_ds` / `test_model` / `test_algo` / `test_service` / `test_search` /
  `test_geo` / `test_tiles` / `test_istanbul_catalog` korunur.
- `rotaist-gui --self-test`: sentetik SFML olayları; fiziksel fare değil.

## 13. Bilinçli sınırlar

- HAVAİST, minibüs, taksi dolmuş ve eksik güncel vapur hatları yok.
- Süre/ücret/canlı sefer/erişilebilirlik bilinmiyorsa boş/null.
- Gerçek yaya ağı yok; düz aktarma çizgisi yürüme rotası değil.
- `calendar_dates.txt` yok; tatil/istisna uygulanamaz.
- 299 desensiz hat ve 8.329 rotaya girmeyen durak vardır.
- 348 aktarmanın hiçbiri bağımsız doğrulanmış değildir.
- Alternatifler K-shortest değildir.
- OSM karo kullanımı ağ ve OSM politikasına bağlıdır.

## 12. Yer indeksi ve konumdan konuma rota (Aşama 9)

- `places::PlaceIndex` (`src/places/place_index.cpp`): UTF-8 TSV yükler,
  sıralı ad indeksi ve token ters indeksi kurar. Önek, token, bitişik yazım ve
  Damerau (OSA) adayları üretir; her adayda skor hesaplanır.
- `app::UnifiedSearch`: sağlayıcı durak araması ile yer aramasını birleştirir,
  tür dengesi uygular, aynı adlı durakları sunumda gruplar.
- `app::RouteEndpoint` + `FullRouteProvider::routes_endpoints`: nokta, durak
  veya yer ucunu kabul eder. Nokta için 1200 m içinde en fazla 6 aday,
  `Network::routes_from_candidates` ile çok kaynaklı Dijkstra. Ana graf
  kopyalanmaz; sanal düğüm eklenmez.
- Yürüme bacakları `walk=true`, `from_is_point/to_is_point` ve "düz çizgi
  tahmini" notu ile işaretlenir. Kıta/ilçe su geçişi adayı elenir.
- Harita: gizli marker tıklanamaz; premium türler z≥9,5, otobüs z≥14,2.
  Küme sayıları varsayılan kapalı, gelişmiş görünümde açılır.
- Test: `tests/test_places.cpp` (gerçek veri), `test_ui_model` konum uçları,
  `--self-test` gizli marker/katman/konum rotası.
