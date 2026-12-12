// ============================================================================
// RotaİST — core/types.hpp
// Ortak tipler ve yardımcılar: Türkçe karakter katlama, saat dönüşümleri,
// sorgu modları. Bu dosya hiçbir veri yapısına bağımlı değildir.
// ============================================================================
#pragma once
#include <string>
#include <stdexcept>
#include <cstdint>

namespace rotaist {

// ---------------------------------------------------------------------------
// Türkçe katlama (fold): arama/sıralama anahtarları için deterministik dönüşüm.
// "İTÜ Ayazağa" -> "itu ayazaga", "Şişli" -> "sisli".
// Görüntülenen ad ASLA değişmez; yalnız indeks anahtarları katlanır.
// UTF-8 iki baytlık Türkçe harfler elle eşlenir (locale bağımlılığı yok).
// Karmaşıklık: O(L) — L kelime uzunluğu.
// ---------------------------------------------------------------------------
inline std::string fold_tr(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {                       // ASCII
            if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c - 'A' + 'a');
            out.push_back(static_cast<char>(c));
        } else if (i + 1 < s.size() && (c == 0xC3 || c == 0xC4 || c == 0xC5)) {
            unsigned char d = static_cast<unsigned char>(s[i + 1]);
            uint32_t cp = ((c & 0x1F) << 6) | (d & 0x3F);
            ++i;
            switch (cp) {
                case 0xE7: case 0xC7: out += 'c'; break;  // ç Ç
                case 0x11F: case 0x11E: out += 'g'; break; // ğ Ğ
                case 0x131: case 0x130: out += 'i'; break; // ı İ
                case 0xF6: case 0xD6: out += 'o'; break;  // ö Ö
                case 0x15F: case 0x15E: out += 's'; break; // ş Ş
                case 0xFC: case 0xDC: out += 'u'; break;  // ü Ü
                case 0xE2: case 0xC2: out += 'a'; break;  // â Â
                case 0xEE: case 0xCE: out += 'i'; break;  // î Î
                case 0xFB: case 0xDB: out += 'u'; break;  // û Û
                default: out += '?'; break;               // bilinmeyen -> ?
            }
        } else {
            out += '?';                                   // çok baytlı diğer
        }
    }
    return out;
}

// "HH:MM" -> dakika (0..1439+). Hatalı biçimde Türkçe istisna fırlatır.
inline int parse_hhmm(const std::string& s) {
    auto fail = [&]() { throw std::runtime_error("Saat biçimi geçersiz (HH:MM bekleniyordu): '" + s + "'"); };
    if (s.size() < 4 || s.size() > 5) fail();
    size_t colon = s.find(':');
    if (colon == std::string::npos) fail();
    int h = 0, m = 0;
    try {
        h = std::stoi(s.substr(0, colon));
        m = std::stoi(s.substr(colon + 1));
    } catch (...) { fail(); }
    if (h < 0 || h > 24 || m < 0 || m > 59) fail();
    if (h == 24 && m != 0) fail();
    return h * 60 + m;
}

// dakika -> "HH:MM" (24 saati aşarsa gün bilgisiyle: "ertesi gün 06:00").
inline std::string fmt_hhmm(int minutes) {
    bool next_day = minutes >= 24 * 60;
    int mm = ((minutes % (24 * 60)) + 24 * 60) % (24 * 60);
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%s%02d:%02d", next_day ? "ertesi gün " : "", mm / 60, mm % 60);
    return std::string(buf);
}

// ---------------------------------------------------------------------------
// Sorgu modları — her biri farklı bir algoritma/maliyet fonksiyonunu tetikler.
// ---------------------------------------------------------------------------
enum class QueryMode {
    Fast,             // Dijkstra: salt efektif süre
    FewestTransfers,  // BFS (hat grafı) + leksikografik Dijkstra: önce aktarma, sonra süre
    Balanced,         // Dijkstra: ağırlıklı maliyet (süre + aktarma + yoğunluk)
    Comfort,          // Dijkstra: konfor ağırlıklı
    FewestStops,      // BFS (durak grafı): en az durak
    FewestWalking,    // tam ağ: önce en az yürüme metresi
    FewestRides,      // tam ağ: önce en az sürüş kenarı
    Accessible        // tam ağ: erişilebilirlik verisi varsa
};

inline const char* mode_name(QueryMode m) {
    switch (m) {
        case QueryMode::Fast: return "hızlı";
        case QueryMode::FewestTransfers: return "az aktarma";
        case QueryMode::Balanced: return "dengeli";
        case QueryMode::Comfort: return "konfor";
        case QueryMode::FewestStops: return "az durak";
        case QueryMode::FewestWalking: return "az yürüme";
        case QueryMode::FewestRides: return "az sürüş";
        case QueryMode::Accessible: return "erişilebilir";
    }
    return "?";
}

inline QueryMode parse_mode(const std::string& s) {
    std::string f = fold_tr(s);
    if (f == "fast" || f == "hizli" || f == "1") return QueryMode::Fast;
    if (f == "fewest_transfers" || f == "az_aktarma" || f == "transfers" || f == "2") return QueryMode::FewestTransfers;
    if (f == "balanced" || f == "dengeli" || f == "3") return QueryMode::Balanced;
    if (f == "comfort" || f == "konfor" || f == "4") return QueryMode::Comfort;
    if (f == "fewest_stops" || f == "az_durak" || f == "stops" || f == "5") return QueryMode::FewestStops;
    if (f == "fewest_walking" || f == "az_yurume" || f == "walking" || f == "6") return QueryMode::FewestWalking;
    if (f == "fewest_rides" || f == "az_surus" || f == "rides" || f == "7") return QueryMode::FewestRides;
    if (f == "accessible" || f == "erisilebilir" || f == "8") return QueryMode::Accessible;
    throw std::runtime_error("Bilinmeyen rota modu: '" + s +
                             "' (fast|fewest_transfers|balanced|comfort|fewest_stops|fewest_walking|fewest_rides|accessible)");
}

// ---------------------------------------------------------------------------
// Tam ağ mod filtreleri. Veri setindeki mod adları küçük harf ve ASCII'dir.
// ---------------------------------------------------------------------------
enum ModeBit : std::uint32_t {
    ModeMetro      = 1u << 0,
    ModeMetrobus   = 1u << 1,
    ModeTram       = 1u << 2,
    ModeFunicular  = 1u << 3,
    ModeCableCar   = 1u << 4,
    ModeMarmaray   = 1u << 5,
    ModeFerry      = 1u << 6,
    ModeBus        = 1u << 7,
    ModeAirportBus = 1u << 8
};

constexpr std::uint32_t kAllTransitModes = (1u << 9) - 1u;

inline std::uint32_t transit_mode_bit(const std::string& mode) {
    if (mode == "metro") return ModeMetro;
    if (mode == "metrobus") return ModeMetrobus;
    if (mode == "tram") return ModeTram;
    if (mode == "funicular") return ModeFunicular;
    if (mode == "cable_car") return ModeCableCar;
    if (mode == "marmaray") return ModeMarmaray;
    if (mode == "ferry") return ModeFerry;
    if (mode == "bus") return ModeBus;
    if (mode == "airport_bus") return ModeAirportBus;
    return 0u;
}

inline const char* transit_mode_label(std::uint32_t bit) {
    switch (bit) {
        case ModeMetro: return "Metro";
        case ModeMetrobus: return "Metrobüs";
        case ModeTram: return "Tramvay";
        case ModeFunicular: return "Füniküler";
        case ModeCableCar: return "Teleferik";
        case ModeMarmaray: return "Marmaray";
        case ModeFerry: return "Vapur";
        case ModeBus: return "Otobüs";
        case ModeAirportBus: return "Havalimanı";
        default: return "?";
    }
}

} // namespace rotaist
