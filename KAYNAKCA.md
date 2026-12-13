# RotaİST – Kaynakça ve Yararlanılan Kaynaklar

## 1. Coğrafi Veri ve Harita Kaynakları

### [1] OpenStreetMap (OSM)
İstanbul'un gerçek dünya haritasının görüntülenmesi, coğrafi koordinatların kullanılması, ulaşım güzergâhlarının çizilmesi ve coğrafi verilerin elde edilmesi amacıyla kullanılmıştır. Uygulamanın temel harita altyapısını oluşturmaktadır.
- **Kaynak:** <https://www.openstreetmap.org/>
- **Harita karo hizmeti:** <https://tile.openstreetmap.org/>

### [2] BBBike – Istanbul OpenStreetMap Extract
İstanbul bölgesine ait OpenStreetMap verilerinin PBF formatında elde edilmesi amacıyla kullanılmıştır. Bu veri kaynağı işlenerek uygulamanın çevrimdışı adres ve yer arama sistemi oluşturulmuştur.

Kaynak verilerden toplam **160.415** kayıt elde edilmiştir:
- 34.907 adres kaydı
- 72.607 ilgi noktası ve kurum (POI) kaydı
- 52.010 cadde ve sokak kaydı
- 891 yerleşim ve yer adı kaydı

Ayrıca ilçe ve mahalle sınırlarının belirlenmesi ve ulaşım duraklarının coğrafi bölgelerle eşleştirilmesi amacıyla kullanılmıştır.
- **Kaynak:** <https://download.bbbike.org/osm/bbbike/Istanbul/>
- **Doğrudan veri dosyası:** <https://download.bbbike.org/osm/bbbike/Istanbul/Istanbul.osm.pbf>
- **Veri indirme tarihi:** 9 Aralık 2026

### [3] OpenStreetMap Nominatim
Bazı eksik raylı sistem istasyonlarının coğrafi koordinatlarının belirlenmesi ve konum bilgilerinin tamamlanması amacıyla yararlanılmıştır. Uygulamanın 160.415 kayıtlık ana adres arama sistemi Nominatim API üzerinden değil, yerel OSM verilerinin işlenmesiyle oluşturulmuştur.
- **Kaynak:** <https://nominatim.openstreetmap.org/>
- **Dokümantasyon:** <https://nominatim.org/release-docs/latest/>

### [4] OpenStreetMap API
İlk gerçek ulaşım ağı prototipinde raylı sistemlerin durak konumlarının, ray geometrilerinin ve güzergâh bağlantılarının elde edilmesi amacıyla kullanılmıştır.
- **Kaynak:** <https://www.openstreetmap.org/>
- **Kullanılan belirli OSM kayıtları:**
  - M1B Metro hattı: <https://www.openstreetmap.org/relation/4289712>
  - Marmaray hattı: <https://www.openstreetmap.org/relation/9987139>
  - M4 Metro hattı: <https://www.openstreetmap.org/relation/2396287>
  - M7 Göztepe Mahallesi istasyonu: <https://www.openstreetmap.org/node/7726686093>

---

## 2. Toplu Taşıma ve Ulaşım Veri Kaynakları

### [5] İstanbul Büyükşehir Belediyesi Açık Veri Portalı
İstanbul'un toplu taşıma sistemine ait açık veri setlerinin temin edilmesinde kullanılan temel resmî veri kaynağıdır. Otobüs, metrobüs, raylı sistem, deniz ulaşımı, durak, güzergâh ve aktarma verileri bu portal üzerinden elde edilmiştir.
- **Kaynak:** <https://data.ibb.gov.tr/>
- **Ulaşım veri kategorisi:** <https://data.ibb.gov.tr/group/ulasim-hizmetleri>

### [6] İETT Genel Müdürlüğü
İstanbul'daki otobüs ve metrobüs hatlarının, durak bilgilerinin, güzergâhların ve ulaşım hizmetlerine ilişkin açık veri kayıtlarının temel sağlayıcısıdır.
- **Resmî internet sitesi:** <https://iett.istanbul/>
- **Açık veri kataloğu:** <https://data.ibb.gov.tr/organization/iett-genel-mudurlugu>

### [7] İETT GTFS Veri Seti – 2026
Otobüs ve metrobüs ulaşım ağının oluşturulması amacıyla kullanılmıştır. Hatların durak sıraları, servis desenleri, duraklar arasındaki bağlantılar ve sefer kayıtları bu veri setinden elde edilerek graf tabanlı rota hesaplama sistemine aktarılmıştır.
- **Kullanılan veri bileşenleri:** `agency`, `routes`, `trips`, `stops`, `stop_times`, `calendar`
- **Kaynak:** <https://data.ibb.gov.tr/dataset/iett-gtfs-verisi>
- **Hizmet geçerlilik aralığı:** 16 Mart 2026 – 31 Aralık 2026

### [8] İETT Otobüs Durakları GeoJSON Veri Seti
İstanbul genelindeki İETT duraklarının coğrafi koordinatlarının elde edilmesi, GTFS durak kayıtlarıyla eşleştirilmesi ve konuma yakın ulaşım noktalarının bulunması amacıyla kullanılmıştır.
- **Kaynak:** <https://data.ibb.gov.tr/dataset/af3c70e8-82d6-44e2-84cf-2e364c242227>

### [9] İETT Hat Güzergâhları GeoJSON Veri Seti
Otobüs ve metrobüs hatlarının gerçek güzergâh geometrilerinin elde edilmesi ve harita üzerinde yol geometrilerine uygun biçimde çizilmesi amacıyla kullanılmıştır.
- **Kaynak:** <https://data.ibb.gov.tr/dataset/b48d2095-851c-413c-8d36-87d2310a22b5>

### [10] Metro İstanbul A.Ş.
İstanbul'daki metro, tramvay, füniküler ve teleferik sistemlerinin hat, istasyon ve aktarma bilgilerinin elde edilmesi ve incelenmesi amacıyla kullanılmıştır.
- **Resmî internet sitesi:** <https://www.metro.istanbul/>
- **Tüm hatlar:** <https://www.metro.istanbul/Hatlarimiz/TumHatlarimiz>
- **Açık veri kataloğu:** <https://data.ibb.gov.tr/organization/metro-istanbul-a-s>
- **İncelenen bazı resmî hat sayfaları:**
  - M1A: <https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M1A>
  - M1B: <https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M1B>
  - M2: <https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M2>
  - M4: <https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M4>
  - M7: <https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M7>

### [11] Metro İstanbul Mobil API – GetStations
Metro İstanbul'a ait istasyon adlarının, hat bilgilerinin, istasyon sıralarının ve coğrafi koordinatların elde edilmesi amacıyla kullanılmıştır. Kaynak anlık görüntüsünde 248 hat-istasyon kaydı bulunmaktadır (aynı fiziksel istasyonun farklı hatlara ait kayıtları ayrı tutulabilmektedir).
- **API bağlantısı:** <https://api.ibb.gov.tr/MetroIstanbul/api/MetroMobile/V2/GetStations>

### [12] İBB Public Transport GTFS Data – 2024
Marmaray, vapur, bazı füniküler hatları ve raylı sistemlere ait geçmiş ulaşım verileri ile duraklar arası seyahat süresi bilgilerinin oluşturulması amacıyla kullanılmıştır. Tarihî bir veri anlık görüntüsü olduğundan güncel veya canlı sefer tarifesi olarak değerlendirilmemektedir.
- **Kaynak:** <https://data.ibb.gov.tr/dataset/public-transport-gtfs-data>

### [13] İBB Raylı Sistem Aktarma Bilgileri Veri Seti
Metro, Marmaray, metrobüs, tramvay ve deniz ulaşımı gibi farklı ulaşım sistemleri arasındaki aktarma bağlantılarının belirlenmesi ve ulaşım grafında aktarma kenarlarının oluşturulması amacıyla kullanılmıştır.
- **Kaynak:** <https://data.ibb.gov.tr/dataset/366f381b-479f-44e2-9c1e-b48f1e096e44>

### [14] TCDD Taşımacılık A.Ş. – Marmaray
Marmaray hattının istasyon sıralarının, güzergâhının ve raylı sistem bağlantılarının incelenmesi amacıyla yararlanılan resmî kaynaktır.
- **Kaynak:** <https://www.tcddtasimacilik.gov.tr/>
- **Marmaray güzergâh bilgileri:** <https://www.tcddtasimacilik.gov.tr/marmaray/tr/neredennereye>
- **Marmaray resmî sitesi:** <https://marmaray.gov.tr/>
- **Sefer bilgileri:** <https://marmaray.gov.tr/sefer-bilgileri/gunluk-tren-saatleri/>

### [15] Wikipedia – M11 İstanbul Metrosu
Ana veri kaynaklarında eksik bulunan bazı raylı sistem hatlarının (M11, T2 ve T6) istasyon listelerinin tamamlanması amacıyla tamamlayıcı yardımcı kaynak olarak kullanılmıştır.
- **Kaynak:** <https://tr.wikipedia.org/wiki/M11_(İstanbul_Metrosu)>

---

## 3. Kullanılan Programlama Dilleri ve Yazılım Kütüphaneleri

### [16] C++ Programlama Dili – C++17
Uygulamanın temel programlama dilidir. Veri yapıları, graf algoritmaları, arama motoru, rota planlama sistemi, harita motoru ve kullanıcı arayüzünün geliştirilmesinde kullanılmıştır.
- **Kaynak:** <https://isocpp.org/>
- **Teknik referans:** <https://en.cppreference.com/>

### [17] SFML – Simple and Fast Multimedia Library 2.6.2
Uygulama penceresinin oluşturulması, grafiklerin çizilmesi, harita karolarının görüntülenmesi, rota çizgilerinin gösterilmesi, fare ve klavye olaylarının yönetilmesi amacıyla kullanılmıştır.
- **Kaynak:** <https://www.sfml-dev.org/>
- **SFML 2.6.2 dokümantasyonu:** <https://www.sfml-dev.org/documentation/2.6.2/>
- **GitHub:** <https://github.com/SFML/SFML>

### [18] Dear ImGui
Uygulamanın grafiksel kullanıcı arayüzünün (rota planlama paneli, arama kutuları, düğmeler, katman kontrolleri, rota sonuçları ve güzergâh detayları) oluşturulmasında kullanılmıştır.
- **Kaynak:** <https://github.com/ocornut/imgui>

### [19] ImGui-SFML
Dear ImGui kullanıcı arayüzü kütüphanesinin SFML grafik altyapısıyla birlikte çalışmasını sağlamak amacıyla kullanılmıştır.
- **Kaynak:** <https://github.com/SFML/imgui-sfml>

### [20] libcurl
OpenStreetMap harita karolarının internet üzerinden HTTP/HTTPS protokolleriyle alınması ve ağ bağlantılarının yönetilmesi amacıyla kullanılmıştır.
- **Kaynak:** <https://curl.se/libcurl/>
- **Dokümantasyon:** <https://curl.se/libcurl/c/>

### [21] OpenGL
SFML ve Dear ImGui grafik altyapısının çalışması, grafiksel içeriklerin ekrana aktarılması ve harita arayüzünün görüntülenmesi amacıyla kullanılan grafik teknolojisidir.
- **Kaynak:** <https://www.opengl.org/>
- **Khronos Group:** <https://www.khronos.org/opengl/>

### [22] nlohmann/json
C++ uygulamasında JSON biçimindeki ulaşım ağı, coğrafi veri kayıtları ve yapılandırma dosyalarının okunması, ayrıştırılması ve işlenmesi amacıyla kullanılan kütüphanedir.
- **Kaynak:** <https://github.com/nlohmann/json>
- **Dokümantasyon:** <https://json.nlohmann.me/>

### [23] doctest
Uygulamanın veri yapılarının, algoritmalarının, rota hesaplama sisteminin ve diğer yazılım bileşenlerinin otomatik birim testlerinin gerçekleştirilmesi amacıyla kullanılmıştır.
- **Kaynak:** <https://github.com/doctest/doctest>

### [24] Python
Ham ulaşım ve coğrafi veri dosyalarının işlenmesi, GTFS kayıtlarının ayrıştırılması, OSM PBF verilerinin dönüştürülmesi, veri doğrulaması ve uygulamaya uygun veri paketlerinin oluşturulması amacıyla kullanılmıştır.
- **Kaynak:** <https://www.python.org/>
- **Dokümantasyon:** <https://docs.python.org/3/>

### [25] SQLite
Ulaşım veri hazırlama sürecinde büyük miktardaki GTFS sefer ve durak zamanı kayıtlarının ara depolanması ve işlenmesi amacıyla Python veri dönüştürme araçlarında kullanılmıştır.
- **Kaynak:** <https://www.sqlite.org/>
- **Python SQLite dokümantasyonu:** <https://docs.python.org/3/library/sqlite3.html>

### [26] zlib
OSM PBF verilerindeki sıkıştırılmış veri bloklarının Python tabanlı coğrafi veri işleme sürecinde açılması amacıyla kullanılmıştır.
- **Kaynak:** <https://zlib.net/>
- **Python zlib dokümantasyonu:** <https://docs.python.org/3/library/zlib.html>

### [27] FreeType
Windows geliştirme ortamında kullanılan grafik ve yazı tipi işleme bağımlılıklarından biridir.
- **Kaynak:** <https://freetype.org/>

---

## 4. Kullanılan Geliştirme ve Derleme Araçları

### [28] CMake
C++ projesinin derleme yapılandırmasının oluşturulması, kaynak dosyalarının yönetilmesi, bağımlılıkların tanımlanması ve test hedeflerinin hazırlanması amacıyla kullanılmıştır.
- **Kaynak:** <https://cmake.org/>
- **Dokümantasyon:** <https://cmake.org/documentation/>

### [29] CTest
Projede bulunan otomatik testlerin çalıştırılması, test sonuçlarının raporlanması ve yazılım bileşenlerinin doğrulanması amacıyla kullanılmıştır.
- **Kaynak:** <https://cmake.org/cmake/help/latest/manual/ctest.1.html>

### [30] Ninja Build System
CMake tarafından oluşturulan derleme yapılandırmasının hızlı ve verimli biçimde çalıştırılması amacıyla kullanılmıştır.
- **Kaynak:** <https://ninja-build.org/>
- **GitHub:** <https://github.com/ninja-build/ninja>

### [31] MSYS2
Windows işletim sisteminde C++ geliştirme ortamının oluşturulması, gerekli derleyici ve yazılım kütüphanelerinin kurulması ve uygulamanın derlenmesi amacıyla kullanılmıştır.
- **Kaynak:** <https://www.msys2.org/>
- **Paket deposu:** <https://packages.msys2.org/>

### [32] GCC – GNU Compiler Collection
C++ kaynak kodunun Windows üzerinde çalıştırılabilir uygulamaya dönüştürülmesi amacıyla MSYS2 UCRT64 geliştirme ortamı üzerinden kullanılan derleyicidir.
- **Kaynak:** <https://gcc.gnu.org/>

### [33] Git
Projenin kaynak kodlarının sürüm kontrolü, geliştirme geçmişinin takibi ve değişikliklerin yönetilmesi amacıyla kullanılmıştır.
- **Kaynak:** <https://git-scm.com/>

---

## 5. Veri Formatları ve Teknik Referanslar

### [34] GTFS – General Transit Feed Specification
Toplu taşıma hatlarının, durakların, seferlerin, servis takvimlerinin ve durak sıralarının standartlaştırılmış biçimde temsil edilmesini sağlayan veri formatıdır. RotaİST'in ulaşım ağı oluşturulurken İBB ve İETT tarafından yayımlanan GTFS verileri işlenmiştir.
- **Kaynak:** <https://gtfs.org/>
- **GTFS Schedule referansı:** <https://gtfs.org/documentation/schedule/reference/>

### [35] GeoJSON – RFC 7946
Coğrafi koordinatların, nokta verilerinin, çizgilerin ve bölgesel geometrilerin JSON tabanlı biçimde temsil edilmesini sağlayan veri standardıdır. RotaİST'te durak koordinatlarının ve ulaşım güzergâhı geometrilerinin işlenmesinde kullanılmıştır.
- **Kaynak:** <https://geojson.org/>
- **Teknik standart:** <https://www.rfc-editor.org/rfc/rfc7946>

### [36] OpenStreetMap PBF Formatı
Büyük miktardaki OpenStreetMap coğrafi verilerinin sıkıştırılmış ikili biçimde saklanmasını sağlayan veri formatıdır. İstanbul bölgesindeki adres, kurum, cadde, sokak ve yerleşim verilerinin yerel olarak işlenmesinde kullanılmıştır.
- **Kaynak:** <https://wiki.openstreetmap.org/wiki/PBF_Format>

### [37] Web Mercator ve Slippy Map Tiles
Coğrafi koordinatların harita üzerindeki piksel konumlarına dönüştürülmesi, yakınlaştırma seviyelerinin hesaplanması ve harita karolarının belirlenmesiyle ilişkili teknik referanslardır.
- **Kaynak:** <https://wiki.openstreetmap.org/wiki/Slippy_map_tilenames>

---

## 6. Algoritmalar ve Veri Yapıları İçin Akademik Başvuru Kaynakları

### [38] Dijkstra, E. W. (1959)
*A Note on Two Problems in Connexion with Graphs.* Numerische Mathematik, 1, 269–271. Dijkstra en kısa yol algoritmasının temel bilimsel çalışmasıdır.
- **Kaynak:** <https://doi.org/10.1007/BF01386390>

### [39] Cormen, T. H., Leiserson, C. E., Rivest, R. L. ve Stein, C. (2022)
*Introduction to Algorithms*, 4th Edition. MIT Press. Graf algoritmaları, Dijkstra, BFS, ağaç, heap, hash tablosu, sıralama ve karmaşıklık analizi için temel başvuru kaynağıdır.
- **Kaynak:** <https://mitpress.mit.edu/9780262046305/introduction-to-algorithms/>

### [40] Adelson-Velsky, G. M. ve Landis, E. M. (1962)
*An Algorithm for the Organization of Information.* AVL dengeli ikili arama ağacı veri yapısının temel bilimsel çalışmasıdır.
- **Kaynak:** <https://www.mathnet.ru/eng/dan26964>

### [41] Fredkin, E. (1960)
*Trie Memory.* Communications of the ACM, 3(9), 490–499. Metin tabanlı önek eşleştirme ve hızlı arama mekanizmalarının temel çalışmasıdır.
- **Kaynak:** <https://doi.org/10.1145/367390.367400>

### [42] Damerau, F. J. (1964)
*A Technique for Computer Detection and Correction of Spelling Errors.* Communications of the ACM, 7(3), 171–176. Hatalı yazılmış yer, adres ve durak adlarını eşleştirme yaklaşımının teorik temelidir.
- **Kaynak:** <https://doi.org/10.1145/363958.363994>

### [43] Hoare, C. A. R. (1962)
*Quicksort.* The Computer Journal, 5(1), 10–16. Quicksort sıralama algoritmasının temel akademik çalışmasıdır.
- **Kaynak:** <https://doi.org/10.1093/comjnl/5.1.10>

### [44] Williams, J. W. J. (1964)
*Algorithm 232: Heapsort.* Communications of the ACM, 7(6), 347–348. Heapsort sıralama algoritmasının temel akademik çalışmasıdır.
- **Kaynak:** <https://doi.org/10.1145/512274.512284>

---

## 7. Veri Lisansları ve Kullanım Politikaları

### [45] İstanbul Büyükşehir Belediyesi Açık Veri Lisansı
İBB Açık Veri Portalı üzerinden elde edilen veri setlerinin kullanım, kaynak gösterme ve yeniden dağıtım koşullarını belirleyen lisans kaynağıdır.
- **Kaynak:** <https://data.ibb.gov.tr/license>

### [46] OpenStreetMap Copyright and License
OpenStreetMap verilerinin kullanım koşullarını ve gerekli kaynak gösterme biçimlerini açıklayan resmî lisans sayfasıdır.
- **Kaynak:** <https://www.openstreetmap.org/copyright>

### [47] Open Database License – ODbL 1.0
OpenStreetMap ve BBBike üzerinden elde edilen coğrafi veri tabanlarının kullanımı, değiştirilmesi ve dağıtılmasıyla ilgili lisans koşullarını belirlemektedir.
- **Kaynak:** <https://opendatacommons.org/licenses/odbl/1-0/>

### [48] OpenStreetMap Tile Usage Policy
OpenStreetMap harita karo sunucularının kullanım koşullarını, önbellekleme kurallarını, kaynak gösterme gereksinimlerini ve ağ kullanımına ilişkin politikaları açıklamaktadır.
- **Kaynak:** <https://operations.osmfoundation.org/policies/tiles/>

### [49] Nominatim Usage Policy
OpenStreetMap Foundation tarafından işletilen Nominatim hizmetinin kullanım koşullarını ve sorgu sınırlarını açıklayan politika kaynağıdır.
- **Kaynak:** <https://operations.osmfoundation.org/policies/nominatim/>

---

## 8. Veri Kaynaklarının Projeye Entegrasyonu

RotaİST uygulamasında farklı açık veri kaynaklarından elde edilen ulaşım ve coğrafi bilgiler işlenerek ortak bir veri modeline dönüştürülmüştür. Oluşturulan veri paketi kapsamında:

| Veri Bileşeni | Kayıt Sayısı |
| :--- | ---: |
| Ulaşım durağı kaydı | 22.737 |
| Ulaşım hattı kaydı | 1.192 |
| Servis deseni | 3.059 |
| Aktarma bağlantısı | 348 |
| Farklı ulaşım türü | 9 |
| Yer ve adres kaydı | 160.415 |
| İlçe sınırı kaydı | 34 |
| Mahalle sınırı kaydı | 726 |

Uygulama metro, Marmaray, metrobüs, otobüs, tramvay, vapur, füniküler, teleferik ve havalimanı otobüsü verilerini ortak bir graf tabanlı ulaşım modeli içerisinde değerlendirmektedir. Dış kaynaklardan hazır rota sonuçları alınmamakta; rota hesaplama işlemleri proje kapsamında geliştirilen C++ tabanlı graf algoritmaları ve veri yapılarıyla gerçekleştirilmektedir.

> **Not:** Veri setleri anlık görüntülerden oluşmaktadır. Bütün kayıtların rotalanabilir olduğu, tüm aktarmaların bağımsız olarak doğrulandığı veya verilerin güncel canlı ulaşım durumunu yansıttığı iddia edilmemektedir.

- **Coğrafi veri atfı:** © OpenStreetMap contributors – Open Database License (ODbL) 1.0.
- **Ulaşım veri atfı:** İstanbul Büyükşehir Belediyesi, İETT Genel Müdürlüğü, Metro İstanbul A.Ş. ve ilgili veri sağlayıcıları.
