#include "real_gui.hpp"
#include "imgui.h"

namespace rotaist::gui {

RealPanelAction draw_real_profile_panel(GuiState& st, const app::TransitRouteProvider& provider) {
    RealPanelAction action;
    ImGui::TextUnformatted("ROTAİST · GERÇEK AĞ MVP");
    ImGui::TextDisabled("M1B · Marmaray · M4 · 18 nokta · 14 sürüş · 2 aktarma");
    ImGui::TextDisabled("© OpenStreetMap (ODbL) · süre/ücret/canlı sefer yok");
    if (!provider.ready()) {
        ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "%s", provider.error().c_str());
    } else {
        ImGui::TextDisabled("Hazır · %d servis noktası", provider.place_count());
    }
    ImGui::Separator();

    // Yalnız iki mod gerçek MVP'de anlamlıdır; diğerleri demo ağına aittir.
    if (ImGui::RadioButton("En az durak", st.mode == QueryMode::FewestStops))
        st.mode = QueryMode::FewestStops;
    ImGui::SameLine();
    if (ImGui::RadioButton("En az aktarma", st.mode == QueryMode::FewestTransfers))
        st.mode = QueryMode::FewestTransfers;
    if (st.mode != QueryMode::FewestStops && st.mode != QueryMode::FewestTransfers) {
        ImGui::TextColored(ImVec4(0.96f, 0.62f, 0.04f, 1.f),
                           "Bu mod gerçek MVP'de yok; iki moddan biri seçilmeli.");
    }

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.07f, 0.09f, 0.11f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.f, 0.72f, 0.15f, 1.f));
    if (ImGui::Button("Rota Bul", ImVec2(-1, 40))) action.compute = true;
    ImGui::PopStyleColor(3);

    if (const app::RouteResult* r = st.current()) {
        ImGui::Spacing();
        if (r->found) {
            ImGui::TextColored(ImVec4(0.13f, 0.78f, 0.37f, 1.f), "Rota bulundu");
            ImGui::TextWrapped("%s", app::route_count_summary(*r).c_str());
            if (st.result_stale)
                ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f),
                                   "Seçim değişti — sonuç güncel değil, yeniden hesaplayın.");
        } else {
            ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "%s", r->error.c_str());
        }
    } else {
        ImGui::TextDisabled("Durak seçip 'Rota Bul'a basın.");
    }
    ImGui::TextWrapped("Süre, bekleme, ücret, erişilebilirlik ve canlı işletme bilgisi yoktur. "
                       "Aktarma yürüme geometrisi gösterilmez.");
    return action;
}

} // namespace rotaist::gui
