// ============================================================================
// RotaİST — gui/self_test.hpp
// Pencere açmadan gerçek SFML olaylarını (fare basış/bırakış/sürükleme/tekerlek)
// OsmMap olay yoluna vererek harita seçimi, bacak seçimi, pan/zoom ve profil
// izolasyonunu sınayan otomasyon. Görsel çizim yapmaz; çizim ölçümü ayrıca
// --screenshot çalıştırmasında raporlanır.
// ============================================================================
#pragma once
#include "../app/full_provider.hpp"
#include "../transit/network.hpp"
#include <string>

namespace rotaist::gui {

// 0 = tüm kontroller geçti, 1 = en az bir kontrol başarısız.
int run_self_test(const transit::Network& net, const app::FullRouteProvider& provider,
                  const std::string& font_path);

} // namespace rotaist::gui
