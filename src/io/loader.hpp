// ============================================================================
// RotaİST — io/loader.hpp
// JSON/CSV yükleme, şema doğrulama (Türkçe, alan bağlamlı hatalar), dışa aktarım.
// nlohmann/json yalnızca AYRIŞTIRMA için kullanılır; tüm veri yapıları elle.
// ============================================================================
#pragma once
#include "../model/network.hpp"
#include "../algo/route.hpp"
#include <string>

namespace rotaist::io {

// data/ klasöründen stops.csv + lines.json + config.json yükler ve doğrular.
// Hata durumunda Türkçe mesajlı std::runtime_error fırlatır.
Network load_network(const std::string& data_dir);

// requests.json → sorgu listesi
ds::DynamicArray<RouteRequest> load_requests(const std::string& path);

// Rota(lar)ı JSON / CSV olarak yaz.
void write_route_json(const std::string& path, const Network& net, const RouteRequest& req,
                      const Route& route);
void write_routes_json(const std::string& path, const Network& net,
                       const ds::DynamicArray<RouteRequest>& reqs,
                       const ds::DynamicArray<Route>& routes);
void write_route_csv(const std::string& path, const Network& net, const Route& route);

} // namespace rotaist::io
