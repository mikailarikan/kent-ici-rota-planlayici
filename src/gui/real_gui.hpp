// ============================================================================
// RotaİST — gui/real_gui.hpp
// Sağ panelin profil bölümü. Pencere, ImGui bağlamı, init veya olay döngüsü
// YOKTUR; yalnız ana GUI'nin çizdiği panelin ortak RouteProvider sözleşmesine
// bağlı bölümünü üretir.
//
// Üç profil (Tüm İstanbul / Gerçek MVP / Demo) aynı işlevi kullanır; sağlayıcıya
// özgü başlık, kapsam, veri notu, desteklenen rota modları ve hazır/hata durumu
// sağlayıcının kendisinden okunur. Somut sağlayıcı tipine bağımlılık yoktur.
// ============================================================================
#pragma once
#include "state.hpp"

namespace rotaist::gui {

struct ProfilePanelAction {
    bool compute = false;      // "Rota Bul" basıldı
    bool mode_changed = false; // kullanıcı rota modunu değiştirdi
};

ProfilePanelAction draw_profile_panel(GuiState& st, const app::RouteProvider& provider);

} // namespace rotaist::gui
