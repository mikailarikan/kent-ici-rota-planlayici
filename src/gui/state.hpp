// ============================================================================
// RotaİST — gui/state.hpp
// GUI durum modeli: seçim, mod, sonuçlar, düzenleme, bildirimler.
// Çekirdek (Network/Planner/Editor) ile arayüz arasındaki tek bağ.
//
// SEÇİM SENKRONİZASYONU (tasarım kuralı):
//  * Kanonik seçim = origin/dest (durak indeksi, -1 = yok).
//  * from_text/to_text = arama kutularındaki metin.
//  * Kullanıcı metni DEĞİŞTİRİRSE seçim geçersizdir (edit_*_text seçimi siler).
//  * Seçim YALNIZCA select_* / swap_selection ile kurulur (metin + indeks atomik).
//  * Rota hesabı yalnız can_compute() doğruyken yapılır; seçim değişince
//    eski sonuç result_stale ile işaretlenir (silinmez, uyarılır).
// ============================================================================
#pragma once
#include "../model/network.hpp"
#include "../algo/route.hpp"
#include <string>

namespace rotaist::gui {

struct Toast {
    std::string text;
    float ttl = 3.0f;
    bool warn = false;
};

struct GuiState {
    // Seçim (kanonik indeksler + arama metinleri)
    int origin = -1, dest = -1;
    std::string from_text, to_text;
    QueryMode mode = QueryMode::Fast;
    float alpha = 1.f, beta = 8.f, gamma = 6.f;
    bool timed = false;          // seferli mod (beklemeler)
    int hour = -1;               // -1 = statik profil kapalı; else dakika

    // Sonuçlar
    ds::DynamicArray<Route> routes;
    int selected_route = 0;
    bool has_result = false;
    bool result_stale = false;   // seçim/mod değişti, sonuç güncel değil

    // Düzenleme
    bool edit_mode = false;
    bool show_labels = true;
    bool show_congestion = true;

    // Bildirimler
    ds::DynamicArray<Toast> toasts;

    // Toplu sorgu
    int batch_done = 0, batch_total = 0;

    // Animasyon
    float dash_offset = 0.f;

    // ---- Seçim senkronizasyonu ----

    // Kullanıcı yazarken: metin güncellenir, eski seçim GEÇERSİZ olur.
    void edit_origin_text(const std::string& t) { from_text = t; origin = -1; mark_stale(); }
    void edit_dest_text(const std::string& t)   { to_text = t;   dest = -1;   mark_stale(); }

    // Öneriden/haritadan seçim: metin + kanonik indeks atomik güncellenir.
    void select_origin(int stop, const std::string& canonical) {
        origin = stop; from_text = canonical; mark_stale();
    }
    void select_dest(int stop, const std::string& canonical) {
        dest = stop; to_text = canonical; mark_stale();
    }

    // Başlangıç/varış yer değiştirme (metin + indeks birlikte).
    void swap_selection() {
        std::swap(origin, dest);
        std::swap(from_text, to_text);
        mark_stale();
    }

    void mark_stale() { if (has_result) result_stale = true; }
    void clear_result() { has_result = false; result_stale = false; routes.clear(); }

    // Rota hesaplanabilir mi? Değilse engeli Türkçe açıklar.
    bool can_compute() const { return compute_blocker().empty(); }
    std::string compute_blocker() const {
        if (origin < 0 && dest < 0) return "Başlangıç ve varış durağı seçilmedi.";
        if (origin < 0) return "Başlangıç durağı seçilmedi — listeden veya haritadan seçin.";
        if (dest < 0) return "Varış durağı seçilmedi — listeden veya haritadan seçin.";
        if (origin == dest) return "Başlangıç ve varış aynı durak — farklı bir durak seçin.";
        return "";
    }

    void toast(const std::string& t, bool warn = false) {
        toasts.push_back(Toast{t, 3.5f, warn});
        while (toasts.size() > 4) {
            // en eskiyi at (basit kaydırma)
            for (std::size_t i = 1; i < toasts.size(); ++i) toasts[i - 1] = toasts[i];
            toasts.pop_back();
        }
    }
    const Route* current() const {
        if (!has_result || routes.empty()) return nullptr;
        int i = selected_route;
        if (i < 0 || i >= (int)routes.size()) i = 0;
        return &routes[i];
    }
};

} // namespace rotaist::gui
