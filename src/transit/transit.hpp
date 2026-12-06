// ============================================================================
// RotaİST — transit/transit.hpp
// Gerçek İstanbul MVP grafı: yalnız doğrulanmış servis noktaları, açık sürüş
// kenarları ve kaynaklı aktarma kenarları. Demo Network'ten bağımsızdır.
//
// SAYAÇ SÖZLÜĞÜ (karıştırmayın):
//   ride_segments          : kullanılan sürüş kenarı sayısı (14 = 14 durak DEĞİL)
//   service_point_visits   : başlangıç + her kenarın varışı (aktarma dahil)
//   transfers              : kullanılan aktarma kenarı sayısı
//   unique_named_stations  : yalnız AD eşitliğine göre farklı istasyon sayısı;
//                            kanonik fiziksel istasyon eşlemesi değildir.
// ============================================================================
#pragma once
#include "../geo/mercator.hpp"
#include "../core/text.hpp"
#include <string>
#include <vector>

namespace rotaist::transit {

struct Station {
    std::string id;          // kalıcı servis noktası kimliği, örn. "M1B:910860019"
    std::string name;
    std::string line;        // "M1B", "B1", "M4", "M7"
    std::string mode;        // hat kodundan türetilir: metro / marmaray ...
    std::string district;    // doğrulanmışsa ilçe; şu an boş olabilir
    std::string source;      // OSM / resmî kaynak URL'si
    std::vector<std::string> aliases;
    long long osm_id = 0;
    geo::GeoPoint point{};
};

struct Edge {
    std::string id;
    std::string line;        // sürüşte hat kodu; aktarmada boş
    std::string kind;        // "ride" | "transfer"
    std::string evidence;    // açık kaynak URL'si
    int from = -1, to = -1;
    bool bidirectional = false;
    std::vector<geo::GeoPoint> shape;  // yalnız doğrulanmış sürüş geometrisi
};

struct Step { int edge = -1, from = -1, to = -1; };

struct SearchHit {
    int station = -1;
    int score = 0;
    MatchKind kind = MatchKind::Substring;
};

struct Route {
    bool found = false;
    int ride_segments = 0;          // sürüş kenarı sayısı
    int transfers = 0;              // aktarma kenarı sayısı
    int service_point_visits = 0;   // başlangıç + adım varışları
    int unique_named_stations = 0;  // ad eşitliğine göre yaklaşık
    std::vector<Step> steps;
};

class TransitGraph {
public:
    static TransitGraph load(const std::string& directory);

    std::vector<Station> stations;
    std::vector<Edge> edges;

    // Ortak arama arayüzü: Türkçe katlama, ad/alias/hat/tür/ilçe, sınırlı fuzzy.
    std::vector<SearchHit> search(const std::string& text, std::size_t limit = 10) const;
    std::vector<int> search_ids(const std::string& text, std::size_t limit = 10) const;

    int find_id(const std::string& id) const;

    // En az sürüş segmenti: gerçek 0-1 BFS (sürüş=1, aktarma=0), elle yazılmış Deque.
    Route least_stops(int from, int to, int excluded_edge = -1) const;

    // En az aktarma: leksikografik (aktarma, sürüş segmenti) Dijkstra, elle yazılmış MinHeap.
    Route least_transfers(int from, int to, int excluded_edge = -1) const;

    // Seçilmiş rotanın kenarlarını tek tek dışlayarak ADAY arar.
    // Genel K-shortest paths değildir; aynı rota tekrar sunulmaz.
    std::vector<Route> alternative_candidates(int from, int to, QueryMode mode,
                                              const Route& selected,
                                              int max_candidates = 3) const;

    static std::string mode_of_line(const std::string& line);

private:
    std::vector<std::vector<int>> adjacency_;
    std::vector<std::string> name_norm_;
    std::vector<std::string> name_joined_;
    std::vector<std::vector<std::string>> name_tokens_;

    void build_search_index();
    Route route_least_stops(int start, int goal, int excluded) const;
    Route route_least_transfers(int start, int goal, int excluded) const;
    Route reconstruct(int start, int goal,
                      const std::vector<int>& parent,
                      const std::vector<int>& parent_edge) const;
};

} // namespace rotaist::transit
