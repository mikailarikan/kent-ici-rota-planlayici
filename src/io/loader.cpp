// ============================================================================
// RotaİST — io/loader.cpp
// Dosya okuma + şema doğrulama + dışa aktarım. Hatalar Türkçe ve bağlamlıdır.
// ============================================================================
#include "loader.hpp"
#include "nlohmann/json.hpp"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <cmath>

using json = nlohmann::json;

namespace rotaist::io {

static std::string read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("Dosya açılamadı: " + path);
    std::ostringstream ss;
    ss << f.rdbuf();
    std::string s = ss.str();
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF
        && static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF)
        s.erase(0, 3);   // UTF-8 BOM
    return s;
}

static std::string trim(const std::string& s) {
    std::size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    std::size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static json parse_json(const std::string& path) {
    try {
        return json::parse(read_file(path));
    } catch (const json::exception& e) {
        throw std::runtime_error(path + ": JSON ayrıştırma hatası — " + e.what());
    }
}

// ---------------------------------------------------------------- stops.csv
static void load_stops(Network& net, const std::string& path) {
    std::istringstream in(read_file(path));
    std::string line;
    int lineno = 0;
    ds::HashMap<int, int> seen_ids;
    ds::HashMap<std::string, int, ds::StringHash> seen_names;
    while (std::getline(in, line)) {
        ++lineno;
        line = trim(line);
        if (line.empty()) continue;
        if (lineno == 1) {
            if (line != "id,name,district,x,y" && line != "id,name,district,x,y,aliases")
                throw std::runtime_error(path + ": başlık 'id,name,district,x,y[,aliases]' olmalı, bulunan: " + line);
            continue;
        }
        // 5 alan: id,name,district,x,y (+ opsiyonel 6.: aliases, noktalı virgüllü liste)
        // (adlarda virgül yok — şema garantisi)
        ds::DynamicArray<std::string> fields;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) fields.push_back(trim(cell));
        auto err = [&](const std::string& msg) {
            throw std::runtime_error(path + ":" + std::to_string(lineno) + ": " + msg);
        };
        if (fields.size() != 5 && fields.size() != 6)
            err("5 veya 6 alan bekleniyordu (id,name,district,x,y[,aliases]), bulunan " + std::to_string(fields.size()));
        Stop st;
        try { st.id = std::stoi(fields[0]); } catch (...) { err("id sayı değil: '" + fields[0] + "'"); }
        if (st.id <= 0) err("id pozitif olmalı");
        if (seen_ids.contains(st.id)) err("yinelenen durak id: " + std::to_string(st.id));
        seen_ids.insert_or_assign(st.id, 1);
        st.name = fields[1];
        st.district = fields[2];
        if (st.name.empty()) err("durak adı boş olamaz");
        if (fields.size() == 6 && !fields[5].empty()) {
            // aliases: "Laleli;İstanbul Üniversitesi" biçiminde, ';' ile ayrılır.
            std::stringstream as(fields[5]);
            std::string one;
            while (std::getline(as, one, ';')) {
                one = trim(one);
                if (!one.empty()) st.aliases.push_back(one);
            }
        }
        std::string fk = fold_tr(st.name);
        if (seen_names.contains(fk)) err("yinelenen durak adı (katlanmış): '" + st.name + "'");
        seen_names.insert_or_assign(fk, 1);
        try { st.x = std::stod(fields[3]); st.y = std::stod(fields[4]); }
        catch (...) { err("x/y sayı değil"); }
        net.stops.push_back(std::move(st));
    }
    if (net.stops.empty()) throw std::runtime_error(path + ": hiç durak yok");
}

// --------------------------------------------------------------- lines.json
static void load_lines(Network& net, const std::string& path) {
    json j = parse_json(path);
    if (!j.contains("lines") || !j["lines"].is_array())
        throw std::runtime_error(path + ": 'lines' dizisi bulunamadı");
    ds::HashMap<std::string, int, ds::StringHash> seen;
    ds::HashMap<int, int> stop_ids;
    for (const Stop& s : net.stops) stop_ids.insert_or_assign(s.id, 1);

    for (const auto& jl : j["lines"]) {
        Line ln;
        auto need = [&](const char* key) -> const json& {
            if (!jl.contains(key))
                throw std::runtime_error(path + " → " + jl.value("id", std::string("?")) + ": '" + key + "' alanı eksik");
            return jl[key];
        };
        ln.id = need("id").get<std::string>();
        if (seen.contains(fold_tr(ln.id)))
            throw std::runtime_error(path + ": yinelenen hat id '" + ln.id + "'");
        seen.insert_or_assign(fold_tr(ln.id), 1);
        ln.name = need("name").get<std::string>();
        ln.mode = need("mode").get<std::string>();
        ln.color = jl.value("color", "#888888");
        ln.headway = need("headway_min").get<int>();
        if (ln.headway <= 0)
            throw std::runtime_error(path + " → " + ln.id + ": headway_min pozitif olmalı");
        const json& svc = need("service");
        ln.service_start = parse_hhmm(svc.value("start", "06:00"));
        ln.service_end = parse_hhmm(svc.value("end", "24:00"));
        if (ln.service_start >= ln.service_end)
            throw std::runtime_error(path + " → " + ln.id + ": servis başlangıcı bitişten önce olmalı");
        ln.congestion_sensitivity = jl.value("congestion_sensitivity", 0.0);
        if (ln.congestion_sensitivity < 0)
            throw std::runtime_error(path + " → " + ln.id + ": congestion_sensitivity >= 0 olmalı");
        for (int sid : need("stops").get<std::vector<int>>()) {
            if (!stop_ids.contains(sid))
                throw std::runtime_error(path + " → " + ln.id + ": stops içinde bilinmeyen durak id " + std::to_string(sid));
            ln.stop_ids.push_back(sid);
        }
        if (ln.stop_ids.size() < 2)
            throw std::runtime_error(path + " → " + ln.id + ": en az 2 durak olmalı");
        for (std::size_t i = 1; i < ln.stop_ids.size(); ++i)
            if (ln.stop_ids[i] == ln.stop_ids[i - 1])
                throw std::runtime_error(path + " → " + ln.id + ": ardışık aynı durak (pozisyon " + std::to_string(i) + ")");
        for (double t : need("segment_times").get<std::vector<double>>()) {
            if (!(t > 0))
                throw std::runtime_error(path + " → " + ln.id + ": segment süreleri > 0 olmalı");
            ln.seg_times.push_back(t);
        }
        if (ln.seg_times.size() != ln.stop_ids.size() - 1)
            throw std::runtime_error(path + " → " + ln.id + ": segment_times " +
                std::to_string(ln.stop_ids.size() - 1) + " değil " + std::to_string(ln.seg_times.size()) + " eleman olmalı");
        net.lines.push_back(std::move(ln));
    }
    if (net.lines.empty()) throw std::runtime_error(path + ": hiç hat yok");
}

// -------------------------------------------------------------- config.json
static void load_config(Network& net, const std::string& path) {
    json j = parse_json(path);
    Config& c = net.config;
    c.transfer_walk = j.value("transfer_walk_min", 5.0);
    if (c.transfer_walk < 0) throw std::runtime_error(path + ": transfer_walk_min >= 0 olmalı");
    auto read_weights = [&](const char* key, Weights& w) {
        if (j.contains("presets") && j["presets"].contains(key)) {
            const auto& p = j["presets"][key];
            w.time = p.value("time", 1.0);
            w.transfer = p.value("transfer", 8.0);
            w.congestion = p.value("congestion", 6.0);
            if (w.time < 0 || w.transfer < 0 || w.congestion < 0)
                throw std::runtime_error(path + ": presets." + key + " ağırlıkları >= 0 olmalı");
        }
    };
    read_weights("balanced", c.balanced);
    read_weights("comfort", c.comfort);
    if (j.contains("alternatives")) {
        c.alternatives_count = j["alternatives"].value("count", 3);
        c.alt_penalty = j["alternatives"].value("edge_penalty_factor", 1.6);
        if (c.alternatives_count < 1 || c.alternatives_count > 10)
            throw std::runtime_error(path + ": alternatives.count 1..10 olmalı");
        if (c.alt_penalty < 1.0)
            throw std::runtime_error(path + ": alternatives.edge_penalty_factor >= 1 olmalı");
    }
    if (j.contains("congestion_profiles")) {
        for (auto it = j["congestion_profiles"].begin(); it != j["congestion_profiles"].end(); ++it) {
            c.profile_modes.push_back(fold_tr(it.key()));
            ds::DynamicArray<HourLevel> levels;
            for (auto pi = it.value().begin(); pi != it.value().end(); ++pi) {
                // anahtar "07-09" biçiminde saat aralığı
                std::string range = pi.key();
                std::size_t dash = range.find('-');
                if (dash == std::string::npos)
                    throw std::runtime_error(path + ": yoğunluk profili aralığı 'SS-SS' olmalı: " + range);
                HourLevel hl;
                hl.from_min = std::stoi(range.substr(0, dash)) * 60;
                hl.to_min = std::stoi(range.substr(dash + 1)) * 60;
                hl.level = pi.value().get<int>();
                if (hl.level < 0 || hl.level > 3)
                    throw std::runtime_error(path + ": yoğunluk kademesi 0..3 olmalı");
                levels.push_back(hl);
            }
            c.profile_levels.push_back(std::move(levels));
        }
    }
}

Network load_network(const std::string& data_dir) {
    Network net;
    std::string dir = data_dir;
    if (!dir.empty() && dir.back() != '/') dir += '/';
    load_stops(net, dir + "stops.csv");
    load_lines(net, dir + "lines.json");
    load_config(net, dir + "config.json");
    net.build();
    return net;
}

// ------------------------------------------------------------- requests.json
ds::DynamicArray<RouteRequest> load_requests(const std::string& path) {
    json j = parse_json(path);
    if (!j.contains("requests") || !j["requests"].is_array())
        throw std::runtime_error(path + ": 'requests' dizisi bulunamadı");
    ds::DynamicArray<RouteRequest> out;
    int auto_id = 0;
    for (const auto& jr : j["requests"]) {
        RouteRequest r;
        r.id = jr.value("id", ++auto_id);
        if (!jr.contains("from") || !jr.contains("to"))
            throw std::runtime_error(path + ": her istekte 'from' ve 'to' olmalı");
        r.from = jr["from"].get<std::string>();
        r.to = jr["to"].get<std::string>();
        r.mode = jr.value("mode", "fast");
        r.depart = jr.value("depart", "");
        out.push_back(std::move(r));
    }
    return out;
}

// ------------------------------------------------------------------ dışa aktarım
static json route_to_json(const Network& net, const RouteRequest& req, const Route& r) {
    json j;
    j["query"] = {{"from", req.from}, {"to", req.to}, {"mode", req.mode}};
    if (!req.depart.empty()) j["query"]["depart"] = req.depart;
    j["status"] = status_name(r.status);
    if (r.status != RouteStatus::Ok) {
        j["message"] = r.message;
        return j;
    }
    j["total_min"] = r.total_min;
    j["ride_min"] = r.ride_min;
    j["wait_min"] = r.wait_min;
    j["walk_min"] = r.walk_min;
    j["transfers"] = r.transfers;
    j["stops"] = r.stop_count;
    j["hops"] = r.hops;
    j["congestion_score"] = r.congestion_score;
    j["timed"] = r.timed;
    json legs = json::array();
    for (const Leg& leg : r.legs) {
        json jl;
        if (leg.is_transfer) {
            jl["transfer_at"] = net.stops[leg.from_stop].name;
            jl["walk_min"] = leg.walk_min;
            if (leg.wait_min > 0) jl["wait_min"] = leg.wait_min;
        } else {
            jl["line"] = net.lines[leg.line].id;
            jl["from"] = net.stops[leg.from_stop].name;
            jl["to"] = net.stops[leg.to_stop].name;
            jl["min"] = leg.ride_min;
            jl["hops"] = leg.hops;
            if (leg.wait_min > 0) jl["wait_min"] = leg.wait_min;
        }
        legs.push_back(jl);
    }
    j["legs"] = legs;
    return j;
}

void write_route_json(const std::string& path, const Network& net, const RouteRequest& req, const Route& route) {
    std::ofstream f(path);
    if (!f) throw std::runtime_error("Dosya yazılamadı: " + path);
    f << route_to_json(net, req, route).dump(2) << "\n";
}

void write_routes_json(const std::string& path, const Network& net,
                       const ds::DynamicArray<RouteRequest>& reqs,
                       const ds::DynamicArray<Route>& routes) {
    std::ofstream f(path);
    if (!f) throw std::runtime_error("Dosya yazılamadı: " + path);
    json j;
    j["results"] = json::array();
    for (std::size_t i = 0; i < routes.size(); ++i)
        j["results"].push_back(route_to_json(net, reqs[i], routes[i]));
    f << j.dump(2) << "\n";
}

void write_route_csv(const std::string& path, const Network& net, const Route& route) {
    std::ofstream f(path);
    if (!f) throw std::runtime_error("Dosya yazılamadı: " + path);
    f << "type,line,from,to,ride_min,wait_min,walk_min,hops\n";
    for (const Leg& leg : route.legs) {
        if (leg.is_transfer) {
            f << "transfer,," << net.stops[leg.from_stop].name << "," << net.stops[leg.from_stop].name
              << ",0," << leg.wait_min << "," << leg.walk_min << ",0\n";
        } else {
            f << "ride," << net.lines[leg.line].id << "," << net.stops[leg.from_stop].name << ","
              << net.stops[leg.to_stop].name << "," << leg.ride_min << "," << leg.wait_min << ",0," << leg.hops << "\n";
        }
    }
    f << "total,,," << "," << route.total_min << "," << route.wait_min << "," << route.walk_min << "," << route.hops << "\n";
}

} // namespace rotaist::io
