# Esenler – M4 Göztepe MVP verisi

© OpenStreetMap contributors — [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/), [atıf](https://www.openstreetmap.org/copyright). Bu klasör, aşağıdaki OSM ilişki ve düğüm anlık görüntülerinden türetilmiş ODbL veritabanıdır. Değiştirilmiştir: sınırlı hat bölümleri seçilmiş, ilgili ardışık duraklar arasındaki OSM raylarının en kısa bağlı yolu çıkarılmış ve resmî hizmet sırası / aktarma olgusu eklenmiştir. Çıkarım kaynakları ve tekrar üretim betiği dağıtımda `data/raw/osm/` ve `tools/build_transit_mvp.py` içindedir. Canlı veri değildir.

- [OSM M1B relation 4289712](https://www.openstreetmap.org/relation/4289712), [resmî M1B ve aktarma](https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M1B).
- [OSM Marmaray relation 9987139](https://www.openstreetmap.org/relation/9987139), [TCDD güzergâh listesi](https://www.tcddtasimacilik.gov.tr/marmaray/tr/neredennereye).
- [OSM M4 relation 2396287](https://www.openstreetmap.org/relation/2396287), [resmî M4 ve aktarma](https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M4).
- M7 Göztepe Mahallesi: [OSM 7726686093](https://www.openstreetmap.org/node/7726686093), [resmî M7](https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M7); grafın geri kalanına bağlı değildir.

`mvp.json` düğümleri çoğunlukla OSM `stop_position` olup **ray üzerindeki konum proxy'sidir**, giriş veya merkez noktası değildir. OSM ID'ler hizmet/peron noktası düzeyinde tutulur; ortak merkezin tek fiziksel kanonik ID olduğuna dair otomatik birleşme yapılmaz. İlçe alanı henüz tek tek doğrulanmamıştır. Resmî aktarmaların mümkün olduğu belirtilir; yürüme güzergâhı, erişilebilirlik, ücret, süre bilinmez; iki açık aktarım kenarı vardır. M1A ile M1B ortak işletme bölgesi meta veridir, M1A grafı tamamlanmamıştır. 

`route_shapes.geojson` 14 ardışık sürüş bağlantısına ait 294 OSM ray noktasıdır. Her bağlantı aynı ilişkide birbirine bağlı OSM way segmentlerinin arasından çıkarıldı. İlgili çizgiler OSM'nin tek yönlü tarifinde bulunduğundan karşı yöndeki tren için çizim yaklaşık/şematik ray temsili olarak düşünülmelidir; ayrı ters ray geometrisi teyit edilmemiştir. Transferler için çizgi uydurulmaz. İşletme durumunu veya çizimin güncelliğini garanti etmez.
