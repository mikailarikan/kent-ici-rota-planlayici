#include "osm_map.hpp"
#include "nlohmann/json.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
namespace rotaist::gui {
OsmMap::OsmMap(TileConfig cfg,const sf::Font& font,const std::string& data):is_osm_(cfg.url.rfind("https://tile.openstreetmap.org/",0)==0),tiles_(std::move(cfg)),font_(font){
    reset();
    try {std::ifstream f(data+"/geodata/metro_station_records.json");nlohmann::json j;f>>j;
        if(j.value("schema",std::string())=="rotaist.metro_station_records.v1")for(auto& s:j.at("records")){
            double lat=s.at("latitude").get<double>(),lon=s.at("longitude").get<double>();
            if(lat>=-90&&lat<=90&&lon>=-180&&lon<=180) stations_.push_back({geo::world_from_wgs84({lat,lon})});
        }
    }catch(...){stations_.clear();}
}
void OsmMap::set_rect(float x,float y,float w,float h){x_=x;y_=y;w_=std::max(1.f,w);h_=std::max(1.f,h);view_.width=w_;view_.height=h_;}
void OsmMap::reset(){center_on(41.025,28.98,11);}
void OsmMap::center_on(double lat,double lon,double z){view_.center=geo::world_from_wgs84({lat,lon});view_.zoom=std::clamp(z,2.,19.);view_.width=w_;view_.height=h_;}
void OsmMap::set_route(const transit::TransitGraph* graph,const transit::Route& route){route_graph_=graph;route_=route;selected_edge_=-1;selected_leg_.clear();}
void OsmMap::fit_route(int edge_id){
    if(!route_graph_||!route_.found)return;
    std::vector<geo::GeoPoint> points;
    for(const auto& step:route_.steps){if(edge_id>=0&&edge_id!=step.edge)continue;const auto& e=route_graph_->edges[step.edge];
        points.push_back(route_graph_->stations[step.from].point);points.push_back(route_graph_->stations[step.to].point);
        for(auto p:e.shape)points.push_back(p);
    }
    geo::fit_points(view_,points,56);
}
void OsmMap::focus_leg(int step_index){
    selected_leg_.clear();if(!route_graph_||step_index<0||step_index>=(int)route_.steps.size())return;
    const auto& selected=route_graph_->edges[route_.steps[step_index].edge];int a=step_index,b=step_index;
    if(selected.kind=="ride"){
        while(a>0 && route_graph_->edges[route_.steps[a-1].edge].kind=="ride" && route_graph_->edges[route_.steps[a-1].edge].line==selected.line)--a;
        while(b+1<(int)route_.steps.size() && route_graph_->edges[route_.steps[b+1].edge].kind=="ride" && route_graph_->edges[route_.steps[b+1].edge].line==selected.line)++b;
    }
    std::vector<geo::GeoPoint> pts;
    for(int i=a;i<=b;++i){const auto& step=route_.steps[i];selected_leg_.push_back(step.edge);pts.push_back(route_graph_->stations[step.from].point);pts.push_back(route_graph_->stations[step.to].point);for(auto p:route_graph_->edges[step.edge].shape)pts.push_back(p);}
    geo::fit_points(view_,pts,56);
}
void OsmMap::handle_event(const sf::Event& e){
    auto inside=[&](int x,int y){return x>=x_ && x<x_+w_ && y>=y_ && y<y_+h_;};
    if(e.type==sf::Event::MouseButtonPressed && e.mouseButton.button==sf::Mouse::Left && inside(e.mouseButton.x,e.mouseButton.y)){
        pressed_=true;last_={e.mouseButton.x,e.mouseButton.y};
    } else if(e.type==sf::Event::MouseButtonReleased && e.mouseButton.button==sf::Mouse::Left)pressed_=false;
    else if(e.type==sf::Event::MouseMoved && pressed_){sf::Vector2i now(e.mouseMove.x,e.mouseMove.y);view_.pan(now.x-last_.x,now.y-last_.y);last_=now;view_.center.x=std::clamp(view_.center.x,0.,1.);view_.center.y=std::clamp(view_.center.y,0.,1.);}
    else if(e.type==sf::Event::MouseWheelScrolled && inside(e.mouseWheelScroll.x,e.mouseWheelScroll.y)){
        view_.zoom_at({e.mouseWheelScroll.x-x_,e.mouseWheelScroll.y-y_},std::clamp(view_.zoom+e.mouseWheelScroll.delta,2.,19.));
        view_.center.x=std::clamp(view_.center.x,0.,1.);view_.center.y=std::clamp(view_.center.y,0.,1.);
    }
    if(e.type==sf::Event::LostFocus)pressed_=false;
}
void OsmMap::draw(sf::RenderTarget& t){
    auto placements=visible_tiles(view_);tiles_.update(placements);
    const sf::View old=t.getView();auto sz=t.getSize();
    sf::View clip(sf::FloatRect(0,0,w_,h_));clip.setViewport(sf::FloatRect(x_/sz.x,y_/sz.y,w_/sz.x,h_/sz.y));t.setView(clip);
    sf::RectangleShape bg({w_,h_});bg.setFillColor(sf::Color(218,224,221));t.draw(bg);
    for(const auto& p:placements){
        if(const sf::Texture* tex=tiles_.texture(p.key)){sf::Sprite sprite(*tex);sprite.setPosition((float)p.x,(float)p.y);sprite.setScale((float)p.size/256,(float)p.size/256);t.draw(sprite);}
        else {sf::RectangleShape box({(float)p.size-1,(float)p.size-1});box.setPosition((float)p.x,(float)p.y);box.setFillColor(sf::Color(208,216,214));box.setOutlineThickness(1);box.setOutlineColor(sf::Color(192,201,199));t.draw(box);}
    }
    if(markers && view_.zoom>=11){
        for(const auto& m:stations_){auto p=view_.to_screen(m.world);if(p.x<0||p.y<0||p.x>w_||p.y>h_)continue;sf::CircleShape c(3.f);c.setOrigin(3,3);c.setPosition((float)p.x,(float)p.y);c.setFillColor(sf::Color(110,65,185,180));c.setOutlineColor(sf::Color::White);c.setOutlineThickness(1);t.draw(c);}
    }
    if(route_graph_ && route_.found){
        auto pixel=[&](geo::GeoPoint gp){auto p=view_.to_screen(geo::world_from_wgs84(gp));return sf::Vector2f((float)p.x,(float)p.y);};
        for(const auto& step:route_.steps){const auto& e=route_graph_->edges[step.edge];if(e.kind!="ride")continue;
            sf::Color color=e.line=="M1B"?sf::Color(230,48,52):e.line=="M4"?sf::Color(231,45,120):sf::Color(0,120,180);
            for(std::size_t i=1;i<e.shape.size();++i){auto a=pixel(e.shape[i-1]),b=pixel(e.shape[i]);float dx=b.x-a.x,dy=b.y-a.y;float len=std::sqrt(dx*dx+dy*dy);if(len<0.01f)continue;
                sf::RectangleShape line({len,(selected_edge_==step.edge||std::find(selected_leg_.begin(),selected_leg_.end(),step.edge)!=selected_leg_.end())?9.f:6.f});line.setOrigin(0,line.getSize().y/2);line.setPosition(a);line.setRotation(std::atan2(dy,dx)*180.f/3.14159265f);line.setFillColor(color);t.draw(line);
            }
        }
        for(const auto& step:route_.steps){
            for(int index:{step.from,step.to}){auto p=pixel(route_graph_->stations[index].point);sf::CircleShape c(4.f);c.setOrigin(4,4);c.setPosition(p);c.setFillColor(sf::Color::White);c.setOutlineColor(sf::Color(30,35,42));c.setOutlineThickness(1.5f);t.draw(c);}
            if(route_graph_->edges[step.edge].kind=="transfer")for(int index:{step.from,step.to}){auto p=pixel(route_graph_->stations[index].point);sf::CircleShape c(7.f,4);c.setOrigin(7,7);c.setPosition(p);c.setRotation(45);c.setFillColor(sf::Color(255,168,30));c.setOutlineColor(sf::Color::White);c.setOutlineThickness(1);t.draw(c);}
        }
        if(!route_.steps.empty()) for(int which=0;which<2;++which){int index=which?route_.steps.back().to:route_.steps.front().from;auto p=pixel(route_graph_->stations[index].point);sf::CircleShape c(9.f);c.setOrigin(9,9);c.setPosition(p);c.setFillColor(which?sf::Color(215,45,50):sf::Color(30,170,95));c.setOutlineColor(sf::Color::White);c.setOutlineThickness(2);t.draw(c);}
    }
    // Always visible over the actual map, not hidden behind controls/panel.
    sf::Text text("",font_,13);
    const std::string attribution=is_osm_ ? "© OpenStreetMap contributors" : "Özel karo sağlayıcısı — test/yapılandırma";
    text.setString(sf::String::fromUtf8(attribution.begin(),attribution.end()));
    text.setFillColor(sf::Color(20,25,25));text.setPosition(5,std::max(0.f,h_-37));
    const std::string link_text=is_osm_ ? "https://www.openstreetmap.org/copyright" : "Sağlayıcı lisans koşullarını kontrol edin";
    sf::Text link(sf::String::fromUtf8(link_text.begin(),link_text.end()),font_,11);
    link.setFillColor(sf::Color(40,65,95));link.setPosition(5,std::max(0.f,h_-18));
    sf::RectangleShape a({std::min(w_,std::max(text.getLocalBounds().width,link.getLocalBounds().width)+12),37});a.setPosition(0,std::max(0.f,h_-37));a.setFillColor(sf::Color(255,255,255,230));t.draw(a);t.draw(text);t.draw(link);
    t.setView(old);
}
}
