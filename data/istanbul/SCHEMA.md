# Faz 2 inceleme veri sözleşmesi v1

Bu şema **üretim rota grafı değildir**. JSON kökleri, `schema`, `routing_ready:false` ve ilgili dizi içerir. Alanlar C++ `dataset.cpp` ve `catalog.cpp` içinde uygulanır.

- `stations.json`: `stations[]` `station_id` (geçici `src:<source_id>` veya insan onaylı mapping kimliği), `canonical_name`, `latitude`, `longitude`, `source_ids`, `verification_status`. Her singleton fiziksel istasyon demek değildir. 0 insan onayı ile 248 geçici grup.
- `lines.json`: `lines[]` `line_id`, `operator`, `mode`, `source_membership_count`, `topology_status`, `geometry_status`; bilinmeyenler null. B1/M11 kaynağa dâhil değil.
- `line_stations.json`: `memberships[]` hat, geçici istasyon, kaynak sıra ve kaynak ID. Bu sıra sürüş kenarı değildir.
- `line_patterns.json`: `patterns[]` ana/kol hizmet dizisi; `source_correlated_review_required`. M2 için Seyrantepe ayrı gösterilir; otomatik topoloji onayı değildir.
- `transfers.json`: `transfers[]` burada yalnız M2 peron/mekik aday bilgisi; yürüyüş süresi `null`. Marmaray gözlemleri `evidence/transfer_observations.json` içinde, düğümler eksik olduğundan graph bağlantısı yoktur. Diğer aktarma türleri ve gerekli kanıtlar aşağıda.
- `station_mapping.json`: yalnız insanın kanıtla onayladığı `groups[]` (station_id, canonical_name, source_ids, evidence_url, review_status=human_verified); şimdilik boş. `evidence/correlation.json` içindeki M1A/M1B 8 kaynak-kanıtlı aday insan onayı değildir.
- `review_required.json`: kaynak sayımları, sıra boşlukları, şehir sınırı için kaba kutu uyarısı ve kanonikleştirme adayları. `route_shapes.geojson`: boş FeatureCollection; düz çizgi veya gerçek geometri iddiası yok.
- `source_manifest.json`: kaynak, lisans kanıtı, indirme durumu. `evidence` dizini yeniden dağıtımı doğrulanmayan yerel çalışma çıktısıdır.

### Aktarma sözleşmesi — sonraki sürüm
`station_internal`, `walking_between_stations`, `platform_change`, `shuttle_platform_change`, `operator_mode_change` farklı tiplerdir. Her biri uç düğüm, yön, kanıt URL + tarih, gözden geçiren, durum, erişilebilirlik ve kaynaklı süre veya null içerir. Bunların hepsi bu sürümde uygulanmış değildir; bilgi yokken kenar üretilmez.

### Doğrulayıcı kapsamı
Program duplicate station/source/line/pattern ID, referanslar, koordinat aralığı, sıra pozitifliği, boş pattern ve `routing_ready=false` kontrolü yapar. Önceki katalog boşluk, yinelenen sıra, kaba İstanbul kutusu ve adayları raporlar. **Doğrulayıcı** kaynağın güvenilirliğini, kaynak lisansını, tam fiziksel istasyon sayısını, aktarmanın gerçekliğini, geometrinin doğruluğunu veya bir insanın onayını doğrulayamaz. Schema v1'de ayrıntılı transfer/geometri ve JSON Schema doğrulaması henüz tamamlanmadı.
