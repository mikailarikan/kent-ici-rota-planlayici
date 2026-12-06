// ============================================================================
// RotaİST — cli/render.hpp
// Terminal çıktı katmanı: ANSI truecolor hat rozetleri, rota güzergâhı,
// tablolar. --no-color veya NO_COLOR ile renkler kapanır (betik/pipe dostu).
// ============================================================================
#pragma once
#include "../model/network.hpp"
#include "../algo/route.hpp"
#include "../service/bench.hpp"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <cstdio>
#include <cmath>

namespace rotaist::cli {

inline bool g_color = true;

inline std::string ansi(const std::string& code) { return g_color ? "\x1b[" + code + "m" : ""; }
inline std::string reset() { return ansi("0"); }
inline std::string bold(const std::string& s) { return ansi("1") + s + reset(); }
inline std::string dim(const std::string& s) { return ansi("2") + s + reset(); }
inline std::string amber(const std::string& s) { return ansi("38;2;245;158;11") + s + reset(); }
inline std::string green(const std::string& s) { return ansi("38;2;34;197;94") + s + reset(); }
inline std::string red(const std::string& s) { return ansi("38;2;239;68;68") + s + reset(); }

inline void hex_rgb(const std::string& hex, int& r, int& g, int& b) {
    r = g = b = 136;
    if (hex.size() == 7 && hex[0] == '#') {
        auto h2 = [&](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
        r = h2(hex[1]) * 16 + h2(hex[2]);
        g = h2(hex[3]) * 16 + h2(hex[4]);
        b = h2(hex[5]) * 16 + h2(hex[6]);
    }
}
inline std::string line_badge(const Line& ln) {
    int r, g, b; hex_rgb(ln.color, r, g, b);
    std::ostringstream ss;
    ss << "\x1b[38;2;" << r << ";" << g << ";" << b << "m[" << ln.id << "]" << "\x1b[0m";
    return g_color ? ss.str() : ("[" + ln.id + "]");
}

inline std::string fmt_min(double v) {
    std::ostringstream ss;
    if (std::abs(v - std::lround(v)) < 0.05) ss << std::lround(v);
    else ss << std::fixed << std::setprecision(1) << v;
    return ss.str();
}

inline void print_route(const Network& net, const Route& r) {
    if (r.status != RouteStatus::Ok) {
        std::cout << red("✗ " + std::string(status_name(r.status))) << " — " << r.message << "\n";
        return;
    }
    if (r.legs.empty()) {
        std::cout << green("● ") << "Başlangıç ve varış aynı durak — 0 dk.\n";
        return;
    }
    std::cout << "\n";
    for (const Leg& leg : r.legs) {
        if (leg.is_transfer) {
            std::cout << " " << dim("⇄ aktarma · " + fmt_min(leg.walk_min) + " dk yürüme") << "\n";
        } else {
            const Line& ln = net.lines[leg.line];
            std::cout << " " << green("●") << " " << bold(net.stops[leg.from_stop].name)
                      << " ──" << line_badge(ln) << "── " << (leg.hops + 1) << " durak · "
                      << fmt_min(leg.ride_min) << " dk ──► " << bold(net.stops[leg.to_stop].name);
            if (leg.wait_min > 0.01) std::cout << dim("  (bekleme " + fmt_min(leg.wait_min) + " dk)");
            std::cout << "\n";
        }
    }
    std::cout << " " << dim("─────────────────────────────────────────────────────────") << "\n";
    std::cout << " " << bold(amber("TOPLAM " + fmt_min(r.total_min) + " dk"))
              << " · " << r.transfers << " aktarma · " << r.stop_count << " durak";
    if (r.congestion_score > 0.01) std::cout << " · yoğunluk " << fmt_min(r.congestion_score);
    if (r.timed) std::cout << dim(" · seferli mod (" + fmt_hhmm(r.depart) + " hareket, " + fmt_min(r.wait_min) + " dk bekleme)");
    std::cout << "\n";
}

inline void print_alternatives(const Network& net, const ds::DynamicArray<Route>& alts) {
    if (alts.size() <= 1) return;
    std::cout << " " << dim("Alternatifler:");
    for (std::size_t i = 1; i < alts.size(); ++i) {
        std::cout << "  [" << (i + 1) << "] " << fmt_min(alts[i].total_min) << " dk / "
                  << alts[i].transfers << " aktarma";
    }
    std::cout << "\n";
    (void)net;
}

inline void print_stops_table(const Network& net, const ds::DynamicArray<int>& idx) {
    std::cout << " " << bold("ID   DURAK                          İLÇE         HATLAR") << "\n";
    for (int i : idx) {
        const Stop& s = net.stops[i];
        std::ostringstream lines;
        for (std::size_t k = 0; k < net.stop_lines[i].size(); ++k) {
            if (k) lines << ",";
            lines << net.lines[net.stop_lines[i][k]].id;
        }
        std::cout << " " << std::setw(4) << s.id << "  " << std::left << std::setw(30) << s.name
                  << std::setw(13) << s.district << lines.str() << std::right << "\n";
    }
    std::cout << dim(" " + std::to_string(idx.size()) + " durak") << "\n";
}

inline void print_bench(const ds::DynamicArray<bench::Row>& rows) {
    std::cout << " " << bold("OPERASYON                      BOYUT              MEDYAN(ms)") << "\n";
    for (const bench::Row& r : rows) {
        std::cout << " " << std::left << std::setw(30) << r.name << std::setw(18) << r.size
                  << std::right << std::setw(10) << std::fixed << std::setprecision(2) << r.ms << "\n";
        if (!r.note.empty()) std::cout << dim("   ↳ " + r.note) << "\n";
    }
}

inline void banner() {
    std::cout << "\n";
    std::cout << amber(" ╔══════════════════════════════════════════════════╗") << "\n";
    std::cout << amber(" ║") << bold("   RotaİST v1.0 — Kent İçi Rota Planlayıcı        ") << amber("║") << "\n";
    std::cout << amber(" ╚══════════════════════════════════════════════════╝") << "\n";
}

} // namespace rotaist::cli
