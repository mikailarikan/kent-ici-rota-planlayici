#pragma once
#include "../geo/mercator.hpp"
#include <string>
#include <vector>
namespace rotaist::transit {
struct Station { std::string id,name,line,source; long long osm_id=0; geo::GeoPoint point{}; };
struct Edge { std::string id,line,kind,evidence; int from=-1,to=-1; bool bidirectional=false; std::vector<geo::GeoPoint> shape; };
struct Step {int edge=-1,from=-1,to=-1;};
struct Route {bool found=false; int stops=0,transfers=0; std::vector<Step> steps;};
class TransitGraph {
public:
 static TransitGraph load(const std::string& directory);
 std::vector<Station> stations; std::vector<Edge> edges;
 std::vector<int> search(const std::string& text) const;
 int find_id(const std::string& id) const;
 Route least_stops(int from,int to,int excluded_edge=-1) const;
 Route least_transfers(int from,int to,int excluded_edge=-1) const;
private:
 std::vector<std::vector<int>> adjacency;
 Route route(int from,int to,bool transfers_first,int excluded_edge) const;
};
}
