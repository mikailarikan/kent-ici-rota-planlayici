# RotaİST — Veri Yapıları, Algoritmalar ve Karmaşıklık

> Bu belge gerçek kaynak kodu denetimine dayanır (8 Aralık 2026). Her yapının
> yalnız tanımı değil, projedeki kullanım yeri ve testi yazılmıştır.

## 1. Kullanım özeti

| Yapı / algoritma | Dosya | Gerçek kullanım | Test |
|---|---|---|---|
| `DynamicArray` | `src/ds/dynamic_array.hpp` | Tüm model dizileri (`stops`, `lines`, `patterns`, arama, batch) | `test_ds` |
| `AvlTree` | `src/ds/avl_tree.hpp` | Demo arama token/ilçe/hat aralık indeksi; `Network::name_avl`; CLI alfabetik/aralık listesi | `test_ds`, `test_search` |
| `Trie` | `src/ds/trie.hpp` | Demo ad öneki önerisi ve popülerlik (`Network::name_trie`) | `test_ds`, `test_search` |
| `HashMap` | `src/ds/hash_map.hpp` | CSV/JSON yüklemede yinelenen kimlik; ad/alias/hat indeksleri; aktarma arama | `test_ds`, `test_search` |
| `MinHeap` | `src/ds/min_heap.hpp` | Tam ağ leksikografik Dijkstra; benchmark | `test_ds`, `test_transit` |
| `Stack` | `src/ds/stack.hpp` | Tam ağ rota yolunu geri kurma; demo undo/redo | `test_ds`, `test_transit`, `test_app` |
| `Queue` | `src/ds/queue.hpp` | Demo bağlı bileşen BFS'i; `BatchProcessor` FIFO kuyruğu | `test_ds`, `test_model`, `test_service` |
| `Deque` | `src/ds/deque.hpp` | Tam ağ 0-1 BFS (sürüş 1, aktarma 0) | `test_ds`, `test_transit` |
| Binary search | `src/ds/binary_search.hpp` | Sıralı durak kimliği; sonraki sefer; benchmark | `test_ds`, `test_model` |
| Quicksort | `src/ds/sorting.hpp` | Arama sonuçları, alternatif rotalar, editor listesi, batch benchmark | `test_ds` |
| Mergesort | `src/ds/sorting.hpp` | Kararlı batch sonuç özeti (eşit sürede istek sırası korunur) | `test_ds` |
| Heapsort | `src/ds/sorting.hpp` | Yalnız `--bench` karşılaştırması; rota akışında değil | `test_ds` |
| BFS | `src/algo/bfs.hpp`, `src/model/network.cpp` | Demo en az durak/aktarma; bağlı bileşen sayısı | `test_algo`, `test_model` |
| Dijkstra | `src/algo/dijkstra.cpp` | Demo hızlı/dengeli/konfor; tam ağ leksikografik aktarma | `test_algo`, `test_transit` |
| 0-1 BFS | `src/transit/transit.cpp` | Tam ağ en az sürüş segmenti | `test_transit` |
| JSON okuma/yazma | `src/io/loader.cpp`, `src/transit/network.cpp` | Demo config/hat/istek; tam ağ `network.json`; sonuç JSON | `test_model`, `test_network` |
| CSV okuma/yazma | `src/io/loader.cpp`, `src/service/bench.cpp` | Demo `stops.csv`; benchmark `bench.csv` | `test_model`, `test_service` |

## 2. Veri yapıları

### DynamicArray — `src/ds/dynamic_array.hpp`
- Ham bellek, kapasite iki katına büyür; kopya/taşıma derinliği yönetilir.
- `push_back` amortized **O(1)**, indeks **O(1)**, sonda silme **O(1)**,
  ortadan ekleme/silme **O(n)**, alan **O(n)**.
- Tüm ağ dizileri ve arama skor dizileri bununla tutulur.

### AVL — `src/ds/avl_tree.hpp`
- LL/RR/LR/RL rotasyonları; `verify()` BST + denge invazyanını denetler.
- `insert`, `find`, `remove` **O(log n)**; `in_order` **O(n)**;
  `range(lo,hi)` budanmış gezinme **O(log n + k)**; alan **O(n)**.
- Demo aramada `tokens_`, `district_tokens_`, `line_tokens_` aralık
  indeksleridir. `name_avl` CLI'de alfabetik liste ve harf aralığı sorgusunda
  kullanılır. Tam ağ araması kendi indeksini kullanır; bu yapı orada değildir.

### Trie — `src/ds/trie.hpp`
- Düğüm başına çocuk `HashMap`; ad katlanmış anahtarla eklenir.
- Ekleme/bulma **O(L)** (L = anahtar uzunluğu); öneri toplama **O(L + k)**,
  popülerlik sıralaması quicksort ile **O(k log k)**; alan **O(toplam L)**.
- `Network::name_trie` demo aramasında ad öneki ve kullanım sıklığı verir.

### HashMap — `src/ds/hash_map.hpp`
- Zincirleme; yük faktöründe rehash. Beklenen **O(1)**, en kötü **O(n)**;
  rehash **O(n)**, alan **O(n)**.
- Yüklemede yinelenen kimlik/hat denetimi, `name_hash`/`line_hash`, arama
  `exact_`/`alias_` indeksleri ve aktarma eşleştirmede kullanılır.

### MinHeap — `src/ds/min_heap.hpp`
- Dizi tabanlı ikili yığın; `push`/`pop` **O(log n)**, `top` **O(1)**,
  Floyd build **O(n)**, alan **O(n)**.
- Tam ağ `least_transfers` Dijkstra'sında öncelik kuyruğu; bayat kayıtlar
  `(dt,dr)` çiftiyle atılır. Benchmark'ta 100.000 işlemle ölçülür.

### Stack — `src/ds/stack.hpp`
- LIFO, dinamik dizi; tüm işlemler amortized **O(1)**, alan **O(n)**.
- Tam ağda hedef durumdan geriye `parent` zinciri yürüyerek `Step` yolunu
  ters çevirir. Demo `NetworkEditor` undo/redo için iki ayrı Stack kullanır.

### Queue — `src/ds/queue.hpp`
- Halka tampon; `enqueue`/`dequeue` amortized **O(1)**, alan **O(n)**.
- Demo ağda bağlı bileşen sayımı BFS'i; `BatchProcessor` istekleri FIFO
  sırasıyla işler.

### Deque — `src/ds/deque.hpp`
- Halka tampon, iki uçta **O(1)** ekleme/çıkarma.
- 0-1 BFS'te 0 ağırlıklı aktarma öne, 1 ağırlıklı sürüş arkaya eklenir;
  toplam **O(V + E)**.

### Binary search — `src/ds/binary_search.hpp`
- `lower_bound`/`upper_bound`/`find_index`; **O(log n)**, alan **O(1)**.
- `Network::stop_index_by_id` sıralı `sorted_ids` üzerinde; `next_departure`
  sıralı sefer dakikalarında; benchmark'ta ölçülür.

## 3. Algoritmalar

| Algoritma | Karmaşıklık | Not |
|---|---|---|
| Demo Dijkstra (durum grafı) | O((V+E) log V) | Süre/aktarma/yoğunluk ağırlıkları |
| Demo BFS (en az durak/aktarma) | O(V+E) | Durak/hat grafı |
| Tam ağ 0-1 BFS | O(V+E) | Sürüş 1, aktarma 0; `Deque` |
| Tam ağ leksikografik Dijkstra | O((V+E) log V) | Önce aktarma, sonra sürüş segmenti |
| Quicksort | Ort. O(n log n), en kötü O(n²) | Median-of-three + küçük parça insertion |
| Mergesort | O(n log n), alan O(n) | Kararlı |
| Heapsort | O(n log n), alan O(1) | Yerinde |
| AVL arama/aralık | O(log n) / O(log n+k) | Dengeli |
| Trie öneri | O(L+k log k) | Popülerlik sıralaması |
| Binary search | O(log n) | Sıralı dizi |
| JSON/CSV ayrıştırma | O(byte) | Bellekte O(byte) |

Rota grafı belleği **O(V+E)**; harita durak ızgarası **O(S)** (S = durak
sayısı). 22.737 durak için marker katmanı isim/hat metni kopyalamaz.

## 4. Adlandırma ve ölçüt doğruluğu

- `least_stops` gerçek **0-1 BFS**'tir; "en az durak" adı tarihseldir, ölçüt
  sürüş segmentidir.
- `least_transfers` leksikografik Dijkstra'dır; aktarma sayısı önce gelir.
- `alternative_candidates` kenar dışlama adaylarıdır; K-shortest paths değildir.
- `ride_segments` sürüş kenarı sayısıdır, durak sayısı değildir.
- `service_point_visits` başlangıç + varışlardır; `unique_named_stations`
  yalnız ad eşitliğidir.

## 5. Kullanılmayan veya sınırlı yapılar

- **Heapsort** yalnız benchmark karşılaştırmasında kullanılır; rota akışında
  değildir. En az iki sıralama gereksinimi quicksort (rota/arama) ve mergesort
  (batch) ile karşılanır.
- **AVL `name_avl`** GUI aramasında değil, CLI alfabetik/aralık listesinde
  kullanılır; GUI araması `tokens_` AVL indeksini kullanır.
- **Trie ve demo AVL indeksleri** yalnız demo profilinde çalışır. Tam İstanbul
  profili kendi arama indeksini ve 0-1 BFS/Dijkstra motorunu kullanır.
- Hiçbir yapı yalnız "göstermelik" değildir; her biri ya rota, ya arama, ya
  yükleme, ya benchmark akışında çağrılır. Yukarıdaki iki sınır dürüstçe
  belirtilmiştir.

## 6. Test kanıtı

- `test_ds`: DynamicArray, Stack, Queue, MinHeap, AVL (dört rotasyon + 8.000
  rastgele işlem), HashMap (rehash), Trie, üç sıralama, binary search.
- `test_model`: bağlı bileşen BFS'i, kimlik araması, sonraki sefer.
- `test_algo`: demo Dijkstra/BFS ve alternatifler.
- `test_service`: batch kuyruğu ve kararlı sıralama.
- `test_transit`: 0-1 BFS, leksikografik Dijkstra, Stack ile yol kurma.
- `test_search`: AVL/Trie/HashMap tabanlı arama sırası.

## Aşama 9 düzeltmesi ve yeni algoritmalar

Tam ağ yönlendirmesi `std::priority_queue` kullanır; elle `MinHeap` Demo ve
yardımcı modüllerde kalır. Tam ağın ana dizileri `std::vector`, elle
`DynamicArray` diğer modüllerde kullanılır. Yeni yer indeksi, Damerau (OSA)
yaklaşık eşleşme, uzamsal ızgara ve çok kaynaklı Dijkstra için dosya, fonksiyon,
karmaşıklık ve test kapsamı: [`AKADEMIK_EK.md`](AKADEMIK_EK.md).

Statik rota kapsamı (tüm desenler), servis desenine bağlı kayıtlar ve belirli
bir tarihte rotalanabilir hizmet kapsamı ayrı kavramlardır; tarihli rota yalnız
o gün aktif desenleri kullanır.
