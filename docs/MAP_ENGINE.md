# OSM karo motoru

**Durum:** `IMPLEMENTED`, `INTEGRATED`; karo motoru ve çevrimdışı/cache
davranışı otomatik testlerle, gerçek MVP harita katmanı otomatik ekran
görüntüsüyle `VERIFIED`. Güncel genel durum için
[`PROJECT_STATUS.md`](PROJECT_STATUS.md), mimari için [`MIMARI.md`](MIMARI.md)
esas alınır. Faz 1'in tarihsel kanıtları
[`FAZ1_OSM_TESLIM.md`](FAZ1_OSM_TESLIM.md) içindedir.

GUI tek harita cephesi (`UnifiedMap`) altında iki görünüm sunar:

- gerçek MVP: OSM raster temel katmanı, doğrulanmış istasyon markerları, ağ
  çizgileri, rota geometrisi, başlangıç/varış/aktarma markerları ve seçili
  bacak,
- demo: ayrı şematik harita.

Gerçek rota overlay'i doğrulanmış OSM sürüş geometrisinden üretilir; aktarma
yürüme geometrisi yoktur ve uydurulmaz. OSM raster kullanımı karo
politikasına ve ağ erişimine bağlıdır.

## Teknik akış

`OsmMap` WGS84/Web Mercator görünümünden `visible_tiles` ile z/x/y çıkarır. Yalnız görünür karolar, merkeze yakın olanlar önce, en çok 256 tane sıraya alınır; sınır durum çipinde bildirilir. Kuyrukta tekrar engellenir ve görünür olmaktan çıkan bekleyen işler atılır. Tek worker libcurl ile ağ/disk ve `sf::Image` decode yapar; `sf::Texture` ve tüm çizim ana thread'dedir. Bekleyen/hatalı alan yer tutucu gösterir. İstek zaman aşımı 3/10 sn, görüntü boyutu üst sınırı 2 MiB ve 256×256 doğrulamasıdır. 429/503'te worker en az 60 sn, sayısal Retry-After ile en fazla 900 sn durur; diğer başarısızlıklar 15 sn sonra yeniden denenir. Kapanış o anki timeout süresine kadar bekleyebilir.

Varsayılan disk sınırı 256 MiB, texture sınırı 256 (ve mevcut görünür sayısı); disk dolunca taze karoları silmek yerine yazma atlanır, dolayısıyla tekrar indirme gerekebilir. Sağlayıcı URL'si bazında ayrı disk alanı kullanılır. HTTP `Cache-Control` max-age/no-cache/no-store, Age, Expires, ETag ve Last-Modified işlenir; başlık yoksa 7 gün kullanılır. ETag/Last-Modified ile 304 koşullu doğrulama yapılır. `no-cache`, `no-store` veya hemen eskiyen görüntü sadece anlık gösterilir, görünür kalırsa 15 sn sonra yeniden doğrulanır; no-store diske yazılmaz ve önceki kopyası silinir. Uygun `stale-if-error` penceresinde eski resim hata/çevrimdışı durumunda sunulabilir ve "eski önbellek" olarak işaretlenir. HTTP direktiflerinin tüm köşe durumlarının eksiksiz genel amaçlı HTTP cache uygulaması olduğu iddia edilmez. Otomatik offline paket, şehir taraması, prefetch yok.

`data/map_config.json` URL/UA/cache dizinini ayarlar; başka sağlayıcının kendi kullanım/lisans/atıf şartlarını kullanıcı uygulamalıdır. OSM için görünür © OpenStreetMap contributors ve copyright URL'si vardır. Dağıtımcı, varsayılan User-Agent'a ulaşılabilir uygulama iletişim bilgisi eklemelidir. OSM politikası: https://operations.osmfoundation.org/policies/tiles/ ; atıf: https://www.openstreetmap.org/copyright . İnternette aşırı kullanım veya yeni servis kuralları için garanti verilmez.
