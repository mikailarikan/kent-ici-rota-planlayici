// ============================================================================
// RotaİST — gui/map/full_markers.hpp
// Tam ağ (22.737 durak) için hafif harita marker listesi. Yalnız koordinat ve
// renk hesaplanır; isim/hat metni kopyalanmaz. Geçersiz koordinat atlanır.
// ============================================================================
#pragma once
#include "stop_layer.hpp"
#include "../../transit/network.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace rotaist::gui {

inline bool parse_hex_rgb(const std::string& hex, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
    if (hex.size() != 7 || hex[0] != '#') return false;
    auto h2 = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int v[6];
    for (int i = 0; i < 6; ++i) {
        v[i] = h2(hex[i + 1]);
        if (v[i] < 0) return false;
    }
    r = static_cast<std::uint8_t>(v[0] * 16 + v[1]);
    g = static_cast<std::uint8_t>(v[2] * 16 + v[3]);
    b = static_cast<std::uint8_t>(v[4] * 16 + v[5]);
    return true;
}

inline void mode_color(const std::string& mode, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
    if (mode == "metro") { r = 210; g = 55; b = 65; }
    else if (mode == "marmaray") { r = 0; g = 120; b = 180; }
    else if (mode == "tram") { r = 20; g = 140; b = 120; }
    else if (mode == "metrobus") { r = 200; g = 90; b = 30; }
    else if (mode == "ferry") { r = 40; g = 110; b = 200; }
    else if (mode == "funicular" || mode == "cable_car") { r = 150; g = 90; b = 60; }
    else if (mode == "airport_bus") { r = 120; g = 70; b = 190; }
    else { r = 90; g = 120; b = 150; }
}

inline std::vector<StopMarker> build_full_markers(const transit::Network& net) {
    std::vector<StopMarker> out;
    out.reserve(net.stops.size());
    for (int i = 0; i < static_cast<int>(net.stops.size()); ++i) {
        const transit::Stop& s = net.stops[i];
        geo::Point w{};
        try {
            w = geo::world_from_wgs84(s.point);
        } catch (...) {
            continue;   // geçersiz koordinat haritaya basılmaz
        }
        StopMarker m;
        m.place = i;
        m.world = w;
        m.routable = net.stop_routable(i);
        bool colored = false;
        if (!s.lines.empty() && s.lines.front() >= 0 &&
            s.lines.front() < static_cast<int>(net.lines.size())) {
            const transit::Line& ln = net.lines[s.lines.front()];
            colored = parse_hex_rgb(ln.color, m.r, m.g, m.b);
            if (!colored) mode_color(ln.mode, m.r, m.g, m.b);
        }
        std::string mode = s.modes.empty() ? std::string() : s.modes.front();
        if (!s.lines.empty() && s.lines.front() >= 0 &&
            s.lines.front() < static_cast<int>(net.lines.size()))
            mode = net.lines[s.lines.front()].mode;
        if (!colored) mode_color(mode, m.r, m.g, m.b);
        m.mode_bit = transit_mode_bit(mode);
        m.premium = mode == "metro" || mode == "marmaray" || mode == "metrobus" ||
                    mode == "tram" || mode == "ferry" || mode == "funicular" ||
                    mode == "cable_car";
        out.push_back(m);
    }
    return out;
}

} // namespace rotaist::gui
