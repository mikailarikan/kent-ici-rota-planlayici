# Güzergâh paneli

**Durum:** `IMPLEMENTED`, `INTEGRATED`; otomatik ekran görüntüsüyle
`VERIFIED`, fiziksel insan sürükleme testi `NOT VERIFIED`.

Panel, tek GUI'nin alt kısmında **tam genişlikte** çalışır ve üç profilde de
(Tüm İstanbul, Gerçek MVP, Demo) aynı `app::RouteResult` modelini tüketir.
Harita ile panel ayrı rota modelleri kullanmaz.

## Yerleşim ve etkileşim

- Başlangıç yüksekliği 220 px'tir; üstteki ince sürükleme alanı yüksekliği
  değiştirir.
- “Güzergâhı daralt / aç” düğmesi paneli kapatır/açar.
- İçerik dikey ve yatay kaydırılabilir.
- Panel genişliği pencere genişliğine bağlıdır; sağdaki arama paneliyle
  çakışmaz.
- Küçük pencerelerde panel yüksekliği sınırlanır; tüm denetimlerin her dar
  boyutta görünür kalması doğrulanmamıştır.

## İçerik

- `route_count_summary()` özeti: sürüş segmenti, servis noktası ziyareti,
  aktarma ve yaklaşık farklı ad sayısı.
- Bilinen süre varsa toplam süre; gerçek profilde “süre bilinmiyor” notu.
- Seçim değiştiyse “sonuç güncel değil” uyarısı.
- Bacak satırları:
  - sürüş bacağı: hat kodu/rengi, biniş → iniş, sürüş segmenti sayısı,
    ara duraklar, süre varsa süre; gerçekte “süre bilinmiyor”,
  - aktarma bacağı: aktarma uçları ve “süre/geometri bilinmiyor” notu.
- Seçili bacak vurgulanır.

## Harita bağlantısı

Panelden bir bacağa tıklandığında:

- `GuiState::selected_leg` güncellenir,
- `UnifiedMap::set_selected_leg()` ile haritada kalınlaştırma yapılır,
- `UnifiedMap::focus_leg()` ile o bacak kadrajlanır.

Gerçek profilde sürüş bacağı doğrulanmış OSM geometrisini kullanır; aktarma
bacağı için geometri uydurulmaz. Demo profilde şematik koordinatlar kullanılır.

**Haritadan tıklanan bacak** panelde seçilir ve görünür alana kaydırılır;
seçim çift yönlüdür (`INTEGRATED`, sentetik SFML olayıyla `VERIFIED`).
Şehir ölçeğinde bacak seçimi için zoom gerekir. Uzun süre/aktarma notları
sarılır; yatay taşma yapmaz.

## Doğrulama ve sınırlar

- Üç profilde panelin dolu hâli otomatik ekran görüntüsünde görülmüştür.
- CTest 17/17; `test_ui_model` ve `--self-test` panel/bacak seçimini kapsar.
- Panel yüksekliğini fareyle sürükleme, daraltma/açma ve dar pencere
  kombinasyonları fiziksel masaüstünde insan tarafından denenmemiştir.
- Erişilebilirlik (klavye odak sırası, ekran okuyucu) kapsam dışıdır.
- Ayrıntılı mimari: [`MIMARI.md`](MIMARI.md); güncel durum:
  [`PROJECT_STATUS.md`](PROJECT_STATUS.md).
