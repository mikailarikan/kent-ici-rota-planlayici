// ============================================================================
// RotaİST — gui/real_gui.hpp
// Gerçek MVP profilinin panel bileşeni. Pencere, ImGui bağlamı, init veya olay
// döngüsü YOKTUR; yalnız ana GUI'nin çizdiği sağ panelin gerçek profile özgü
// bölümünü üretir.
// ============================================================================
#pragma once
#include "state.hpp"
#include "../app/transit_provider.hpp"

namespace rotaist::gui {

struct RealPanelAction {
    bool compute = false;
};

RealPanelAction draw_real_profile_panel(GuiState& st, const app::TransitRouteProvider& provider);

} // namespace rotaist::gui
