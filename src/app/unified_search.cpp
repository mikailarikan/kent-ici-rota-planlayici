#include "unified_search.hpp"

#include <algorithm>
#include <map>

namespace rotaist::app {
namespace {

std::string stop_mode_label(const std::string& mode) {
    const std::uint32_t bit = transit_mode_bit(mode);
    return bit == 0u ? std::string("Durak") : std::string(transit_mode_label(bit));
}

std::string short_lines(const std::vector<std::string>& lines, int& overflow) {
    std::string s;
    const std::size_t shown = std::min<std::size_t>(3, lines.size());
    for (std::size_t i = 0; i < shown; ++i) {
        if (!s.empty()) s += " · ";
        s += lines[i];
    }
    overflow = static_cast<int>(lines.size() > shown ? lines.size() - shown : 0);
    if (overflow > 0) s += " · +" + std::to_string(overflow) + " hat";
    return s;
}

std::string place_kind_category(places::PlaceKind k, const std::string& category) {
    if (!category.empty()) return category;
    switch (k) {
        case places::PlaceKind::Place: return "Yer";
        case places::PlaceKind::Poi: return "Kurum/yer";
        case places::PlaceKind::Street: return "Cadde/sokak";
        case places::PlaceKind::Address: return "Adres";
        default: return "Kayıt";
    }
}

std::string normalized(const std::string& s) { return normalize_key(s); }

} // namespace

UnifiedResults UnifiedSearch::query(const std::string& text, SearchCategory category,
                                    std::size_t limit) const {
    UnifiedResults out;
    const std::string q = normalize_key(text);
    if (q.empty()) return out;

    if (category != SearchCategory::Places && category != SearchCategory::Addresses) {
        // Duraklar: sağlayıcının kendi indeksi. Servis deseni olmayan kayıtlar
        // gizlenmez; listede sona düşer ve "rotalanamaz" olarak işaretlenir.
        for (const SearchHit& h : provider_.search(text, 60)) {
            const PlaceInfo p = provider_.place(h.place);
            if (p.index < 0) continue;
            UnifiedEntry e;
            e.kind = UnifiedEntry::Kind::Stop;
            e.stop = h.place;
            e.title = p.name;
            e.category = stop_mode_label(p.mode);
            e.lines.assign(p.lines.begin(), p.lines.end());
            std::string detail = short_lines(e.lines, e.line_overflow);
            e.district = places_ ? places_->stop_district(p.id) : p.district;
            if (e.district.empty()) e.district = p.district;
            if (places_) e.neighborhood = places_->stop_neighborhood(p.id);
            if (!e.district.empty() && e.district != e.title)
                detail = e.district + (detail.empty() ? "" : " · " + detail);
            if (!h.routable) detail += (detail.empty() ? "" : " · ") + std::string("servis deseni yok");
            e.detail = detail;
            e.routable = h.routable;
            e.fuzzy = h.kind == MatchKind::Fuzzy;
            // Durak skoru (0..1000) yer skoruyla (1000..2030) aynı banda taşınır;
            // yoksa her durak her yer kaydının arkasında kalır.
            e.score = 1000 + h.score;
            e.has_geo = p.has_geo;
            e.lat = p.geo.lat;
            e.lon = p.geo.lon;
            e.group = normalized(p.name) + "|" + e.category + "|" + e.district;
            e.members.push_back(h.place);
            out.entries.push_back(std::move(e));
        }
    }

    if (category != SearchCategory::Stops && places_ && places_->ready()) {
        places::PlaceFilter filter = places::PlaceFilter::All;
        if (category == SearchCategory::Places) filter = places::PlaceFilter::Places;
        if (category == SearchCategory::Addresses) filter = places::PlaceFilter::Addresses;
        for (const places::PlaceHit& h : places_->search(text, filter, 60)) {
            const places::Place& p = places_->at(h.index);
            UnifiedEntry e;
            e.place = h.index;
            switch (p.kind) {
                case places::PlaceKind::Place:
                    e.kind = p.category == "İlçe" ? UnifiedEntry::Kind::District
                                                  : UnifiedEntry::Kind::Place;
                    break;
                case places::PlaceKind::Street: e.kind = UnifiedEntry::Kind::Street; break;
                case places::PlaceKind::Address: e.kind = UnifiedEntry::Kind::Address; break;
                default: e.kind = UnifiedEntry::Kind::Place; break;
            }
            e.title = p.name;
            e.category = place_kind_category(p.kind, p.category);
            e.district = p.district;
            e.neighborhood = p.neighborhood;
            std::string detail;
            if (p.kind == places::PlaceKind::Address) {
                detail = p.street.empty() ? p.category : p.street;
                if (!p.house.empty()) detail += " No: " + p.house;
            } else {
                // Başlığı tekrar etme: "Sancaktepe" kartında ikinci satır
                // "Sancaktepe · Semt" değil yalnız "Semt" olur.
                if (!e.district.empty() && e.district != e.title) detail = e.district;
                if (!e.neighborhood.empty() && e.neighborhood != e.district &&
                    e.neighborhood != e.title)
                    detail += (detail.empty() ? "" : " · ") + e.neighborhood;
                if (!e.category.empty() && e.category != e.title &&
                    e.category != e.district)
                    detail += (detail.empty() ? "" : " · ") + e.category;
            }
            e.detail = detail;
            e.routable = true;
            e.fuzzy = h.fuzzy;
            e.score = h.score;
            e.lat = p.lat;
            e.lon = p.lon;
            e.has_geo = true;
            e.group = normalized(p.name) + "|" + e.category + "|" + e.district;
            out.entries.push_back(std::move(e));
        }
    }

    // Tam adı sorguyla aynı olan durak (ör. "Sancaktepe" M5) aynı adlı çok
    // sayıda POI'nin arkasında kalmasın; yer sonuçları yine görünür kalır.
    for (auto& e : out.entries) {
        if (e.kind != UnifiedEntry::Kind::Stop || normalized(e.title) != q) continue;
        const std::string& c = e.category;
        if (c == "Metro" || c == "Marmaray" || c == "Metrobüs" || c == "Tramvay" ||
            c == "Vapur" || c == "Füniküler" || c == "Teleferik")
            e.score += 50;
    }

    std::sort(out.entries.begin(), out.entries.end(), [](const UnifiedEntry& a, const UnifiedEntry& b) {
        if (a.routable != b.routable) return a.routable;
        if (a.score != b.score) return a.score > b.score;
        if (a.title != b.title) return a.title < b.title;
        return a.detail < b.detail;
    });

    // Durak grupları: aynı ad + tür + ilçe tek satırda; üyeler korunur.
    std::vector<UnifiedEntry> grouped;
    grouped.reserve(out.entries.size());
    std::map<std::string, std::size_t> index_of;
    for (auto& e : out.entries) {
        if (e.kind != UnifiedEntry::Kind::Stop) {
            grouped.push_back(std::move(e));
            continue;
        }
        auto it = index_of.find(e.group);
        if (it == index_of.end()) {
            index_of[e.group] = grouped.size();
            grouped.push_back(std::move(e));
        } else {
            UnifiedEntry& g = grouped[it->second];
            ++g.group_count;
            for (int m : e.members)
                if (std::find(g.members.begin(), g.members.end(), m) == g.members.end())
                    g.members.push_back(m);
        }
    }
    // Tümü: tek tür sonuçları (ör. "Kadıköy" adlı çok sayıda POI) durakları
    // ekrandan tamamen itmesin. Duraklar ve yerler için taban pay ayrılır;
    // kalan yerler ikinci geçişte skor sırasıyla doldurulur.
    if (grouped.size() > limit) {
        const std::size_t place_cap = limit * 3 / 5;
        std::vector<UnifiedEntry> picked;
        std::vector<char> used(grouped.size(), 0);
        std::size_t places = 0;
        picked.reserve(limit);
        for (std::size_t i = 0; i < grouped.size() && picked.size() < limit; ++i) {
            const bool is_stop = grouped[i].kind == UnifiedEntry::Kind::Stop;
            if (!is_stop && places >= place_cap) continue;
            if (!is_stop) ++places;
            used[i] = 1;
            picked.push_back(std::move(grouped[i]));
        }
        for (std::size_t i = 0; i < grouped.size() && picked.size() < limit; ++i)
            if (!used[i]) picked.push_back(std::move(grouped[i]));
        grouped = std::move(picked);
    }
    out.entries = std::move(grouped);

    // Yazım hatası önerisi: yalnız güçlü eşleşme yoksa ve öneri farklıysa.
    if (places_ && places_->ready()) {
        const bool weak = out.entries.empty() || out.entries.front().score < 1700;
        if (weak) {
            const std::string s = places_->suggest(text);
            if (!s.empty() && normalized(s) != q) out.suggestion = s;
        }
    }
    return out;
}

} // namespace rotaist::app
