# RotaİST — Güncel Mimari

> Bu belge, RotaİST'in **tek güncel mimari belgesidir** (6 Aralık 2026).
> Güncel durum, test kanıtları ve bilinen sınırlar için
> [`PROJECT_STATUS.md`](PROJECT_STATUS.md) esas alınır. Faz 1 ve Faz 2 teslim
> raporları tarihsel kayıtlardır; güncel MVP kapsamı için
> [`FAZ3_MVP.md`](FAZ3_MVP.md) okunmalıdır. Bu belgeyle çelişen eski raporlarda
> bu belge geçerlidir.

## 1. Tek uygulama ilkesi

RotaİST artık iki ayrı GUI değil, **tek bir C++17 uygulamasıdır**:

- Tek `project()` ve tek `rotaist-gui` hedefi.
- Tek `sf::RenderWindow`, tek ImGui bağlamı (`Init`/`Shutdown`), tek ana döngü.
- Tek `gui::GuiState` ve tek olay döngüsü.
- Demo ağı ile gerçek MVP ağı aynı `RouteProvider` sözleşmesini kullanır.
- `src/gui/real_gui.cpp` bağımsız bir uygulama değildir; yalnız gerçek profil
  panelinin ImGui bileşenidir. İçinde pencere, init veya döngü yoktur.

Bu ilke `tests/test_architecture.cpp` tarafından kaynak düzeyinde denetlenir:
`main_gui.cpp` içinde bir `RenderWindow`, bir `ImGui::SFML::Init`, bir `main`,
bir `while (window.pollEvent(e))` bulunur; `real_gui.cpp` bunların hiçbirini
içermez.

## 2. Katmanlar

```
                         +---------------------------+
                         |        rotaist-gui        |
                         | main_gui.cpp              |
                         | GuiState + UnifiedMap     |
                         +-------------+-------------+
                                       |
                    +------------------+------------------+
                    |                                     |
          +---------v----------+               +----------v---------+
          |   rotaist_app      |               |  GUI çizim/olay    |
          | RouteProvider      |               |  MapView / OsmMap  |
          | RouteResult        |               |  real_gui paneli   |
          | MapOverlay         |               +--------------------+
          +----+----------+----+
               |          |
   +-----------v--+   +---v----------------+
   | DemoProvider |   | TransitProvider    |
   | Network      |   | TransitGraph       |
   | Planner      |   | 0-1 BFS / Dijkstra |
   | Search       |   | arama              |
   +--------------+   +--------------------+
               \          /
            +---v--------v---+
            |  rotaist_core  |
            | DS + model +   |
            | demo algo/I-O  |
            +----------------+
```

Katman kuralları:

- `rotaist_core`: elle yazılmış veri yapıları, demo `Network`, demo
  algoritmaları, I/O ve demo arama servisi. Gerçek MVP'den bağımsızdır.
- `rotaist_transit`: yalnız doğrulanmış `data/transit/` verisini yükleyen
  `TransitGraph`. Demo `Network`'ten bağımsızdır.
- `rotaist_app`: iki veri kaynağını ortak `RouteProvider`, `RouteResult` ve
  `MapOverlay` modeline bağlar. GUI'nin rota/arama için gördüğü sözleşme budur.
- `rotaist-gui`: arama, rota, harita ve paneli çizer. Arama/rota çağrıları
  aktif `RouteProvider` üzerinden yapılır. OSM ağ katmanı bir kez doğrulanmış
  `TransitGraph` geometrisinden kurulur; bu, rota motorunu ikinci kez
  çalıştırmak değil, haritada gösterilecek doğrulanmış çizgileri hazırlamaktır.

## 3. Çalışma zamanı ve profil izolasyonu

`main_gui.cpp` başlangıçta iki veri profilini de yüklemeyi dener:

| Durum | Varsayılan profil |
|---|---|
| Gerçek `data/transit` geçerli | **Gerçek MVP** |
| Gerçek veri yok, demo var | Demo |
| İkisi de yok | Uygulama açılmaz, hata verir |

Profil değişimi `GuiState::switch_profile()` ile yapılır. Bu fonksiyon:

- `origin`/`dest` indekslerini `-1` yapar,
- arama metinlerini temizler,
- önceki `routes`/`has_result`/`selected_leg` sonuçlarını siler,
- modu profile göre sıfırlar (`Real` → en az durak, `Demo` → hızlı),
- demo düzenleme ve saat durumunu kapatır.

Böylece demo durak indeksleri ile gerçek servis noktası indeksleri asla aynı
seçim uzayında karışmaz. Harita da `UnifiedMap::set_style()` ile değişir:
gerçek profil OSM, demo profil şematik harita kullanır.

## 4. Ortak sözleşme

### 4.1 `RouteProvider`

`src/app/route_api.hpp` içindeki soyut arayüz:

- `profile()`, `title()`, `scope_note()`, `data_note()`
- `ready()`, `error()`
- `place_count()`, `place(index)`
- `search(query, limit)`
- `routes(from, to, options)`
- `supports_mode(mode)`, `supports_editing()`

Demo sağlayıcısı tüm demo modlarını ve düzenlemeyi destekler. Gerçek sağlayıcı
yalnız `FewestStops` ve `FewestTransfers` destekler; düzenleme yoktur.

### 4.2 `RouteResult` ve sayaçlar

`RouteResult`, harita ve güzergâh panelinin **tek ortak modelidir**. Aynı sonuç
nesnesinden hem çizim hem metin üretilir.

| Alan | Anlam |
|---|---|
| `ride_segments` | Kullanılan **sürüş kenarı** sayısı. “Durak sayısı” değildir. |
| `service_point_visits` | Başlangıç + her kenarın varışı; aktarma uçları dahil. |
| `transfers` | Kullanılan **aktarma kenarı** sayısı. |
| `unique_named_stations` | Yalnız ad eşitliğine göre farklı ad sayısı; kanonik fiziksel istasyon sayısı değildir. |
| `legs` | Aynı hat üzerindeki ardışık sürüşlerin gruplandığı bacaklar; aktarmalar ayrı bacak. |
| `time_known` / `time_note` | Gerçek profilde `false`; süre uydurulmaz. |
| `overlay` | Haritanın tükettiği `MapOverlay`. |

Esenler → M4 Göztepe örneğinde:

- **14 sürüş segmenti** (14 durak değil),
- **2 aktarma**,
- **17 servis noktası ziyareti**,
- **15 farklı ad (yaklaşık)**,
- 5 güzergâh bacağı: 3 sürüş + 2 aktarma.

`route_count_summary()` bu dili tek yerde üretir; GUI ve CLI aynı terimleri
kullanır. “14 durak” ifadesi gerçek MVP için kullanılmaz.

### 4.3 `MapOverlay`

`MapOverlay`, koordinat sistemini `geographic` ile bildirir:

- `geographic=true`: x=lat, y=lon (gerçek MVP).
- `geographic=false`: şematik x/y (demo).

Alanlar:

- `route`: fit/kadraj için tüm doğrulanmış noktalar,
- `start`, `end`: başlangıç/varış işaretleri,
- `transfers`: aktarma uç noktaları (gerçekte iki aktarma → 4 nokta),
- `legs`: seçilebilir bacaklar; sürüş bacağı doğrulanmış OSM geometrisini taşır,
  aktarma bacağının `points` alanı **boştur** (yürüme geometrisi uydurulmaz).

## 5. Demo yolu

Demo profili eski akademik ağı korur:

- `Network`: 46 durak, 9 hat, 57 segment, 66 durum, 162 kenar.
- `RoutePlanner`: hızlı/dengeli/konfor/az aktarma/az durak, saat profili,
  seferli mod, alternatifler.
- `StopSearchService`: HashMap + Trie + AVL + sınırlı Levenshtein.
- `NetworkEditor`: segment kapatma/açma, yoğunluk, undo/redo, toplu sorgu.

`DemoRouteProvider`, `Route` sonucunu ortak `RouteResult`'a çevirir. Şematik
overlay, `state_path` üzerindeki duraklardan üretilir; süreler demo ağının
temsilî değerleridir ve arayüzde bu şekilde etiketlenir. Demo düzenleme,
undo/redo, batch ve benchmark akışları korunmuştur.

## 6. Gerçek MVP yolu

### 6.1 Veri yükleme ve doğrulama

`TransitGraph::load("data/transit")`:

- `mvp.json` şemasını (`rotaist.transit.mvp.v1`) ve `route_shapes.geojson`
  `FeatureCollection` yapısını doğrular,
- istasyon kimliklerini, OSM ID'lerini ve HTTPS kaynak URL'lerini denetler,
- sürüş kenarlarının geometri uçlarının istasyon koordinatlarıyla eşleşmesini
  ister,
- aktarma kenarlarında geometri bulunmasını reddeder,
- aynı isim veya koordinatı otomatik aktarma yapmaz.

Kapsam: 18 servis noktası, 14 sürüş kenarı, 2 açık aktarma kenarı, 14 OSM
LineString ve 294 koordinat. M1B 9, B1 4, M4 4 servis noktası; M7 Göztepe
Mahallesi 1 izole noktadır. M1A/M1B ortak koridoru yalnız meta veridir; M1A
rotalanmaz.

### 6.2 En az sürüş segmenti — gerçek 0-1 BFS

`least_stops()`:

- sürüş kenarı ağırlığı **1**, aktarma kenarı ağırlığı **0**,
- elle yazılmış `ds::Deque` kullanılır,
- 0 ağırlıklı geçişler öne, 1 ağırlıklı geçişler arkaya eklenir,
- bayat kuyruk kayıtları `du != dist[u]` ile atılır,
- karmaşıklık `O(V + E)`.

Bu, “en az durak” adını taşısa da gerçek MVP'de doğru ölçü **sürüş
segmenti**dir; servis noktası ziyaretleri aktarma uçları nedeniyle daha
fazladır.

### 6.3 En az aktarma — leksikografik Dijkstra

`least_transfers()`:

- öncelik çifti `(transfer, ride_segment)`dir; önce aktarma, sonra sürüş
  segmenti en küçültülür,
- elle yazılmış `ds::MinHeap` kullanılır,
- her düğüm için `(dt, dr)` çifti saklanır; yalnız aynı çift bayat sayılır,
- karmaşıklık `O((V + E) log V)`.

### 6.4 Alternatif arama — kenar dışlama adayları

`alternative_candidates()` **K-shortest paths değildir**. Seçilmiş rotanın her
kenarını sırayla dışlayıp aynı modda yeniden arama yapar; bulunan adayları
imza ile tekilleştirir ve moda göre sıralar. Bu nedenle:

- aynı rota tekrar sunulmaz,
- “İstanbul genelinde alternatif yok” iddiası üretilmez,
- sonuçlar yalnız bu dar ağdaki kenar dışlama adaylarıdır.

### 6.5 Sonuç dönüşümü

`TransitRouteProvider`, ham `Step` dizisini panel için anlamlı bacaklara
gruplar:

- aynı hat üzerindeki ardışık sürüş adımları tek bacak,
- her aktarma kenarı ayrı bacak,
- sürüş bacağı `stops` listesini ve doğrulanmış geometriyi taşır,
- aktarma bacağı yalnız uç noktaları taşır; yürüme süresi/geometrisi yoktur,
- `time_known=false`, süre/ücret/canlı sefer notu açıkça gösterilir.

## 7. Ortak arama

`src/core/text.hpp` iki profil için de tek normalizasyon kaynağıdır:

- `fold_tr`: Türkçe I/İ/ı/i ve diğer harfleri ASCII arama anahtarına katlar,
- `normalize_key`: noktalama ve fazla boşlukları temizler,
- `tokenize`: kelimelere ayırır,
- `edit_distance`: sınırlı Levenshtein (erken çıkış).

Gerçek ağ aramasında puan sırası:

1. tam ad,
2. tam kimlik,
3. tam alternatif ad,
4. ad öneki,
5. kimlik parçası,
6. kelime öneki,
7. ad içi,
8. ilçe,
9. hat kodu / türü,
10. sınırlı fuzzy.

Demo aramasında ek olarak Trie popülerliği eşit puanda öncelik verir; AVL
token/ilçe/hat indeksleri kullanılır. İki profilde de gösterilen adlar
değiştirilmez. Aynı adlı farklı servis noktaları birleştirilmez:
`Göztepe` (M4) ile `Göztepe Mahallesi` (M7) ayrı sonuçlardır. M7 izole olduğu
için M7'ye rota bulunamaz.

## 8. Harita ve güzergâh paneli

### 8.1 `UnifiedMap`

`UnifiedMap`, `MapView` (şematik) ve `OsmMap` (raster) üzerinde tek cephe
sunar:

- `set_style()`: profil değişiminde harita türünü seçer,
- `handle_event()`: tıklama/pan/zoom olaylarını aktif haritaya yönlendirir,
- `set_overlay()` / `clear_overlay()`: ortak rota overlay'i,
- `focus_route()`: rota tamamlanınca otomatik fit,
- `set_selected_leg()` / `focus_leg()`: panelden seçilen bacağı vurgular ve
  kadrajlar,
- `fit()`: rota yoksa ağın tamamına döner.

OSM haritası:

- raster karolar, pan/zoom, önbellek/çevrimdışı mod,
- doğrulanmış istasyon markerları ve ağ çizgileri,
- rota geometrisi, başlangıç/varış ve aktarma markerları,
- seçili bacak kalınlaştırması,
- görünür `© OpenStreetMap contributors` atfı ve copyright bağlantısı.

Aktarma için düz çizgi veya yürüme geometrisi çizilmez.

### 8.2 Güzergâh paneli

Panel tam genişlikte, üst kenarından sürüklenerek yeniden boyutlandırılabilir,
daraltılabilir ve yatay/dikey kaydırılabilir. İçerik:

- `route_count_summary()` özeti,
- bilinen süre varsa toplam süre; gerçekte süre yok notu,
- bayat sonuç uyarısı,
- bacak satırları: hat kodu/rengi, biniş–iniş, sürüş segmenti sayısı,
- seçili bacak vurgusu ve haritada kadraj.

Panel ve harita aynı `RouteResult` nesnesini kullanır; ayrı bir rota modeli
yoktur. Panelden haritaya bacak seçimi `INTEGRATED`'dır. Haritadan tıklanan
bacağın panelde seçilmesi bu sürümde `NOT_IMPLEMENTED`'dır.

## 9. Veri katmanları

| Yol | Rol | Runtime rota kaynağı mı? |
|---|---|---|
| `data/stops.csv`, `data/lines.json` | 46 duraklı demo ağı | Evet (demo profili) |
| `data/transit/mvp.json`, `data/transit/route_shapes.geojson` | Doğrulanmış dar gerçek MVP | Evet (gerçek profil) |
| `data/istanbul/` | Faz 2 katalog/inceleme prototipleri, `routing_ready=false` | **Hayır** |
| `data/geodata/metro_station_records.json` | Lisansı uç noktaya özgü doğrulanmamış yerel snapshot | **Hayır**; `.gitignore`'da, kod okumaz |
| `data/raw/osm/` | OSM kaynak anlık görüntüleri ve manifest | Yalnız kaynak/kanıt |

`data/istanbul/` ve `data/geodata/` birbirine karıştırılmamalıdır. İlki
inceleme kataloğu, ikincisi dağıtılmayan yerel snapshot'tır. Gerçek rota
yalnız `data/transit/` üzerinden üretilir.

## 10. CLI ve profil davranışı

| Komut | Profil | Başlangıç örneği / harita |
|---|---|---|
| `rotaist-gui` | Gerçek (geçerliyse) | OSM, örnek yok |
| `rotaist-gui --real` | Gerçek | OSM, örnek yok |
| `rotaist-gui --demo` | Demo | Şematik, Levent → Kadıköy, 08:00 |
| `rotaist-gui --real --demo` | Gerçek | OSM, Esenler → Göztepe |
| `rotaist-gui --schematic` | Demo | Şematik |
| `rotaist-gui --offline` | Aktif profil | Karo ağı kullanılmaz |

`--screenshot`, `--frames`, `--width`, `--height`, `--data`, `--headless`,
`--tile-url`, `--tile-cache` ve `--allow-local-http` test/otomasyon içindir.
`rotaist-cli` eski demo CLI'sidir; `rotaist-transit` dar gerçek ağ CLI'sidir.

## 11. Test mimarisi

- `test_transit`: gerçek graf, sıra, sayaçlar, ters rota, aktarma kanıtı,
  M7 izolasyonu, fit ve kenar dışlama adayları.
- `test_app`: iki sağlayıcı, ortak `RouteResult`, Esenler → Göztepe sayaçları,
  Göztepe/M7 ayrımı, Türkçe normalizasyon, profil izolasyonu, Deque,
  undo/redo.
- `test_architecture`: tek GUI/tek döngü, `real_gui` panel bileşeni, CMake
  bağlantıları, OSM'nin veri opsiyonelliği.
- `cli_transit`: gerçek CLI çıktısında “14 sürüş segmenti, 2 aktarma,
  17 servis noktası ziyareti” ifadesi.
- Eski testler (`test_ds`, `test_model`, `test_algo`, `test_service`,
  `test_search`, `test_geo`, `test_tiles`, `test_istanbul_catalog`) korunur.

Ayrıntılı sayılar ve son doğrulama için `PROJECT_STATUS.md`.

## 12. Bilinçli sınırlar

- Gerçek ağ yalnız M1B / Marmaray B1 / M4 koridorudur. M2, M3, M5, otobüs ve
  vapur yoktur.
- Süre, bekleme, ücret, canlı sefer, erişilebilirlik ve aktarma yürüme
  geometrisi **bilinmiyorsa boş/null kalır**; tahmin üretilmez.
- Kanonik fiziksel istasyon kataloğu ve ilçe eşlemesi tamamlanmamıştır.
- Alternatif arama K-shortest paths değildir; kenar dışlama adaylarıdır.
- OSM raster kullanımı OSM karo politikasına ve ağ erişimine bağlıdır.
- Fiziksel masaüstünde insan tarafından manuel GUI testi yapılmamıştır;
  otomatik ekran görüntüsü ve birim testleri vardır.
