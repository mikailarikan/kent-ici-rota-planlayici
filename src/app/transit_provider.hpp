// ============================================================================
// RotaİST — app/transit_provider.hpp
// Gerçek M1B / Marmaray / M4 MVP grafını ortak RouteProvider arayüzüne bağlar.
// Süre, ücret, erişilebilirlik, canlı sefer ve aktarma geometrisi yoktur;
// bunlar null/boş kalır ve arayüzde açıkça belirtilir.
// ============================================================================
#pragma once
#include "route_api.hpp"
#include "../transit/transit.hpp"

namespace rotaist::app {

class TransitRouteProvider : public RouteProvider {
public:
    explicit TransitRouteProvider(const transit::TransitGraph& graph, std::string load_error = {});

    Profile profile() const override { return Profile::Real; }
    std::string title() const override { return "Gerçek İstanbul ağı (MVP)"; }
    std::string scope_note() const override {
        return "M1B / Marmaray / M4 koridoru · 18 servis noktası · 14 sürüş kenarı · 2 aktarma";
    }
    std::string data_note() const override {
        return "© OpenStreetMap contributors (ODbL) · doğrulanmış sınırlı koridor · "
               "süre, ücret, canlı sefer, erişilebilirlik ve aktarma yürüme geometrisi yok";
    }
    bool ready() const override { return ready_; }
    std::string error() const override { return error_; }

    int place_count() const override { return static_cast<int>(graph_.stations.size()); }
    PlaceInfo place(int index) const override;
    std::vector<SearchHit> search(const std::string& query, std::size_t limit = 10) const override;
    std::vector<RouteResult> routes(int from, int to, const RouteOptions& options) const override;

    bool supports_mode(QueryMode mode) const override {
        return mode == QueryMode::FewestStops || mode == QueryMode::FewestTransfers;
    }
    bool supports_editing() const override { return false; }

    const transit::TransitGraph& graph() const { return graph_; }

private:
    RouteResult convert(const transit::Route& r, QueryMode mode) const;

    const transit::TransitGraph& graph_;
    bool ready_ = false;
    std::string error_;
};

} // namespace rotaist::app
