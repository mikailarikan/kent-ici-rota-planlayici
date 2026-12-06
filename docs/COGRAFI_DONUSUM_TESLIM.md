> **Tarihsel belge:** OSM Faz 1 sonrası güncel durum ve test kapsamı için [Faz 1 teslim raporuna](FAZ1_OSM_TESLIM.md) bakın. Bu belgedeki önceki durum ifadeleri artık geçerli olmayabilir.

# Coğrafi harita ve güzergâh çalışması — kısmi teslim

**Nihai hedef tamamlanmadı.** GUI hâlâ mevcut 46 duraklı, 9 hatlı şematik demo ağını kullanır. Gerçek OSM haritası, gerçek hat geometrileri ve gerçek veriye dayalı rota hesaplama yoktur. Demo sürelerini gerçek tarife/seyahat süresi olarak değerlendirmeyin.

## Durum tablosu

| İstenen | Durum ve kanıt |
|---|---|
| OSM harita entegrasyonu / sağlayıcı | **NOT_IMPLEMENTED** — mevcut harita şematik. |
| Asenkron karo/cache/retry/7 gün/atıf | **NOT_IMPLEMENTED** — indirme yapılmaz; bu yüzden cache ve OSM atfı uygulanmış değildir. |
| WGS84–Mercator/ekran dönüşümü | **VERIFIED** — `src/geo/mercator.hpp`, `test_geo` 3 vaka/19 assertion. **GUI'ye entegre değil.** |
| Metro kaynağından veri | **PROTOTYPE** — 248 kaynak hat-istasyon kaydı JSON'a dönüştürüldü. 18 hat kodu; bu rakamlar benzersiz fiziksel istasyon veya çalışan hat sayısı değildir. Ayrı dosya GUI/CLI grafına bağlı değil. |
| İETT otobüs verisi | **NOT_IMPLEMENTED** — verilen Clip servisi erişilebilir fakat 36 kayıt döndürdü; İstanbul kapsamı doğrulanmadı. Sayfalama aracı yazılmadı. |
| Gerçek hat geometri ve rota vurgusu | **NOT_IMPLEMENTED** — gerçek geometriyle gösterilen 0 hat; demo hatlarının tümü geometri bakımından eksik. |
| Eski x/y | **NOT_IMPLEMENTED** — hâlâ şematik çizimde kullanılıyor; sessizce WGS84 olarak sunulmuyor. |
| Alt güzergâh paneli | **INTEGRATED** — 220 px, tam genişlik, aç/daralt, sürükleme, özet ve dinamik adımlar. Demo bacağı tıklanınca şematik kadraj değişir. Harita → panel seçim bağlantısı/gerçek geometri bacak vurgusu yok. |
| Küçük pencere | **PROTOTYPE** — 800×600'de panel sağdaki kontrolleri ve durum çubuğunu kısmen kesiyor. |
| Derleme/test | **VERIFIED** — Linux Release derleme; CTest 6/6, `test_geo` 3/3 ve 19/19 assertion. |
| GUI manuel test | **PROTOTYPE** — Xvfb üzerinde fare olayları gönderildi ve görüntüler incelendi; fiziksel Windows masaüstünde insan eliyle test edilmedi. |
| İnternetsiz davranış | **VERIFIED** — mevcut yerel demo çalışır; **gerçek çevrimdışı harita değildir**. |
| Veri lisansı | **PROTOTYPE** — kaynak ve bağlantılar belgelendi; GetStations uç noktasının özel yeniden dağıtım şartları bağımsız doğrulanmadı. Dağıtımdan önce kontrol gerekir. |

## Dosyalar

Değiştirilen: `CMakeLists.txt`, `README.md`, `src/gui/main_gui.cpp`, `src/gui/map_view.hpp`, `src/gui/map_view.cpp`, `docs/KURULUM_WINDOWS.md`. Yeni: `src/geo/mercator.hpp`, `tests/test_geo.cpp`, `tools/import_metro.cpp`, `data/geodata/metro_station_records.json`, coğrafya/harita/panel/kaynak/test raporları ve `docs/gui-testleri/panel-*.png`.

Dönüştürülmüş kayıtlar ham kaynak kimliklerini, hat sırasını, kaynak adını ve WGS84 koordinatlarını korur; birleştirme yapılmaz. Araç indirilen dosyayı okur, `Success`, `Data`, kaynak ID ve WGS84 sınırlarını doğrulayıp çıktı üretir; trafik grafik bağlantısı veya süre üretmez. Yeniden çalıştırma ve lisans uyarısı `VERI_KAYNAKLARI.md` dosyasındadır.

## Sonraki kritik işler

1. Kaynak lisanslarını ve tam veri kapsamını kesinleştir; gerçek hat geometrilerini ve doğrulanmış bağlantıları temin et.
2. Sayfalı İETT alma aracını ID temelli eksiksizlik kontrolüyle uygula; istasyon kimliklerini konuma ve kaynağa göre birleştir, belirsizlikleri insan kontrolüne bırak.
3. Graf, geometri ve tarife şemalarını ayır; sürüm, geometri–istasyon uzaklığı, geçersiz geometri, tarihsellik ve bağlantı testleri ekle.
4. Asenkron, sınırlı bellek/disk cache'li, kullanıcı aracısı ve atıflı yapılandırılabilir OSM motorunu yerel sahte sunucuyla test ederek GUI'ye entegre et.
5. Gerçek geometri üzerinde bacak vurgusu ve çift yönlü panel eşleşmesini ekle; dar pencere ve Windows ortamında test et.

## Windows cmd çalıştırma

Paket masaüstüne `rota-ist` klasörü olarak çıkarıldıysa, yeni Komut İstemi'nde aşağıdakileri sırayla çalıştırın. Önce `docs/KURULUM_WINDOWS.md` içindeki CMake, WinLibs GCC 13.1.0 ve SFML 2.6.2 kurulumunu ve DLL kopyalama adımını tamamlayın.

```bat
set "PATH=C:\mingw64\bin;%PATH%"
cd /d "%USERPROFILE%\Desktop\rota-ist"
chcp 65001
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DSFML_DIR=C:/SFML-2.6.2/lib/cmake/SFML
cmake --build build -j2
ctest --test-dir build --output-on-failure
build\rotaist-gui.exe --demo
```

Yol farklıysa `cd /d` satırını kendi klasörünüzle değiştirin. Windows üzerinde bu komutlar bu oturumda çalıştırılmamıştır.
