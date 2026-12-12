> **Tarihsel belge:** OSM Faz 1 sonrası güncel durum ve test kapsamı için [Faz 1 teslim raporuna](FAZ1_OSM_TESLIM.md) bakın. Bu belgedeki önceki durum ifadeleri artık geçerli olmayabilir.

# Veri kaynakları ve doğrulama

Erişim kontrol tarihi: **2026-12-01**. Erişim, verinin güncel, eksiksiz veya kullanım koşullarının uygun olduğunu tek başına kanıtlamaz.

## Metro İstanbul GetStations

- Kaynak: https://api.ibb.gov.tr/MetroIstanbul/api/MetroMobile/V2/GetStations
- HTTP 200, `Success:true`, 248 `Data` kaydı; 18 farklı `LineName`. Her kayıtta kaynak Id, hat, sıra ve `DetailInfo.Latitude/Longitude` görüldü. Bunlar **hat-istasyon kaydıdır**, tekilleştirilmiş istasyon sayısı değildir.
- Kaynak örnekleri: M2 Levent 41.0767734293, 29.0136876237; M4 Kadıköy 40.990663811475805, 29.02200761747134. Bunlar kaynakta bildirilen değerlerdir; bağımsız saha doğrulaması yapılmadı.
- `data/geodata/metro_station_records.json` dönüştürülmüş veri anlık görüntüsüdür, uygulamaya bağlanmadı. Kaynak güncelleme tarihi uç noktada tespit edilemedi; ağ/tarife bilgisi değildir.
- Portalda İBB Açık Veri Lisansı kapsamındaki Metro veri kümeleri listelenmektedir; **bu spesifik uç noktanın yeniden dağıtım şartları bağımsız olarak doğrulanmadı.** Yeniden dağıtmadan önce yayıncı şartlarını doğrulayın. Kaynak gösterimi: İstanbul Büyükşehir Belediyesi / Metro İstanbul. Genel lisans: https://data.ibb.gov.tr/license

## İETT ArcGIS aday katmanı

- https://services1.arcgis.com/DbPykcCwUUYq5zKg/ArcGIS/rest/services/IETT_DURAK_Clip/FeatureServer/0
- Metadata HTTP 200: `maxRecordCount=2000`, `supportsPagination=true`, nesne kimliği `OBJECTID_1`. `returnCountOnly` ve `returnIdsOnly` her ikisi de **36 kayıt** verdi. Bu Clip katmanının tüm İstanbul'u kapsadığı kanıtlanmadı; İstanbul geneli veri olarak sunulamaz. Hiçbir İETT kaydı uygulamaya aktarılmadı.
- Metadata servis açıklamasını içerir; bu ArcGIS kopyasının kullanım koşulları ayrıca doğrulanmalıdır. İBB portalında ayrı İETT GeoJSON veri kümesi ve İBB Açık Veri Lisansı listeleniyor: https://data.ibb.gov.tr/en/organization/iett-genel-mudurlugu?license_id=ibb-license . O veri kümesinin bu servisle aynı olduğu doğrulanmadı.
- Gelecek içe aktarma eksiksizlik için Object ID listesi, parti doğrulaması, yinelenen/eksik ID denetimi ve kaynak değişiyorsa tekrar denetimi yapmalıdır. Şu an İETT sayfalama içe aktarımı **NOT_IMPLEMENTED**.

## Hat geometrileri

İBB portalında raylı sistem istasyon noktaları ve hat vektör GeoJSON veri kümeleri listeleniyor: https://data.ibb.gov.tr/group/ulasim-hizmetleri?organization=ulasim-daire-baskanligi . Listede 2025-06-05 güncellemesi ve İBB Açık Veri Lisansı belirtiliyor. Dosyalar bu çalışmada alınmadı, şema veya hat üyelikleri doğrulanmadı. OSM relation veya GTFS shape de alınmadı. **Gerçek geometriyle uygulamada çizilen hat sayısı 0.**

## OSM

Bu sürüm OSM karosu veya OSM verisi indirmez. Kullanım politikası: https://operations.osmfoundation.org/policies/tiles/ ; veri ve atıf: https://www.openstreetmap.org/copyright . OSM verileri ile karoların ayrı koşulları vardır. Gerçek karo entegrasyonu ve görünür atıf henüz yoktur.

## Kaynak dönüştürücüyü Windows cmd ile tekrar çalıştırma

Proje kökünde, derleme ve bağımlılıklar `KURULUM_WINDOWS.md` uyarınca tamamlandıktan sonra:

```bat
curl.exe -fL "https://api.ibb.gov.tr/MetroIstanbul/api/MetroMobile/V2/GetStations" -o metro-kaynak.json
build\rotaist-import-metro.exe metro-kaynak.json data\geodata\metro_station_records.json 2026-12-01
```

İkinci komuttaki tarihi **gerçek indirme günüyle** değiştirin. Araç internete erişmez; tüm girdiyi doğrular, aynı kaynak Id'yi reddeder, koordinatları kontrol eder, sonra JSON üretir. Mevcut uygulama bu dosyayı okumaz. Eksik geometri veya bağlantılar tahmin edilmez. Kaynak lisansı netleşmeden çıktıyı yeniden dağıtmayın.

## OSM yer/adres paketi (Aşama 9)

| Alan | Değer |
|---|---|
| Kaynak | BBBike Istanbul OSM extract |
| URL | https://download.bbbike.org/osm/bbbike/Istanbul/Istanbul.osm.pbf |
| Lisans | ODbL 1.0, atıf: © OpenStreetMap contributors |
| İndirme | 2026-12-09 |
| SHA-256 | `d4ade9838ea9c42c890c12ed2daf48c1d037680595fad194839290a70c6079bd` |
| Üretim | `tools/import_places.py`, yerel PBF, üç geçiş |

Bu paket ulaşım ağından ayrıdır ve `network.json` değiştirilmez. Genel
Nominatim/Overpass API kullanılmadı. Ayrıntı ve sayılar:
[`../data/places/README.md`](../data/places/README.md).
