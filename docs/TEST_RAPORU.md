> **Tarihsel belge:** OSM Faz 1 sonrası güncel durum ve test kapsamı için [Faz 1 teslim raporuna](FAZ1_OSM_TESLIM.md) bakın. Bu belgedeki önceki durum ifadeleri artık geçerli olmayabilir.

# Test raporu — 2026-12-01

- Linux, C++17 Release, SFML 2.6.2: derleme başarılı.
- `ctest --test-dir build --output-on-failure`: **6/6 test programı geçti**; `test_geo`: 3 test case / 19 assertion. Dönüşüm, sınırlar, geçersiz koordinatlar, pan ve fare noktasına sabit zoom matematiği sınandı. Bu testler gerçek harita görünümünü sınamaz.
- Metro kaynak dönüştürme: canlı GetStations yanıtından 248 hat-istasyon kaydı üretildi; boş `Data` hatayla reddedildi ve çıktı oluşturulmadı. Kaynak sürekliliği, lisans ve saha konumu bağımsız doğrulanmadı.
- CLI regresyon kontrolü: Levent→Kadıköy demo ağı 40 dk / 2 aktarma. Bu bir gerçek ulaşım süresi iddiası değildir.
- GUI: Xvfb ve xdotool ile demo penceresi açıldı, ekran görüntüleri gözle incelendi: alt panel gösterimi, daralt/aç, sürükleyerek genişletme, demo rota bacağı seçilip şematik haritada kadraj. Görseller `docs/gui-testleri/panel-*.png`. Bu, fiziksel makinede insan eliyle manuel test değildir. 800×600 görüntüsünde sağ panel ve alt çubuğun kesildiği görüldü.
- **NOT VERIFIED / NOT_IMPLEMENTED:** canlı OSM karo, cache/çevrimdışı, gerçek geometri, gerçek istasyon haritası, bacak geometrisi, İETT sayfalama, Windows derlemesi, fiziksel GUI testi. Kullanılmayan `test_geo` modülünün geçmesi bu özellikleri doğrulamaz.
