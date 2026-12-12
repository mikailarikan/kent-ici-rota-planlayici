// ============================================================================
// RotaİST — gui/route_dates.hpp
// Tarih/saat arayüzü için saf yardımcılar. Takvim verisi üretmez; yalnız
// kullanıcının girdiği ISO tarihini doğrular ve hafta gününü hesaplar.
// ============================================================================
#pragma once
#include <cstdio>
#include <string>

namespace rotaist::gui {

inline bool is_leap_year(int y) {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

// "YYYY-MM-DD" biçimini ve gerçek takvim gününü doğrular.
inline bool valid_iso_date(const std::string& s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (i == 4 || i == 7) continue;
        if (s[i] < '0' || s[i] > '9') return false;
    }
    const int y = std::stoi(s.substr(0, 4));
    const int m = std::stoi(s.substr(5, 2));
    const int d = std::stoi(s.substr(8, 2));
    if (y < 1900 || y > 2200 || m < 1 || m > 12 || d < 1) return false;
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int max_day = days[m - 1];
    if (m == 2 && is_leap_year(y)) max_day = 29;
    return d <= max_day;
}

// 0 = Pazartesi ... 6 = Pazar. Geçersiz tarihte -1.
inline int iso_weekday(const std::string& s) {
    if (!valid_iso_date(s)) return -1;
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int y = std::stoi(s.substr(0, 4));
    const int m = std::stoi(s.substr(5, 2));
    const int d = std::stoi(s.substr(8, 2));
    if (m < 3) --y;
    const int w = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;  // 0=Pazar
    return (w + 6) % 7;
}

inline const char* weekday_label(int day) {
    switch (day) {
        case 0: return "Pazartesi";
        case 1: return "Salı";
        case 2: return "Çarşamba";
        case 3: return "Perşembe";
        case 4: return "Cuma";
        case 5: return "Cumartesi";
        case 6: return "Pazar";
        default: return "bilinmiyor";
    }
}

} // namespace rotaist::gui
