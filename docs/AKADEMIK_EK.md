# RotaİST — Akademik Belge Eki (Aşama 9)

Bu ek, `docs/AKADEMIK.md` içindeki kullanım yerlerini gerçek kaynak koda göre
düzeltir ve yeni arama/konum algoritmalarını belgeler.

## 1. Veri yapılarının gerçek kullanımı

| Yapı | Dosya | Gerçek kullanım | Karmaşıklık |
|---|---|---|---|
| `std::priority_queue` | `src/transit/network.cpp` | Tam İstanbul tek/çok kaynaklı Dijkstra etiket kuyruğu | O((V+E) log V) |
| Elle `MinHeap` | `src/core/ds.hpp`, Demo ağı `src/core/graph.cpp` | Demo/şematik ve yardımcı modüllerde Dijkstra/BFS kuyruğu | O(log n) ekle/çıkar |
| `std::vector` | `src/transit/network.cpp` | Tam ağın durak, hat, desen, kenar dizileri | O(V+E) alan |
| Elle `DynamicArray` | `src/core/ds.hpp` | Demo ağı ve eski modüllerde dinamik dizi | O(1) amortize ekleme |
| AVL | `src/core/ds.hpp` | Düğüm/durak adı dengeli ağaç indeksi | O(log n) |
| Trie | `src/core/ds.hpp`, `src/transit/network.cpp` | Durak adı önek araması | O(uzunluk) |
| HashMap | `src/core/ds.hpp` | Ad → indeks eşlemesi | O(1) ortalama |
| Stack / Queue | `src/core/ds.hpp` | BFS, 0-1 BFS ve geri izleme yardımcıları | O(1) |
| Binary Search | `src/core/algo.hpp` | Sıralı dizide arama | O(log n) |
| QuickSort / MergeSort / HeapSort | `src/core/algo.hpp` | Sonuç ve hat sıralama | O(n log n) |

Önceki metinde "tam ağ yönlendirmesi elle MinHeap kullanır" ifadesi yanlıştı;
tam ağ `std::priority_queue` kullanır. Elle yazılmış yapılar kaldırılmadı,
Demo ve yardımcı modüllerde çalışmaya devam eder.

## 2. Yeni algoritmalar

### 2.1 Türkçe katlama ve sözlük indeksi

- Dosya: `src/core/text.hpp`, `src/places/place_index.cpp`.
- `normalize_key`: Türkçe karakterleri ASCII karşılığına indirger, küçük harfe
  çevirir. Zaman: O(n), alan: O(n).
- `damerau_distance`: OSA varyantı; ekleme, silme, yer değiştirme ve komşu
  harf takası. Zaman: O(m·n), alan: O(n).
- Ad indeksi: sıralı `by_name_` + token ters indeksi. Önek araması ikili
  aramayla aralık taraması, O(log N + k).

### 2.2 Uzamsal durak ızgarası

- Dosya: `src/gui/map/stop_layer.hpp`, `src/transit/network.cpp`.
- Sabit hücreli ızgara; görünür alan sorgusu ve `nearby_stops` yarıçap
  taraması. Zaman: ortalama O(1 + k) hücre başına, alan: O(V).

### 2.3 Çok kaynaklı / çok hedefli Dijkstra

- Dosya: `src/transit/network.cpp` (`routes_points`, `routes_from_candidates`).
- Sanal başlangıç/varış düğümü **eklenmez**; ana graf kopyalanmaz. Her yakın
  durak adayı `(durak, yürüme mesafesi)` çiftiyle başlangıç etiketi olur.
  Varışta tüm hedef adaylarından en iyi maliyet seçilir ve geri izleme yapılır.
- Zaman: O((V+E) log V) bir arama; aday sayısı en fazla 6. Alan: O(V).
- Yürüme bağlantısı düz çizgi × 1,30 ve 1,2 m/s; "tahmini" olarak etiketlenir.
  Kıta/ilçe su geçişi koruması yanlış yürüme adayını eler.

### 2.4 Birleşik arama ve sıralama

- Dosya: `src/app/unified_search.cpp`.
- Durak skoru (0–1000) yer skoruyla aynı banda taşınır (`1000 + skor`).
- Sıralama ölçütleri: rotalanabilirlik, skor, ad, ayrıntı. Tam adlı metro/
  Marmaray/metrobüs/tramvay/vapur/füniküler/teleferik durağı +50 öncelik alır;
  otobüs durağı bu bonusu almaz, böylece AVM gibi yerler görünür kalır.
- Sonuçlar tür dengesiyle kesilir: ilk %60 yer, kalan duraklar; böylece tek
  tür (ör. çok sayıda POI) diğerlerini ekrandan itmez.
- Aynı adlı duraklar yalnız sunumda `ad + tür + ilçe` anahtarıyla gruplanır;
  graf kayıtları birleştirilmez.

### 2.5 Test kapsamı

- `tests/test_places.cpp`: 8 test, 501 doğrulama; gerçek İstanbul verisi.
- `tests/test_ui_model.cpp`: konum uçları, yerel tarih, eski sonuç temizliği.
- `rotaist-gui --self-test`: 42 kontrol; gizli marker, katman, konum rotası.
