# RotaİST — Proje Durumu

> **Son güncelleme:** 8 Aralık 2026 · Kanonik proje: `rota-ist/`
> Mimari: [`MIMARI.md`](MIMARI.md) · Akademik denetim:
> [`AKADEMIK.md`](AKADEMIK.md) · Testler: bu belge.

## 1. Kısa özet

RotaİST tek bir C++17 uygulamasıdır. Aynı GUI, aynı `RouteProvider` sözleşmesi
ve aynı `RouteResult` modeli üzerinde üç profil çalışır:

| Profil | Kapsam | Durum |
|---|---|---|
| **Tüm İstanbul** (varsayılan) | 22.737 durak, 1.192 hat, 9 tür | `INTEGRATED`, `VERIFIED` |
| Gerçek MVP | M1B + Marmaray B1 + M4; 18 servis noktası | `INTEGRATED`, `VERIFIED` |
| Demo | 46 durak, 9 hat; şematik harita, editör | `INTEGRATED`, `VERIFIED` |

Varsayılan açılış Tüm İstanbul'dur. Tam ağ yüklenemezse açık hata gösterilir;
sessiz demo düşüşü yoktur. Tam ağ yoksa Gerçek MVP, o da yoksa Demo açılır.

## 2. Durum etiketleri

| Etiket | Anlam |
|---|---|
| `NOT_IMPLEMENTED` | Yok veya bilinçli kapsam dışı. |
| `PROTOTYPE` | Kod/veri var; ana akışa bağlı değil veya insan doğrulaması bekler. |
| `IMPLEMENTED` | Kod ve arayüz var. |
| `INTEGRATED` | Ana GUI/çalışma akışına bağlı. |
| `VERIFIED` | Belirtilen otomatik test/ölçümle sınandı; fiziksel insan testi değildir. |
| `BLOCKED_BY_DATA_OR_LICENSE` | Veri veya lisans yokluğu nedeniyle yapılamaz. |

## 3. Özellik durumu

| Alan | Durum | Kanıt / sınır |
|---|---|---|
| Tek GUI, tek pencere, tek döngü | `INTEGRATED`, `VERIFIED` | `main_gui.cpp`; `test_architecture` |
| Varsayılan Tüm İstanbul profili | `INTEGRATED`, `VERIFIED` | `startup.hpp`; öz-test |
| Tam ağ arama ve seçim | `INTEGRATED`, `VERIFIED` | 22.737 durak; öz-test |
| Haritadan durak seçme | `INTEGRATED`, `VERIFIED` | Sentetik SFML olayı; öz-test |
| Panel → harita bacak seçimi | `INTEGRATED`, `VERIFIED` | Öz-test |
| Harita → panel bacak seçimi | `INTEGRATED`, `VERIFIED` | Sentetik olay; öz-test |
| Kümeleme + görünür alan çizimi | `INTEGRATED`, `VERIFIED` | 3.493/22.737 görünür, 248 küme; 1,45 ms |
| En hızlı rota (0-1 BFS) | `INTEGRATED`, `VERIFIED` | `test_transit`, `test_routing` |
| En az aktarma (Dijkstra) | `INTEGRATED`, `VERIFIED` | `test_transit`, `test_routing` |
| Alternatif rota adayları | `INTEGRATED`, `VERIFIED` | K-shortest değil; öz-test |
| Otomatik rotaya sığdırma | `INTEGRATED`, `VERIFIED` | Öz-test |
| Tarih ve kalkış saati | `INTEGRATED`, `VERIFIED` | `test_routing`; geçersiz tarih reddi |
| Başarısız rotada eski overlay temizliği | `INTEGRATED`, `VERIFIED` | Aşama 8 düzeltmesi; öz-test |
| 9 ulaşım türü | `INTEGRATED`, `VERIFIED` | `test_routing` dokuz tür senaryosu |
| Çok modlu rota | `INTEGRATED`, `VERIFIED` | Kayıtlı aktarma; `test_routing` |
| Geometri sınıfları | `INTEGRATED`, `VERIFIED` | Düz/kesikli/çizgisiz; `test_ui_model` |
| 240 resmî + 108 küratörlü aktarma | `INTEGRATED`, `VERIFIED` | Bağımsız doğrulanmadı etiketi |
| `calendar_dates.txt` | `BLOCKED_BY_DATA_OR_LICENSE` | Veri paketinde yok |
| Gerçek yaya ağı/geometrisi | `BLOCKED_BY_DATA_OR_LICENSE` | Lisanslı yaya ağı yok |
| HAVAİST, minibüs, taksi dolmuş | `NOT_IMPLEMENTED` | Kapsam dışı |
| Eksik güncel vapur güzergâhları | `NOT_IMPLEMENTED` | Veri eksik |
| Fiziksel insan faresi testi | `NOT VERIFIED` | Sentetik olay + ekran görüntüsü var |

## 4. Veri paketi

`data/network/network.json` — şema `rotaist.transit.network.v2`, 13,8 MB.
Kaynak/lisans/hash: `data/network/manifest.json`.

| Ölçü | Sayı |
|---|---:|
| Durak | 22.737 |
| Hat | 1.192 |
| Desen | 3.059 |
| Servis geçerli desen | 3.047 |
| Pozitif kenar süreli desen | 3.046 |
| Rotaya girebilen durak | 14.408 |
| Rotaya girebilen hat | 887 |
| Desensiz hat | 299 |
| Rotaya girmeyen durak | 8.329 |
| Aktarma | 348 (240 + 108) |
| Kullanılmayan aday aktarma | 1.097 |

Türler: metro, Marmaray, metrobüs, otobüs, tramvay, vapur, füniküler,
teleferik, havalimanı otobüsü.

Zaman sınırları:

- İETT otobüs/metrobüs 2026 GTFS; zaman noktaları arası düz mesafeyle
  interpole edilir (**tahmini**).
- M1A, M1B, M2, T1, T4, F1 ve Marmaray/vapur tarifelerinin bir kısmı **2024
  GTFS**'tir; tarihîdir, 2026 tarifesi değildir.
- Metro süreleri resmî hat süresinden mesafeye göre dağıtılır (**tahmini**).
- Ortalama bekleme sıklığın yarısıdır; gerçek kalkış saati değildir.
- `calendar_dates.txt` yoktur; resmî tatil/istisna uygulanamaz.

## 5. Derleme ve test kanıtı

Ortam: Windows 11, MSYS2 UCRT64, CMake 4.5.1, Ninja 1.13.2, g++ 16.2.0,
SFML 2.6.2, Release, GUI etkin.

```bash
export PATH=/c/msys64/ucrt64/bin:/c/msys64/usr/bin:$PATH
cmake -S . -B build-final -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64 -DROTAIST_BUILD_GUI=ON
cmake --build build-final -j 4
ctest --test-dir build-final --output-on-failure
```

- **CTest 17/17** (eski 17 hedefin tamamı korunur).
- `test_routing`: **9 vaka / 1.081 assertion**.
- `test_ui_model`: **6 vaka / 86 assertion**.
- `rotaist-gui --self-test`: **32 kontrol / 0 hata**.
- Veri hash'leri bu aşamada değişmedi.

Öz-test sentetik SFML olaylarını gerçek `OsmMap::handle_event` yolundan geçirir.
Fiziksel fare, canlı pencere sürükleme veya insan gözüyle manuel tıklama testi
değildir.

## 6. Arayüz

- 1400×900 ve 1000×650 boyutlarında otomatik ekran görüntüsü alındı.
- Sağ panelde profil düğmeleri, arama, tarih/saat, mod ve rota özeti görünür.
- Güzergâh paneli tam genişlikte, dikey kaydırmalı ve yeniden boyutlandırılabilir.
- Uzun süre/veri notları sarılır; yatay taşma yoktur.
- Harita 1400×900'de 3.493/22.737 görünür durak, 248 küme; 1000×650'de
  4.432 görünür, 95 küme.
- Fiziksel insan tarafından manuel tıklama yapılmadı.

## 7. Bilinen sınırlar

- HAVAİST, minibüs, taksi dolmuş ve eksik güncel vapur hatları yoktur.
- Gerçek yaya sokak ağı yoktur; aktarma düz çizgisi yürüme rotası değildir.
- 299 hattın deseni, 8.329 durağın rotalanabilir deseni yoktur.
- 348 aktarmanın hiçbiri bağımsız doğrulanmış değildir.
- `curated_bus_rail` kaynağının URL ve lisans alanı boştur.
- Alternatif arama K-shortest paths değildir.
- OSM karo kullanımı ağ ve OSM politikasına bağlıdır.
- MultiLineString: mevcut veride 0; importer kopuk parçayı birleştirmez,
  150 m üstü boşlukta geometriyi atlar ve durak polylinesi yedeğine düşer.

## 8. Paketleme

Kanonik kaynak `rota-ist/` ağacıdır. `build-*`, `tile-cache/`, `imgui.ini`,
`results.json` ve geçici ekran görüntüleri dağıtım dışıdır. `data/network/`
izlenmiyor olsa da teslim paketinde **bulunmalıdır**; yoksa Tüm İstanbul profili
açılmaz. Yeni proje kopyası veya ZIP üretilmedi.

## 9. Aşama 9 — konumdan konuma planlayıcı

- 160.415 OSM yer/adres kaydı yerel indekste; 18.053 durak ilçesi eşlendi.
- Birleşik arama, Türkçe katlama, önek, bitişik yazım ve Damerau toleransı.
- Konum uçları: 6 aday durak, çok kaynaklı Dijkstra, yürüme × 1,30.
- `test_places` eklendi: CTest 18/18. GUI self-test 42 kontrol, 0 hata.
- Ekran görüntüleri `docs/screenshots/` altında; fiziksel fare testi yapılmadı.
- Kısıtlar: gerçek yaya ağı yok (tahmini bağlantı), calendar_dates yok,
  BBBike extract 34 ilçe içerir, 4.684 durağa ilçe atanamadı.
