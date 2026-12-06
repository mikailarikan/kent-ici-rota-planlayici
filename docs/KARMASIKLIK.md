# RotaİST — Karmaşıklık Analizi ve Performans

> **Kapsam notu:** Bu belge ağırlıklı olarak **46 duraklı demo ağı** ve eski
> `RoutePlanner` içindir. Gerçek MVP'nin 0-1 BFS, leksikografik Dijkstra ve
> kenar dışlama aday araması karmaşıklığı [`MIMARI.md`](MIMARI.md) içindedir.
> Güncel durum: [`PROJECT_STATUS.md`](PROJECT_STATUS.md).

Bu belge, projede **elle yazılmış** tüm veri yapılarının ve algoritmaların zaman/uzay
karmaşıklığını, gerçek senaryodaki kullanım yerini ve ölçülen performansını içerir.
Ölçümler `rotaist-cli --bench` ile alınmıştır (işleme göre 3 veya 5 tekrarın medyanı, `std::chrono::steady_clock`);
ham sonuçlar [`bench.csv`](../bench.csv) ve [`bench.md`](../bench.md) dosyalarındadır.

> Ölçüm ortamı: g++ 14.2 `-O2`, tek çekirdek, Linux. Değerler donanıma göre değişir;
> önemli olan **büyüme mertebesidir** (n → 10n iken sürenin nasıl ölçeklendiği).

---

## 1. Veri Yapıları (çekirdek — %100 elle)

| Yapı | Operasyon | Ortalama | En kötü | Uzay | Gerçek senaryodaki kullanım |
|---|---|---|---|---|---|
| **DynamicArray** | `push_back` | O(1)* | O(n) | O(n) | Durak/hat/kenar listeleri, rota bacakları |
| | `operator[]` / `get` | O(1) | O(1) | | Her yerde indeksli erişim |
| | `pop_back` | O(1) | O(1) | | Alternatif/sonuç budama |
| **Stack** (dizi tabanlı) | `push` / `pop` / `top` | O(1) | O(1) | O(n) | Dijkstra sonrası **rotayı geri kurma** (state_path) |
| **Queue** (halka tampon) | `enqueue` / `dequeue` | O(1) | O(1) | O(n) | BFS kuyruğu, **toplu sorgu** işleme sırası |
| **MinHeap** (ikili yığın) | `push` / `pop` | O(log n) | O(log n) | O(n) | Dijkstra öncelik kuyruğu |
| | `peek` | O(1) | O(1) | | En yakın durum |
| | `build` (Floyd) | O(n) | O(n) | | Heapsort başlangıcı |
| **AvlTree** (yükseklik dengeli BST) | `insert` / `find` / `erase` | O(log n) | O(log n) | O(n) | Sıralı durak indeksi, aralık/sıralı dolaşım |
| | `inorder` | O(n) | O(n) | | Sıralı rapor |
| **HashMap** (zincirleme + FNV-1a) | `insert` / `find` | O(1) | O(n)† | O(n) | Ad→durak, hat indeksi, alternatif **imza** kümesi |
| **Trie** (önek ağacı, 36'lık çocuk) | `insert` / `search` | O(L) | O(L) | O(ΣL·α) | Durak adı **otomatik tamamlama** |
| | `suggestions(prefix,k)` | O(L + k·log k) | O(L + N) | | "mec…" → Mecidiyeköy önerileri |

\* amortized (büyümede O(n) yeniden ayırma, geometrik kapasite ile seyreltilir).
† tüm anahtarlar aynı kovaya düşerse; yük faktörü > 0.75'te **rehash** ile bastırılır.
L = anahtar uzunluğu, α = alfabe (36), N = düğüm sayısı.

---

## 2. Algoritmalar

| Algoritma | Zaman | Uzay | Kullanım |
|---|---|---|---|
| **Dijkstra** (min-heap + tembel silme) | O((S + E)·log S) | O(S + E) | En hızlı / dengeli / konfor rotası |
| **Dijkstra — leksikografik** (aktarma, süre) | O((S + E)·log S) | O(S + E) | Önce az aktarma, sonra süre |
| **BFS — hat grafı** (klik + çok kaynak) | O(S + E) | O(S + E) | **En az aktarma** |
| **BFS — durak grafı** | O(S + E) | O(S + E) | **En az durak** |
| **Quicksort** (median-of-three + Hoare + insertion) | O(n log n) ort. · O(n²) en kötü | O(log n) | Sonuç/öneri sıralama |
| **Mergesort** (kararlı) | O(n log n) | O(n) | Kararlı sıralama gerektiğinde |
| **Heapsort** (yerinde) | O(n log n) | O(1) | Yerinde sıralama |
| **Binary search** (`lower_bound`) | O(log n) | O(1) | **Sonraki sefer** sorgusu |
| **Prefix-sum** ile segment süresi | O(1) sorgu · O(n) ön işlem | O(n) | İki durak arası ray süresi |

S = durum sayısı (durak × hat), E = kenar sayısı (ray + aktarma).
Demo ağ: **S = 66, E = 162** (48 aktarma kenarı).

### Rota sorgusunun maliyeti
- Tek sorgu (Dijkstra): **O((S+E)·log S)** — demo ağda ~2.8 µs.
- Alternatif üretimi: ≤ `k×4` deneme, her biri cezalı Dijkstra → **O(k·(S+E)·log S)**;
  aynı imzalı rotalar HashMap ile elenir.
- Seferli mod: her binişte `lower_bound` ile sonraki sefer **O(log T)** (T = hat sefer sayısı);
  bekleme süresi biniş bacağına eklenir.
- Yoğunluk: segment/ride başına **O(1)** (override → hat → saat profili → 0).

---

## 3. Sıralama Karşılaştırması (n = 100.000, ölçülen)

| Algoritma | Medyan (ms) | Teorik | Pratik not |
|---|---|---|---|
| Quicksort | **5.73** | O(n log n) | median-of-three + küçük parçada insertion → en hızlı |
| Mergesort | **9.19** | O(n log n) | kararlı, O(n) ek bellek |
| Heapsort | **9.34** | O(n log n) | yerinde, önbellek dostu değil |

Üçü de aynı `DynamicArray` üzerinde, aynı veriyle ölçüldü; fark sabit çarpanlardan gelir.

---

## 4. Ölçeklenme — Sentetik Ağ (W×H ızgara)

| Ağ | Durak / Durum | 100 sorgu (ms) | Sorgu başına |
|---|---|---|---|
| Demo | 46 / 66 | 1.40 (500 sorgu) | **2.79 µs** |
| Sentetik küçük | 1.023 / 2.046 | 11.07 | **0.111 ms** |
| Sentetik büyük | 10.000 / 20.000 | 156.98 | **1.57 ms** |

Durak sayısı ~10× artınca sorgu süresi ~14× artar → **(S+E)·log S** büyümesiyle uyumlu.

---

## 5. DS Kütüphanesi Mikro-Ölçümleri (n = 100.000 / 200.000)

| Operasyon | Medyan (ms) | Hedef | Durum |
|---|---|---|---|
| AVL insert (100k) | 34.20 | < 300 | ✅ |
| AVL find (100k) | 6.65 | — | ✅ |
| MinHeap push+pop (100k) | 9.55 | — | ✅ |
| HashMap insert+find (100k) | 28.27 | — | ✅ |
| Queue enq+deq (200k) | 1.57 | — | ✅ |
| Stack push+pop (200k) | 0.12 | — | ✅ |
| Binary search (100k) | 3.28 | — | ✅ |

> Not: Birikimli ölçümlerde sonuç `volatile` bir sink'e yazılır; böylece derleyicinin
> ölü-kod eleme (DCE) yapıp döngüyü silmesi engellenir ve ölçüm dürüst kalır.

---

## 6. Tasarım Hedefleri — Gerçekleşen

| Hedef | Ölçülen | Sonuç |
|---|---|---|
| Demo sorgu < 1 ms | 2.79 µs | ✅ ~350× altında |
| 10k durak sorgu < 50 ms | 1.57 ms | ✅ ~32× altında |
| 100k AVL insert < 300 ms | 34.2 ms | ✅ |
| Quicksort < 20 ms | 5.73 ms | ✅ |
| Mergesort < 30 ms | 9.19 ms | ✅ |
| Heapsort < 40 ms | 9.34 ms | ✅ |

Tüm performans hedefleri rahatlıkla karşılanmıştır.
