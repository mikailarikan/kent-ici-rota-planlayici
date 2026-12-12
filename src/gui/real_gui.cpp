#include "real_gui.hpp"
#include "imgui.h"

namespace rotaist::gui {
namespace {

struct ModeChip {
    const char* label;
    QueryMode mode;
};

// Profil başına sunulan mod listesi. Yalnız sağlayıcının gerçekten
// desteklediği modlar gösterilir; desteklenmeyen mod düğmesi üretilmez.
int profile_chips(app::Profile profile, ModeChip (&out)[5]) {
    switch (profile) {
        case app::Profile::Demo:
            out[0] = {"Hızlı", QueryMode::Fast};
            out[1] = {"Az Akt.", QueryMode::FewestTransfers};
            out[2] = {"Dengeli", QueryMode::Balanced};
            out[3] = {"Konfor", QueryMode::Comfort};
            out[4] = {"Az Durak", QueryMode::FewestStops};
            return 5;
        case app::Profile::Real:
            out[0] = {"Az Durak", QueryMode::FewestStops};
            out[1] = {"Az Aktarma", QueryMode::FewestTransfers};
            return 2;
        case app::Profile::Full:
            // Normal kullanıcı arayüzünde yalnız iki mod sunulur. Az Yürüme ve
            // Az Sürüş enum/algoritma/test olarak korunur, GUI'de görünmez.
            out[0] = {"Hızlı", QueryMode::Fast};
            out[1] = {"Az Aktarma", QueryMode::FewestTransfers};
            return 2;
    }
    return 0;
}

} // namespace

ProfilePanelAction draw_profile_panel(GuiState& st, const app::RouteProvider& provider) {
    ProfilePanelAction action;

    // Kullanıcıya açık bölüm yalnız rota modları ve "Rota Bul"dur. Veri
    // kalitesi/kaynak notları sağ panelin "Gelişmiş görünüm ve veri"
    // bölümünde kalır; burada tekrar edilmez.
    if (!provider.ready()) {
        ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "%s", provider.error().c_str());
        return action;
    }

    ModeChip all[5];
    const int total = profile_chips(provider.profile(), all);
    ModeChip shown[5];
    int visible = 0;
    for (int i = 0; i < total; ++i) {
        if (provider.supports_mode(all[i].mode)) shown[visible++] = all[i];
    }
    if (visible > 0) {
        const float chip_w =
            (ImGui::GetContentRegionAvail().x - 4.f * (visible - 1)) / static_cast<float>(visible);
        for (int i = 0; i < visible; ++i) {
            const bool active = st.mode == shown[i].mode;
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.07f, 0.09f, 0.11f, 1.f));
            }
            if (ImGui::Button(shown[i].label, ImVec2(chip_w, 28)) && !active) {
                st.mode = shown[i].mode;
                action.mode_changed = true;
            }
            if (active) ImGui::PopStyleColor(2);
            if (i + 1 < visible) ImGui::SameLine(0, 4);
        }
    }
    if (!provider.supports_mode(st.mode)) {
        ImGui::TextColored(ImVec4(0.96f, 0.62f, 0.04f, 1.f),
                           "Seçili rota modu bu profilde yok; yukarıdaki modlardan birini seçin.");
    }

    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.961f, 0.620f, 0.043f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.07f, 0.09f, 0.11f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.f, 0.72f, 0.15f, 1.f));
    if (ImGui::Button("Rota Bul", ImVec2(-1, 40))) action.compute = true;
    ImGui::PopStyleColor(3);
    if (!st.can_compute()) ImGui::TextDisabled("%s", st.compute_blocker().c_str());

    if (const app::RouteResult* r = st.current()) {
        ImGui::Spacing();
        if (r->found) {
            ImGui::TextColored(ImVec4(0.13f, 0.78f, 0.37f, 1.f), "Rota bulundu");
            ImGui::TextWrapped("%s", app::route_count_summary(*r).c_str());
            if (r->time_estimated)
                ImGui::TextColored(ImVec4(0.96f, 0.62f, 0.04f, 1.f),
                                   "Süre kısmen tahmini — bacak notlarına bakın.");
            if (st.result_stale)
                ImGui::TextColored(ImVec4(0.961f, 0.620f, 0.043f, 1.f),
                                   "Seçim değişti — sonuç güncel değil, yeniden hesaplayın.");
        } else {
            ImGui::TextColored(ImVec4(0.94f, 0.27f, 0.27f, 1.f), "%s", r->error.c_str());
        }
    } else {
        ImGui::TextDisabled("Durak seçip 'Rota Bul'a basın.");
    }

    return action;
}

} // namespace rotaist::gui
