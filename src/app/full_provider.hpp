// ============================================================================
// RotaİST — app/full_provider.hpp
// İstanbul geneli çok modlu ağı ortak RouteProvider/RouteResult modeline bağlar.
// Ağ modeli ve yönlendirme transit::Network içindedir; bu sınıf yalnızca GUI
// sözleşmesine dönüştürür.
// ============================================================================
#pragma once
#include "route_api.hpp"
#include "../transit/network.hpp"
#include "../places/place_index.hpp"

namespace rotaist::app {

class FullRouteProvider : public RouteProvider {
public:
    explicit FullRouteProvider(const transit::Network& net, std::string load_error = {},
                               const places::PlaceIndex* places = nullptr);

    // Yer indeksi sonradan yüklenirse bağlanır (durak ilçesi ve su geçişi
    // koruması için). Sahiplik sağlayıcıda değildir.
    void set_places(const places::PlaceIndex* places) { places_ = places; }

    Profile profile() const override { return Profile::Full; }
    std::string title() const override { return "Tüm İstanbul çok modlu ağ"; }
    std::string scope_note() const override { return scope_; }
    std::string data_note() const override { return data_note_; }
    std::string quality_note() const override { return quality_note_; }
    std::string schedule_note() const override { return schedule_note_; }
    bool ready() const override { return ready_; }
    std::string error() const override { return error_; }

    int place_count() const override { return static_cast<int>(net_.stops.size()); }
    PlaceInfo place(int index) const override;
    std::vector<SearchHit> search(const std::string& query, std::size_t limit = 10) const override;
    std::vector<RouteResult> routes(int from, int to, const RouteOptions& options) const override;
    std::vector<RouteResult> routes_endpoints(const RouteEndpoint& from,
                                               const RouteEndpoint& to,
                                               const RouteOptions& options) const override;

    bool supports_mode(QueryMode mode) const override {
        return mode == QueryMode::Fast || mode == QueryMode::FewestTransfers ||
               mode == QueryMode::FewestWalking || mode == QueryMode::FewestRides;
    }
    bool supports_editing() const override { return false; }
    bool routable_place(int index) const override { return net_.stop_routable(index); }

    const transit::Network& network() const { return net_; }

private:
    RouteResult convert(const transit::RoutePlan& plan, const RouteOptions& options) const;

    const transit::Network& net_;
    const places::PlaceIndex* places_ = nullptr;
    bool ready_ = false;
    std::string error_;
    std::string scope_;
    std::string data_note_;
    std::string quality_note_;
    std::string schedule_note_;
};

} // namespace rotaist::app
