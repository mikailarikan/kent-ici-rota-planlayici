// ============================================================================
// RotaİST — app/demo_provider.hpp
// Mevcut 46 duraklı akademik ağı ortak RouteProvider arayüzüne bağlar.
// Network + StopSearchService + RoutePlanner korunur; GUI artık doğrudan
// bunlara bağlı değildir.
// ============================================================================
#pragma once
#include "route_api.hpp"
#include "../model/network.hpp"
#include "../service/planner.hpp"
#include "../service/search.hpp"

namespace rotaist::app {

class DemoRouteProvider : public RouteProvider {
public:
    explicit DemoRouteProvider(Network& net);

    Profile profile() const override { return Profile::Demo; }
    std::string title() const override { return "Akademik demo ağı"; }
    std::string scope_note() const override {
        return "46 durak / 9 hat · süreler temsilî, resmî tarife değildir";
    }
    std::string data_note() const override {
        return "data/stops.csv + data/lines.json · akademik demo veri seti";
    }
    bool ready() const override { return ready_; }
    std::string error() const override { return error_; }

    int place_count() const override { return static_cast<int>(net_.stops.size()); }
    PlaceInfo place(int index) const override;
    std::vector<SearchHit> search(const std::string& query, std::size_t limit = 10) const override;
    std::vector<RouteResult> routes(int from, int to, const RouteOptions& options) const override;

    bool supports_mode(QueryMode) const override { return true; }
    bool supports_editing() const override { return true; }

    // Demo düzenleme özellikleri (undo/redo, yoğunluk) ana GUI'de NetworkEditor
    // üzerinden yürür; sağlayıcı yalnız arama/rota sonucu üretir.
    Network& network() { return net_; }
    const Network& network() const { return net_; }

private:
    RouteResult convert(const Route& r) const;

    Network& net_;
    StopSearchService search_;
    RoutePlanner planner_;
    bool ready_ = false;
    std::string error_;
};

} // namespace rotaist::app
