#include "dataset.hpp"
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
void need(bool v,const std::string& msg){if(!v)throw std::runtime_error(msg);}
json wrap(const char* schema,const char* key,const json& rows){return {{"schema",schema},{"routing_ready",false},{key,rows}};}
}
ReviewBundle prepare_review_bundle(const json& source,const json& mapping){
    auto result=audit_catalog(source,mapping);
    auto& c=result.catalog;
    ReviewBundle b;
    b.stations=wrap("rotaist.review.stations.v1","stations",c.at("stations"));
    b.memberships=wrap("rotaist.review.memberships.v1","memberships",c.at("line_stations"));
    b.review=result.review;
    b.lines=wrap("rotaist.review.lines.v1","lines",json::array());
    b.patterns=wrap("rotaist.review.patterns.v1","patterns",json::array());
    b.transfers=wrap("rotaist.review.transfers.v1","transfers",json::array());
    b.shapes={{"type","FeatureCollection"},{"features",json::array()},{"routing_ready",false},{"note","Geometri kaynağı alınmadı; düz çizgi üretilmedi."}};
    std::map<int,std::string> name_by_source; std::map<int,std::string> sid_by_source;
    for(const auto&r:source.at("records"))name_by_source[r.at("source_id").get<int>()]=r.at("name").get<std::string>();
    for(const auto&m:b.memberships.at("memberships"))sid_by_source[m.at("source_station_id").get<int>()]=m.at("station_id").get<std::string>();
    for(const auto& l:b.review.at("lines")) {
        const auto id=l.at("line_code").get<std::string>();
        std::string mode=id.rfind("TF",0)==0?"teleferik":id.rfind("T",0)==0?"tramvay":id.rfind("F",0)==0?"funikuler":id.rfind("M",0)==0?"metro":"unknown";
        b.lines["lines"].push_back({{"line_id",id},{"operator","Metro İstanbul (kaynak kapsamı)"},{"mode",mode},{"name",nullptr},{"color",nullptr},{"source_membership_count",l.at("memberships")},{"first_station",nullptr},{"last_station",nullptr},{"geometry_status","missing"},{"topology_status","not_validated"},{"source_url",source.value("source_url",std::string())}});
    }
    // These are explicit service patterns, NOT auto-derived edges. The operator's
    // page states that Seyrantepe is a shuttle with a transfer at Sanayi.
    json main=json::array(); int sanayi=0,seyrantepe=0;
    for(const auto& m:b.memberships.at("memberships")) if(m.at("line_id")=="M2") {
        int id=m.at("source_station_id").get<int>(); auto name=rotaist::fold_tr(name_by_source.at(id));
        if(name=="sanayi mahallesi")sanayi=id;
        if(name=="seyrantepe"){seyrantepe=id;continue;}
        main.push_back(m.at("station_id"));
    }
    if(sanayi&&seyrantepe&&main.size()>=2){
        const std::string url="https://www.metro.istanbul/Hatlarimiz/HatDetay?hat=M2";
        b.patterns["patterns"].push_back({{"pattern_id","M2:main"},{"line_id","M2"},{"stations",main},{"status","source_correlated_review_required"},{"evidence_url",url}});
        b.patterns["patterns"].push_back({{"pattern_id","M2:seyrantepe_shuttle"},{"line_id","M2"},{"stations",json::array({sid_by_source.at(sanayi),sid_by_source.at(seyrantepe)})},{"status","source_correlated_review_required"},{"evidence_url",url}});
        b.transfers["transfers"].push_back({{"type","shuttle_platform_change"},{"station_id",sid_by_source.at(sanayi)},{"from_pattern","M2:main"},{"to_pattern","M2:seyrantepe_shuttle"},{"walking_minutes",nullptr},{"accessibility",nullptr},{"status","source_correlated_review_required"},{"source_url",url}});
    } else if(!main.empty()) b.review["warnings"].push_back({{"type","M2_branch_incomplete"},{"note","M2 dalı kurmak için gerekli kaynak adları yok"}});
    b.review["license_status"]=source.value("license_status",std::string("unknown"));
    b.review["source_url"]=source.value("source_url",std::string());
    validate_review_bundle(b); return b;
}
void validate_review_bundle(const ReviewBundle& b){
    for(const json* x:{&b.stations,&b.lines,&b.memberships,&b.patterns,&b.transfers,&b.shapes,&b.review}) need(x->is_object()&&x->contains("routing_ready")&&x->at("routing_ready")==false,"routing_ready mutlaka false olmalı");
    need(b.stations.value("schema","")=="rotaist.review.stations.v1"&&b.lines.value("schema","")=="rotaist.review.lines.v1"&&b.memberships.value("schema","")=="rotaist.review.memberships.v1"&&b.patterns.value("schema","")=="rotaist.review.patterns.v1"&&b.transfers.value("schema","")=="rotaist.review.transfers.v1","Geçersiz şema");
    need(b.shapes.value("type","")=="FeatureCollection"&&b.shapes.at("features").is_array(),"Geçersiz GeoJSON");
    std::set<std::string> stations,lines,patterns;std::set<int> sourceids;
    for(const auto&s:b.stations.at("stations")) {
        auto id=s.at("station_id").get<std::string>();need(!id.empty()&&stations.insert(id).second,"Yinelenen istasyon id");
        double lat=s.at("latitude").get<double>(),lon=s.at("longitude").get<double>();need(std::isfinite(lat)&&std::isfinite(lon)&&std::abs(lat)<=90&&std::abs(lon)<=180,"Geçersiz koordinat");
    }
    for(const auto&l:b.lines.at("lines"))need(lines.insert(l.at("line_id").get<std::string>()).second,"Yinelenen hat id");
    for(const auto&m:b.memberships.at("memberships")){
        need(stations.count(m.at("station_id").get<std::string>())&&lines.count(m.at("line_id").get<std::string>()),"Bilinmeyen üyelik referansı");
        need(sourceids.insert(m.at("source_station_id").get<int>()).second,"Yinelenen kaynak üyelik ID");
        need(m.at("sequence_order").get<int>()>0,"Geçersiz sıra");
    }
    for(const auto&p:b.patterns.at("patterns")){
        need(patterns.insert(p.at("pattern_id").get<std::string>()).second,"Yinelenen pattern id");
        need(lines.count(p.at("line_id").get<std::string>())&&p.at("stations").is_array()&&p.at("stations").size()>=2,"Geçersiz pattern");
        for(const auto&s:p.at("stations"))need(stations.count(s.get<std::string>()),"Bilinmeyen pattern istasyonu");
    }
    for(const auto&t:b.transfers.at("transfers"))need(stations.count(t.at("station_id").get<std::string>())&&patterns.count(t.at("from_pattern").get<std::string>())&&patterns.count(t.at("to_pattern").get<std::string>()),"Geçersiz aktarma referansı");
}
}
