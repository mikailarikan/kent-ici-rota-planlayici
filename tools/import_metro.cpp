// Controlled, offline converter of a GetStations response. Does not build a graph.
#include "nlohmann/json.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
using json = nlohmann::json;
static double coordinate(const json& j) {
    if (j.is_number()) return j.get<double>();
    if (!j.is_string()) throw std::runtime_error("koordinat sayı/metin değil");
    const auto str=j.get<std::string>(); std::size_t n=0; double d=std::stod(str,&n);
    if (n!=str.size()) throw std::runtime_error("koordinatın sonunda geçersiz karakter var");
    return d;
}
int main(int argc,char** argv) {
    if (argc != 4) { std::cerr << "Kullanım: rotaist-import-metro kaynak.json çıktı.json YYYY-AA-GG\n"; return 2; }
    try {
        std::ifstream in(argv[1],std::ios::binary); if(!in) throw std::runtime_error("kaynak açılamadı");
        json root; in >> root;
        if (!root.is_object() || !root.value("Success",false) || !root.contains("Data") || !root["Data"].is_array() || root["Data"].empty())
            throw std::runtime_error("başarılı, boş olmayan Data dizisi gerekli");
        const std::string date=argv[3];
        if (date.size()!=10 || date[4]!='-' || date[7]!='-') throw std::runtime_error("tarih YYYY-AA-GG biçiminde olmalı");
        std::set<int> ids;
        json out={{"schema","rotaist.metro_station_records.v1"},
                  {"source_url","https://api.ibb.gov.tr/MetroIstanbul/api/MetroMobile/V2/GetStations"},
                  {"retrieved_date",date}, {"license_status","endpoint-specific terms not independently verified"},
                  {"note","Line-station records; not deduplicated physical stations; not a routing graph."},
                  {"records",json::array()}};
        for (const auto& station: root["Data"]) {
            int id=station.at("Id").get<int>();
            if(id <= 0 || !ids.insert(id).second) throw std::runtime_error("geçersiz/yinelenen kaynak Id");
            auto details=station.at("DetailInfo");
            double lat=coordinate(details.at("Latitude")), lon=coordinate(details.at("Longitude"));
            if(!std::isfinite(lat)||!std::isfinite(lon)||lat < -90||lat>90||lon < -180||lon>180)
                throw std::runtime_error("WGS84 sınırı dışında koordinat");
            auto name=station.at("Description").get<std::string>(); auto line=station.at("LineName").get<std::string>();
            if(name.empty()||line.empty()) throw std::runtime_error("ad veya hat kodu boş");
            out["records"].push_back({{"source_id",id},{"functional_code",station.at("FunctionalCode")},
                {"name",name},{"line_id",station.at("LineId")},{"line_code",line},
                {"order",station.at("Order")},{"latitude",lat},{"longitude",lon}});
        }
        out["record_count"]=out["records"].size();
        // Validate the entire source before opening the output file.
        std::ofstream file(argv[2],std::ios::binary|std::ios::trunc); if(!file) throw std::runtime_error("çıktı açılamadı");
        file << out.dump(2) << '\n'; if (!file) throw std::runtime_error("çıktı yazılamadı");
        std::cout << out["records"].size() << " hat-istasyon kaydı; fiziksel istasyon sayısı değil.\n";
    } catch (const std::exception& ex) { std::cerr << "İçe aktarma başarısız: " << ex.what() << '\n'; return 1; }
}
