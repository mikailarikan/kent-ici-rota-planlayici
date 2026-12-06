// ============================================================================
// RotaİST — algo/route.hpp
// Rota sonuç modeli: durum, bacaklar (sürüş/aktarma), özet metrikler.
// GUI ve CLI aynı Route nesnesini tüketir → tek çekirdek, iki arayüz.
// ============================================================================
#pragma once
#include "../ds/dynamic_array.hpp"
#include "../core/types.hpp"
#include <string>

namespace rotaist {

enum class RouteStatus {
    Ok,
    NoPath,          // kapalı kenarlar / kopuk ağ nedeniyle yol yok
    UnknownStop,     // başlangıç veya varış bulunamadı
    ServiceEnded,    // sefer dizisi boş (tanımsız servis)
};

inline const char* status_name(RouteStatus s) {
    switch (s) {
        case RouteStatus::Ok: return "OK";
        case RouteStatus::NoPath: return "NO_PATH";
        case RouteStatus::UnknownStop: return "UNKNOWN_STOP";
        case RouteStatus::ServiceEnded: return "SERVICE_ENDED";
    }
    return "?";
}

// Bir bacak: ya hat üzerinde sürüş ya da aktarma yürümesi.
struct Leg {
    bool is_transfer = false;
    int line = -1;              // sürüş: hat indeksi; aktarma: -1
    int from_stop = -1;         // durak indeksleri
    int to_stop = -1;
    double ride_min = 0;        // efektif sürüş süresi
    double wait_min = 0;        // biniş beklemesi (seferli mod)
    double walk_min = 0;        // aktarma yürümesi
    int hops = 0;               // kaç segment
};

struct Route {
    RouteStatus status = RouteStatus::Ok;
    QueryMode mode = QueryMode::Fast;
    bool timed = false;         // sefer saatli mod mu?
    int depart = -1;            // hareket saati (dk)
    double total_min = 0;       // sürüş + bekleme + yürüme
    double ride_min = 0, wait_min = 0, walk_min = 0;
    int transfers = 0;
    int stop_count = 0;         // ziyaret edilen farklı durak sayısı
    int hops = 0;               // toplam segment
    double congestion_score = 0;   // süre ağırlıklı ortalama yoğunluk (0..3)
    ds::DynamicArray<Leg> legs;
    ds::DynamicArray<int> state_path;   // durum grafı yolu (GUI çizimi)
    ds::DynamicArray<int> ride_edges;   // kullanılan sürüş kenarları (ceza/çizim)
    std::string message;                // hata/uyarı açıklaması
};

} // namespace rotaist
