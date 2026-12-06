#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "istanbul/catalog.hpp"
#include "istanbul/dataset.hpp"
#include <limits>
using nlohmann::json;
using rotaist::istanbul::audit_catalog;
static json record(int id,const char* name,const char* line,int order,double lat=41.0,double lon=29.0) {
    return {{"source_id",id},{"name",name},{"line_code",line},{"order",order},{"latitude",lat},{"longitude",lon},{"functional_code","F"}};
}
static json source(){return {{"schema","rotaist.metro_station_records.v1"},{"records",json::array({record(1,"Levent","M2",2),record(2,"Levent","M6",1),record(3,"Göztepe Mahallesi","M7",3,41.05,28.85),record(4,"Göztepe","M4",1,40.99,29.05)})}};}
static json mapping(){return {{"schema","rotaist.station_mapping.v1"},{"groups",json::array()}};}
static json verified_group(){return {{"station_id","levent-verified"},{"canonical_name","Levent"},{"source_ids",json::array({1,2})},{"evidence_url","https://example.org/source"},{"review_status","human_verified"}};}
TEST_CASE("Name and distance only generate candidates, not merges or transfers") {
    auto r=audit_catalog(source(),mapping());
    CHECK(r.catalog["routing_ready"]==false);CHECK(r.catalog["stations"].size()==4);
    CHECK(r.catalog["line_stations"].size()==4);CHECK(r.review["candidate_pairs"].size()>=1);
    CHECK(r.review["candidate_pairs"][0]["status"]=="review_only_not_a_transfer");
    bool a=false,b=false;for(const auto& s:r.catalog["stations"]){if(s["canonical_name"]=="Göztepe")a=true;if(s["canonical_name"]=="Göztepe Mahallesi")b=true;}CHECK(a);CHECK(b);
}
TEST_CASE("Only explicitly reviewed mappings merge and invalid mappings fail") {
    auto m=mapping();m["groups"].push_back(verified_group());auto r=audit_catalog(source(),m);CHECK(r.catalog["stations"].size()==3);
    CHECK(r.review["reviewed_mapping_groups"]==1);
    m["groups"][0]["review_status"]="candidate";CHECK_THROWS(audit_catalog(source(),m));
    m["groups"][0]=verified_group();m["groups"][0]["evidence_url"]="";CHECK_THROWS(audit_catalog(source(),m));
    m["groups"][0]=verified_group();m["groups"][0]["source_ids"].push_back(999);CHECK_THROWS(audit_catalog(source(),m));
    m["groups"][0]=verified_group();m["groups"].push_back(verified_group());CHECK_THROWS(audit_catalog(source(),m));
}
TEST_CASE("Duplicate identifiers and invalid coordinates are rejected") {
    auto s=source();s["records"][1]["source_id"]=1;CHECK_THROWS(audit_catalog(s,mapping()));
    s=source();s["records"][1]["latitude"]=91;CHECK_THROWS(audit_catalog(s,mapping()));
    s=source();s["records"][1]["order"]=0;CHECK_THROWS(audit_catalog(s,mapping()));
}
TEST_CASE("Sequences sorted, duplicate orders and gaps are flagged") {
    auto s=source();s["records"].push_back(record(5,"Son","M2",5));s["records"].push_back(record(6,"Aynı sıra","M2",2));
    auto r=audit_catalog(s,mapping());bool got=false;for(const auto& l:r.review["lines"])if(l["line_code"]=="M2"){got=true;CHECK_FALSE(l["gaps"].empty());CHECK_FALSE(l["duplicate_orders"].empty());}CHECK(got);
    int last=0;for(const auto& m:r.catalog["line_stations"])if(m["line_id"]=="M2"){int x=m["sequence_order"];CHECK(x>=last);last=x;}
}
TEST_CASE("Out of Istanbul coordinate is review warning not silent rejection") {
    auto s=source();s["records"][0]["latitude"]=39.0;auto r=audit_catalog(s,mapping());CHECK(r.review["warnings"].size()==1);
}

TEST_CASE("M2 shuttle source order is never treated as a validated route") {
    auto s=source();s["records"].push_back(record(10,"Sanayi Mahallesi","M2",11));s["records"].push_back(record(11,"Seyrantepe","M2",12));
    auto r=audit_catalog(s,mapping());bool found=false;
    for(const auto& w:r.review["warnings"])if(w["type"]=="known_branch_requires_review")found=true;
    CHECK(found); CHECK(r.catalog["routing_ready"]==false);
}

TEST_CASE("Prepared M2 patterns split shuttle and remain review-only") {
 auto s=source();s["records"].push_back(record(10,"Sanayi Mahallesi","M2",11));s["records"].push_back(record(11,"Seyrantepe","M2",12));s["records"].push_back(record(12,"İTÜ-Ayazağa","M2",13));
 auto b=rotaist::istanbul::prepare_review_bundle(s,mapping());
 CHECK(b.patterns["patterns"].size()==2);CHECK(b.transfers["transfers"].size()==1);
 CHECK(b.patterns["patterns"][0]["stations"]==json::array({"src:1","src:10","src:12"}));
 CHECK(b.patterns["patterns"][1]["stations"]==json::array({"src:10","src:11"}));
 CHECK(b.stations["routing_ready"]==false);CHECK(b.shapes["features"].empty());
 b.transfers["transfers"][0]["station_id"]="invalid";CHECK_THROWS(rotaist::istanbul::validate_review_bundle(b));
}
TEST_CASE("Bundle validator detects bad ids, invalid coordinates and unsafe readiness") {
 auto b=rotaist::istanbul::prepare_review_bundle(source(),mapping());
 b.stations["stations"][0]["latitude"]=91;CHECK_THROWS(rotaist::istanbul::validate_review_bundle(b));
 b=rotaist::istanbul::prepare_review_bundle(source(),mapping());b.lines["routing_ready"]=true;CHECK_THROWS(rotaist::istanbul::validate_review_bundle(b));
 b=rotaist::istanbul::prepare_review_bundle(source(),mapping());b.memberships["memberships"][0]["station_id"]="missing";CHECK_THROWS(rotaist::istanbul::validate_review_bundle(b));
}
