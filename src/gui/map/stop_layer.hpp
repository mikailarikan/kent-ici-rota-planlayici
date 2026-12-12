// ============================================================================
// RotaİST — gui/map/stop_layer.hpp
// 22.737 durağın tamamını her karede çizmek yerine yalnız görünür bölgedeki
// kayıtları seçen hafif uzamsal katman. Durak başına tutulan veri yalnız
// (yer indeksi, dünya koordinatı, renk) üçlüsüdür; isim/hat bilgisi gerektiğinde
// aktif sağlayıcıdan okunur. Böylece büyük metin/vektör kopyaları oluşmaz.
//
// Izgara hücreleri dünya (Web Mercator 0..1) uzayındadır. Görünüm çok genişse
// (düşük zoom) hücre taraması yerine doğrusal tarama yapılır; bu, 22 bin kayıt
// için de ucuzdur ve yanlış sonuç üretmez.
// ============================================================================
#pragma once
#include "../../geo/mercator.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace rotaist::gui {

struct StopMarker {
    int place = -1;            // aktif sağlayıcıdaki yer indeksi
    geo::Point world{};        // Web Mercator dünya koordinatı
    std::uint8_t r = 90, g = 120, b = 150;
    // Görünürlük ve tıklama aynı kuralları kullanır:
    std::uint32_t mode_bit = 0;   // ulaşım türü (0 = bilinmiyor)
    bool routable = true;         // servis desenine bağlı
    bool premium = false;         // metro/marmaray/metrobüs/tramvay/vapur/raylı
};

class StopLayer {
public:
    // cell: dünya birimi cinsinden hücre kenarı. Varsayılan ~1.8 km.
    void build(std::vector<StopMarker> markers, double cell = 0.00005) {
        markers_ = std::move(markers);
        cell_ = cell > 0.0 ? cell : 0.00005;
        grid_.clear();
        by_place_.clear();
        grid_.reserve(markers_.size() / 4 + 1);
        by_place_.reserve(markers_.size());
        for (int i = 0; i < static_cast<int>(markers_.size()); ++i) {
            const geo::Point& p = markers_[i].world;
            grid_[key(cell_of(p.x), cell_of(p.y))].push_back(i);
            if (markers_[i].place >= 0) by_place_[markers_[i].place] = i;
        }
    }

    void clear() { markers_.clear(); grid_.clear(); by_place_.clear(); }
    bool empty() const { return markers_.empty(); }
    std::size_t size() const { return markers_.size(); }
    const std::vector<StopMarker>& markers() const { return markers_; }

    int find_place(int place) const {
        auto it = by_place_.find(place);
        return it == by_place_.end() ? -1 : it->second;
    }

    // [mn, mx] dünya dikdörtgenindeki marker indeksleri. out temizlenir.
    void query(const geo::Point& mn, const geo::Point& mx, std::vector<int>& out) const {
        out.clear();
        if (markers_.empty()) return;
        if (mn.x > mx.x || mn.y > mx.y) return;
        const long long ix0 = cell_of(mn.x), ix1 = cell_of(mx.x);
        const long long iy0 = cell_of(mn.y), iy1 = cell_of(mx.y);
        const long long span = (ix1 - ix0 + 1) * (iy1 - iy0 + 1);
        if (span <= 0 || span > 4096 || markers_.size() < 64) {
            // Geniş görünüm: doğrusal tarama (hâlâ sınırlı ve doğru).
            for (int i = 0; i < static_cast<int>(markers_.size()); ++i) {
                const geo::Point& p = markers_[i].world;
                if (p.x >= mn.x && p.x <= mx.x && p.y >= mn.y && p.y <= mx.y)
                    out.push_back(i);
            }
            return;
        }
        for (long long ix = ix0; ix <= ix1; ++ix) {
            for (long long iy = iy0; iy <= iy1; ++iy) {
                auto it = grid_.find(key(ix, iy));
                if (it == grid_.end()) continue;
                for (int i : it->second) {
                    const geo::Point& p = markers_[i].world;
                    if (p.x >= mn.x && p.x <= mx.x && p.y >= mn.y && p.y <= mx.y)
                        out.push_back(i);
                }
            }
        }
    }

    // Dünya uzayında max_dist yarıçapındaki en yakın marker; yoksa -1.
    int nearest(const geo::Point& w, double max_dist) const {
        if (max_dist <= 0.0 || markers_.empty()) return -1;
        std::vector<int> cand;
        query({w.x - max_dist, w.y - max_dist}, {w.x + max_dist, w.y + max_dist}, cand);
        int best = -1;
        double best_d = max_dist * max_dist;
        for (int i : cand) {
            const double dx = markers_[i].world.x - w.x;
            const double dy = markers_[i].world.y - w.y;
            const double d = dx * dx + dy * dy;
            if (d <= best_d) { best_d = d; best = i; }
        }
        return best;
    }

private:
    long long cell_of(double v) const {
        return static_cast<long long>(std::floor(v / cell_));
    }
    static std::uint64_t key(long long ix, long long iy) {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(ix)) << 32) |
               static_cast<std::uint32_t>(iy);
    }

    std::vector<StopMarker> markers_;
    double cell_ = 0.00005;
    std::unordered_map<std::uint64_t, std::vector<int>> grid_;
    std::unordered_map<int, int> by_place_;
};

} // namespace rotaist::gui
