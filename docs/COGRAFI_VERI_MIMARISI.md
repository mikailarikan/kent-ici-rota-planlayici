> **Tarihsel belge:** OSM Faz 1 sonrası güncel durum ve test kapsamı için [Faz 1 teslim raporuna](FAZ1_OSM_TESLIM.md) bakın. Bu belgedeki önceki durum ifadeleri artık geçerli olmayabilir.

# Coğrafi veri mimarisi — aşamalı çalışma

**Durum: PROTOTYPE. Uygulama gerçek coğrafi haritaya henüz geçmedi.**

`src/geo/mercator.hpp`, WGS84 enlem/boylamı 0–1 arası Web Mercator dünya koordinatlarına, oradan ekran koordinatlarına çevirir. ±85.0511287798066° enlem sınırı uygulanır. Tam tersi dönüşüm, zoomun fare altında sabitlenmesi ve pan fonksiyonları mevcuttur ve birim testleri vardır. Boylam ±180° aralığında doğrulanır; viewport'ta antimeridyen sarımı uygulanmaz. Bu bileşen mevcut `MapView` tarafından kullanılmıyor.

Mevcut `data/stops.csv` x/y değerleri **temsili şematik** konumlardır; enlem/boylam olarak yorumlanmaz. Mevcut rota grafı ve süreleri demo verisidir; gerçek bağlantı, tarife veya seyahat süresi olarak kullanılmamalıdır. `data/geodata/metro_station_records.json` ise bağımsız kaynak kayıtlarıdır; loader, arama ve rota grafına bağlı değildir. Hat-istasyon satırları fiziksel istasyonlara otomatik birleştirilmemiştir.

Gerekli devam işleri: şema sürümlü WGS84 loader; resmi kimlik+konum ile insan denetimli eşleştirme; yönlü gerçek servis grafı; açıkça ayrılmış geometri ve tarife; durak–geometri mesafe kontrolleri; ilgili lisansların doğrulanması. Eski x/y sistemini kaldırmadan veya gerçek verileri doğrulamadan uygulama gerçek coğrafi planlayıcı sayılmaz.
