#include "catalog.hpp"
#include "../core/types.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using json=nlohmann::json;
namespace rotaist::istanbul {
namespace {
struct Rec { int id, order; std::string name,line,functional; double lat,lon; };
double distance(const Rec&a,const Rec&b) {
    constexpr double pi=3.14159265358979323846, R=6371000.;
    double a1=a.lat*pi/180., a2=b.lat*pi/180., dlat=(b.lat-a.lat)*pi/180., dlon=(b.lon-a.lon)*pi/180.;
    double h=std::sin(dlat/2)*std::sin(dlat/2)+std::cos(a1)*std::cos(a2)*std::sin(dlon/2)*std::sin(dlon/2);
    return 2*R*std::asin(std::sqrt(std::min(1.,h)));
}
void require(bool b,const std::string& why) { if(!b)throw std::runtime_error(why); }
}
CatalogResult audit_catalog(const json& source,const json& mapping) {
    require(source.is_object() && source.value("schema","")=="rotaist.metro_station_records.v1", "Geçersiz kaynak şeması");
    require(source.contains("records")&&source["records"].is_array()&&!source["records"].empty(), "Kaynak kayıtları boş");
    require(mapping.is_object() && mapping.value("schema","")=="rotaist.station_mapping.v1" && mapping.contains("groups") && mapping["groups"].is_array(),"Geçersiz mapping şeması");
    std::vector<Rec> records; std::map<int,std::size_t> by_id; std::map<std::string,std::vector<std::size_t>> lines;
    json warnings=json::array();
    for(const auto& r:source["records"]) {
        Rec x{r.at("source_id").get<int>(),r.at("order").get<int>(),r.at("name").get<std::string>(),r.at("line_code").get<std::string>(),r.value("functional_code",std::string()),r.at("latitude").get<double>(),r.at("longitude").get<double>()};
        require(x.id>0 && !by_id.count(x.id),"Geçersiz/yinelenen source_id: "+std::to_string(x.id));
        require(x.order>0&&!x.name.empty()&&!x.line.empty(),"Eksik hat/sıra/ad: "+std::to_string(x.id));
        require(std::isfinite(x.lat)&&std::isfinite(x.lon)&&std::abs(x.lat)<=90&&std::abs(x.lon)<=180,"Geçersiz WGS84: "+std::to_string(x.id));
        if(x.lat<40.7||x.lat>41.7||x.lon<27.9||x.lon>30.2)
            warnings.push_back({{"type","outside_review_bbox"},{"source_id",x.id},{"note","Yaklaşık inceleme kutusu; resmî sınır değil"}});
        by_id[x.id]=records.size(); lines[x.line].push_back(records.size()); records.push_back(x);
    }
    json line_summary=json::array();
    for(auto& pair:lines) {
        auto& v=pair.second;
        std::sort(v.begin(),v.end(),[&](std::size_t a,std::size_t b){return records[a].order<records[b].order;});
        json gaps=json::array(),duplicate=json::array();
        if(records[v.front()].order>1)gaps.push_back({{"before_first_order",records[v.front()].order}});
        for(std::size_t i=1;i<v.size();++i) {
            int a=records[v[i-1]].order,b=records[v[i]].order;
            if(a==b)duplicate.push_back(a);
            if(b>a+1)gaps.push_back({{"after",a},{"before",b}});
        }
        line_summary.push_back({{"line_code",pair.first},{"memberships",v.size()},{"first_source_order",records[v.front()].order},{"last_source_order",records[v.back()].order},{"gaps",gaps},{"duplicate_orders",duplicate},{"topology_status","not_validated"}});
    }
    // Metro İstanbul documents Seyrantepe as a shuttle branch from Sanayi.
    // A source's linear display order cannot establish branch edges or service.
    if(lines.count("M2")) {
        bool sanayi=false,seyrantepe=false;
        for(auto i:lines.at("M2")) {sanayi |= fold_tr(records[i].name)=="sanayi mahallesi";seyrantepe |= fold_tr(records[i].name)=="seyrantepe";}
        if(sanayi && seyrantepe) warnings.push_back({{"type","known_branch_requires_review"},{"line_id","M2"},{"note","Seyrantepe, Sanayi Mahallesi'nden mekik koludur; liste sırası otomatik kenara dönüştürülemez."},{"source_url","https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M2"}});
    }
    std::map<int,std::string> grouping; std::map<std::string,json> groupinfo;
    for(const auto& g:mapping["groups"]) {
        require(g.is_object()&&g.value("review_status","")=="human_verified", "Mapping insan doğrulamalı olmalı");
        std::string station=g.value("station_id",std::string()), name=g.value("canonical_name",std::string()), evidence=g.value("evidence_url",std::string());
        require(!station.empty()&&!name.empty() && (evidence.rfind("https://",0)==0),"Mapping station_id, ad ve HTTPS kanıtı zorunlu");
        require(!groupinfo.count(station),"Yinelenen station_id: "+station);
        require(g.contains("source_ids") && g["source_ids"].is_array() && g["source_ids"].size()>=2,"Mapping en az iki source_id içermeli");
        std::set<std::string> used_lines;
        for(const auto& ji:g["source_ids"]) {
            int id=ji.get<int>(); require(by_id.count(id),"Mapping bilinmeyen source_id: "+std::to_string(id));
            require(!grouping.count(id),"Mapping source_id tekrarı: "+std::to_string(id));
            require(used_lines.insert(records[by_id.at(id)].line).second,"Aynı hat içi eşleme manuel inceleme gerektirir");
            grouping[id]=station;
        }
        groupinfo[station]=g;
    }
    // Stable singleton namespace is separate from manual IDs.
    for(const auto& g:groupinfo)require(g.first.rfind("src:",0)!=0,"src: namespace saklıdır");
    std::map<std::string,json> station_map;
    for(const auto& r:records) {
        std::string sid=grouping.count(r.id)?grouping.at(r.id):"src:"+std::to_string(r.id);
        if(!station_map.count(sid)) {
            bool mapped=groupinfo.count(sid);
            station_map[sid]={{"station_id",sid},{"canonical_name",mapped?groupinfo.at(sid).at("canonical_name").get<std::string>():r.name},
                {"district",nullptr},{"latitude",r.lat},{"longitude",r.lon},{"coordinate_source_id",r.id},
                {"aliases",json::array()},{"source_ids",json::array()},
                {"verification_status",mapped?"mapping_declared_human_verified":"unreviewed_single_source"}};
            if(mapped)station_map[sid]["mapping_evidence_url"]=groupinfo.at(sid).at("evidence_url");
        }
        auto& station=station_map[sid]; station["source_ids"].push_back(r.id);
        if(r.name!=station["canonical_name"]) station["aliases"].push_back(r.name);
    }
    json candidates=json::array();
    for(std::size_t i=0;i<records.size();++i)for(std::size_t j=i+1;j<records.size();++j){
        const auto&a=records[i];const auto&b=records[j]; if(a.line==b.line)continue;
        double d=distance(a,b);bool same=fold_tr(a.name)==fold_tr(b.name);
        if(same||d<=300.)candidates.push_back({{"source_id_a",a.id},{"source_id_b",b.id},{"line_a",a.line},{"line_b",b.line},{"name_a",a.name},{"name_b",b.name},{"distance_m",std::round(d)},{"same_folded_name",same},{"functional_code_a",a.functional},{"functional_code_b",b.functional},{"status","review_only_not_a_transfer"}});
    }
    json catalog={{"schema","rotaist.istanbul_catalog.audit.v1"},{"source_url",source.value("source_url",std::string())},{"retrieved_date",source.value("retrieved_date",std::string())},{"license_status",source.value("license_status",std::string("unknown"))},{"routing_ready",false},{"stations",json::array()},{"line_stations",json::array()}};
    for(auto& kv:station_map)catalog["stations"].push_back(kv.second);
    for(const auto& pair:lines)for(auto i:pair.second){const auto&r=records[i];catalog["line_stations"].push_back({{"line_id",r.line},{"station_id",grouping.count(r.id)?grouping.at(r.id):"src:"+std::to_string(r.id)},{"sequence_order",r.order},{"source_station_id",r.id},{"functional_code",r.functional},{"direction",nullptr},{"verification_status","source_order_only_not_topology"}});}
    json review={{"schema","rotaist.istanbul_review.v1"},{"routing_ready",false},{"source_records",records.size()},{"line_count",lines.size()},{"provisional_station_groups",station_map.size()},{"reviewed_mapping_groups",groupinfo.size()},{"warnings",warnings},{"lines",line_summary},{"candidate_pairs",candidates},{"caution","Adaylar birleştirme veya aktarma değildir; sıra bilgisi dallanma ve işletme yönü için yeterli değildir."}};
    return {catalog,review};
}
}
