// ============================================================================
// RotaİST — app/unified_search.hpp
// Tek arama kutusu: gerçek ulaşım durakları + OSM yer/adres kayıtları aynı
// listede, kategoriye göre ayrılmış biçimde. Sıralama tam ad, kelime öneki,
// hat kodu, tür ve yaklaşık eşleşme kalitesini birlikte değerlendirir.
//
// Gruplama yalnız SUNUM içindir: aynı adlı duraklar tek satırda toplanır ama
// graf/durak kayıtları birleştirilmez; grup açıldığında her durak ayrı seçilir.
// ============================================================================
#pragma once
#include "route_api.hpp"
#include "../places/place_index.hpp"
#include <string>
#include <vector>

namespace rotaist::app {

enum class SearchCategory : std::uint8_t { All = 0, Places, Addresses, Stops };

inline const char* search_category_label(SearchCategory c) {
    switch (c) {
        case SearchCategory::Places: return "Yerler";
        case SearchCategory::Addresses: return "Adresler";
        case SearchCategory::Stops: return "Duraklar";
        default: return "Tümü";
    }
}

struct UnifiedEntry {
    enum class Kind : std::uint8_t { Stop, Place, Street, Address, District };
    Kind kind = Kind::Stop;
    int stop = -1;       // aktif sağlayıcıdaki yer indeksi
    int place = -1;      // PlaceIndex kaydı
    std::string title;
    std::string category;       // "Metro", "AVM", "Adres", ...
    std::string district, neighborhood;
    std::string detail;         // kısa alt satır (hatlar, yön, cadde)
    std::vector<std::string> lines;   // en fazla üç kod gösterilir
    int line_overflow = 0;            // +N hat
    bool routable = true;
    bool fuzzy = false;
    int score = 0;
    double lat = 0.0, lon = 0.0;
    bool has_geo = false;
    std::string group;          // aynı ad + kategori grubu
    int group_count = 1;
    std::vector<int> members;   // gruptaki durak indeksleri
    bool is_stop_record() const { return kind == Kind::Stop; }
};

struct UnifiedResults {
    std::vector<UnifiedEntry> entries;
    std::string suggestion;     // "Bunu mu demek istediniz?" — boşsa yok
};

class UnifiedSearch {
public:
    UnifiedSearch(const RouteProvider& provider, const places::PlaceIndex* places)
        : provider_(provider), places_(places) {}

    UnifiedResults query(const std::string& text, SearchCategory category,
                         std::size_t limit = 12) const;

    // Haritada/rota ucunda gösterilecek etiket: durak adı veya yer adı.
    static std::string entry_label(const UnifiedEntry& e) { return e.title; }

private:
    const RouteProvider& provider_;
    const places::PlaceIndex* places_;
};

} // namespace rotaist::app
