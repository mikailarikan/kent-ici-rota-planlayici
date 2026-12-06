# Esenler – M4 Göztepe MVP verisi

> Bu klasör, RotaİST'in **runtime gerçek ağ kaynağıdır**. Yalnız M1B /
> Marmaray B1 / M4 koridorunu içerir; İstanbul geneli değildir. Süre, ücret,
> canlı sefer ve aktarma yürüme geometrisi yoktur.

© OpenStreetMap contributors — [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/), [atıf](https://www.openstreetmap.org/copyright). Bu klasör, aşağıdaki OSM ilişki ve düğüm anlık görüntülerinden türetilmiş ODbL veritabanıdır. Değiştirilmiştir: sınırlı hat bölümleri seçilmiş, ilgili ardışık duraklar arasındaki OSM raylarının en kısa bağlı yolu çıkarılmış ve resmî hizmet sırası / aktarma olgusu eklenmiştir. Çıkarım kaynakları ve tekrar üretim betiği dağıtımda `data/raw/osm/` ve `tools/build_transit_mvp.py` içindedir. Canlı veri değildir.

## Kaynaklar

- [OSM M1B relation 4289712](https://www.openstreetmap.org/relation/4289712), [resmî M1B ve aktarma](https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M1B).
- [OSM Marmaray relation 9987139](https://www.openstreetmap.org/relation/9987139), [TCDD güzergâh listesi](https://www.tcddtasimacilik.gov.tr/marmaray/tr/neredennereye).
- [OSM M4 relation 2396287](https://www.openstreetmap.org/relation/2396287), [resmî M4 ve aktarma](https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M4).
- M7 Göztepe Mahallesi: [OSM 7726686093](https://www.openstreetmap.org/node/7726686093), [resmî M7](https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M7); grafın geri kalanına bağlı değildir.

Ayrıntılı kaynak sürümleri, SHA-256 ve lisans bilgisi `source_manifest.json`
içindedir.

## Graf kapsamı

- **18 servis noktası**: M1B 9, B1 4, M4 4, M7 1 izole.
- **14 sürüş kenarı**: her biri doğrulanmış bir OSM LineString geometrisine
  sahiptir.
- **2 açık aktarma kenarı**: Yenikapı (M1B → B1) ve Ayrılık Çeşmesi
  (B1 → M4). Aktarma kenarlarının geometrisi yoktur; yürüme süresi veya
  güzergâhı uydurulmaz.
- M1A/M1B ortak koridoru yalnız meta veridir; M1A rotalanmaz.
- M7 Göztepe Mahallesi tek düğümdür ve ana bileşene bağlı değildir.

## Esenler → M4 Göztepe sayaçları

`M1B:910860019` → `M4:7706814160` seçilişmiş rota:

- **14 sürüş segmenti** — “14 durak” değildir.
- **2 aktarma**.
- **17 servis noktası ziyareti** — başlangıç + her kenarın varışı; aktarma
  uçları dahil.
- **15 farklı ad (yaklaşık)** — yalnız ad eşitliğine göre; kanonik fiziksel
  istasyon sayısı değildir.
- **5 panel bacağı**: 3 sürüş + 2 aktarma.
- Süre, ücret, canlı sefer: **bilinmiyor**.

Sıra: Esenler → Otogar → Kocatepe → Sağmalcılar → Bayrampaşa-Maltepe →
Topkapı-Ulubatlı → Emniyet-Fatih → Aksaray → Yenikapı; Marmaray Sirkeci →
Üsküdar → Ayrılık Çeşmesi; M4 Acıbadem → Ünalan → Göztepe.

## Koordinatlar ve geometri

`mvp.json` düğümleri çoğunlukla OSM `stop_position` olup **ray üzerindeki konum proxy'sidir**, giriş veya merkez noktası değildir. OSM ID'ler hizmet/peron noktası düzeyinde tutulur; ortak merkezin tek fiziksel kanonik ID olduğuna dair otomatik birleşme yapılmaz. İlçe alanı henüz tek tek doğrulanmamıştır. Resmî aktarmaların mümkün olduğu belirtilir; yürüme güzergâhı, erişilebilirlik, ücret, süre bilinmez; iki açık aktarma kenarı vardır. M1A ile M1B ortak işletme bölgesi meta veridir, M1A grafı tamamlanmamıştır.

`route_shapes.geojson` 14 ardışık sürüş bağlantısına ait 294 OSM ray noktasıdır. Her bağlantı aynı ilişkide birbirine bağlı OSM way segmentlerinin arasından çıkarıldı. İlgili çizgiler OSM'nin tek yönlü tarifinde bulunduğundan karşı yöndeki tren için çizim yaklaşık/şematik ray temsili olarak düşünülmelidir; ayrı ters ray geometrisi teyit edilmemiştir. Transferler için çizgi uydurulmaz. İşletme durumunu veya çizimin güncelliğini garanti etmez.

## Sınırlar

- M2, M3, M5, otobüs ve vapur kapsam dışıdır.
- Süre, bekleme, ücret, canlı sefer ve erişilebilirlik yoktur.
- Aktarma yürüme geometrisi yoktur; haritada düz çizgi bile çizilmez.
- Aynı adlı farklı istasyonlar otomatik birleştirilmez.
- Veri canlı değildir; güncel işletme bilgisi için resmî kaynaklara
  bakılmalıdır.
