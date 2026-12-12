// ============================================================================
// RotaİST — places/place_index.hpp
// Çevrimdışı OSM yer/adres indeksi. data/places/places.tsv (ODbL) dosyasını
// yükler; hızlı önek + token + sınırlı fuzzy arama yapar. Genel Nominatim API
// kullanılmaz; ağ erişimi gerekmez.
//
// Veri yapıları:
//  * Sıralı ad indeksi (binary search ile önek taraması)
//  * Token ters indeksi (std::map; önek aralığı = equal_range)
//  * Aday daraltmalı Damerau-Levenshtein (transpozisyon dahil)
//  * Durak kimliği -> ilçe/mahalle eşlemesi (OSM idari sınırları)
// ============================================================================
#pragma once
#include "../core/text.hpp"
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace rotaist::places {

enum class PlaceKind : std::uint8_t {
    Unknown = 0,
    Place,      // ilçe / mahalle / semt
    Poi,        // kurum, AVM, hastane, park, ...
    Street,     // cadde / sokak
    Address     // kapı numaralı adres
};

enum class PlaceFilter : std::uint8_t { All = 0, Places, Addresses, Stops };

inline const char* place_kind_label(PlaceKind k) {
    switch (k) {
        case PlaceKind::Place: return "Yer";
        case PlaceKind::Poi: return "Kurum/yer";
        case PlaceKind::Street: return "Cadde/sokak";
        case PlaceKind::Address: return "Adres";
        default: return "Kayıt";
    }
}

inline PlaceKind kind_of_code(const std::string& s) {
    if (s == "place") return PlaceKind::Place;
    if (s == "poi") return PlaceKind::Poi;
    if (s == "street") return PlaceKind::Street;
    if (s == "address") return PlaceKind::Address;
    return PlaceKind::Unknown;
}

struct Place {
    std::string name;
    std::string category;      // Türkçe kategori etiketi
    std::string district;
    std::string neighborhood;
    std::string street;
    std::string house;
    double lat = 0.0, lon = 0.0;
    PlaceKind kind = PlaceKind::Unknown;
};

struct PlaceHit {
    int index = -1;
    int score = 0;
    MatchKind match = MatchKind::Substring;
    bool fuzzy = false;
};

class PlaceIndex {
public:
    bool load(const std::string& path, std::string* error = nullptr);
    bool load_stop_districts(const std::string& path, std::string* error = nullptr);
    bool ready() const { return !items_.empty(); }
    std::size_t size() const { return items_.size(); }
    const Place& at(int i) const { return items_[static_cast<std::size_t>(i)]; }

    // Durak kimliği -> ilçe / mahalle. Veri yoksa boş döner; ad tahmini yapılmaz.
    std::string stop_district(const std::string& stop_id) const;
    std::string stop_neighborhood(const std::string& stop_id) const;
    std::size_t stop_district_count() const { return stop_districts_.size(); }

    std::vector<PlaceHit> search(const std::string& query, PlaceFilter filter,
                                 std::size_t limit) const;

    // "Bunu mu demek istediniz?" için tek öneri; güçlü eşleşme varsa boş.
    std::string suggest(const std::string& query) const;

    std::size_t count_kind(PlaceKind k) const;

private:
    struct Scored {
        int index = -1;
        int score = 0;
        MatchKind match = MatchKind::Substring;
        bool fuzzy = false;
    };

    std::vector<Place> items_;
    std::vector<std::string> norm_;                 // normalize ad
    std::vector<std::string> joined_;               // boşluksuz normalize ad
    std::vector<int> by_name_;                      // norm_ sırasına göre indeks
    std::map<std::string, std::vector<int>> tokens_; // token -> kayıt indeksleri
    std::unordered_map<std::string, std::pair<std::string, std::string>> stop_districts_;

    void build_indices();
    int score_item(int index, const std::string& q,
                   const std::vector<std::string>& qtoks,
                   const std::string& qjoined, bool allow_fuzzy) const;
    void collect_prefix(const std::string& q, std::vector<Scored>& out,
                        std::vector<char>& seen) const;
    void collect_tokens(const std::vector<std::string>& qtoks, bool allow_fuzzy,
                        std::vector<Scored>& out, std::vector<char>& seen) const;
    static bool filter_ok(PlaceKind k, PlaceFilter f) {
        if (f == PlaceFilter::All) return true;
        if (f == PlaceFilter::Places) return k == PlaceKind::Place || k == PlaceKind::Poi;
        if (f == PlaceFilter::Addresses) return k == PlaceKind::Address || k == PlaceKind::Street;
        return false;   // Stops: OSM yer indeksinde durak yok
    }
};

} // namespace rotaist::places
