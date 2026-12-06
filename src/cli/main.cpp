// ============================================================================
// RotaİST — cli/main.cpp
// Türkçe etkileşimli menü + betik (script) modu.
//
// Betik örnekleri:
//   rotaist-cli --from Levent --to Kadıköy --mode fast --hour 08:00
//   rotaist-cli --from Levent --to Kadıköy --mode fast --depart 08:00 --json out.json
//   rotaist-cli --batch data/requests.json --out results.json
//   rotaist-cli --list-stops --stops-prefix mec
//   rotaist-cli --line M2 --next-depart "M2 08:15"
//   rotaist-cli --bench --stats
// ============================================================================
#include "render.hpp"
#include "../io/loader.hpp"
#include "../service/planner.hpp"
#include "../service/editor.hpp"
#include "../service/batch.hpp"
#include "../service/bench.hpp"
#include "../service/search.hpp"
#include <iostream>
#include <string>
#include <cstdlib>
#include <cstdio>
#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  #include <shellapi.h>
  #include <io.h>
  #ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
    #define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
  #endif
#else
  #include <unistd.h>
#endif

static bool stdout_is_tty() {
#ifdef _WIN32
    return _isatty(_fileno(stdout));
#else
    return isatty(STDOUT_FILENO);
#endif
}

using namespace rotaist;
using namespace rotaist::cli;

namespace {

struct Options {
    std::string data = "data";
    std::string from, to, mode = "fast", depart, hour;
    std::string json_out, csv_out, batch_path, batch_out = "results.json";
    std::string line_info, next_depart, stops_prefix;
    int alts = 3;
    bool list_stops = false, stats = false, bench_flag = false, help = false, no_color = false;
};

void usage() {
    std::cout <<
    "RotaİST — Kent İçi Rota ve Hat Planlayıcı\n"
    "Kullanım: rotaist-cli [seçenekler]\n"
    "  --data DIR            Veri klasörü (varsayılan: data)\n"
    "  --from A --to B       Rota sorgusu (ad veya id)\n"
    "  --mode M              fast|fewest_transfers|balanced|comfort|fewest_stops\n"
    "  --hour HH:MM          Yoğunluk saat profili (statik süreler)\n"
    "  --depart HH:MM        Seferli mod (beklemeler dahil)\n"
    "  --alts N              Alternatif rota sayısı (varsayılan 3)\n"
    "  --json PATH           Rotayı JSON yaz\n"
    "  --csv PATH            Rotayı CSV yaz\n"
    "  --batch PATH          Toplu sorgu (requests.json)\n"
    "  --out PATH            Toplu sonuç dosyası (varsayılan results.json)\n"
    "  --list-stops          Durakları alfabetik listele (AVL)\n"
    "  --stops-prefix P      Önek önerileri (Trie)\n"
    "  --line ID             Hat bilgisi\n"
    "  --next-depart \"L HH:MM\"  Sonraki sefer (binary search)\n"
    "  --stats               Ağ istatistikleri\n"
    "  --bench               Performans ölçümü (bench.csv + bench.md)\n"
    "  --no-color            Renksiz çıktı\n"
    "  --help                Bu yardım\n";
}

bool ask(const std::string& prompt, std::string& out) {
    std::cout << prompt << std::flush;
    if (!std::getline(std::cin, out)) return false;
    return true;
}

std::string trim(const std::string& s) {
    auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

void print_stats(const Network& net) {
    std::cout << bold(" Ağ istatistikleri") << "\n";
    std::cout << "  Durak: " << net.stops.size() << " · Hat: " << net.lines.size()
              << " · Segment: " << net.rides.size() << "\n";
    std::cout << "  Durum düğümü: " << net.states.size()
              << " · Aktarma kenarı: " << net.transfer_edge_count() << "\n";
    std::size_t edges = 0; for (auto& l : net.adj) edges += l.size();
    std::cout << "  Toplam durum kenarı: " << edges
              << " · Bağlantılı bileşen: " << net.component_count() << "\n";
    int tr = 0; for (auto& sl : net.stop_lines) if (sl.size() > 1) ++tr;
    std::cout << "  Aktarma durağı: " << tr << "\n";
    std::cout << "  Saat profili: " << (net.current_minutes >= 0 ? fmt_hhmm(net.current_minutes) : "kapalı (statik)") << "\n";
}

// Ortak arama servisiyle çözümleme: tek güvenilir eşleşme yoksa adayları
// gösterip -1 döner (belirsiz durak onaysız seçilmez).
int resolve_or_report(const Network& net, const StopSearchService& search, const std::string& text) {
    ResolveResult r = search.resolve(text);
    if (r.kind == ResolveKind::Exact) return r.stop;
    if (r.kind == ResolveKind::NotFound) {
        std::cout << red(" Durak bulunamadı: '") << text << red("'") << "\n";
        return -1;
    }
    std::cout << red(" Belirsiz durak: '") << text << red("' — olası eşleşmeler:\n");
    for (std::size_t i = 0; i < r.hits.size(); ++i)
        std::cout << "   " << (i + 1) << ") " << describe_stop(net, r.hits[i].stop)
                  << dim("  (" + std::string(match_kind_name(r.hits[i].kind)) + ")") << "\n";
    std::cout << dim(" Tam adı veya id'si ile yeniden deneyin.") << "\n";
    return -1;
}

void do_route(Network& net, const RoutePlanner& pl, const StopSearchService& search,
              const std::string& from, const std::string& to,
              QueryMode mode, int depart, int alts, const std::string& json_out, const std::string& csv_out) {
    // Önce doğrula, sonra algoritmayı çağır (geçersiz indeksle çağrı yok).
    int f = resolve_or_report(net, search, from);
    int t = resolve_or_report(net, search, to);
    if (f < 0 || t < 0) return;
    auto routes = pl.with_alternatives(f, t, mode, depart, alts);
    std::cout << dim(" Mod: " + std::string(mode_name(mode)) + (depart >= 0 ? " · seferli " + fmt_hhmm(depart) : "")) << "\n";
    print_route(net, routes[0]);
    print_alternatives(net, routes);
    if (!json_out.empty()) {
        RouteRequest req; req.from = from; req.to = to; req.mode = mode_name(mode);
        if (depart >= 0) req.depart = fmt_hhmm(depart);
        if (routes.size() == 1) io::write_route_json(json_out, net, req, routes[0]);
        else {
            ds::DynamicArray<RouteRequest> reqs;
            for (std::size_t i = 0; i < routes.size(); ++i) reqs.push_back(req);
            io::write_routes_json(json_out, net, reqs, routes);
        }
        std::cout << dim(" JSON yazıldı: " + json_out) << "\n";
    }
    if (!csv_out.empty()) {
        io::write_route_csv(csv_out, net, routes[0]);
        std::cout << dim(" CSV yazıldı: " + csv_out) << "\n";
    }
}

// Etkileşimli durak seçimi: ortak arama servisi + numaralı liste onayı.
// Boş satır = vazgeç (-1). Belirsizde kullanıcı numara seçer.
int pick_stop_interactive(const Network& net, const StopSearchService& search, const std::string& label) {
    for (;;) {
        std::string s;
        if (!ask(label, s)) return -1;
        s = trim(s);
        if (s.empty()) return -1;
        ResolveResult r = search.resolve(s);
        if (r.kind == ResolveKind::Exact) return r.stop;
        if (r.kind == ResolveKind::NotFound) {
            std::cout << red(" Bulunamadı: '") << s << red("' — yeniden deneyin (boş = vazgeç).\n");
            continue;
        }
        std::cout << " Birden çok eşleşme — numara seçin (0 = vazgeç):\n";
        for (std::size_t i = 0; i < r.hits.size(); ++i)
            std::cout << "   " << (i + 1) << ") " << describe_stop(net, r.hits[i].stop)
                      << dim("  (" + std::string(match_kind_name(r.hits[i].kind)) + ")") << "\n";
        std::string c;
        if (!ask(" Numara: ", c)) return -1;
        c = trim(c);
        if (c == "0" || c.empty()) return -1;
        try {
            int n = std::stoi(c);
            if (n >= 1 && n <= (int)r.hits.size()) return r.hits[n - 1].stop;
        } catch (...) {}
        std::cout << red(" Geçersiz numara.\n");
    }
}

void menu_route(Network& net, const RoutePlanner& pl, const StopSearchService& search) {
    int f = pick_stop_interactive(net, search, " Nereden: ");
    if (f < 0) return;
    int t = pick_stop_interactive(net, search, " Nereye : ");
    if (t < 0) return;
    std::string m, dep;
    std::cout << " Mod: [1] Hızlı [2] Az aktarma [3] Dengeli [4] Konfor [5] Az durak\n";
    if (!ask(" Seçim (1): ", m)) return;
    m = trim(m); if (m.empty()) m = "1";
    if (!ask(" Hareket saati (boş = statik): ", dep)) return;
    try {
        QueryMode mode = parse_mode(m);
        int depart = trim(dep).empty() ? -1 : parse_hhmm(trim(dep));
        if (depart >= 0) net.set_hour(depart);
        // Kanonik indekslerle doğrudan çağır (çift çözümleme yok).
        do_route(net, pl, search, net.stops[f].name, net.stops[t].name, mode, depart, 3, "", "");
    } catch (const std::exception& e) { std::cout << red(" Hata: ") << e.what() << "\n"; }
}

void menu_stops(const Network& net) {
    std::cout << " [1] Alfabetik liste (AVL)  [2] Önek önerisi (Trie)  [3] Aralık sorgusu (AVL)  [4] ID ile\n";
    std::string c; if (!ask(" Seçim: ", c)) return;
    c = trim(c);
    if (c == "1") {
        ds::DynamicArray<int> idx;
        net.name_avl.in_order([&](const std::string&, const int& i) { idx.push_back(i); });
        print_stops_table(net, idx);
    } else if (c == "2") {
        std::string p; if (!ask(" Önek: ", p)) return;
        auto sug = net.name_trie.suggestions(trim(p), 10);
        if (sug.empty()) { std::cout << dim(" Öneri yok.") << "\n"; return; }
        ds::DynamicArray<int> idx;
        for (auto& s : sug) idx.push_back(s.value);
        print_stops_table(net, idx);
    } else if (c == "3") {
        std::string lo, hi;
        if (!ask(" Alt anahtar (ör. a): ", lo)) return;
        if (!ask(" Üst anahtar (ör. m): ", hi)) return;
        ds::DynamicArray<int> idx;
        net.name_avl.range(fold_tr(trim(lo)), fold_tr(trim(hi)), [&](const std::string&, const int& i) { idx.push_back(i); });
        print_stops_table(net, idx);
    } else if (c == "4") {
        std::string id; if (!ask(" Durak ID: ", id)) return;
        int i = net.resolve_stop(trim(id));
        if (i < 0) { std::cout << red(" Bulunamadı.") << "\n"; return; }
        ds::DynamicArray<int> idx{i};
        print_stops_table(net, idx);
    }
}

void menu_line(const Network& net) {
    std::string id; if (!ask(" Hat ID (ör. M2): ", id)) return;
    int li = net.line_index(trim(id));
    if (li < 0) { std::cout << red(" Bilinmeyen hat.") << "\n"; return; }
    const Line& ln = net.lines[li];
    std::cout << " " << line_badge(ln) << " " << bold(ln.name) << "\n";
    std::cout << "  Tür: " << ln.mode << " · Sıklık: " << ln.headway << " dk · Servis: "
              << fmt_hhmm(ln.service_start) << "–" << fmt_hhmm(ln.service_end)
              << " · Yoğunluk hassasiyeti: " << ln.congestion_sensitivity << "\n";
    double acc = 0;
    for (std::size_t p = 0; p < ln.stop_ids.size(); ++p) {
        int si = net.stop_index_by_id(ln.stop_ids[p]);
        if (p) acc += ln.seg_times[p - 1];
        std::cout << "   " << std::setw(2) << (p + 1) << ". " << net.stops[si].name
                  << dim("  (+" + fmt_min(acc) + " dk)") << "\n";
    }
    std::cout << "  Uçtan uca: " << fmt_min(acc) << " dk\n";
}

void menu_depart(const Network& net) {
    std::string id, t;
    if (!ask(" Hat ID: ", id)) return;
    if (!ask(" Saat (HH:MM): ", t)) return;
    int li = net.line_index(trim(id));
    if (li < 0) { std::cout << red(" Bilinmeyen hat.") << "\n"; return; }
    try {
        int tm = parse_hhmm(trim(t));
        int nd = net.next_departure(li, tm);
        std::cout << " " << fmt_hhmm(tm) << " sonrası ilk " << net.lines[li].id
                  << " seferi: " << bold(fmt_hhmm(nd)) << dim("  (binary search)") << "\n";
    } catch (const std::exception& e) { std::cout << red(" Hata: ") << e.what() << "\n"; }
}

void menu_edit(Network& net, NetworkEditor& ed) {
    for (;;) {
        std::cout << "\n" << bold(" Ağ Düzenleme") << dim("  [undo:" + std::to_string(ed.undo_depth()) +
                  " redo:" + std::to_string(ed.redo_depth()) + "]") << "\n";
        std::cout << " 1) Segment kapat  2) Segment aç  3) Hat yoğunluğu  4) Segment yoğunluğu\n"
                     " 5) Geri al (undo) 6) İleri al (redo) 7) Kapalı listesi  8) Saat profili  9) Durum  0) Geri\n";
        std::string c; if (!ask(" Seçim: ", c)) return;
        c = trim(c);
        try {
            if (c == "0" || c.empty()) return;
            else if (c == "1" || c == "2") {
                std::string l, a, b;
                if (!ask(" Hat: ", l) || !ask(" Durak A: ", a) || !ask(" Durak B: ", b)) return;
                std::string w = c == "1" ? ed.close_segment(trim(l), trim(a), trim(b))
                                         : ed.reopen_segment(trim(l), trim(a), trim(b));
                std::cout << green(" ✓ ") << (c == "1" ? "Kapatıldı" : "Açıldı") << ": " << l << " " << a << "–" << b << "\n";
                if (!w.empty()) std::cout << red(" " + w) << "\n";
            } else if (c == "3") {
                std::string l, v;
                if (!ask(" Hat: ", l) || !ask(" Kademe (-1..3): ", v)) return;
                ed.set_line_congestion(trim(l), std::stoi(trim(v)));
                std::cout << green(" ✓ ") << "Hat yoğunluğu ayarlandı.\n";
            } else if (c == "4") {
                std::string l, a, b, v;
                if (!ask(" Hat: ", l) || !ask(" Durak A: ", a) || !ask(" Durak B: ", b) || !ask(" Kademe (-1..3): ", v)) return;
                ed.set_segment_congestion(trim(l), trim(a), trim(b), std::stoi(trim(v)));
                std::cout << green(" ✓ ") << "Segment yoğunluğu ayarlandı.\n";
            } else if (c == "5") {
                std::cout << (ed.undo() ? green(" ✓ Geri alındı.") : dim(" Geri alınacak iş yok.")) << "\n";
            } else if (c == "6") {
                std::cout << (ed.redo() ? green(" ✓ İleri alındı.") : dim(" İleri alınacak iş yok.")) << "\n";
            } else if (c == "7") {
                auto list = ed.closed_segments();
                if (list.empty()) std::cout << dim(" Kapalı segment yok.") << "\n";
                for (auto& s : list) std::cout << "  " << red("✕ ") << s << "\n";
            } else if (c == "8") {
                std::string t;
                if (!ask(" Saat (HH:MM, boş = kapat): ", t)) return;
                t = trim(t);
                net.set_hour(t.empty() ? -1 : parse_hhmm(t));
                std::cout << green(" ✓ ") << "Saat profili: " << (t.empty() ? "kapalı" : t) << "\n";
            } else if (c == "9") {
                print_stats(net);
            }
        } catch (const std::exception& e) { std::cout << red(" Hata: ") << e.what() << "\n"; }
    }
}

void menu_batch(Network& net) {
    std::string path, out;
    if (!ask(" İstek dosyası (data/requests.json): ", path)) return;
    path = trim(path); if (path.empty()) path = "data/requests.json";
    if (!ask(" Çıktı dosyası (results.json): ", out)) return;
    out = trim(out); if (out.empty()) out = "results.json";
    try {
        auto reqs = io::load_requests(path);
        BatchProcessor bp(net);
        auto results = bp.run(reqs);
        ds::DynamicArray<RouteRequest> rs; ds::DynamicArray<Route> rr;
        std::cout << bold(" Toplu sorgu sonuçları (FIFO)") << "\n";
        for (auto& res : results) {
            rs.push_back(res.req); rr.push_back(res.route);
            std::cout << "  #" << res.req.id << " " << res.req.from << " → " << res.req.to
                      << " [" << res.req.mode << "]: ";
            if (res.route.status == RouteStatus::Ok)
                std::cout << green(fmt_min(res.route.total_min) + " dk") << " · " << res.route.transfers << " aktarma\n";
            else std::cout << red(status_name(res.route.status)) << "\n";
        }
        io::write_routes_json(out, net, rs, rr);
        std::cout << dim(" Yazıldı: " + out) << "\n";
    } catch (const std::exception& e) { std::cout << red(" Hata: ") << e.what() << "\n"; }
}

void menu_perf(const Network& net) {
    std::cout << dim(" Ölçülüyor (birkaç saniye)...") << "\n";
    auto rows = bench::quick(net);
    print_bench(rows);
    std::string full;
    if (!ask(" Tam ölçüm (DS + sentetik ağlar) yapılsın mı? (e/h): ", full)) return;
    if (trim(full) == "e") {
        auto all = bench::full(net);
        print_bench(all);
        bench::write_csv("bench.csv", all);
        bench::write_markdown("bench.md", all);
        std::cout << dim(" bench.csv + bench.md yazıldı.") << "\n";
    }
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    // cmd/PowerShell: UTF-8 giriş/çıkış + ANSI renk (VT) etkinleştir.
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    {
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (GetConsoleMode(hOut, &mode))
            SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    // Türkçe argümanları (ör. "Kadıköy") geniş komut satırından UTF-8'e çevir.
    ds::DynamicArray<std::string> utf8_args;
    ds::DynamicArray<char*> argv_utf8;
    int wargc = 0;
    if (LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc)) {
        for (int i = 0; i < wargc; ++i) {
            int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(n > 0 ? static_cast<std::size_t>(n - 1) : 0, '\0');
            if (n > 1) WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, s.data(), n, nullptr, nullptr);
            utf8_args.push_back(std::move(s));
        }
        LocalFree(wargv);
        for (std::size_t i = 0; i < utf8_args.size(); ++i) argv_utf8.push_back(utf8_args[i].data());
        argv = argv_utf8.begin();
        argc = wargc;
    }
#endif
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--data") o.data = next();
        else if (a == "--from") o.from = next();
        else if (a == "--to") o.to = next();
        else if (a == "--mode") o.mode = next();
        else if (a == "--depart") o.depart = next();
        else if (a == "--hour") o.hour = next();
        else if (a == "--alts") o.alts = std::stoi(next());
        else if (a == "--json") o.json_out = next();
        else if (a == "--csv") o.csv_out = next();
        else if (a == "--batch") o.batch_path = next();
        else if (a == "--out") o.batch_out = next();
        else if (a == "--line") o.line_info = next();
        else if (a == "--next-depart") o.next_depart = next();
        else if (a == "--stops-prefix") o.stops_prefix = next();
        else if (a == "--list-stops") o.list_stops = true;
        else if (a == "--stats") o.stats = true;
        else if (a == "--bench") o.bench_flag = true;
        else if (a == "--no-color") o.no_color = true;
        else if (a == "--help" || a == "-h") o.help = true;
        else { std::cerr << "Bilinmeyen seçenek: " << a << "\n"; usage(); return 2; }
    }
    g_color = !o.no_color && stdout_is_tty() && !std::getenv("NO_COLOR");
    if (o.help) { usage(); return 0; }

    Network net;
    try { net = io::load_network(o.data); }
    catch (const std::exception& e) { std::cerr << red("Yükleme hatası: ") << e.what() << "\n"; return 1; }

    try {
        if (!o.hour.empty()) net.set_hour(parse_hhmm(o.hour));
        RoutePlanner pl(net);
        StopSearchService search(net);

        if (o.stats) print_stats(net);
        if (o.list_stops) {
            ds::DynamicArray<int> idx;
            if (!o.stops_prefix.empty()) {
                for (auto& s : net.name_trie.suggestions(o.stops_prefix, 50)) idx.push_back(s.value);
            } else {
                net.name_avl.in_order([&](const std::string&, const int& i) { idx.push_back(i); });
            }
            print_stops_table(net, idx);
        }
        if (!o.line_info.empty()) {
            int li = net.line_index(o.line_info);
            if (li < 0) { std::cerr << "Bilinmeyen hat: " << o.line_info << "\n"; return 1; }
            const Line& ln = net.lines[li];
            std::cout << ln.id << " " << ln.name << " · " << ln.mode << " · " << ln.headway << " dk sıklık\n";
            double acc = 0;
            for (std::size_t p = 0; p < ln.stop_ids.size(); ++p) {
                if (p) acc += ln.seg_times[p - 1];
                std::cout << "  " << net.stops[net.stop_index_by_id(ln.stop_ids[p])].name << " (+" << fmt_min(acc) << ")\n";
            }
        }
        if (!o.next_depart.empty()) {
            auto sp = o.next_depart.find(' ');
            if (sp == std::string::npos) { std::cerr << "--next-depart \"Hat HH:MM\" biçiminde olmalı\n"; return 1; }
            int li = net.line_index(o.next_depart.substr(0, sp));
            if (li < 0) { std::cerr << "Bilinmeyen hat\n"; return 1; }
            int t = parse_hhmm(o.next_depart.substr(sp + 1));
            std::cout << fmt_hhmm(net.next_departure(li, t)) << "\n";
        }
        if (!o.batch_path.empty()) {
            auto reqs = io::load_requests(o.batch_path);
            BatchProcessor bp(net);
            auto results = bp.run(reqs);
            ds::DynamicArray<RouteRequest> rs; ds::DynamicArray<Route> rr;
            for (auto& res : results) { rs.push_back(res.req); rr.push_back(res.route); }
            io::write_routes_json(o.batch_out, net, rs, rr);
            std::cout << "Toplu sorgu: " << results.size() << " sonuç → " << o.batch_out << "\n";
        }
        if (o.bench_flag) {
            auto rows = bench::full(net);
            print_bench(rows);
            bench::write_csv("bench.csv", rows);
            bench::write_markdown("bench.md", rows);
        }
        if (!o.from.empty() || !o.to.empty()) {
            if (o.from.empty() || o.to.empty()) { std::cerr << "--from ve --to birlikte verilmeli\n"; return 2; }
            QueryMode mode = parse_mode(o.mode);
            int depart = o.depart.empty() ? -1 : parse_hhmm(o.depart);
            if (depart >= 0) net.set_hour(depart);
            do_route(net, pl, search, o.from, o.to, mode, depart, o.alts, o.json_out, o.csv_out);
        }
        // Betik modunda herhangi bir işlem yapıldıysa menüye girme.
        bool scripted = o.stats || o.list_stops || !o.line_info.empty() || !o.next_depart.empty()
                        || !o.batch_path.empty() || o.bench_flag || !o.from.empty();
        if (scripted) return 0;

        // ---- Etkileşimli menü ----
        NetworkEditor ed(net);
        banner();
        std::cout << dim(" Ağ yüklendi: " + std::to_string(net.stops.size()) + " durak, " +
                         std::to_string(net.lines.size()) + " hat. Yardım için menüyü kullanın.") << "\n";
        for (;;) {
            std::cout << "\n 1) Rota bul           5) Ağ düzenleme (kapat/aç · yoğunluk · undo/redo)\n"
                         " 2) Durak ara/listele  6) Toplu sorgu (requests.json → results.json)\n"
                         " 3) Hat bilgisi        7) Dışa aktar (son rota JSON/CSV)\n"
                         " 4) Sefer sorgula      8) Performans testi\n"
                         "                       0) Çıkış\n";
            std::string c;
            if (!ask(" Seçim: ", c)) break;
            c = trim(c);
            if (c == "0") break;
            else if (c == "1") menu_route(net, pl, search);
            else if (c == "2") menu_stops(net);
            else if (c == "3") menu_line(net);
            else if (c == "4") menu_depart(net);
            else if (c == "5") menu_edit(net, ed);
            else if (c == "6") menu_batch(net);
            else if (c == "7") {
                std::cout << dim(" Dışa aktarım betik modunda: --json/--csv seçenekleriyle.\n");
            }
            else if (c == "8") menu_perf(net);
        }
        std::cout << dim(" Görüşürüz! 👋") << "\n";
    } catch (const std::exception& e) {
        std::cerr << red("Hata: ") << e.what() << "\n";
        return 1;
    }
    return 0;
}
