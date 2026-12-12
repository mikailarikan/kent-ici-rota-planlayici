// ============================================================================
// RotaİST — gui/startup.hpp
// Başlangıç profili seçimi tek yerde. Ana kullanım profili Tüm İstanbul'dur;
// tam ağ yoksa Gerçek MVP, o da yoksa Demo açılır. Hiçbiri yoksa main çıkar.
// ============================================================================
#pragma once
#include "../app/route_api.hpp"

namespace rotaist::gui {

inline app::Profile choose_initial_profile(bool full_ready, bool real_ready,
                                           bool demo_ready) {
    if (full_ready) return app::Profile::Full;
    if (real_ready) return app::Profile::Real;
    (void)demo_ready;   // Demo son çare; çağıran hiç veri yoksa zaten çıkar.
    return app::Profile::Demo;
}

} // namespace rotaist::gui
