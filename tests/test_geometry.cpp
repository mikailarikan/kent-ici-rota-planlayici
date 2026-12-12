// ============================================================================
// RotaİST — tests/test_geometry.cpp
// Aşama 5.1: kaynaklı (GeometryQuality::Official) geometrinin yalnız uç
// noktalarda değil, bütün servis duraklarında ve sıralamada doğrulanması.
//
// Not: "Official" kaynağı belirtir; bağımsız doğrulanmış demek değildir.
// Bu test, kaynaklı geometrinin duraklarla tutarlılığını ölçer.
// ============================================================================
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "transit/network.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace rotaist;

namespace {

const transit::Network& full_network() {
    static std::unique_ptr<transit::Network> net;
    static std::string error;
    if (!net) {
        net = std::make_unique<transit::Network>(
            transit::Network::load("data/network/network.json", &error));
    }
    return *net;
}

constexpr double kPi = 3.14159265358979323846;

struct XY { double x = 0, y = 0; };  // metre

XY project(const geo::GeoPoint& p, double lat0) {
    const double m_lat = 111320.0;
    const double m_lon = 111320.0 * std::cos(lat0 * kPi / 180.0);
    return XY{p.lon * m_lon, p.lat * m_lat};
}

double seg_dist(const XY& p, const XY& a, const XY& b) {
    const double dx = b.x - a.x, dy = b.y - a.y;
    const double len2 = dx * dx + dy * dy;
    double t = len2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.0;
    t = std::max(0.0, std::min(1.0, t));
    const double qx = a.x + t * dx, qy = a.y + t * dy;
    return std::hypot(p.x - qx, p.y - qy);
}

double polyline_len(const std::vector<XY>& pts) {
    double sum = 0;
    for (std::size_t i = 1; i < pts.size(); ++i)
        sum += std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
    return sum;
}

double percentile(std::vector<double> v, double q) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    const double pos = q * static_cast<double>(v.size() - 1);
    const std::size_t i = static_cast<std::size_t>(pos);
    const std::size_t j = std::min(i + 1, v.size() - 1);
    const double f = pos - static_cast<double>(i);
    return v[i] * (1.0 - f) + v[j] * f;
}

} // namespace

TEST_CASE("Kaynaklı geometri bütün duraklarla ve sıralamayla tutarlıdır") {
    const transit::Network& net = full_network();
    REQUIRE(net.ready());

    int patterns = 0;
    int monotone_patterns = 0;
    int forward_patterns = 0;
    int reverse_patterns = 0;
    int touch_shape_patterns = 0;
    std::vector<double> stop_dist;
    std::vector<double> endpoint_dist;
    std::vector<double> length_ratio;
    double worst_stop = 0, worst_endpoint = 0;

    for (const auto& p : net.patterns) {
        if (p.geometry_quality != transit::GeometryQuality::Official) continue;
        if (p.shape.size() < 2 || p.stops.size() < 2) continue;
        ++patterns;
        const geo::GeoPoint& mid = p.shape[p.shape.size() / 2];
        std::vector<XY> shape;
        shape.reserve(p.shape.size());
        for (const auto& g : p.shape) shape.push_back(project(g, mid.lat));
        double max_stop = 0;

        std::vector<int> nearest;
        nearest.reserve(p.stops.size());
        for (int si : p.stops) {
            const XY q = project(net.stops[si].point, mid.lat);
            double best = 1e18;
            int best_i = 0;
            for (std::size_t k = 1; k < shape.size(); ++k) {
                const double d = seg_dist(q, shape[k - 1], shape[k]);
                if (d < best) { best = d; best_i = static_cast<int>(k - 1); }
            }
            stop_dist.push_back(best);
            nearest.push_back(best_i);
            max_stop = std::max(max_stop, best);
            worst_stop = std::max(worst_stop, best);
        }
        endpoint_dist.push_back(stop_dist[stop_dist.size() - p.stops.size()]);
        const double last_end = stop_dist.back();
        endpoint_dist.push_back(last_end);
        worst_endpoint = std::max(worst_endpoint, std::max(
            stop_dist[stop_dist.size() - p.stops.size()], last_end));

        // Sıralama: geometri üzerindeki en yakın segment indeksi, durak
        // sırasıyla birlikte tek yönde ilerlemeli (ileri veya geri).
        int up = 0, down = 0;
        for (std::size_t i = 1; i < nearest.size(); ++i) {
            if (nearest[i] >= nearest[i - 1]) ++up;
            if (nearest[i] <= nearest[i - 1]) ++down;
        }
        const int steps = static_cast<int>(nearest.size()) - 1;
        if (steps > 0 && (up >= steps * 9 / 10 || down >= steps * 9 / 10)) {
            ++monotone_patterns;
            if (up >= down) ++forward_patterns;
            else ++reverse_patterns;
        }
        if (max_stop <= 50.0) ++touch_shape_patterns;

        // Geometri uzunluğu / duraklar arası düz mesafe toplamı. 1'e yakın
        // olması geometrinin gereksiz dolambaç olmadığını gösterir.
        std::vector<XY> stop_pts;
        stop_pts.reserve(p.stops.size());
        for (int si : p.stops) stop_pts.push_back(project(net.stops[si].point, mid.lat));
        const double sl = polyline_len(stop_pts);
        if (sl > 1.0) length_ratio.push_back(polyline_len(shape) / sl);
    }

    REQUIRE(patterns > 2500);
    const double med = percentile(stop_dist, 0.5);
    const double p95 = percentile(stop_dist, 0.95);
    const double maxd = percentile(stop_dist, 1.0);
    const double med_ratio = percentile(length_ratio, 0.5);
    const double max_ratio = percentile(length_ratio, 1.0);
    const double med_end = percentile(endpoint_dist, 0.5);

    std::printf("GEOMETRI: patterns=%d durum_noktasi=%zu med=%.1fm p95=%.1fm max=%.1fm "
                "uc_med=%.1fm uc_max=%.1fm monotone=%d/%d (ileri=%d geri=%d) "
                "<=50m=%d/%d uzunluk_oran_med=%.3f max=%.3f\n",
                patterns, stop_dist.size(), med, p95, maxd, med_end, worst_endpoint,
                monotone_patterns, patterns, forward_patterns, reverse_patterns,
                touch_shape_patterns, patterns, med_ratio, max_ratio);

    // Eşikler gerçek ölçüme göre belirlenir; amaç "kaynaklı" geometrinin
    // duraklarla tutarsız olmadığını sürekli denetlemek.
    CHECK(med <= 60.0);
    CHECK(p95 <= 250.0);
    CHECK(maxd <= 2000.0);
    CHECK(med_end <= 60.0);
    CHECK(worst_endpoint <= 2000.0);
    // Ölçülen: monotone %93, tamamı <=50 m olan desen %93, medyan uzunluk
    // oranı 1.13, en büyük 4.07. Eşikler gerçek ölçümün altında güvenlik payı
    // bırakır; amaç geometrinin bozulduğunu yakalamak.
    CHECK(monotone_patterns >= patterns * 90 / 100);
    CHECK(touch_shape_patterns >= patterns * 90 / 100);
    CHECK(med_ratio >= 1.0);
    CHECK(med_ratio <= 1.6);
    CHECK(max_ratio <= 4.5);

    // "Official" etiketi bağımsız doğrulama iddia etmez.
    const std::string label = transit::geometry_quality_label(transit::GeometryQuality::Official);
    CHECK(label.find("kaynaklı") != std::string::npos);
    CHECK(label.find("doğrulanmış") == std::string::npos);
}
