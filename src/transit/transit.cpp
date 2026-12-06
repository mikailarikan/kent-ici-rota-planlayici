#include "transit.hpp"
#include "nlohmann/json.hpp"
#include "../core/types.hpp"
#include "../ds/queue.hpp"
#include "../ds/stack.hpp"
#include "../ds/min_heap.hpp"
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <cmath>
#include <algorithm>
using nlohmann::json;
namespace rotaist::transit {
namespace {
json read(const std::string&p){std::ifstream f(p);if(!f)throw std::runtime_error("Gerçek ağ dosyası açılamadı: "+p);json j;f>>j;return j;}
void require(bool v,const std::string& s){if(!v)throw std::runtime_error(s);}
}
TransitGraph TransitGraph::load(const std::string& dir){
 auto data=read(dir+"/mvp.json"),geojson=read(dir+"/route_shapes.geojson");
 require(data.value("schema","")=="rotaist.transit.mvp.v1","Gerçek ağ şeması yanlış");require(geojson.value("type","")=="FeatureCollection","GeoJSON geçersiz");
 TransitGraph g;std::map<std::string,int> index;std::map<std::string,std::vector<geo::GeoPoint>> shapes;
 for(const auto& f:geojson.at("features")){
  auto id=f.at("properties").at("id").get<std::string>();require(!shapes.count(id),"Yinelenen geometri ID");require(f.at("geometry").at("type")=="LineString","LineString bekleniyor");
  std::vector<geo::GeoPoint> p;for(const auto& c:f.at("geometry").at("coordinates")){require(c.is_array()&&c.size()>=2,"Koordinat eksik");geo::GeoPoint x{c.at(1).get<double>(),c.at(0).get<double>()};geo::world_from_wgs84(x);p.push_back(x);}require(p.size()>=2,"Geometri eksik");shapes[id]=p;
 }
 for(const auto& s:data.at("stations")){
  Station st;st.id=s.at("id").get<std::string>();st.name=s.at("name").get<std::string>();st.line=s.at("line").get<std::string>();st.source=s.at("source_url").get<std::string>();st.osm_id=s.at("osm_id").get<long long>();st.point={s.at("lat").get<double>(),s.at("lon").get<double>()};geo::world_from_wgs84(st.point);
  require(!st.id.empty()&&!st.name.empty()&&st.osm_id>0&&st.source.rfind("https://www.openstreetmap.org/",0)==0&&!index.count(st.id),"Geçersiz istasyon");index[st.id]=(int)g.stations.size();g.stations.push_back(st);
 }
 std::set<std::string> ids;g.adjacency.resize(g.stations.size());
 for(const auto& e:data.at("edges")){
  Edge x;x.id=e.at("id").get<std::string>();x.kind=e.at("kind").get<std::string>();x.line=e.at("line").is_null()?"":e.at("line").get<std::string>();x.evidence=e.at("evidence_url").get<std::string>();x.bidirectional=e.at("bidirectional").get<bool>();
  auto a=e.at("from").get<std::string>(),b=e.at("to").get<std::string>();require(index.count(a)&&index.count(b)&&a!=b&&ids.insert(x.id).second,"Geçersiz kenar");x.from=index[a];x.to=index[b];require(x.evidence.rfind("https://",0)==0,"Kanıtsız kenar");
  require(x.kind=="ride"||x.kind=="transfer","Bilinmeyen kenar türü");
  if(x.kind=="ride") {auto id=e.at("geometry_id").get<std::string>();require(shapes.count(id)&&x.line==g.stations[x.from].line&&x.line==g.stations[x.to].line,"Sürüş geometrisi/hat uyuşmuyor");x.shape=shapes[id];
   auto near=[](geo::GeoPoint a,geo::GeoPoint b){return std::abs(a.lat-b.lat)<0.00002&&std::abs(a.lon-b.lon)<0.00002;};
   require(near(x.shape.front(),g.stations[x.from].point)&&near(x.shape.back(),g.stations[x.to].point),"Sürüş geometrisi uçları istasyonlarla uyuşmuyor");
  }
  else require(e.at("geometry_id").is_null(),"Aktarma geometrisi doğrulanmadı");
  int ei=(int)g.edges.size();g.edges.push_back(x);g.adjacency[x.from].push_back(ei);if(x.bidirectional)g.adjacency[x.to].push_back(ei);
 }
 return g;
}
int TransitGraph::find_id(const std::string&id) const{for(std::size_t i=0;i<stations.size();++i)if(stations[i].id==id)return (int)i;return -1;}
std::vector<int> TransitGraph::search(const std::string& q) const {std::vector<int> out;auto folded=fold_tr(q);if(folded.empty())return out;for(std::size_t i=0;i<stations.size();++i)if(fold_tr(stations[i].name).find(folded)!=std::string::npos)out.push_back((int)i);return out;}
Route TransitGraph::least_stops(int a,int b,int excluded) const{return route(a,b,false,excluded);}
Route TransitGraph::least_transfers(int a,int b,int excluded) const{return route(a,b,true,excluded);}
Route TransitGraph::route(int start,int goal,bool transfers_first,int excluded)const{
 Route result;int n=(int)stations.size();if(start<0||goal<0||start>=n||goal>=n)return result;
 const long long INF=std::numeric_limits<long long>::max()/4;std::vector<long long> d(n,INF);std::vector<int> parent(n,-1),edge(n,-1);d[start]=0;
 auto visit=[&](int u,auto enqueue){for(int id:adjacency[u]){if(id==excluded)continue;const auto&e=edges[id];int v=e.from==u?e.to:e.from;if(e.from!=u&&!e.bidirectional)continue;
  // Lexicographic optimization using a multiplier larger than any simple path.
  long long weight=transfers_first?(e.kind=="transfer"?n+1:1):(e.kind=="ride"?1:0);
  if(d[u]+weight<d[v]){d[v]=d[u]+weight;parent[v]=u;edge[v]=id;enqueue(v,d[v]);}}
 };
 if(transfers_first){using Item=std::pair<long long,int>;ds::MinHeap<Item> heap;heap.push({0,start});while(!heap.empty()){auto [cost,u]=heap.pop();if(cost!=d[u])continue;visit(u,[&](int v,long long c){heap.push({c,v});});}}
 else { // Queue-based 0/1 BFS relaxation: transfer costs zero, ride costs one.
  ds::Queue<int> q;std::vector<bool> queued(n,false);q.enqueue(start);queued[start]=true;
  while(!q.empty()){int u=q.dequeue();queued[u]=false;visit(u,[&](int v,long long){if(!queued[v]){q.enqueue(v);queued[v]=true;}});}
 }
 if(d[goal]==INF)return result;
 result.found=true;ds::Stack<Step> stack;
 for(int v=goal;v!=start;v=parent[v]){if(v<0||parent[v]<0)throw std::runtime_error("Graf parent zinciri hatalı");stack.push({edge[v],parent[v],v});}
 while(!stack.empty()){auto s=stack.pop();result.steps.push_back(s);if(edges[s.edge].kind=="ride")++result.stops;else ++result.transfers;}
 return result;
}
}
