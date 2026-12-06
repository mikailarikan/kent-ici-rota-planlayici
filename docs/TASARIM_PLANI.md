# RotaİST — Kent İçi Rota ve Hat Planlayıcı
## Tasarım Planı v1.0

> **Tarihsel tasarım belgesi:** Uygulanan güncel mimari ve tek GUI için
> [`MIMARI.md`](MIMARI.md); güncel durum için
> [`PROJECT_STATUS.md`](PROJECT_STATUS.md) esas alınır. Bu plan ilk fazların
> tasarım gerekçelerini kaydeder.

> **Ders:** Veri Yapıları — Final Projesi · **Konu 1:** Kent İçi Rota ve Hat Planlayıcı (Graf + Kuyruk + Arama)
> **Dil:** C++17 (tek dil) · **Ekip:** 2 kişi · **Arayüz:** CLI + GUI (ikisi de birinci sınıf vatandaş)
> **Tarih:** 1 Aralık 2026 · **Durum:** Tasarım onaya hazır

---

## 0. Yönetici Özeti

**RotaİST**, otobüs/metro/tramvay/vapur duraklarını düğüm, hat segmentlerini kenar kabul eden bir kent içi rota planlayıcıdır. İstanbul'dan esinlenen **46 duraklı, 9 hatlı** bir demo ağ üzerinde çalışır; **en hızlı rota (Dijkstra)**, **en az aktarmalı rota (BFS)** ve **çok kriterli rota** (süre + aktarma + yoğunluk) üretir. Ağ canlı düzenlenebilir: segment kapatma, yoğunluk ayarı, **undo/redo**. Tüm veri yapıları (AVL, min-heap, kuyruk, stack, dinamik dizi, hash tablosu) **elle yazılır**; sıralama ve binary search gerçek senaryolarda kullanılır. Çıktılar JSON/CSV'dir.

Üç iddialı hedef:

1. **Doğru modelleme:** Aktarma maliyetini kaybetmeyen *(durak, hat)* durum grafı — projenin teknik omurgası.
2. **Gerçek kullanım senaryoları:** Her zorunlu DS/alg, "olsun diye" değil, somut bir özelliğin motoru olarak kullanılır (undo/redo → stack, toplu sorgu → queue, sefer saati → binary search...).
3. **İkinci arayüz:** CLI kadar özenli, harita üzerinde rota çizen, düzenleme yapılabilen bir GUI (SFML + Dear ImGui) — ek puan hedefi.

**İş bölümü:** Kodun tamamı Arena asistanı tarafından fazlar halinde yazılıp burada çalıştırılarak teslim edilir; ekip rapor, Medium blogu, sunum ve kabul testlerini yürütür. Her fazın sonunda çalışan çıktı + test sonucu gösterilir.

---

## 1. Gereksinim Eşleme Tablosu (PDF → Tasarım)

PDF'teki her zorunluluğun tasarımdaki karşılığı:

| # | PDF zorunluluğu | RotaİST'teki karşılığı | Durum |
|---|---|---|---|
| 1 | Dengeli arama ağacı (AVL/RB) **veya** Trie | **AVL ağacı**: durak isim indeksi (sıralı listeleme, aralık sorgusu). **Trie**: GUI/CLI otomatik tamamlama (v1.1, ikisi birden) | ✅ plana alındı |
| 2 | Kısa yol (BFS/Dijkstra) veya yol bulma (A*) | **Dijkstra** (süre, min-heap ile) + **BFS** (hat grafında en az aktarma; durak grafında en az durak) — kategori fazlasıyla karşılanıyor | ✅ |
| 3 | En az iki sıralama + binary search | **Quicksort** (rota/sonuç sıralama), **mergesort** (kararlı durak/hat listeleme), **heapsort** (üçüncü + benchmark); **binary search** (sonraki sefer saati, sıralı dizide arama) | ✅ |
| 4 | Stack & Queue gerçek senaryoları | **Stack ×2**: ağ düzenlemede undo/redo; ayrıca rota geri kurulumu. **Queue**: BFS cephesi + toplu sorgu FIFO görev kuyruğu | ✅ |
| 5 | JSON/CSV I/O + CLI menü | `stops.csv`, `lines.json`, `config.json`, `requests.json` → `results.json`, `rota.csv`; Türkçe CLI menü + betik modu | ✅ |
| 6 | Zaman/uzay analizi tablosu | Bölüm 13: her ana operasyon için tablo; benchmark ile ölçülen değerler rapora | ✅ |
| 7 | Tek dil C/C++/Java | **C++17**, CMake; üçüncü parti kütüphaneler yalnızca I/O, GUI ve test altyapısı için (DS'ler elle) | ✅ |
| 8 | Konu 1: en kısa süre, en az aktarma, çok kriterli | Dijkstra / BFS / ağırlıklı maliyet + hazır profil ve elle ayar | ✅ |
| 9 | Ekstra: kapalı yollar, canlı yoğunluk | NetworkEditor (kapat/aç + undo/redo), CongestionManager (saat profili + elle) | ✅ |
| 10 | Zorluk ölçekleme: önce tek ölçüt, sonra ekle | Faz 3 önce statik süre; Faz 4'te zaman/aktarma/yoğunluk katmanları | ✅ |
| 11 | Ek puan: GitHub + Medium + GUI + sunum | Bölüm 17'de dördü için de somut plan ve taslaklar | ✅ |

---

## 2. Mimari

![Katmanlı mimari](figures/mimari.svg)

**Kural:** Bağımlılıklar yalnızca aşağıya akar. `rotaist-cli` ve `rotaist-gui` aynı çekirdek kütüphaneyi (`rotaist_core`) kullanır; çekirdek hiçbir arayüzü bilmez. Bu sayede GUI sonradan eklense bile çekirdek tek satır değişmez — ve CLI'da çalışan her şey GUI'da da çalışır.

| Katman | İçerik | Sorumluluk |
|---|---|---|
| Sunum | `cli/`, `gui/` | Menü/etkileşim, biçimli çıktı, harita çizimi |
| Servis | `RoutePlanner`, `NetworkEditor`, `CongestionManager`, `BatchProcessor` | İş akışı: mod seçimi, düzenleme + undo/redo, yoğunluk, toplu sorgu |
| Algoritma | `dijkstra`, `bfs`, `multicriteria`, `alternatives`, `sort/search` | Saf fonksiyonlar: graf + parametre → sonuç |
| Model | `Network`, `StateGraph`, `Timetable`, `StopIndex` | Graf temsili, durum grafı, sefer dizileri, indeksler |
| DS kütüphanesi | `ds/` | Elle yazılmış şablon yapılar; hiçbir iş mantığı içermez |
| I/O | `io/` | CSV/JSON okuma-yazma, şema doğrulama, Türkçe hata mesajları |

**Repo yapısı:**

```
rota-ist/
├── CMakeLists.txt
├── data/                  # stops.csv, lines.json, config.json, requests.json
├── src/
│   ├── ds/                # avl_tree.hpp, min_heap.hpp, queue.hpp, stack.hpp,
│   │                      # dynamic_array.hpp, hash_map.hpp, trie.hpp (v1.1),
│   │                      # sorting.hpp, binary_search.hpp
│   ├── model/             # stop, line, edge, network, state_graph, timetable, stop_index
│   ├── algo/              # dijkstra, bfs, multicriteria, alternatives, route
│   ├── service/           # planner, editor (command+undo), congestion, batch
│   ├── io/                # csv_reader, json_io, loader, validator, exporter
│   ├── cli/               # main_cli.cpp, menu, render (ANSI)
│   ├── gui/               # main_gui.cpp, map_view, panels, theme
│   └── core/              # types, error, clock
├── tests/                 # doctest birim + altın dosya + fuzz + bench
├── tools/                 # make_map.py (yalnızca doküman üretimi)
└── docs/                  # bu plan, karmaşıklık raporu, kullanım kılavuzu, figures/
```

**Kütüphane politikası (hocaya teyit edilecek):** Çekirdek veri yapıları ve algoritmalar %100 elle. Üçüncü parti yalnızca: `nlohmann/json` (JSON ayrıştırma — tek header), `SFML + Dear ImGui + ImGui-SFML` (GUI), `doctest` (test). Çekirdekte `std::string` ve `std::fstream` dışında hazır container kullanılmaz; `std::sort`/`std::priority_queue` yalnızca **test oraklesi** olarak test kodunda yer alır.

---

## 3. Veri Modeli ve Graf Temsili

### 3.1 Varlıklar

| Varlık | Alanlar | Not |
|---|---|---|
| `Stop` | `id (int)`, `name`, `district`, `x, y (şematik koordinat)` | id 1..N sürekli; isim benzersiz |
| `Line` | `id ("M2","34"...)`, `name`, `mode`, `color`, `headway_min`, `service{start,end}`, `stops[]`, `segment_times[]`, `congestion_sensitivity` | Çift yönlü kabul edilir |
| `Edge` (türetilmiş) | `from, to, line_id, base_time, closed (bayrak), congestion_override` | Yüklenirken hatlardan üretilir |
| `Network` | `DynArray<Stop>`, `DynArray<Line>`, **adjacency list** | Kenar kapatma = bayrak, O(1) |
| `Timetable` | hat başına **sıralı sefer dizisi** (dk cinsinden) | Servis penceresi + headway'den üretilir |

**Adjacency list:** düğüm başına `DynArray<Edge>`; paralel kenar serbest (aynı durak çifti arasında M2 ve 34 gibi). Kenar silme fiziksel değil **bayrak** ile yapılır → kapat/aç O(1), undo/redo ucuz, graf yapısı bozulmaz.

### 3.2 Kritik karar: Durum Grafı (aktarma modellemesi)

![Durum grafı](figures/durum-grafi.svg)

Yalın durak grafında "Gayrettepe" tek düğümdür; M2 ile gelip 34'e binen yolcunun 5 dk aktarma yürümesini Dijkstra **göremez**, çünkü düğüm hangi hatla geldiğini tutmaz. Çözüm:

- **Düğüm = (durak, hat)** ikilisi ("durum"). Sürüş kenarları aynı hat içinde kalır.
- **Aktarma kenarı:** aynı duraktaki iki hat durumu arasında, ağırlığı `transfer_walk_min` (varsayılan 5 dk, durak bazında override edilebilir).
- Aynı hatta devam etmek aktarma değildir → ceza yok. Başlangıç/varış için sanal kaynak/hedef durumları eklenir (kaynak → duraktaki tüm hat durumları, maliyet 0; hat durumları → hedef, maliyet 0).

**Demo ağın ölçekleri:** 46 durak → **66 durum düğümü**; 57 segment → **114 yönlü sürüş kenarı**; 16 aktarma durağı → **48 aktarma kenarı**; toplam **162 kenar**. Durum grafı bir kez kurulur (O(Σ hat uzunluğu + Σ k²)), düzenlemelerde yalnız kenar bayrakları değişir.

Bu model sayesinde **üç ölçüt de aynı graf üzerinde** hesaplanır: süre (Dijkstra), aktarma sayısı (BFS/leksikografik), ağırlıklı maliyet (Dijkstra).

### 3.3 Hat grafı (en az aktarma için ikincil graf)

Düğüm = hat (9 tane); iki hat, en az bir ortak durak paylaşıyorsa kenar var. **BFS** ile kaynak hatlarından hedef hatlarına en kısa hat zinciri bulunur → aktarma sayısı = zincir uzunluğu − 1. Beton durak yolu, ardışık hatların ortak durakları arasından **hat içi prefix-sum dizisiyle O(1)** süre karşılaştırması yapılarak seçilir. (v1.1 ince ayar: durum grafında leksikografik `(aktarma, süre)` Dijkstra'sı ile tam optimum.)

---

## 4. Demo Veri Seti: İstanbul-Esinli Mini Ağ

![Demo ağı haritası](figures/ag-haritasi.svg)

Gerçek coğrafyadan esinlenen, **süreleri temsilî** (resmî tarife değildir) bir ağ. Şematik koordinatlar GUI haritasının temelidir. Dosyalar hazır: `data/stops.csv`, `data/lines.json`.

| Hat | Tür | Güzergâh | Durak | Uçtan uca | Sefer sıklığı |
|---|---|---|---|---|---|
| M2 | metro | Hacıosman ↔ Yenikapı | 11 | 24 dk | 6 dk |
| M1A | metro | Yenikapı ↔ Atatürk Havalimanı | 8 | 19 dk | 8 dk |
| T1 | tramvay | Bağcılar ↔ Kabataş | 12 | 29 dk | 8 dk |
| F1 | füniküler | Taksim ↔ Kabataş | 2 | 2 dk | 5 dk |
| B1 | Marmaray | Bakırköy ↔ Gebze | 8 | 36 dk | 10 dk |
| M4 | metro | Kadıköy ↔ Sabiha Gökçen | 7 | 26 dk | 8 dk |
| V1 | vapur | Eminönü ↔ Kadıköy | 2 | 20 dk | 30 dk |
| V2 | vapur | Eminönü ↔ Üsküdar | 2 | 15 dk | 30 dk |
| 34 | metrobüs | Avcılar ↔ Söğütlüçeşme | 14 | 57 dk | 4 dk |

**Tasarımın bilinçli özellikleri:**
- **16 aktarma durağı** (Yenikapı 3 hatlı, Topkapı/Zeytinburnu/Eminönü 3 hatlı...) → zengin aktarma kararları.
- **Paralel koridor:** M2 ve 34, Mecidiyeköy–Gayrettepe arasında aynı segmenti paylaşır → paralel kenar testi.
- **Çok modlu ulaşım:** raylı + karayolu + deniz → yoğunluk hassasiyeti moda göre değişir (metrobüs 0.35, raylı 0.05, vapur 0.10, füniküler 0).
- **Köprü alternatifi:** Boğazı hem Marmaray (tünel) hem 34 (köprü) hem vapur geçer → kapatma ve yoğunluk senaryoları dramatik.
- **İki havalimanı** → uzun mesafe demo sorguları.

**Elle hesaplanmış örnek (altın test adayı):** `Levent → Kadıköy`
- *Statik, en hızlı:* M2 Levent→Gayrettepe (2) + aktarma (5) + 34 Gayrettepe→Söğütlüçeşme (15) + aktarma (5) + B1 →Ayrılık Çeşmesi (3) + aktarma (5) + M4 →Kadıköy (3) = **38 dk, 3 aktarma**.
- *Aynı sorgu, 08:00 yoğunluk profili:* 34 segmentleri ×1.7 → o rota 48.5 dk'ya çıkar; kazanan M2→Yenikapı (16) + B1→Ayrılık Çeşmesi (11) + M4 (3) + 2 aktarma (10) = **40 dk, 2 aktarma**. *(GUI mockup'ındaki kart budur.)*
- *En az aktarma:* 2 aktarma (Marmaray zinciri). *En az durak:* 34 zinciri, 6 durak.

Aynı sorgunun saate/moda göre kazananının değişmesi, sunumun en güçlü anı olacak.

---

## 5. Veri Yapıları Kütüphanesi (`src/ds/`)

Tamamı şablon (template), başlık-only, elle yazılmış. Her birinin **gerçek kullanım yeri** vardır:

### 5.1 AVL Ağacı — `avl_tree.hpp`
- **Görev:** Durak isim indeksi. Anahtar = Türkçe-katlamalı isim (`İ/ı→i, ş→s, ğ→g, ç→c, ö→o, ü→u` + küçük harf), değer = durak id.
- **API:** `insert, remove, find, in_order, range(a,b), size, height`.
- **Detay:** LL/RR/LR/RL rotasyonları; her düğümde yükseklik; silmede iki çocuk → in-order successor. `range` budanmış in-order gezinme ile O(log n + k).
- **Kullanım:** alfabetik durak listesi, "A–M arası duraklar", isimle arama, yüklemede benzersizlik denetimi.
- **Karmaşıklık:** insert/find/remove O(log n), uzay O(n).

### 5.2 İkili Min-Heap — `min_heap.hpp`
- **Görev:** Dijkstra'nın öncelik kuyruğu + heapsort'un motoru.
- **API:** `push, pop, peek, build_heap (Floyd O(n)), size`.
- **Detay:** dizi tabanlı; sift-up/sift-down. **Tembel silme** (lazy deletion): decrease-key yerine yeni kayıt eklenir, pop'ta `d > dist[u]` ise atılır — elde yazımı sade, asimptotik aynı.
- **Karmaşıklık:** push/pop O(log m), peek O(1), build O(m).

### 5.3 Kuyruk — `queue.hpp` (halka tampon)
- **Görev:** BFS cephesi (hat grafı + durak grafı) ve **BatchProcessor FIFO görev kuyruğu**.
- **API:** `enqueue, dequeue, front, size, empty`; kapasite dolunca ×2 büyür.
- **Karmaşıklık:** enqueue/dequeue O(1) amortized.

### 5.4 Stack — `stack.hpp`
- **Görev:** `NetworkEditor`'da **undo/redo** (iki ayrı stack) + rota geri kurulumunda parent zincirini ters çevirme.
- **API:** `push, pop, top, size`; dinamik dizi tabanlı.
- **Karmaşıklık:** push/pop O(1) amortized.

### 5.5 Dinamik Dizi — `dynamic_array.hpp`
- **Görev:** çekirdeğin her yerinde container (adjacency list, sefer dizileri, sonuç listeleri). `operator[], push_back, size, reserve`; ×2 büyüme.
- **Karmaşıklık:** erişim O(1), push_back amortized O(1).

### 5.6 Hash Tablosu — `hash_map.hpp`
- **Görev:** katlamalı isim → id **O(1)** tam eşleşme (AVL'nin sıralı yeteneklerine ek hızlı yol); hat id → hat indeksi.
- **Detay:** ayrı zincirleme (separate chaining), yük faktörü 0.75, ×2 rehash; FNV-1a hash.
- **Karmaşıklık:** ortalama O(1), en kötü O(n).

### 5.7 Trie — `trie.hpp` *(v1.1, planlı genişleme)*
- **Görev:** GUI arama kutusu ve CLI'da **yazarken öneri** ("mec" → Mecidiyeköy). Düğüm başına çocuk dizisi + terminal bayrağı + kullanım sayacı; prefix altında en popüler k öneri min-heap ile.
- **Karmaşıklık:** ekleme/arama O(L), öneri O(L + k log k).

### 5.8 Sıralamalar — `sorting.hpp`
| Algoritma | Gerçek kullanım | Not |
|---|---|---|
| **Quicksort** | alternatif rotaları maliyete göre, toplu sonuçları süreye göre sıralama | median-of-three pivot + küçük dizide insertion cutoff → en kötü durum pratikte bastırılır |
| **Mergesort (kararlı)** | durakları (ilçe, isim), hatları (tür, isim) sıralı listeleme | eşit anahtarlarda yükleme sırası korunur — kararlılık burada **gerekli** |
| **Heapsort** | üçüncü algoritma + benchmark karşılaştırması + "en yoğun N segment" raporu | MinHeap'in sift-down'ı yeniden kullanılır, yerinde O(1) ek uzay |

### 5.9 Binary Search — `binary_search.hpp`
- **Gerçek kullanım 1 — sonraki sefer:** hatın sıralı sefer dizisinde `lower_bound(t)` → "08:15'ten sonra ilk M2 seferi". Tam eşleşme, aralık, servis sonu sonrası (→ ertesi gün ilk sefer) kenar durumları test edilir.
- **Gerçek kullanım 2:** sıralı id dizisinde durak konumu bulma (indekslemenin doğrulanması) ve sıralı skor listesinde konum sorgusu.

---

## 6. Algoritmalar (`src/algo/`)

### 6.1 Dijkstra — en hızlı rota (durum grafında)

```
dijkstra(G, kaynak_durumlar, hedef_durak, maliyet_fonksiyonu):
  dist[] ← ∞ ; parent[] ← yok
  H ← MinHeap()                          # (maliyet, düğüm)
  her kaynak durum s için: dist[s] ← 0 ; H.push((0, s))
  while H boş değil:
    (d, u) ← H.pop()
    if d > dist[u]: continue             # bayat kayıt (tembel silme)
    if durak(u) = hedef: break           # erken çıkış
    her kenar e = (u → v):
      if e.closed: continue              # kapalı segmentler atlanır
      w ← maliyet_fonksiyonu(e)          # süre | ağırlıklı | (aktarma, süre)
      if dist[u] + w < dist[v]:
        dist[v] ← dist[u] + w ; parent[v] ← (u, e)
        H.push((dist[v], v))
  rota ← parent zincirini Stack ile ters çevir; sürüş/aktarma bacaklarına böl
```

- **Karmaşıklık:** O((V+E) log V) — V=66, E=162 demo ağda; sentetik 20k düğümde de hedef <50 ms.
- **Maliyet fonksiyonu soyutlaması** tek kod tabanından üç mod üretir: `fast` (efektif süre), `balanced/comfort` (ağırlıklı), `lexicographic` (aktarma, süre).

### 6.2 BFS — en az aktarma (hat grafında) + en az durak (durak grafında)
- Hat grafı: çok kaynaklı BFS (kaynak durağı içeren tüm hatlar) → hedef hatlara en kısa zincir. **Queue** burada.
- Zincir → beton güzergâh: ardışık hatların ortak durakları arasından, hat içi **prefix-sum** ile O(1) süre hesabı yapıp en iyi transfer durağı seçilir.
- Durak grafında sıradan BFS = **en az durak** modu (üçüncü bir sorgu tipi, bedavaya gelir).
- **Karmaşıklık:** O(V+E).

### 6.3 Çok kriterli maliyet

```
cost(e) = α · efektif_süre(e) + β · [e aktarma kenarı mı] + γ · yoğunluk_puanı(e)
efektif_süre = taban_süre × (1 + mod_hassasiyeti × c)      # c ∈ {0,1,2,3}
```

| Profil | α (süre) | β (aktarma, dk eşdeğeri) | γ (yoğunluk) | Davranış |
|---|---|---|---|---|
| `fast` | 1 | 0 | 0 | salt süre (yoğunluk efektif süreye zaten girer) |
| `balanced` | 1 | 8 | 6 | dengeli |
| `comfort` | 1 | 10 | 15 | aktarmadan ve kalabalıktan kaçar |
| `fewest_transfers` | — | — | — | BFS ile **tam** minimum (ağırlık değil) |

Tüm katsayılar ≥ 0 olduğundan Dijkstra doğruluğu bozulmaz; GUI'da kaydırıcılarla canlı ayarlanır. *(Pareto sınırı üretimi kapsam dışı — "gelecek çalışma" olarak rapora yazılır.)*

### 6.4 Alternatif rotalar (top-3)
1. En iyi rotayı bul. 2. Rota üzerindeki sürüş kenarlarının maliyetini **yalnızca alternatif üretimi için** ×1.6 cezalandır. 3. Tekrar çalıştır; durak dizisi aynıysa ele, değilse listeye ekle. 4. 3 farklı rota veya deneme bütçesi dolana dek sürdür; sonuçları quicksort ile sırala.
- "Rota 1: 40 dk/2 aktarma · Rota 2: 48.5 dk/3 aktarma (köprü) · Rota 3: 50 dk/3 aktarma (vapur)" gibi sunumluk çıktı.

### 6.5 Sefer saatli mod (zaman-bağımlı, binary search)
- Sefer dizileri `service.start..end` aralığında `headway` adımla üretilir (örn. M2: 06:00, 06:06, ... 24:00 → 181 kayıt, sıralı).
- Kural: **ilk biniş ve her aktarma** için `lower_bound(varış_saati)` ile sonraki sefer beklenir; **aynı hatta devam** beklemez (araçta kalınır).
- Bekleme süresi rotaya eklenir; FIFO özelliği (beklemek serbest) sayesinde zaman-bağımlı Dijkstra doğrudur.
- Basitleştirmeler (rapora yazılır): kapasite sonsuz, duruş süresi 0, seferler simetrik çift yön.

### 6.6 Yoğunluk ve kapatma
- `CongestionManager`: saat → hat bazlı `c` (config'teki saat profili; metrobüs 07–09 ve 17–20'de 2, diğer saatler 0–1; raylı varsayılan 0). Elle override: hat veya segment düzeyinde.
- `NetworkEditor.close_segment(hat, A, B)`: iki yönlü kenar bayrağı `closed=true` → algoritmalar kenarı görmez; graf yeniden kurulmaz. Kapatma sonrası tüm bileşenler bağlantılı mı diye BFS ile kontrol edilir; kopuş varsa kullanıcı uyarılır ("Bu kapatma Gebze'yi erişilemez yapar" gibi).

---

## 7. Dinamik Düzenleme + Undo/Redo (Command deseni)

```
Command (soyut)
 ├─ CloseSegment(hat, A, B)      # eski bayrak saklanır
 ├─ ReopenSegment(hat, A, B)
 └─ SetCongestion(hedef, değer)  # eski değer saklanır

apply(cmd):  cmd.execute() ; undoStack.push(cmd) ; redoStack.clear()
undo():      cmd = undoStack.pop() ; cmd.revert() ; redoStack.push(cmd)
redo():      cmd = redoStack.pop() ; cmd.execute() ; undoStack.push(cmd)
```

- Her komut **önceki durumu** saklar → geri alma O(1). Yeni düzenleme redo geçmişini siler (standart davranış).
- CLI: `undo` / `redo` komutları; GUI: butonlar + **Ctrl+Z / Ctrl+Y**.
- Demo senaryosu: "Şirinevler–Zeytinburnu'nu kapat → rota değişti → Ctrl+Z → eski rota geri geldi."

## 8. Toplu Sorgu Kuyruğu (Queue'nun ikinci gerçek senaryosu)

`data/requests.json` içindeki sorgular **FIFO kuyruğa** alınır, sırayla çözülür, `results.json`'a yazılır. GUI'da ilerleme çubuğu ("3/4 tamam"), CLI'da özet tablo. Sorgu hataları (bilinmeyen durak, yol yok) kuyruğu durdurmaz; sonuçta `status` alanıyla raporlanır.

---

## 9. Dosya Formatları

**`stops.csv`** (hazır):
```csv
id,name,district,x,y
4,Levent,Beşiktaş,580,210
5,Gayrettepe,Beşiktaş,580,264
```

**`lines.json`** (hazır) — segment süreleri durak sırasıyla hizalı:
```json
{ "id": "M2", "name": "M2 Hacıosman–Yenikapı", "mode": "metro",
  "color": "#00A94F", "headway_min": 6,
  "service": {"start": "06:00", "end": "24:00"},
  "congestion_sensitivity": 0.05,
  "stops": [1,2,3,4,5,6,7,8,9,10,11],
  "segment_times": [3,2,3,2,2,2,2,3,3,2] }
```

**`config.json`** (hazır): aktarma yürüme süresi, profil katsayıları, alternatif sayısı/cezası, saat-yoğunluk profilleri.

**`results.json`** (üretilecek):
```json
{ "query": {"from":"Levent","to":"Kadıköy","mode":"fast","depart":"08:00"},
  "status": "OK", "total_min": 40.0, "transfers": 2, "stops": 12,
  "legs": [
    {"line":"M2","from":"Levent","to":"Yenikapı","min":16,"wait_min":2},
    {"transfer_at":"Yenikapı","walk_min":5},
    {"line":"B1","from":"Yenikapı","to":"Ayrılık Çeşmesi","min":11,"wait_min":4},
    {"transfer_at":"Ayrılık Çeşmesi","walk_min":5},
    {"line":"M4","from":"Ayrılık Çeşmesi","to":"Kadıköy","min":3,"wait_min":3} ] }
```

**Doğrulama kuralları (yükleyici):** benzersiz id/isim; hat durakları mevcut; `len(segment_times) == len(stops)-1`; süreler > 0; headway > 0; servis penceresi geçerli; ardışık aynı durak yasak; ağırlıklar ≥ 0; bağlantılılık uyarısı (BFS bileşen analizi). Hatalar Türkçe ve alan/satır bağlamlı: `"lines.json → M2: segment_times 10 değil 11 eleman olmalı"`.

---

## 10. CLI Tasarımı

Türkçe menü + ANSI renk (hat renklerine en yakın terminal rengi), ayrıca betik modu:

```
$ rotaist-cli --data data/ --from "Levent" --to "Kadıköy" --mode fast --depart 08:00 --json out.json
```

**Etkileşimli örnek (08:00, hızlı mod):**

```
╔══════════════════════════════════════════════╗
║   RotaİST v1.0 — Kent İçi Rota Planlayıcı    ║
╚══════════════════════════════════════════════╝
 1) Rota bul           5) Ağ düzenleme (kapat/aç · yoğunluk · undo/redo)
 2) Durak ara/listele  6) Toplu sorgu (requests.json → results.json)
 3) Hat bilgisi        7) Dışa aktar (JSON/CSV)
 4) Sefer sorgula      8) Performans testi
                       0) Çıkış
Seçim: 1   Nereden: Levent   Nereye: Kadıköy   Mod: [1] Hızlı   Saat: 08:00

 ● Levent ──[M2]── 7 durak · 16 dk ──► Yenikapı      (bekleme 2 dk)
 ⇄ aktarma · 5 dk yürüme
 ● Yenikapı ──[B1]── 3 durak · 11 dk ──► Ayrılık Çeşmesi (bekleme 4 dk)
 ⇄ aktarma · 5 dk yürüme
 ● Ayrılık Çeşmesi ──[M4]── 1 durak · 3 dk ──► Kadıköy
 ─────────────────────────────────────────────────────────────
 TOPLAM 40 dk · 2 aktarma · 12 durak
 Alternatifler: [2] 48.5 dk / 3 aktarma (34·köprü)   [3] 50 dk / 3 aktarma (vapur)
```

Diğer ekranlar: durak arama (AVL/Trie önerileri), hat bilgisi (durak listesi + uçtan uca süre + sefer sıklığı), sefer sorgusu ("08:15 sonrası ilk M2: 08:18" — binary search), düzenleme menüsü, performans tablosu.

## 11. GUI Tasarımı (SFML + Dear ImGui)

![GUI hedef tasarım](figures/gui-mockup.svg)

**Neden SFML + ImGui?** Tamamı C++ (tek dil kuralı bozulmaz), CMake FetchContent ile kurulur, 2D harita çizimi SFML'de doğal, ImGui ile modern koyu tema paneller hızlıca çıkar. Qt'ye göre kurulumu hafif; web tabanlı arayüze göre "tek dil" riski yok.

| Bölge | Özellikler |
|---|---|
| Harita (sol) | Şematik ağ, hat renkleri, aktarma durakları çift halka; **zoom/pan**; durağa tıkla → başlangıç (sol tık) / varış (sağ tık); hover tooltip (hatlar, ilçe) |
| Rota vurgusu | Kalın amber çizgi + **akan kesik animasyonu**; rotaya otomatik kadraj; başlangıç yeşil / varış kırmızı pin |
| Sağ panel | Nereden/Nereye (Trie otomatik tamamlama), 4 mod çipi, α/β/γ kaydırıcıları, "Rota Bul", sonuç kartı (dk · aktarma · durak), bacak bacak güzergâh, Rota 1/2/3 sekmeleri |
| Düzenleme modu | Segmente tıkla → kapat/aç (kırmızı kesik + ✕); sağ tık → yoğunluk kademesi; değişiklikte rota yeniden hesaplanır |
| Alt bar | **Saat kaydırıcısı 06:00–24:00** (yoğunluk profili canlı), kapalı segment çipleri, **Geri Al / İleri Al** (Ctrl+Z/Y), toplu sorgu ilerlemesi |
| Bildirimler | Toast kuyruğu: "Segment kapatıldı — Ctrl+Z ile geri al", "Bu kapatma ağı ikiye bölüyor!" |

**Doğrulama yöntemi:** GUI burada (sandbox) Xvfb ile derlenip ekran görüntüleri alınarak doğrulanır; ekip kendi bilgisayarında çalıştırır (README'de Windows/Linux adımları). Çekirdek davranışı CLI testleriyle zaten garantili olduğundan GUI katmanı ince kalır.

---

## 12. Hata Yönetimi ve Kod Standartları

- **İstisna politikası:** I/O ve doğrulama hataları → Türkçe mesajlı `std::runtime_error` (dosya/alan bağlamlı). Sorgu sonuçları → `status` alanı (`OK, NO_PATH, UNKNOWN_STOP, SERVICE_ENDED, NETWORK_SPLIT`). GUI hataları toast olarak gösterir, uygulama çökmez.
- C++17, CMake ≥ 3.16, `-Wall -Wextra -Wpedantic`; testlerde ASan/UBSan.
- RAII: çıplak `new/delete` yok; sahiplik `std::unique_ptr` veya değer semantiği.
- Tanımlayıcılar İngilizce, **yorumlar ve kullanıcı metinleri Türkçe** — sunumda kodu savunmayı kolaylaştırır.
- clang-format dosyası repoda; her faz sonunda testler yeşil olmadan teslim yok.

---

## 13. Karmaşıklık Analizi Tablosu (raporun çekirdeği)

V = durum düğümü, E = durum kenarı, n = kayıt, m = heap elemanı, L = kelime uzunluğu, D = hat başına sefer sayısı.

| Operasyon | Zaman (ort.) | Zaman (en kötü) | Uzay | Nerede |
|---|---|---|---|---|
| AVL insert / find / remove | O(log n) | O(log n) | O(n) | durak indeksi |
| AVL in-order / range | O(n) / O(log n + k) | aynı | O(1) ek | listeleme |
| HashMap insert / find | O(1) | O(n) | O(n) | isim→id hızlı yol |
| MinHeap push / pop | O(log m) | O(log m) | O(m) | Dijkstra |
| MinHeap peek / build | O(1) / O(m) | aynı | — | öncelik / heapsort |
| Queue enqueue / dequeue | O(1) am. | O(1) am. | O(n) | BFS, toplu sorgu |
| Stack push / pop | O(1) am. | O(1) am. | O(n) | undo/redo, rota kurulumu |
| DynArray erişim / push_back | O(1) / O(1) am. | O(1) / O(n) | O(n) | her yerde |
| Quicksort | O(n log n) | O(n²)* | O(log n) | rota sıralama |
| Mergesort (kararlı) | O(n log n) | O(n log n) | O(n) | durak/hat listeleme |
| Heapsort | O(n log n) | O(n log n) | O(1) | benchmark/rapor |
| Binary search (sefer) | O(log D) | O(log D) | O(1) | sonraki sefer |
| Graf kurulumu | O(V + E) | aynı | O(V + E) | yükleme |
| Durum grafı kurulumu | O(ΣSₗ + Σk²) | aynı | O(V + E) | yükleme |
| Dijkstra (tembel silme) | O((V+E) log V) | aynı | O(V + E) | rota |
| BFS (hat / durak grafı) | O(V + E) | aynı | O(V + E) | az aktarma / az durak |
| Alternatif ×k | O(k (V+E) log V) | aynı | O(V + E) | top-3 |
| Segment kapat / aç | O(1) | O(1) | O(1) | bayrak |
| Undo / redo | O(1) | O(1) | O(1) | komut geri al |
| Yoğunluk ayarla (hat) | O(Eₗ) | O(Eₗ) | O(1) | kenar başına çarpan |
| Sonraki sefer | O(log D) | O(log D) | O(1) | timetable |

\* median-of-three + insertion cutoff ile pratikte bastırılır; en kötü durum analizde dürüstçe raporlanır. **Her satır benchmark ile ölçülüp rapora "teorik vs ölçülen" olarak işlenir.**

## 14. Test Planı

| Katman | Yöntem | Örnekler |
|---|---|---|
| DS birim | doctest + invariant denetleyiciler | AVL: 4 rotasyon tipi, 10k rastgele ekle/sil sonrası balance+order doğrulama; Heap: rastgele işlemler ↔ `std::sort` oraklesi; Queue: halka taşması; Stack: underflow |
| Sıralama/arama | özellik tabanlı | boş/tek/eş anahtarlı/ters sıralı diziler; mergesort kararlılık kanıtı; binary search sınır değerleri (tam eşleşme, aralık, son sefer sonrası) |
| Algoritma | orak + altın dosya | Dijkstra ↔ Bellman-Ford (rastgele 100 graf); BFS aktarma ↔ kaba kuvvet; **altın sorgular** (aşağıda) |
| Senaryo | uçtan uca | kapatma → rota değişimi; undo/redo → birebir eski durum; 08:00 profili → kazanan değişimi; servis dışı saat |
| Doğrulama | bozuk dosya setleri | eksik alan, negatif süre, olmayan durak referansı, kopuk ağ uyarısı |
| Performans | std::chrono, işleme göre 3 veya 5 tekrar, medyan | sentetik 1k/10k/50k düğüm; `bench.csv` + grafik |

**Altın sorgular (elle hesap, Faz 3'te oraklle çapraz doğrulanır):**

| Sorgu | Mod / Saat | Beklenen |
|---|---|---|
| Levent → Kadıköy | hızlı / statik | 38 dk · 3 aktarma (34 üzerinden) |
| Levent → Kadıköy | hızlı / 08:00 | 40 dk · 2 aktarma (Marmaray) |
| Levent → Kadıköy | az aktarma | 2 aktarma · 40 dk |
| Levent → Kadıköy | en az durak | 6 durak (34 zinciri) |
| Hacıosman → Sabiha Gökçen | hızlı / statik | 60 dk · 3 aktarma |
| Taksim → Üsküdar | hızlı / statik | 21 dk · 1 aktarma (M2+B1) |
| Bağcılar → Gebze | az aktarma | 1 aktarma (T1+B1, Sirkeci) |
| Yenikapı → Yenikapı | herhangi | 0 dk · 0 aktarma (kenar durum) |
| Gebze → Avcılar, Marmaray kapalı | hızlı | 34 köprüsü üzerinden alternatif |

**Performans hedefleri (ölçülecek, raporlanacak):** demo ağda rota < 1 ms; 1k durak < 5 ms; 10k durak < 50 ms; 100k AVL işlemi < 300 ms; 100k eleman sıralama: quick < 20 ms, merge < 30 ms, heap < 40 ms (referans donanım: sandbox; ekip makinesi ayrıca ölçülür).

---

## 15. Yol Haritası ve İş Bölümü

**İlke:** Her faz = çalışan, test edilmiş, burada gösterilmiş bir teslim. Fazlar sıralı ama her biri önceki fazı bozmadan ilerler. PDF'in 10–15. hafta planıyla eşleme aşağıda.

| Faz | İçerik | Kabul kriteri | PDF haftası |
|---|---|---|---|
| **0 ✅** | Tasarım planı + veri seti + şemalar (bu teslim) | Plan onayı | 10 |
| **1** | DS kütüphanesi: AVL, MinHeap, Queue, Stack, DynArray, HashMap + sıralamalar + binary search + birim testler | Tüm DS testleri yeşil; invariant denetleyiciler geçiyor | 10–11 |
| **2** | Model + I/O + doğrulama + CLI iskeleti | `load → durak listele (AVL) → ara → hat bilgisi` çalışıyor; bozuk dosya testleri | 11–12 |
| **3** | Dijkstra + BFS + çok kriterli + alternatifler + CLI rota | Altın sorguların tamamı doğru; orak testleri yeşil | 12–13 |
| **4** | Kapat/aç + undo/redo + yoğunluk + sefer modu + toplu kuyruk | 5 demo senaryosu uçtan uca; `results.json` üretiliyor | 13–14 |
| **5** | GUI: harita, paneller, düzenleme, animasyon, saat kaydırıcısı | Mockup'taki akışlar çalışıyor; ekran görüntüleriyle doğrulandı | 14 |
| **6** | Benchmark + karmaşıklık raporu + README + blog/sunum materyalleri + cila | "Teorik vs ölçülen" tablo dolu; demo provası tamam | 14–15 |

**Kim ne yapar:**

| Arena asistanı (kod) | Ekip (2 kişi) |
|---|---|
| Faz 1–6'nın tüm kodu + testler | Her fazın kabul testi (kendi makinenizde çalıştırma) |
| Burada derleyip çıktı/ekran görüntüsü gösterme | Rapor (iskelet Bölüm 17'de hazır), karmaşıklık yorumları |
| README, kullanım kılavuzu, kod içi Türkçe yorumlar | Medium blogu (taslak başlıklar hazır), sunum slaytları |
| Benchmark koşuları + `bench.csv` | Hocaya teyit soruları (Bölüm 18), ekip formu, sunum randevusu |
| Hata düzeltmeleri (geri bildiriminize göre) | Demo provası + sunum (ek puan, 14–15. hafta öncesi) |

> **Sunumda savunma notu:** Her modülün başına "nasıl çalışır" özet yorumu ve `docs/` altına kısa teknik notlar eklenecek — hocanın "şu rotasyonu göster" sorusuna birlikte hazır olursunuz.

---

## 16. Demo Senaryoları (sunum akışı, ~8 dk)

1. **Açılış (1 dk):** Problem + harita; "46 durak, 9 hat, 3 ulaşım modu."
2. **Temel rota (1 dk):** Levent → Kadıköy, hızlı/statik → 38 dk/3 aktarma; modu "az aktarma" yap → 40 dk/2 aktarma. "Neden farklı? Maliyet fonksiyonu aynı graf, farklı ölçüt."
3. **Canlı yoğunluk (1,5 dk):** Saat kaydırıcısını 08:00'e çek → 34 pahalanır → kazanan Marmaray olur. **Aynı sorgu, farklı saat, farklı kazanan.**
4. **Kapatma + undo (1,5 dk):** Marmaray Sirkeci–Üsküdar kapat → rota 34 köprüsüne kayar; Ctrl+Z → her şey geri gelir. Stack'ler burada konuşulur.
5. **DS vitrini (1,5 dk):** AVL ile A–M durak aralığı; binary search ile "08:15 sonrası ilk vapur"; toplu sorgu kuyruğu 4/4; karmaşıklık tablosundan 2 satır + benchmark grafiği.
6. **Kapanış (1 dk):** Mimari diyagram + "tek çekirdek, iki arayüz" + GitHub/Medium linkleri.

## 17. Ek Puan Planı

- **GitHub:** bu repo yapısı aynen; README'ye harita + GUI ekran görüntüsü/GIF, kurulum, kullanım; `good first issue` etiketli küçük işler; GitHub Actions ile derleme+test CI (bonus cilâ). Commit'ler faz faz, anlamlı mesajlarla.
- **Medium blog taslağı:** ① "Aktarmayı bedava sanan graf: durum grafı hikâyesi" ② "Elle AVL yazarken öğrendiklerimiz" ③ "Tembel silmeli Dijkstra: decrease-key'siz hayat" ④ "Aynı sorgu, farklı saat: yoğunluk modeli" ⑤ "Teorik vs ölçülen: benchmark tablomuz". (1 yazı yeterli, seri bonus.)
- **Rapor iskeleti:** Giriş/Problem → Gereksinim eşleme (Bölüm 1) → Mimari (2) → Veri modeli & durum grafı (3) → DS kütüphanesi (5) → Algoritmalar (6) → Karmaşıklık (13) → Test & sonuçlar (14) → Demo senaryoları (16) → Sonuç & gelecek çalışma (Pareto, A*, gerçek GTFS verisi).
- **Sunum:** Bölüm 16 akışı; PDF'e göre final haftasından önce (14–15. hafta arası) veya direkt hocaya yapılabilir — erken slot alınması önerilir.

## 18. Riskler ve Hocaya Sorulacaklar

| Risk | Önlem |
|---|---|
| Kütüphane izni belirsizliği | DS'ler zaten elle; yalnızca JSON/GUI/test kütüphaneleri için hoca onayı istenir (aşağıda) |
| SFML kurulum süresi | FetchContent yerine hazır paket yolu README'de alternatif; GUI Faz 5'te izole |
| Türkçe karakter sıralaması | Deterministik katlama tablosu (Bölüm 5.1); görüntülenen ad bozulmaz |
| Kapsam şişmesi | Pareto, A*, gerçek GTFS **kapsam dışı** → "gelecek çalışma"; Trie v1.1'e etiketli |
| GUI'nin sandbox'ta görüntüsü | Xvfb ile offscreen doğrulama + ekran görüntüleri; asıl kullanım ekip makinesinde |
| Zaman baskısı | Fazlar bağımsız teslim; Faz 4 sonu "CLI tam ürün" olarak tek başına teslim edilebilir durumda |

**Hocaya sorulacaklar (ekip yürütür):**
1. Çekirdek DS'ler elle yazılmak koşuluyla `nlohmann/json`, `SFML + Dear ImGui`, `doctest` kullanımı uygun mu?
2. C++'ta GUI (SFML/ImGui) ek puan kapsamında kabul ediliyor mu? (PDF JavaFX örneği veriyor, C++ için CLI yeterli diyor.)
3. Ekip bilgi formu + sunum slotu (14–15. hafta öncesi) ne zaman doldurulmalı?
4. İlk sayfadaki "Python olabilir" ile sonraki "C/C++/Java tek dil" notu — biz C++ seçtik, teyit yeterli mi?

---

## 19. Onay Sonrası İlk Adım

Bu plan onaylandığında **Faz 1** başlar: `ds/` kütüphanesinin tamamı + doctest birim testleri yazılır, burada derlenip test sonuçları gösterilir. Sizden beklenen: plan notları (varsa) + Bölüm 18'deki hoca teyitleri.

*Ek dosyalar: `data/` (4 dosya, hazır ve doğrulanmış), `docs/figures/` (4 şema), `tools/make_map.py` (harita üretici).*
