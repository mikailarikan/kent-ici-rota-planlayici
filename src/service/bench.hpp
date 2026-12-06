// ============================================================================
// RotaİST — service/bench.hpp
// Performans ölçümleri: DS operasyonları + sıralamalar + rota sorguları.
// std::chrono ile 30 tekrar medyanı alınır; sonuçlar CSV/Markdown'a yazılır.
// Sentetik ağ üreteci: W×H ızgara, satır/sütun hatları → gerçekçi yoğun graf.
// ============================================================================
#pragma once
#include "../model/network.hpp"
#include <string>

namespace rotaist::bench {

struct Row {
    std::string name;
    std::string size;
    double ms = 0;
    std::string note;
};

// Hızlı ölçüm (CLI menüsü): demo ağ rota + sıralamalar.
ds::DynamicArray<Row> quick(const Network& net);

// Tam ölçüm: DS kütüphanesi + sentetik ağlar (1k/10k durak).
ds::DynamicArray<Row> full(const Network& net);

// Sentetik ızgara ağı üretir (yaklaşık target durak).
Network make_synthetic(int target);

void write_csv(const std::string& path, const ds::DynamicArray<Row>& rows);
void write_markdown(const std::string& path, const ds::DynamicArray<Row>& rows);

} // namespace rotaist::bench
