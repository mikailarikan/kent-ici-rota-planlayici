#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "transit/transit.hpp"
#include <cmath>
#include <set>
using namespace rotaist;
using transit::TransitGraph;
static TransitGraph load(){return TransitGraph::load("data/transit");}
TEST_CASE("Operator-backed actual itinerary and explicit interchange edges"){
 auto g=load();auto a=g.find_id("M1B:910860019"),b=g.find_id("M4:7706814160");REQUIRE(a>=0);REQUIRE(b>=0);
 auto r=g.least_stops(a,b);REQUIRE(r.found);CHECK(r.ride_segments==14);CHECK(r.transfers==2);
 CHECK(r.service_point_visits==17);CHECK(r.unique_named_stations==15);
 std::vector<std::string> names;names.push_back(g.stations[a].name);for(auto st:r.steps)names.push_back(g.stations[st.to].name);
 std::vector<std::string> expected={"Esenler","Otogar","Kocatepe","Sağmalcılar","Bayrampaşa-Maltepe","Topkapı-Ulubatlı","Emniyet-Fatih","Aksaray","Yenikapı","Yenikapı","Sirkeci","Üsküdar","Ayrılık Çeşmesi","Ayrılık Çeşmesi","Acıbadem","Ünalan","Göztepe"};CHECK(names==expected);
 int transfers=0;for(auto s:r.steps){const auto&e=g.edges[s.edge];if(e.kind=="transfer"){++transfers;CHECK(e.evidence.find("metro.istanbul")!=std::string::npos);CHECK(e.shape.empty());}else CHECK(e.shape.size()>=2);}CHECK(transfers==2);
 auto mintransfer=g.least_transfers(a,b);CHECK(mintransfer.found);CHECK(mintransfer.transfers==2);CHECK(mintransfer.ride_segments==14);
 auto rev=g.least_stops(b,a);CHECK(rev.found);CHECK(rev.ride_segments==14);CHECK(rev.transfers==2);
 for(auto s:r.steps)CHECK_FALSE(g.least_stops(a,b,s.edge).found);
}
TEST_CASE("Search distinguishes M4, M7 and service context"){
 auto g=load();auto hits=g.search("goztepe");bool m4=false,m7=false;for(auto h:hits){m4|=g.stations[h.station].line=="M4";m7|=g.stations[h.station].line=="M7";}CHECK(m4);CHECK(m7);CHECK_FALSE(g.least_stops(g.find_id("M1B:910860019"),g.find_id("M7:7726686093")).found);
}
TEST_CASE("All OSM points and full geometries fit available map viewport"){
 auto g=load();auto r=g.least_stops(g.find_id("M1B:910860019"),g.find_id("M4:7706814160"));REQUIRE(r.found);std::vector<geo::GeoPoint> points;
 for(auto s:r.steps){points.push_back(g.stations[s.from].point);points.push_back(g.stations[s.to].point);for(auto p:g.edges[s.edge].shape)points.push_back(p);}
 CHECK(points.size()>250);geo::Viewport v{{0,0},880,550,10};REQUIRE(geo::fit_points(v,points,56));for(auto p:points){auto q=v.to_screen(geo::world_from_wgs84(p));CHECK(q.x>=55.99);CHECK(q.x<=824.01);CHECK(q.y>=55.99);CHECK(q.y<=494.01);}
 for(auto s:r.steps){const auto&e=g.edges[s.edge];if(e.kind=="ride"){CHECK(e.shape.front().lat==doctest::Approx(g.stations[e.from].point.lat));CHECK(e.shape.back().lon==doctest::Approx(g.stations[e.to].point.lon));}}
}
TEST_CASE("Fit includes intermediate geometry, not just endpoints"){
 geo::Viewport v{{0,0},600,400,10};std::vector<geo::GeoPoint> pts={{41.00,28.90},{41.00,29.00},{41.08,28.95}};
 REQUIRE(geo::fit_points(v,pts,30));for(auto p:pts){auto q=v.to_screen(geo::world_from_wgs84(p));CHECK(q.x>=29.99);CHECK(q.x<=570.01);CHECK(q.y>=29.99);CHECK(q.y<=370.01);}
}
TEST_CASE("Alternative candidates are deduplicated edge-exclusion probes"){
 auto g=load();auto a=g.find_id("M1B:910860019"),b=g.find_id("M4:7706814160");
 auto selected=g.least_stops(a,b);REQUIRE(selected.found);
 auto alts=g.alternative_candidates(a,b,QueryMode::FewestStops,selected,3);
 std::set<std::string> sigs;for(const auto& r:alts){std::string s;for(const auto& st:r.steps){s+=std::to_string(st.edge);s+=',';}CHECK(sigs.insert(s).second);}
 CHECK(sigs.size()==alts.size());
}
