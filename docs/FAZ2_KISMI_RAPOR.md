> **Tarihsel belge:** Lisans araştırması ve derleme/test sonuçları için
> `FAZ2_DEVAM_RAPOR.md`; güncel durum için
> [`PROJECT_STATUS.md`](PROJECT_STATUS.md) geçerlidir. Aşağıdaki tarihli rapor
> önceki durumun kaydıdır; gerçek MVP artık `data/transit/` üzerinden çalışır.

# Faz 2 — kısmi teslim ve veri doğruluğu engeli

**Bu, tamamlanmış gerçek rota planlayıcısı değildir.** Faz 1'deki GUI/CLI hâlâ demo grafını kullanır. Yeni kod yalnızca **Faz A için yerel kaynak denetimi ve geçici katalog prototipi**dir; arama servisine, graf veya GUI'ye bağlanmamıştır. Kullanıcı bu uygulamayı gerçek ulaşımda yol tarifi almak için kullanmamalıdır.

## Yapılanlar ve ölçülenler

- **PROTOTYPE / bağımsız testli:** `src/istanbul/catalog.cpp/.hpp` ve `rotaist-audit-metro`, normalized Metro kayıtlarını okur, WGS84 doğrular, tekrar eden kaynak ID'lerini reddeder, sıraları hat kodu ve kaynak `order` alanına göre sıralar, eksik/tekrarlı sıra ve İstanbul inceleme kutusu uyarılarını raporlar. Kutu idari sınır değil yaklaşık bir filtre; sıra boşluğu tek başına eksik işletme istasyonu demek değildir.
- **PROTOTYPE:** istasyon ve hat üyelikleri ayrı dizilerde saklanır; her kaynak kaydı başlangıçta ayrı `src:ID` geçici grubudur. İsim/mesafe/hat/fonksiyon kodu içeren aday listesi yalnız inceleme içindir: aday = aktarma veya birleştirme değildir. `routing_ready=false` her zaman kapalıdır. Geçici grupların sayısı **fiziksel istasyon sayısı değildir**.
- **PROTOTYPE:** `data/istanbul/station_mapping.json` içindeki açıkça insan doğrulamalı ve HTTPS kaynak bağlantılı mapping grupları birleştirilebilir. Boş dosyada hiçbir birleştirme yoktur; araç kanıt bağlantısının içeriğini doğrulamaz, kullanıcı/inceleyici denetimi zorunludur. Her mapping kaynak ID'leri ve kanıtını saklar. Aynı ID'nin birden çok mapping'e girmesi hata; aynı hat içi eşlemeler bu sürümde reddedilir. Birleştirilen noktada koordinat kaynak kayıtlardan ilkine aittir, doğrulanmış ortak peron konumu iddia edilmez.
- **INTEGRATED (derleme yapılandırmasına):** `CMakeLists.txt` yeni bağımsız kütüphane, araç ve testi tanımlar. **CMake derlemesi bu oturumda doğrulanmadı.** Uygulama GUI'sine entegrasyon yapılmadı.

Yerel, eski Faz 1 anlık görüntüsü `data/geodata/metro_station_records.json` üzerinde denetim (bu dosya yeniden dağıtım koşulları uç nokta düzeyinde doğrulanamadığı için bu ZIP'te **yoktur**):

| Ölçüm | Sonuç |
|---|---:|
| Kaynak hat-istasyon kaydı | 248 |
| Kaynak hat kodu | 18 |
| Tekrarlanan source ID | 0 |
| İnsan doğrulamalı mapping grubu | 0 |
| Geçici, birleştirilmemiş grup | 248 (**fiziksel sayı değil**) |
| Yakınlık veya aynı katlanmış adla inceleme adayı | 45 çift (**aktarma sayısı değil**) |
| Yaklaşık İstanbul kutusu dışında kayıt | 0 |
| Doğrulanmış fiziksel istasyon sayısı | Bilinmiyor |
| Doğrulanmış gerçek aktarma sayısı / geometriye sahip hat sayısı | Belirlenmedi / belirlenmedi |

Anlık görüntünün metadata edinim tarihi `2026-12-01`; SHA-256: `c0353075a23ff9d744f98e80de4e34885b746919b9911d917f85b52aa1a09c13`. Bu, anlık görüntünün içeriğini tanımlar; kaynağın güncel veya lisanslı olduğunu doğrulamaz.

| Hat | Üyelik | Kaynak sıra aralığı |
|---|---:|---|
| M1A | 18 | 1–18 |
| M1B | 13 | 1–13 |
| M2 | 16 | 1–16 |
| M3 | 20 | 1–22; 16 ile 19 arasında boşluk |
| M4 | 23 | 1–23 |
| M5 | 24 | 1–24 |
| M6 | 4 | 1–4 |
| M7 | 17 | 3–19; 1–2 yok |
| M8 | 13 | 1–13 |
| M9 | 14 | 1–14 |
| T1 | 31 | 1–31 |
| T3 | 11 | 1–11 |
| T4 | 22 | 1–22 |
| T5 | 14 | 1–14 |
| F1 | 2 | 1–2 |
| F4 | 2 | 1–2 |
| TF1 | 2 | 1–2 |
| TF2 | 2 | 1–2 |

Hiçbir satır, yalnızca bu sıradan üretilmiş doğrulanmış graf değildir. **M2 özellikle kritik:** kaynak sıra Seyrantepe'yi Sanayi Mahallesi ve İTÜ-Ayazağa arasında listeler; Metro İstanbul [M2 sayfası](https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M2) ise Sanayi'den Seyrantepe'ye ayrı mekik ve aktarma olduğunu açıklar. Salt sıralamayla kurulacak Seyrantepe→İTÜ kenarı uydurma olur. T3 daire/yön işletmesi ayrıca incelenmelidir.

Esenler M1B, Göztepe M4 ve Göztepe Mahallesi M7 kayıtları ayrı kaynak üyelikleridir; bunlar ad ve koordinata göre birleştirilmedi. Marmaray B1 kaynakta yok. **Esenler→Göztepe sonucu hesaplanmadı**; B1 dizisi, Yenikapı/Ayrılık Çeşmesi aktarma ilişkileri ve gerekli kaynaklar olmadan doğru sonuç veya süre iddia edilemez.

## Kaynak ve lisans bulguları

1. Metro İstanbul [GetStations](https://api.ibb.gov.tr/MetroIstanbul/api/MetroMobile/V2/GetStations): mevcut normalize anlık görüntünün kaynağı. İBB portalı benzer [istasyon servisi kataloğunu](https://data.ibb.gov.tr/organization/metro-istanbul-a-s) İBB Açık Veri Lisansı ile listeliyor; bunun bu **kesin V2 uç noktasına** uygulanışı/yeniden dağıtım izni ayrıca doğrulanamadı. Bu nedenle ham ve türetilmiş kayıtlar ZIP'e konmadı.
2. [İBB Toplu Ulaşım GTFS](https://data.ibb.gov.tr/dataset/public-transport-gtfs-data): katalog Marmaray, Metro ve şekil/durak/sefer dosyaları ile İBB Açık Veri Lisansı listeliyor. Arama indeksinde Marmaray verisi 24.05.2022, Metro 09.01.2023 ve veri güncellenmeyecek olarak açıklanmış; farklı dil sayfası farklı eski tarihler veriyor. **İçerik/dosya sürümü ve güncelliği doğrulanamadı.** Bu oturumda portal kaynağı/CKAN doğrudan bağlantısı başarısız; dosyalar indirilip incelenemedi. Eski tarife canlı veya güncel olarak gösterilemez.
3. [İBB raylı hat vektör kataloğu](https://data.ibb.gov.tr/group/ulasim-hizmetleri?organization=ulasim-daire-baskanligi): GeoJSON ve İBB lisansı listelenmiş, metadata güncellemesi 05.06.2025. Dosyaya erişilemedi; şema, hat eşleşmeleri, mevcut/planlanan ayrımı ve geometri doğrulanmadı.
4. [İBB aktarma kataloğu](https://data.ibb.gov.tr/organization/metro-istanbul-a-s): XLSX ve İBB lisansı listeleniyor; dosya/şema erişimi doğrulanmadı. Yalnız katalog bilgisi aktarma bağlantısı üretmek için yeterli değildir.
5. 36 kayıtlı İETT Clip katmanı tam şehir otobüs ağı olarak kullanılmadı. OSM çizgi verisi alınmadı. B1/M11 gibi Metro İstanbul dışı hatlar mevcut veriyle eklenmedi.

## İstenilen Faz 2 özelliklerinin durumu

- **NOT_IMPLEMENTED:** doğrulanmış fiziksel katalog, tam hat topolojisi, açık aktarma kenarları, B1, gerçek seyahat süreleri ve tarife.
- **NOT_IMPLEMENTED:** gerçek geometri, tüm hat overlay'leri, rota geometrisi parçalama ve çizimi, rota/alternatif/bacak için fit-route, harita durağı seçimi, panel senkronizasyonu ve gerçek veriye bağlanmış arama.
- **NOT_IMPLEMENTED:** gerçek graf üzerinde Dijkstra/BFS, istenen örnek rota/segment kapatma testleri; Esenler→Göztepe dahil herhangi bir gerçek yolculuk sonucu yok. Demo algoritmaları korunmuştur, gerçek ağda test edilmedi.
- **NOT_IMPLEMENTED:** Faz 2 GUI ekran görüntüleri, fit-route testleri ve gerçek masaüstü doğrulaması. Önceki Faz 1 görselleri Faz 2 kanıtı değildir; ihtiyatlı kaynak dağıtımı için bu kısmi ZIP'te yer almaz.
- **NOT_IMPLEMENTED:** Windows derleme/çalıştırma doğrulaması. `docs/KURULUM_WINDOWS.md` önceki fazın doğrulanmamış reçetesidir.

## Test sonuçları

Bu oturumda sistemde CMake/SFML/Xvfb bulunmadığından **CTest, GUI, karo testleri ve Windows testleri çalıştırılmadı**. Linux'ta g++ 14.2 ile bağımsız derleme/çalıştırma yapıldı:

| Test | Sonuç |
|---|---|
| `test_ds` | 24 case / 193325 assertion geçti |
| `test_model` | 8 / 54 geçti |
| `test_algo` | 16 / 222 geçti |
| `test_service` | 7 / 44 geçti |
| `test_search` | 19 / 115 geçti |
| `test_geo` | 3 / 19 geçti |
| `test_istanbul_catalog` | 6 / 25 geçti |

Son test sentetik kayıtlarla: birleştirmeme, Göztepe ayrımı, açık mapping, yinelenen ID, koordinat reddi, sıra denetimi ve M2 uyarısı. Gerçek fiziksel eşleme veya GUI doğrulaması değildir. Faz 1'in eski Linux 7/7 CTest sonucunun ayrıntıları eski raporda; bugünkü kaynak için CTest sonucu değildir.

## Devam etmek için gerekli dosyalar

Lütfen İBB portalından, dağıtım/lisans bağlantısıyla birlikte erişilebilen orijinal dosyaları sağlayın:
1. `stops`, `routes`, `trips`, `stop_times`, `shapes` ve varsa `transfers`, `calendar`, `frequencies` içeren **Toplu Ulaşım GTFS**, özellikle Marmaray; veri edinim tarihi.
2. Raylı Sistem Hatları Vektör Verisi GeoJSON ve veri açıklaması; varsa istasyon noktaları GeoJSON.
3. Raylı Sistemlere Ait Aktarma Bilgileri XLSX ve ilgili güncel işletmeci/aktarma referansları.
4. Metro `GetStations` kaydının bu uç noktaya özgü lisans/yeniden dağıtım belgesi veya portal kaynak bağlantısı.

Ardından önce doğrulanabilir eşleme ve dal/yön topolojisi; sonra geometri-hat/istasyon mesafe incelemesi ve Marmaray/aktarmalar; sonra gerçek grafik, rota ve fit-route sırasıyla geliştirilebilir. Dosyanın varlığı güncellik veya lisans doğruluğuna eşit değildir.

## Yerel denetim — Windows cmd

Önce `docs/KURULUM_WINDOWS.md` ile derleme ortamını kurun ve komutları **proje kökünde**, aynı cmd oturumunda çalıştırın. Normalize edilmiş kaynak dosya elinizdeyse:

```bat
cmake --build build-ucrt --target rotaist-audit-metro test_istanbul_catalog
build-ucrt\test_istanbul_catalog.exe
build-ucrt\rotaist-audit-metro.exe data\geodata\metro_station_records.json data\istanbul\station_mapping.json data\istanbul\catalog-local.json data\istanbul\review-local.json
```

Kaynak JSON zip'te yoktur; elde edilmeden son komut çalışmaz. Üretilen iki JSON'un lisansı kaynağa bağlıdır; doğrulama olmadan dağıtmayın. Eğer elinizde yalnız ham `GetStations` yanıtı varsa önce önceki `rotaist-import-metro` aracının C++ dönüştürücüsünü kullanın; önce ham kaynağın kullanım koşullarını doğrulayın.

Mapping şeması örneği (sentetik ID'ler; **gerçek eşleme değildir**, kopyalayıp doğrulanmış saymayın):
```json
{"schema":"rotaist.station_mapping.v1","groups":[{"station_id":"ornek","canonical_name":"Örnek","source_ids":[1,2],"review_status":"human_verified","evidence_url":"https://example.org/evidence"}]}
```
