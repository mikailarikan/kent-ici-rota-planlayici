// ============================================================================
// RotaİST — gui/state.hpp
// TEK uygulama durumu. Demo ve gerçek MVP profilleri aynı RouteResult modelini
// ve aynı seçim kurallarını kullanır. Profil değişince seçim/sonuç temizlenir;
// böylece demo durak indeksleri gerçek servis noktası indekslerine karışmaz.
//
// SEÇİM SENKRONİZASYONU:
//  * Kanonik seçim = origin/dest (aktif sağlayıcının yer indeksi, -1 = yok).
//  * from_text/to_text = arama kutularındaki metin.
//  * Kullanıcı metni değiştirirse seçim geçersizdir.
//  * Seçim yalnızca select_* / swap_selection ile kurulur (metin + indeks atomik).
// ============================================================================
#pragma once
#include "../app/route_api.hpp"
#include "../core/types.hpp"
#include "../ds/dynamic_array.hpp"
#include <string>
#include <utility>
#include <vector>

namespace rotaist::gui {

struct Toast {
    std::string text;
    float ttl = 3.0f;
    bool warn = false;
};

struct GuiState {
    // Aktif profil ve kanonik seçim (aktif sağlayıcının indeks uzayı).
    app::Profile profile = app::Profile::Real;
    int origin = -1, dest = -1;
    std::string from_text, to_text;

    QueryMode mode = QueryMode::FewestStops;
    float alpha = 1.f, beta = 8.f, gamma = 6.f;
    bool timed = false;          // demo seferli mod
    int hour = -1;               // -1 = statik; değilse dakika

    // Sonuçlar: her zaman ortak RouteResult (harita ve panel aynı model).
    std::vector<app::RouteResult> routes;
    int selected_route = 0;
    int selected_leg = -1;       // overlay.legs indeksi; -1 = yok
    bool has_result = false;
    bool result_stale = false;

    // Demo düzenleme / katmanlar
    bool edit_mode = false;
    bool show_labels = true;
    bool show_congestion = true;

    // Bildirimler
    ds::DynamicArray<Toast> toasts;

    // Toplu sorgu (yalnız demo)
    int batch_done = 0, batch_total = 0;

    // Animasyon
    float dash_offset = 0.f;

    // Haritadan gelen, henüz başlangıç/varış olarak atanmamış yer.
    int pending_place = -1;

    // ---- Seçim senkronizasyonu ----
    void edit_origin_text(const std::string& t) { from_text = t; origin = -1; mark_stale(); }
    void edit_dest_text(const std::string& t)   { to_text = t;   dest = -1;   mark_stale(); }

    void select_origin(int place, const std::string& canonical) {
        origin = place; from_text = canonical; pending_place = -1; mark_stale();
    }
    void select_dest(int place, const std::string& canonical) {
        dest = place; to_text = canonical; pending_place = -1; mark_stale();
    }

    void swap_selection() {
        std::swap(origin, dest);
        std::swap(from_text, to_text);
        mark_stale();
    }

    void mark_stale() { if (has_result) result_stale = true; }
    void clear_result() {
        has_result = false;
        result_stale = false;
        selected_route = 0;
        selected_leg = -1;
        routes.clear();
    }

    // Profil değişimi: indeks uzayları karışmasın diye her şeyi temizle.
    void switch_profile(app::Profile p) {
        if (profile == p) return;
        profile = p;
        origin = dest = -1;
        from_text.clear();
        to_text.clear();
        pending_place = -1;
        clear_result();
        mode = p == app::Profile::Real ? QueryMode::FewestStops : QueryMode::Fast;
        edit_mode = false;
        hour = -1;
        timed = false;
    }

    bool can_compute() const { return compute_blocker().empty(); }
    std::string compute_blocker() const {
        if (origin < 0 && dest < 0) return "Başlangıç ve varış noktası seçilmedi.";
        if (origin < 0) return "Başlangıç seçilmedi — listeden veya haritadan seçin.";
        if (dest < 0) return "Varış seçilmedi — listeden veya haritadan seçin.";
        if (origin == dest) return "Başlangıç ve varış aynı nokta — farklı bir yer seçin.";
        return "";
    }

    void toast(const std::string& t, bool warn = false) {
        toasts.push_back(Toast{t, 3.5f, warn});
        while (toasts.size() > 4) {
            for (std::size_t i = 1; i < toasts.size(); ++i) toasts[i - 1] = toasts[i];
            toasts.pop_back();
        }
    }

    const app::RouteResult* current() const {
        if (!has_result || routes.empty()) return nullptr;
        int i = selected_route;
        if (i < 0 || i >= static_cast<int>(routes.size())) i = 0;
        return &routes[i];
    }
};

} // namespace rotaist::gui
