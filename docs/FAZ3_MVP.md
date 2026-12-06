# Faz 3 — Esenler → M4 Göztepe, dar kapsamlı gerçek ağ MVP

## Çalıştırma
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
ctest --test-dir build --output-on-failure
./build/rotaist-gui --real
# önceden seçilmiş örnek:
./build/rotaist-gui --real --demo
# çevrimdışı (yalnız önbellek varsa arka plan karoları görünür):
./build/rotaist-gui --real --offline
# CLI doğrulama:
./build/rotaist-transit data/transit M1B:910860019 M4:7706814160
```
Başlangıç ve varış alanında yazın ve öneriyi seçin; `Goztepe` aranırsa hem M4 Göztepe hem M7 Göztepe Mahallesi listelenir. M7 izole düğümdür, M7 rotası yoktur. `Rota Bul`, `Alternatif ara`, `Rotaya Sığdır` ve alttaki bacağa tıklama çalışır. Sadece bu koridorda arama/rota yapar; eski demo `./build/rotaist-gui` ile olduğu gibi durur. Alternatif bulunamaması **İstanbul genelinde** alternatif yok demek değildir.

## Kaynak, kapsam ve doğruluk
`data/transit/README.md` ve veri dosyaları kaynak/lisansı açıklar. Metro İstanbul'un M1B sayfası Yenikapı–Otogar ortak M1A/M1B işletmesi ve Yenikapı Marmaray aktarmasını; M4 sayfası Ayrılık Çeşmesi Marmaray aktarmasını belirtir. TCDD sayfasındaki ters sıradan Yenikapı–Sirkeci–Üsküdar–Ayrılıkçeşmesi dizisi doğrulandı. Bunlar güncel sefer çalışacağına garanti değildir.

Bu örnek 18 hizmet noktası, 14 sürüş kenarı, 2 açık aktarma kenarı, 14 OSM şekli içerir. Esenler → Otogar → Kocatepe → Sağmalcılar → Bayrampaşa-Maltepe → Topkapı-Ulubatlı → Emniyet-Fatih → Aksaray → Yenikapı; Marmaray Sirkeci → Üsküdar → Ayrılık Çeşmesi; M4 Acıbadem → Ünalan → Göztepe. Sonuç **14 durak / 2 aktarma**. Genel ağın en kısa/az aktarmalı rotası olarak sunulmaz.

Ayrı `TransitGraph` servis noktaları ve açık sürüş/aktarma kenarlarını yükler; aynı isim veya koordinat otomatik aktarma oluşturmaz. M1A/M1B ortak koridoru meta veride ayrı gösterilir; M1A rotası eklenmedi ve her durakta aktarma yok. M2 grafın kapsamı dışındadır. Aktarma yolları, erişilebilirlik ve bekleme/sürüş süreleri null; gösterilen zaman, ücret veya canlı saat yok. OSM yol ilişkilerinde çıkarılan tek yön ray geometrisi ters yönde yaklaşık çizim olarak etiketlenmiştir. Durak koordinatları OSM stop_position proxy'sidir, tek bir fiziksel merkez noktası olduğuna dair iddia değildir. Kullanıcı bağlantılar için güncel işletme bilgilerini ayrıca kontrol etmelidir.

`Network::build()` ve demo bozulmadan tutuldu. Bu MVP eski `StopSearchService` ve eski Network yerine geçici olarak **ayrı `TransitGraph::search`** kullanır; mevcut arama servisinin gerçek kanonik fiziksel katalog ile birleştirilmesi henüz yapılmadı. Servis düğümleri gerçek OSM ID'leridir; tüm fiziksel istasyonlar için kalıcı, insan onaylı kanonik katalog ve ilçe eşlemesi tamamlanmadı. Eski algoritma fonksiyonları birebir çağrılmaz; yeni graf için uyarlanmış en az durak sıfır/bir maliyetli kuyruk gevşetmesi ve en az aktarma Dijkstra'sı projenin elle yazılmış Queue, MinHeap ve Stack yapılarını kullanır. Zaman ağı ve gerçek maliyet Dijkstra'sı uygulanmadı.

## Test ve sınırlar
- Release CMake ile GUI + CLI derlendi, CTest 9/9 geçti; gerçek MVP verisinde istasyon sırası, çift aktarma, alternatif olmaması, ters rota, Göztepe ayrımı, tam geometri fit, orta noktası sınır dışı olan özel fit, OSM geometri uçları sınandı.
- Xvfb sanal ekranda `xdotool` ile Esenler yazıp seçme, `Goztepe` arama ve M4'ü seçme, rota/alternatif butonu, Marmaray bacağına tıklama ve rotaya sığdırma uygulandı; ekran görüntüleri gözle incelendi. Gerçek OSM karoları başlangıç görünümünde gösterildi; çevrimdışı etkileşimde mevcut karo önbelleği kullanıldı. Bu **fiziksel masaüstünde insan tarafından manuel test değildir**.
- Elle tıklama akışı, Windows/macOS, erişilebilirlik, gerçek zamanlı arıza ve bağımsız saha doğrulaması yapılmadı. Bu nedenle kullanıcının bütün tamamlanma kriterleri karşılanmış sayılmamalıdır.
- Test penceresi için `xvfb-run -a -s '-screen 0 1280x800x24' sh tests/gui_real_smoke.sh`; ekran görüntülerini gözle inceleyin. Bu betik CTest yerine geçmez; `xdotool`, ImageMagick ve Xvfb gerektirir. OSM sunucusuna toplu pan/zoom testi yapmayın, `--offline` kullanın.
