# Faz 2 devamı — 1 Aralık 2026

> **Tarihsel belge:** Bu rapor Faz 2 katalog/inceleme çalışmasının kaydıdır.
> “Rota grafı yok” ifadesi o tarihe aittir; güncel gerçek MVP grafı
> `data/transit/` üzerinden çalışır. Güncel durum:
> [`PROJECT_STATUS.md`](PROJECT_STATUS.md); mimari: [`MIMARI.md`](MIMARI.md).

## Sonuç
Rota grafı yok; `routing_ready=false`. Çalışma alanında gerçek 248 hat-istasyon kaydı işlendi: 18 hat, 248 geçici singleton, 45 birleşme adayı, 0 insan doğrulamalı grup. Bunlar fiziksel istasyon sayısı değildir. M3'te 16 ile 19 arası ve M7'de ilk iki kaynak sıra eksik. M1A/M1B/M2/M4/M7 listeleri resmî sayfayla ajan tarafından karşılaştırıldı: 5/5 ad ve gösterim sırası aynı; bu gözlem insan doğrulaması veya geçerli canlı tarife değildir. M2 ekran sırası doğrudan graf için kullanılmaz. M1A/M1B Yenikapı–Otogar ortak işletmesi için 8 kanıtlı çift, insan onayı bekleyen adaydır.

M2 ana desen ve Sanayi Mahallesi–Seyrantepe ayrı mekik; resmî sayfa ayrı peron ve aktarma açıklıyor, süre bilinmiyor. M1B Yenikapı–Marmaray, M4 Ayrılık Çeşmesi–Marmaray resmî aktarım açıklamaları var; düğümler, yürüyüş ayrıntısı, süre ve kaynaklı Marmaray ağı yok. Bunlar aktarım kanıtı, hazır rota değildir. M4 Göztepe (`src:5`) ile M7 Göztepe Mahallesi (`src:159`) farklı tutuldu; Marmaray Göztepe de M4 değildir. Esenler–M4 Göztepe senaryosu çalışıyor denmedi.

## Kaynak ve lisans kararı
- İBB, [Metro İstanbul İstasyon Bilgi Listesi](https://data.ibb.gov.tr/organization/metro-istanbul-a-s) katalog sayfası indeksinde İBB Açık Veri Lisansı gösteriyor. Lisansın [indekslenen metni](https://data.ibb.gov.tr/license) kopyalama, uyarlama ve dağıtıma atıf koşuluyla izin veriyor; CC BY 4.0 ile uyum, lisansın kendisinin CC BY 4.0 olduğu anlamına gelmez. Önceki “lisans bulunamadı” ifadesi artık fazla kesin: lisans metni ve katalog kaydı bulundu.
- [Üçüncü taraf sayfa](https://apify.com/zinin/ispark-metro-destination-access-scorer) GetStations uç noktasını katalog UUID'si ile eşliyor; **resmî kaynak/resource kaydıyla endpoint eşleşmesi ve üçüncü taraf hakları doğrulanamadı**. İBB portalı HTTP 500, sandbox indirmeleri zaman aşımı verdi. İhtiyatlı karar: ham snapshot ve türevlerini ZIP'e koyma; kullanıcıya ait çalışma alanında yerel işle. Operatör web sayfası yeniden kullanım koşulları da teyit edilmediğinden tam listelerin yerel dökümleri ZIP'e alınmadı. Bu hukuki görüş değildir.
- Ham snapshot SHA-256 `c0353075a23ff9d744f98e80de4e34885b746919b9911d917f85b52aa1a09c13`; kaynak sürümü ve güncellik garantisi değil.
- [İBB GTFS](https://data.ibb.gov.tr/dataset/public-transport-gtfs-data) katalogda lisanslı görünse de güncellenmeyeceği söyleniyor; kaynak dosyası alınamadı. İBB hattı/istasyon GeoJSON ve aktarma XLSX de alınamadı. Marmaray B1 ve M11 bu snapshot kapsamı dışında; ayrı işletmeci olarak ele alınmalı.

## Tekrarlama
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
ctest --test-dir build --output-on-failure
build/rotaist-prepare-istanbul data/geodata/metro_station_records.json data/istanbul/station_mapping.json data/istanbul
build/rotaist-validate-istanbul data/istanbul
python3 tools/correlate_evidence.py data/geodata/metro_station_records.json data/istanbul/evidence/official_observations.json data/istanbul/evidence/correlation.json
```
Girdi ve türevler ZIP'te yok; çalıştırmak için kaynağı ve yasal yeniden kullanım durumunu kendiniz temin edin. Hazırlayıcı belirtilen çıktı dosyalarını üzerine yazar; `station_mapping.json` üzerine yazmaz. Hazırlama ve denetleme araçları GUI'ye veya Network'e bağlanmaz.

## Derleme / test
Bu oturumda Debian üzerinde CMake 3.31.6, GNU 14.2 ve SFML 2.6.2 kuruldu; GUI hedefi dahil Release derlemesi yapıldı; CTest **8/8** geçti (katalog ve M2 testleri dahil; tile testi mock ile). Gerçek masaüstü GUI, Windows ve gerçek rota test edilmedi. C++ testleri kaynak doğruluğuna veya insan onayına kanıt değildir.

## C++ ağ adapter tasarımı ve engel
`Network::build()` ortak `Stop` üzerinden hatlar arası otomatik aktarma ve doğrusal `Line::stop_ids` üzerinden çift yönlü segmentler üretir. Ham/eksik kaynakları buna yüklemek yetkisiz birleşme ve sahte kenar riski taşır. Bu yüzden **üretim loader/adapter uygulanmadı**. Önce explicit hizmet deseni + kaynaklı ride segment + yönlü/süreli transfer kenarlarının ve kanonik durak ID→tamsayı eşlemesinin doğrulandığı yeni bir giriş tipi hazırlanmalı; `Network::build` transferleri sadece explicit kenardan üretmeli, süreler null iken Dijkstra zaman ağı kapatılmalı. Mevcut veri yapıları ve algoritmalar korunabilir; uyarlama, geriye uyumlu demo testleriyle ayrı aşamada yapılmalıdır. `rotaist-prepare-istanbul`/`rotaist-validate-istanbul` inceleme loader'ı/denetimidir, routing adapter değildir.

## Tamamlama girdileri
1. İBB portalından “Metro İstanbul İstasyon Bilgi Listesi” resource → GetStations resmî bağlantısı, lisans metni ve üçüncü taraf hakları teyidi. Kaynaklar: `data/geodata/` altında, türevler `data/istanbul/` altında yerel tutulur.
2. Portalda “Raylı Sistem Hatları Vektör Verisi”, “Raylı Sistem İstasyon Noktaları” GeoJSON ve “Raylı Sistemlere Ait Aktarma Bilgileri” XLSX; dosyaları `data/raw/ibb/` altına ve SHA/lisans/tarihi manifest'e koyun. Portal erişimi bu oturumda başarısızdır.
3. Marmaray ve M11 için işletmeciden güncel, yeniden kullanımı izinli hat/istasyon, gerçek sıra, tarifeler ve aktarma kaynakları `data/raw/marmaray/`, `data/raw/m11/`. Eski GTFS yalnız arşiv olarak etiketlenir. Segment geometrisi ve süre boşsa tahmin resmî diye yazılmaz.
4. Adayları insan inceleyip gerekçeli mapping eklemeli, kanıtlı yönlü aktarmalar ve çelişkili sıralar değerlendirilmelidir. Lisans ve güncellik belirsizken dağıtmayın; hiçbir eşleşme sırf ad/mesafe nedeniyle birleştirilmez.
