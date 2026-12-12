# Veri Yeniden Üretimi — Öneri

Bu belge bir uygulama değişikliği değil, **öneri**dir. Ham GTFS/GeoJSON dosyaları
şu an repoda yoktur; bu nedenle `data/network/network.json` mevcut hâliyle
yeniden üretilemez. Ham veri gelişigüzel repoya eklenmemelidir.

## Amaç

Her veri paketi için indirilen kaynağın kimliğini, anlık görüntü tarihini,
bütünlük özetini ve onu üreten komutu kalıcı olarak saklamak; böylece aynı
çıktının tekrar üretilebilmesi ve denetlenebilmesi.

## Önerilen kaynak kaydı (manifest şeması v3)

Her kaynak için aşağıdaki alanlar tutulmalıdır:

| Alan | Açıklama |
| --- | --- |
| `name` | İnsan okunur kaynak adı |
| `provider` | Yayımlayan kurum |
| `url` | Verinin indirildiği tam URL |
| `license` / `license_url` | Kaynağın gerçek lisansı; bilinmiyorsa boş bırakılır, uydurulmaz |
| `snapshot_at` | İndirmenin yapıldığı UTC zaman |
| `effective_date` | Kaynağın beyan ettiği geçerlilik tarihi veya aralığı |
| `published_at` | Kaynağın kendi yayım/güncelleme tarihi (varsa) |
| `files[]` | `path`, `bytes`, `sha256` — her ham dosya için |
| `checksum_algorithm` | `sha256` |
| `import_command` | Veriyi üreten tam komut |
| `import_version` | Üretici script/şema sürümü (`rotaist.transit.network.v2` gibi) |
| `validation_status` | Ayrıştırma/doğrulama durumu; "doğrulandı" iddiası değil |

`manifest.json` zaten `retrieved_at`, `files[].sha256` ve `network_sha256`
taşımaktadır. Eksik olan alanlar: `snapshot_at` (indirme zamanı),
`published_at`, `import_command` ve `import_version`.

## Önerilen dosya düzeni

```
data/
  raw/                     # repoya commit edilmez (.gitignore)
    iett_gtfs_2026/        # indirilen ham dosyalar
    ibb_gtfs_2024/
  network/
    manifest.json          # kaynak kayıtları + checksum
    network.json           # üretilen çıktı
```

Ham dosyalar bir nesne deposunda (S3/R2) veya sürümlü bir arşivde tutulmalı;
repoya yalnız manifest ve üretilmiş çıktı girmelidir.

## Örnek import komutu

```bash
py -3 tools/import_network.py \
  --raw-dir data/raw \
  --out data/network/network.json \
  --manifest data/network/manifest.json \
  --snapshot-at 2026-12-07T12:32:40Z \
  --import-version rotaist.transit.network.v2
```

Komut, her ham dosyanın SHA-256 özetini hesaplayıp manifest'e yazmalı; kaynak
URL'si veya snapshot tarihi eksikse **hata vermeli**, sessizce devam etmemelidir.

## Doğrulama

1. `manifest.json` içindeki her `files[].sha256` ham dosyayla eşleşmeli.
2. `network_sha256`, üretilen `network.json` ile eşleşmeli.
3. `import_version` ve `import_command` alanları dolu olmalı.
4. Lisansı bilinmeyen kaynak `license: ""` olarak kalmalı; `UNKNOWN` dışında bir
   değer uydurulmamalı.
