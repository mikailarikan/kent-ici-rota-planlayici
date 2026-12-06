# RotaİST — arama ve seçim teslim raporu

> **Tarihsel belge:** Bu rapor arama/seçim çalışmasının o tarihteki kaydıdır.
> Ortak arama artık `src/core/text.hpp` üzerinden iki profilde de çalışır;
> güncel durum [`PROJECT_STATUS.md`](PROJECT_STATUS.md), mimari
> [`MIMARI.md`](MIMARI.md).

Bu raporda VERIFIED yalnız belirtilen test veya gözlem için kullanılır. Xvfb/xdotool ile GUI olayları gönderilmiş ve ilgili ekran görüntüleri incelenmiştir; fiziksel Windows makinesinde insan tarafından manuel test yapılmamıştır. Betik görüntü üretir, otomatik doğrulama/başarı iddiası taşımaz.

## Dosyalar

Bu görevde değiştirilen başlıca dosyalar: `CMakeLists.txt`, `src/cli/main.cpp`, `src/gui/main_gui.cpp`, `src/gui/state.hpp`, `src/gui/map_view.cpp`, `src/gui/map_view.hpp`, `README.md`, `docs/KURULUM_WINDOWS.md`, `docs/KARMASIKLIK.md`, `docs/TASARIM_PLANI.md`, `docs/tasarim-plani.html`. Yeni dosyalar: `src/service/search.hpp`, `src/service/search.cpp`, `tests/test_search.cpp`, `tools/gui_auto_test.sh`, bu rapor. Klasörde Git geçmişi olmadığından liste geçmişe göre otomatik diff değildir.

## Mimari ve durum

- **VERIFIED — Ortak arama:** GUI ve CLI `StopSearchService` kullanır. Elle yazılmış HashMap ile tam ad/alternatif ad, Trie ile ad öneki, AVL ile token/ilçe/hat indeksleri ve sınırlı Levenshtein kullanılır. Hat kodu, adı tokenları ve ulaşım türü indekslenir. Tam ad > tam alternatif > ad öneki > kelime öneki > ad içi > ilçe > hat > yaklaşık; kullanım sayısı yalnız eşit puanda öncelik verir; sonuçlar ada ve kimliğe göre deterministik sıralanır. GUI en fazla 10 sonuç ister.
- **VERIFIED — Türkçe:** `fold_tr` Türkçe harfleri ASCII arama anahtarına katlar; I/İ/ı/i aynı i'ye eşlenir. Noktalama boşluğa dönüştürülür, boşluklar birleştirilir. Gerçek gösterim adları değiştirilmez. Bu, genel Unicode normalizasyonu değil Türkçe veri kümesi için katlamadır.
- **VERIFIED — Seçim mantığı:** sorgu metni ve durak indeksi ayrı tutulur; düzenleme önceki seçimi temizler; boş/aynı durak rota hesaplamasını engeller; yer değiştirme kimlik ve metni birlikte taşır. Değişen seçim eski sonucu bayat işaretler. Bunlar GuiState birim testleri ve bazı GUI görüntüleriyle sınanmıştır; tüm motor/harita uçtan uca kombinasyonları otomatik test edilmiş değildir.
- **VERIFIED — CLI entegrasyonu:** tam çözümleme, belirsiz eşleşmede numaralı kullanıcı seçimi ve geçersiz sorgu işleme önceki CLI koşularında sınandı. Geçerli indekslerle planner çağrılır. CLI bayrakları korunmuştur.
- **INTEGRATED — GUI:** bağımsız sorgu alanları, temizleme, opak öneri listesi, fare seçimi, yukarı/aşağı, Enter, Escape, dışarı tıklama, yer değiştirme ve seçim uyarıları uygulanmıştır. Gerçek girişle öneri, aşağı ok, Enter ve Escape gözlemlendi; fareyle öneri seçimi de gözlemlendi; Tab, Ctrl+Y ve dış tıklama uçtan uca ayrıca doğrulanmalıdır.
- **INTEGRATED — Harita:** sol tık kartı, adaylar, başlangıç/varış ataması ve 6 px sürükleme eşiği uygulanmıştır; yeşil/kırmızı işaretler kullanılır. Kadıköy'e tıklama ve başlangıç ataması ile pan görüntülerde görüldü. Yakın birden çok durak, düşük zoom ve tüm ImGui fare-yakalama sınırları ayrıca sınanmalıdır.
- **PROTOTYPE — Dar pencere:** 800×600 yeniden boyutlandırma ile panel görünür ve harita alanı güncellenir; alt çubuk sağda kesiliyor, panelin alt kısmı kaydırmaya ihtiyaç duyuyor ve kart bazen panelin üstüne taşıyor. Dar pencere koşulu henüz tamamen karşılanmıyor.
- **NOT_IMPLEMENTED — Öneri kartı ayrıntıları:** listede ad, ilçe ve hat kodları metinle gösterilir; her satırda renkli hat rozetleri, ulaşım türü ve benzersiz ID gösterimi yoktur. Harita kartında renkli hat rozetleri ve ulaşım türü vardır. Aynı ada/ilçeye/hatlara sahip farklı durakların listede ayırt edilmesi bu nedenle yetersiz kalabilir.

## Test ve derleme

- **VERIFIED:** Linux Release C++17 GUI + CLI derlemesi; `ctest --test-dir build --output-on-failure`: 5/5 test programı geçti. `test_search`: 19 test case / 115 assertion. Diğer testler silinmedi.
- **VERIFIED:** arama testleri Türkçe yazımlar, noktalama, İstanbul/Üniversite tokenları, ilçe, hat kodu ve hat adı, fuzzy, sıralama, alias, adaş duraklar, boş sonuç/çözümleme içerir.
- **VERIFIED:** GuiState testleri metin değişiminde seçim iptali, bağımsız alanlar, yer değiştirme, rota engelleri, bayat rota işaretlemesini kapsar. Harita ve GUI senkronizasyonunun tamamı birim testi kapsamında değildir.
- **VERIFIED — GUI gözlemleri:** Xvfb üzerinde yazılan `kadikoy` için opak liste; Escape ile metnin korunması; `havalimani` listesinde ikinci öneriye okla geçme ve Enter; yer değiştirme; Kadıköy harita kartı ve başlangıç ataması; pan sırasında seçimin korunması; Şişli panodan yapıştırma; fareyle Mecidiyeköy önerisini seçme; Kadıköy → Mecidiyeköy rotasının hesaplanması (33 dk, 2 aktarma, 6 durak). Ekran görüntüleri test koşusunda `build/gui_tests/` altında üretilir; seçilmiş kanıtlar `docs/gui-testleri/` altındadır.
- **NOT VERIFIED:** Windows derlemesi, fiziksel masaüstünde manuel GUI testi; Tab, Ctrl+Y ve yakın aday seçimi GUI'de güncel uçtan uca koşuda. Betiğin yalnızca çalışması testlerin geçtiği anlamına gelmez.

## Kullanım ve Windows cmd

1. Proje klasörünü bilgisayarınıza çıkarın; içinde `CMakeLists.txt` bulunmalı.
2. `docs/KURULUM_WINDOWS.md` adımlarını izleyerek CMake, WinLibs GCC 13.1.0 MSVCRT ve SFML 2.6.2 kurun. Aşağıdaki örnekte masaüstündeki klasör adı `rota-ist` kabul edilir.
3. Yeni Komut İstemi açın ve sırasıyla çalıştırın:

```bat
set "PATH=C:\mingw64\bin;%PATH%"
cd /d "%USERPROFILE%\Desktop\rota-ist"
chcp 65001
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DSFML_DIR=C:/SFML-2.6.2/lib/cmake/SFML
cmake --build build -j2
ctest --test-dir build --output-on-failure
```

4. GUI için kılavuzun 6. adımındaki SFML ve derleyici DLL'lerini `build` içine kopyalayın.
5. Proje kökünden `build\rotaist-gui.exe` veya `build\rotaist-cli.exe` çalıştırın. Klasör yolu farklıysa `cd` yolunu değiştirin.

## Tekrarlanacak manuel GUI kontrol listesi

Fareyle her iki alanın önerisinden seçim; ↑/↓/Enter/Escape; Tab ve Ctrl+A/C/V; edit modu açıkken arama içinde Ctrl+Z/Y; dışarı tıklama; 800×600 ve daha küçük pencereler; yakın/üst üste durak adayları; sürükleme eşiği; haritadan iki alanı atama; metin–kimlik–işaretçi uyumu; geçersiz ve aynı durakta rota engeli; başarılı rota sonrası değişiklikte bayatlık; UTF-8 Türkçe yazma/yapıştırma; Windows'ta bağımlılık/DLL çalışması. Kalanlar doğrulanmadan tam uyumluluk iddia edilmemelidir.
