// ============================================================================
// RotaİST — model/model.hpp
// Çekirdek veri modeli: Stop, Line, RideEdge, State (durum), SEdge, Config.
//
// GRAF TEMSİLİ (tasarım planı §3):
//  * Yalın graf: durak = düğüm, segment = kenar (en az durak BFS'i için).
//  * Durum grafı: düğüm = (durak, hat). Sürüş kenarları hat içinde kalır;
//    aktarma kenarları aynı duraktaki hat durumları arasındadır. Böylece
//    Dijkstra aktarma maliyetini DOĞRU görür.
//  * Kenar kapatma fiziksel silme değil BAYRAKTIR → O(1), undo/redo ucuz.
// ============================================================================
#pragma once
#include <string>
#include "../ds/dynamic_array.hpp"

namespace rotaist {

// --------------------------------------------------------------------- Varlıklar
struct Stop {
    int id = 0;                 // dosyadaki kalıcı kimlik (1..N)
    std::string name;           // görüntülenen ad (Türkçe karakterler korunur)
    std::string district;
    double x = 0, y = 0;        // şematik harita koordinatı (GUI)
    ds::DynamicArray<std::string> aliases;  // alternatif adlar (arama için; stops.csv 6. sütun)
};

struct Line {
    std::string id;             // "M2", "34", "V1"...
    std::string name;
    std::string mode;           // metro | tramvay | funikuler | marmaray | vapur | metrobüs
    std::string color;          // "#RRGGBB"
    int headway = 10;           // sefer sıklığı (dk)
    int service_start = 360;    // dk (06:00)
    int service_end = 1440;     // dk (24:00)
    double congestion_sensitivity = 0.0;   // efektif süre çarpanı: 1 + sens * c
    ds::DynamicArray<int> stop_ids;        // güzergâh sırası (durak id'leri)
    ds::DynamicArray<double> seg_times;    // segment süreleri (dk), len = stops-1
};

// Sürüş kenarı: çift yön TEK kaydı paylaşır (kapatma ikisini birden etkiler).
struct RideEdge {
    int line = -1;              // hat indeksi
    int pos = -1;               // segment pozisyonu: pos -> pos+1
    int from_stop = -1;         // durak indeksleri (pozitif yön)
    int to_stop = -1;
    double base_time = 0;       // taban süre (dk)
    bool closed = false;        // kapatma bayrağı
    int congestion_override = -1;  // -1 = otomatik (profil / hat override)
};

// Durum grafı düğümü: (durak, hat, hat üzerindeki pozisyon)
struct State {
    int stop = -1;              // durak indeksi
    int line = -1;              // hat indeksi
    int pos = -1;               // hat üzerindeki sıra
};

// Durum grafı kenarı
struct SEdge {
    int to = -1;                // hedef durum indeksi
    bool transfer = false;      // aktarma kenarı mı?
    int ride = -1;              // sürüş kenarı indeksi (aktarmada -1)
    double walk = 0;            // aktarma yürüme süresi (dk)
};

// --------------------------------------------------------------------- Ayarlar
struct Weights {
    double time = 1.0;          // α
    double transfer = 8.0;      // β (dk eşdeğeri)
    double congestion = 6.0;    // γ
};

// Saat aralığı → yoğunluk kademesi (0..3)
struct HourLevel {
    int from_min = 0, to_min = 1440;
    int level = 0;
};

struct Config {
    double transfer_walk = 5.0;             // varsayılan aktarma yürümesi (dk)
    Weights balanced{1.0, 8.0, 6.0};
    Weights comfort{1.0, 10.0, 15.0};
    int alternatives_count = 3;
    double alt_penalty = 1.6;               // alternatif üretiminde kenar cezası
    // moda göre saat profilleri ("default" yedek)
    ds::DynamicArray<std::string> profile_modes;
    ds::DynamicArray<ds::DynamicArray<HourLevel>> profile_levels;

    // Bir mod + saat için yoğunluk kademesi (profil yoksa 0).
    int profile_level(const std::string& mode_folded, int minutes) const;
};

// Toplu sorgu isteği (requests.json)
struct RouteRequest {
    int id = 0;
    std::string from, to;
    std::string mode = "fast";
    std::string depart;         // boş = statik mod
};

} // namespace rotaist
