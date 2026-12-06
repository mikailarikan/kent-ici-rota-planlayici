# Faz 1 teslim raporu — OSM gerçek harita

> **Tarihsel belge:** Bu rapor Faz 1 zamanındaki durumu kaydeder. Gerçek MVP
> grafı, rota overlay'i ve tek GUI entegrasyonu sonradan eklendiği için
> aşağıdaki “gerçek rota yok” ifadeleri artık geçerli değildir. Güncel durum:
> [`PROJECT_STATUS.md`](PROJECT_STATUS.md); mimari: [`MIMARI.md`](MIMARI.md).

## Durum etiketleri

- **INTEGRATED / VERIFIED (Linux):** gerçek OSM ana harita GUI, görünür atıf, İstanbul başlangıcı, demo/OSM modları; gerçek sunucuda tek başlangıç görünümü ve yerel mock ile pan/zoom. `gui-testleri/osm-gercek-baslangic.png`: gerçek OSM, 12/12 karo; bu görsel son UI değişikliklerinden öncedir.
- **INTEGRATED / VERIFIED (yerel mock):** asenkron karo indirme/decode, pan/zoom, cache ve çevrimdışı tekrar; görseller `gui-testleri/son-mock-baslangic.png`, `son-mock-pan.png`, `son-mock-zoom.png`, `son-mock-offline.png`. "Özel karo sağlayıcısı" sunucunun OSM olmadığını açıkça gösterir.
- **INTEGRATED / gözlemsel:** 800×600 sağ panel aşağı kaydırma ve şematik geçiş (`son-800-panel-asagi.png`, `son-sematik.png`), OSM atfı ve eski cache etiketi (`osm-800-son.png`). Alttaki denetimlere yatay scrollbar ile erişilir. Tüm denetimlerin her kombinasyonu otomatik doğrulanmadı. Koordinata ortalama GUI'ye eklendi; elle sayısal girişle uçtan uca doğrulanmadı.
- **IMPLEMENTED / testli:** Mercator ve tile geometri, imleçte zoom/pan matematiği; dedup, taze disk cache, offline, HTTP 503, 304+ETag, no-cache, no-store, disk yazma sınırı, timeout, bozuk PNG yerel mock testleri. Retry-After 429/503 bekleme süreleri, tüm 304/Expires/Age varyasyonları, gerçek servis hataları, resize'ın tüm boyutları ve güvenlik/kaynak tüketimi stres testi ayrı ayrı doğrulanmadı.
- **PROTOTYPE:** `data/geodata/metro_station_records.json` 248 kaynak istasyon-hat kaydı/18 hat; mor noktalar yalnız geçici kaynak markerları, doğrulanmış fiziksel durak veya rota motoru düğümü değildir. Kaynağın uç noktaya özel lisansı ayrıca incelenmeli.
- **NOT_IMPLEMENTED:** gerçek ulaşım grafı, İETT/metro hat geometrisi, gerçek rota çizimi, gerçek durak eşleme, sağlayıcılar için genel amaçlı tam HTTP cache, önceden indirilmiş offline bölge paketleri. Şematik x/y OSM koordinatı olarak kullanılmaz. Rota sonuçları sadece eski demo ağıdır.

## Derleme ve test

Linux Release: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build -j2`, `ctest --test-dir build --output-on-failure`: **7/7 test programı geçti**. Tile testi Xvfb altında yerel HTTP sunucusu kullanır. Windows fiziksel ortamda veya çapraz derlemede test edilmedi; [cmd kurulum reçetesi](KURULUM_WINDOWS.md) doğrulanmamış bir yol haritasıdır ve Windows mock soket testleri atlanır.

## Dosyalar

`src/gui/map/tile_manager.hpp/.cpp`: libcurl worker, disk/RAM/cache politikası; `src/gui/map/osm_map.hpp/.cpp`: OSM görünümü, marker ve atıf; `src/geo/mercator.hpp`: projeksiyon; `src/gui/main_gui.cpp`: kontrol/panel/mod entegrasyonu; `data/map_config.json`: sağlayıcı, UA, cache; `tests/test_tiles.cpp`, `tests/test_geo.cpp`: otomatik test; `tools/import_metro.cpp`: kontrollü çevrimdışı kaynak dönüşümü. Ayrıntılı sınırlar ve OSM politikası [MAP_ENGINE.md](MAP_ENGINE.md). Eski coğrafi dönüşüm/arama belgeleri yazıldıkları zamanın tarihsel raporlarıdır; durum için bu rapor esas alınmalıdır.
