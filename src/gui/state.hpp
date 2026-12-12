// ============================================================================
// RotaİST — gui/state.hpp
// TEK uygulama durumu. Üç profil (Tüm İstanbul, Gerçek MVP, Demo) aynı
// RouteResult modelini ve aynı seçim kurallarını kullanır. Profil değişince
// seçim/sonuç temizlenir; böylece bir profilin yer indeksleri diğerine karışmaz.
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
#include <cstdio>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

namespace rotaist::gui {

// Bilgisayarın yerel tarihi (YYYY-MM-DD). Sabit tarih kullanılmaz.
inline std::string local_today_iso() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char buf[16];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    return std::string(buf);
}

struct Toast {
    std::string text;
    float ttl = 3.0f;
    bool warn = false;
};

struct GuiState {
    GuiState() {
        std::snprintf(service_date, sizeof(service_date), "%s", local_today_iso().c_str());
    }

    // Aktif profil ve kanonik seçim (aktif sağlayıcının indeks uzayı).
    app::Profile profile = app::Profile::Real;
    int origin = -1, dest = -1;
    // Konum ucu: OSM adresi/kurumu veya haritada seçilen koordinat. Durak
    // seçiminde bu alanlar temizlenir; iki model karışmaz.
    bool origin_has_point = false, dest_has_point = false;
    double origin_lat = 0, origin_lon = 0, dest_lat = 0, dest_lon = 0;
    std::string origin_label, dest_label, origin_district, dest_district;
    std::string from_text, to_text;

    QueryMode mode = QueryMode::FewestStops;
    float alpha = 1.f, beta = 8.f, gamma = 6.f;
    bool timed = false;          // demo seferli mod
    int hour = -1;               // -1 = statik; değilse dakika

    // Tüm İstanbul profili: hizmet günü ve kalkış saati. Varsayılan kapalıdır;
    // açıkken takvimi bilinmeyen desenler o gün çalışıyor sayılmaz.
    bool use_datetime = false;
    char service_date[16] = "";   // yerel tarihle doldurulur (constructor)
    int depart_min = 480;
    // Haritadan seçilen bacağın panelde görünür alana kaydırılması için.
    bool leg_focus_scroll = false;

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
    void edit_origin_text(const std::string& t) {
        from_text = t; origin = -1; origin_has_point = false;
        origin_label.clear(); origin_district.clear(); mark_stale();
    }
    void edit_dest_text(const std::string& t) {
        to_text = t; dest = -1; dest_has_point = false;
        dest_label.clear(); dest_district.clear(); mark_stale();
    }

    void select_origin(int place, const std::string& canonical) {
        origin = place; origin_has_point = false; origin_label = canonical;
        from_text = canonical; pending_place = -1; mark_stale();
    }
    void select_dest(int place, const std::string& canonical) {
        dest = place; dest_has_point = false; dest_label = canonical;
        to_text = canonical; pending_place = -1; mark_stale();
    }
    void select_origin_point(double lat, double lon, const std::string& label,
                             const std::string& district = {}) {
        origin = -1; origin_has_point = true; origin_lat = lat; origin_lon = lon;
        origin_label = label; origin_district = district;
        from_text = label; pending_place = -1; mark_stale();
    }
    void select_dest_point(double lat, double lon, const std::string& label,
                           const std::string& district = {}) {
        dest = -1; dest_has_point = true; dest_lat = lat; dest_lon = lon;
        dest_label = label; dest_district = district;
        to_text = label; pending_place = -1; mark_stale();
    }

    bool origin_ready() const { return origin >= 0 || origin_has_point; }
    bool dest_ready() const { return dest >= 0 || dest_has_point; }

    void swap_selection() {
        std::swap(origin, dest);
        std::swap(from_text, to_text);
        std::swap(origin_has_point, dest_has_point);
        std::swap(origin_lat, dest_lat);
        std::swap(origin_lon, dest_lon);
        std::swap(origin_label, dest_label);
        std::swap(origin_district, dest_district);
        mark_stale();
    }

    void mark_stale() { if (has_result) result_stale = true; }
    void select_leg(int leg) { selected_leg = leg; leg_focus_scroll = leg >= 0; }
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
        origin_has_point = dest_has_point = false;
        origin_label.clear(); dest_label.clear();
        origin_district.clear(); dest_district.clear();
        from_text.clear();
        to_text.clear();
        pending_place = -1;
        clear_result();
        mode = p == app::Profile::Real ? QueryMode::FewestStops : QueryMode::Fast;
        edit_mode = false;
        hour = -1;
        timed = false;
        use_datetime = false;
        depart_min = 480;
        leg_focus_scroll = false;
    }

    bool can_compute() const { return compute_blocker().empty(); }
    std::string compute_blocker() const {
        if (!origin_ready() && !dest_ready()) return "Başlangıç ve varış noktası seçilmedi.";
        if (!origin_ready()) return "Başlangıç seçilmedi — listeden veya haritadan seçin.";
        if (!dest_ready()) return "Varış seçilmedi — listeden veya haritadan seçin.";
        if (origin >= 0 && dest >= 0 && origin == dest)
            return "Başlangıç ve varış aynı nokta — farklı bir yer seçin.";
        if (origin_has_point && dest_has_point &&
            std::abs(origin_lat - dest_lat) < 0.0001 &&
            std::abs(origin_lon - dest_lon) < 0.0001)
            return "Başlangıç ve varış aynı konum — farklı bir yer seçin.";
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
