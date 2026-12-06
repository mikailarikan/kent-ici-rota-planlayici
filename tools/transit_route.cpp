#include "transit/transit.hpp"
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "Kullanım: rotaist-transit DATA/transit KAYNAK_ID HEDEF_ID [transfers]\n";
        return 2;
    }
    try {
        auto g = rotaist::transit::TransitGraph::load(argv[1]);
        int from = g.find_id(argv[2]), to = g.find_id(argv[3]);
        if (from < 0 || to < 0) {
            std::cerr << "Bilinmeyen servis noktası kimliği.\n";
            return 2;
        }
        auto r = argc > 4 && std::string(argv[4]) == "transfers" ? g.least_transfers(from, to)
                                                                : g.least_stops(from, to);
        if (!r.found) {
            std::cerr << "Bu kısıtlı ağda rota bulunamadı.\n";
            return 1;
        }
        std::cout << "Kısıtlı ağ: " << r.ride_segments << " sürüş segmenti, "
                  << r.transfers << " aktarma, " << r.service_point_visits
                  << " servis noktası ziyareti, " << r.unique_named_stations
                  << " farklı ad (yaklaşık); süre ve tarife bilinmiyor.\n";
        for (auto s : r.steps) {
            auto& e = g.edges[s.edge];
            std::cout << (e.kind == "ride" ? e.line : "AKTARMA") << " | "
                      << g.stations[s.from].name << " → " << g.stations[s.to].name << "\n";
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
    return 0;
}
