# Windows kurulumu — Komut İstemi (cmd), adım adım

**Doğrulama (8 Aralık 2026):** Bu reçetedeki MSYS2 **UCRT64** yolu Windows'ta bizzat doğrulandı: CMake **4.5.1**, Ninja **1.13.2**, g++ **16.2.0**, SFML **2.6.2**; Release GUI + CLI temiz `build-final` dizininde derlendi ve CTest **17/17** geçti. Otomatik GUI ekran görüntüleri alındı; fiziksel masaüstünde insan tarafından manuel tıklama testi yapılmadı. Bir adım hata verirse sonraki adıma geçmeyin. C++17, SFML **2.6.2**, libcurl ve aynı UCRT64 derleyicisi gerekir; MSYS2'nin güncel `sfml` paketi 3.x olabilir ve bu proje ile uyumlu değildir. Doğrulanan ortamda SFML 2.6.2 UCRT64 ağacına kuruluydu; alternatif kaynak derleme adımları aşağıda korunmuştur. MSVCRT/WinLibs DLL'leriyle karıştırmayın.

## 1. Dosyaları yerleştir

Proje klasörünü Masaüstüne yerleştir. İçinde `CMakeLists.txt`, `src` ve `data` olan klasörü bul. Aşağıdaki örnek konum `%USERPROFILE%\Desktop\rota-ist` varsayar; farklıysa `cd /d` yolunu kendi klasörünle değiştir. OneDrive Masaüstünde ise gerçek yolu Explorer adres çubuğundan al.

## 2. MSYS2 kur ve güncelle

https://www.msys2.org/ adresindeki resmi kurucuyu kullan; varsayılan `C:\msys64` yolunu seç. cmd aç ve sırayla çalıştır:

```bat
C:\msys64\usr\bin\bash.exe -lc "pacman -Syu --noconfirm"
```

Güncelleme kabuğu kapatmanı isterse cmd'yi kapatıp yeniden aç. Ardından:

```bat
C:\msys64\usr\bin\bash.exe -lc "pacman -Syu --noconfirm"
C:\msys64\usr\bin\bash.exe -lc "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-curl mingw-w64-ucrt-x86_64-freetype ca-certificates"
```

İkinci güncelleme de yeniden başlatma isterse tekrar açıp güncelle. Kurulum yerin farklıysa `C:\msys64` yollarını düzelt.

## 3. cmd ortamını ve proje dizinini ayarla

```bat
chcp 65001
set "PATH=C:\msys64\ucrt64\bin;C:\msys64\usr\bin;%PATH%"
cd /d "%USERPROFILE%\Desktop\rota-ist"
dir CMakeLists.txt
g++ --version
cmake --version
ninja --version
```

`dir` dosyayı bulmuyorsa proje yolunu düzelt. Aynı cmd penceresinde devam et. Windows TLS sertifikaları için kurulumun CA deposu çalışmalıdır; sertifika hatası alınırsa MSYS2 `ca-certificates` güncellemesini ve ağın TLS proxy ayarlarını kontrol et; TLS doğrulamasını kapatma.

## 4. SFML 2.6.2 kaynağını indir ve UCRT64 ile derle

Proje klasöründeyken cmd'de, sırasıyla:

```bat
mkdir deps
powershell -NoProfile -Command "Invoke-WebRequest -Uri 'https://github.com/SFML/SFML/archive/refs/tags/2.6.2.zip' -OutFile 'deps/sfml-2.6.2.zip'"
powershell -NoProfile -Command "Expand-Archive -Path 'deps/sfml-2.6.2.zip' -DestinationPath 'deps' -Force"
cmake -S deps/SFML-2.6.2 -B deps/sfml-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="%CD%/deps/sfml-install" -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64 -DSFML_BUILD_AUDIO=OFF -DSFML_BUILD_NETWORK=OFF -DSFML_BUILD_EXAMPLES=OFF -DSFML_BUILD_TEST_SUITE=OFF
cmake --build deps/sfml-build -j 2
cmake --install deps/sfml-build
```

İnternet/GitHub erişimi ve yeterli disk alanı gerekir. Bu kaynak derleme yolu alternatiftir; doğrulanan makinede SFML 2.6.2 doğrudan `C:\msys64\ucrt64` altına kuruluydu. Daha önce başka derleyiciyle oluşturulmuş `build` ve `deps/sfml-build` dizinlerini kullanmayın.

## 5. Projeyi derle ve test et

Doğrulanan kısa yol (SFML 2.6.2 `C:\msys64\ucrt64` altındaysa):

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/msys64/ucrt64
cmake --build build -j 4
ctest --test-dir build --output-on-failure
```

Özel SFML kurulumu kullanıyorsanız:

```bat
cmake -S . -B build-ucrt -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="%CD%/deps/sfml-install;C:/msys64/ucrt64" -DSFML_DIR="%CD%/deps/sfml-install/lib/cmake/SFML"
cmake --build build-ucrt -j 2
ctest --test-dir build-ucrt --output-on-failure
```

Yapılandırma çıktısında **GUI etkin** olduğuna ve `build\rotaist-gui.exe`
oluştuğuna bak. SFML bulunamadığı için GUI atlanırsa CTest başarısı GUI'nin
çalıştığını göstermez. Windows doğrulamasında `test_tiles` dahil 17/17 CTest
geçti; canlı OSM sunucusuna toplu pan/zoom testi yapılmadı. GUI ve ağ
davranışını ayrıca elle sınamak gerekir.

## 6. Çalıştır

En kolay yol, proje kökündeki `run_rotaist.cmd` dosyasıdır. DLL yolunu ayarlar,
`rotaist-gui.exe` dosyasını bulur ve Tüm İstanbul profilini açar:

```bat
run_rotaist.cmd
```

Elle, aynı cmd ve proje kökünden:

```bat
set "PATH=C:\msys64\ucrt64\bin;C:\msys64\usr\bin;%PATH%"
build-final\rotaist-gui.exe --full
```

Özel SFML kurulumu kullandıysanız `build-ucrt` yolunu ve SFML `bin` dizinini
PATH'e ekleyin. Demo CLI:

```bat
build\rotaist-cli.exe --from Levent --to Kadıköy --hour 08:00
```

Gerçek MVP CLI:

```bat
build\rotaist-transit.exe data/transit M1B:910860019 M4:7706814160
```

İlk açılışta OSM için internet gerekir; önceden görüntülenmiş ve geçerliliğini koruyan karolar `tile-cache` içinden tekrar kullanılabilir. `build-ucrt\rotaist-gui.exe --schematic` demo haritayı açar; `--offline` ağ kullanmaz. Bu DLL/PATH ayarı sadece açık cmd için geçerlidir. Yeni cmd açınca 3. ve 6. adımlardaki PATH'i yeniden ayarla. Programın exe'sini tek başına taşıma: veri, font ve DLL'ler gerekir.

## Yer/adres paketi ve otomatik ekran görüntüsü

`data/places/` klasörü (`places.tsv`, `stop_districts.tsv`, `districts.json`)
uygulama ile birlikte bulunmalıdır. Yoksa uygulama açılır ve durak araması
çalışır; konsolda "Yer/adres veri paketi bulunamadı" yazar, yer/adres
sonuçları görünmez. İnternet gerekmez.

Yeniden üretim (ham PBF proje dışında tutulur):

```bat
py -3 tools\import_places.py --pbf C:\yol\Istanbul.osm.pbf
```

GUI otomasyonu ve ekran görüntüsü:

```bat
build-final\rotaist-gui.exe --full --search "Sancaktepe" --screenshot ekran.png --width 1000 --height 650 --frames 40
build-final\rotaist-gui.exe --full --from-point 41.046867,28.897144 --to-point 41.043,29.009 --screenshot rota.png --width 1400 --height 900
```

`run_rotaist.cmd` Tüm İstanbul profilini açar. Git Bash'ten çalıştırırken
cmd'nin geçerli klasör kuralı için `cmd /c ".\run_rotaist.cmd"` kullanın.
