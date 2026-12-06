#include "real_gui.hpp"
#include "map/osm_map.hpp"
#include "../transit/transit.hpp"
#include "imgui.h"
#include "imgui-SFML.h"
#include <SFML/Graphics.hpp>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <algorithm>
#include <fstream>
namespace rotaist::gui {
namespace {
std::string asset(const char* n){for(const char* p:{"assets/","../assets/","../../assets/","/usr/share/fonts/truetype/dejavu/"}){std::string x=std::string(p)+n;if(std::ifstream(x).good())return x;}return n;}
}
int run_real_gui(int width,int height,const std::string& data,const TileConfig& cfg,bool demo,const std::string& screenshot,int frames){
 transit::TransitGraph graph;try{graph=transit::TransitGraph::load(data+"/transit");}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
 sf::RenderWindow window(sf::VideoMode(width,height),"RotaİST — Gerçek ağ MVP",sf::Style::Default);window.setFramerateLimit(60);
 if(!ImGui::SFML::Init(window))return 1;
 static const ImWchar ranges[]={0x20,0xff,0x100,0x17f,0x2000,0x206f,0x2190,0x21ff,0};auto&io=ImGui::GetIO();io.Fonts->Clear();
 if(!io.Fonts->AddFontFromFileTTF(asset("DejaVuSans.ttf").c_str(),16,nullptr,ranges)){std::cerr<<"Font eksik\n";return 1;}if(!ImGui::SFML::UpdateFontTexture()){std::cerr<<"Font dokusu güncellenemedi\n";return 1;}ImGui::StyleColorsDark();
 sf::Font font;if(!font.loadFromFile(asset("DejaVuSans.ttf")))return 1;OsmMap map(cfg,font,data);map.markers=false;
 transit::Route route;int from=-1,to=-1,mode=0;char from_text[160]="",to_text[160]="";bool fit=false, show_alternatives=false;int focus_leg=-1;
 auto calculate=[&](){route=mode==0?graph.least_stops(from,to):graph.least_transfers(from,to);map.set_route(&graph,route);fit=route.found;show_alternatives=false;};
 if(demo){from=graph.find_id("M1B:910860019");to=graph.find_id("M4:7706814160");std::snprintf(from_text,sizeof(from_text),"Esenler");std::snprintf(to_text,sizeof(to_text),"Göztepe");calculate();}
 sf::Clock clock;int frame=0;while(window.isOpen()){
  sf::Event e{};while(window.pollEvent(e)){ImGui::SFML::ProcessEvent(window,e);if(e.type==sf::Event::Closed)window.close();
   if(e.type==sf::Event::Resized){width=e.size.width;height=e.size.height;window.setView(sf::View(sf::FloatRect(0,0,(float)width,(float)height)));}
   if(!ImGui::GetIO().WantCaptureMouse||e.type==sf::Event::MouseButtonReleased||e.type==sf::Event::LostFocus)map.handle_event(e);
  }
  ImGui::SFML::Update(window,clock.restart());float panel=std::min(390.f,std::max(230.f,width*0.38f));float bottom=std::min(250.f,std::max(150.f,height*0.34f));float mw=std::max(1.f,width-panel),mh=std::max(1.f,height-bottom);map.set_rect(0,0,mw,mh);
  if(fit){map.fit_route();fit=false;}if(focus_leg>=0){map.focus_leg(focus_leg);focus_leg=-1;}
  window.clear(sf::Color(17,24,32));map.draw(window);
  ImGui::SetNextWindowPos({mw,0});ImGui::SetNextWindowSize({panel,mh});ImGui::Begin("##realplan",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
  ImGui::TextUnformatted("ROTAİST · GERÇEK AĞ MVP");ImGui::TextWrapped("Kısıtlı koridor: M1B · Marmaray · M4");ImGui::Separator();
  auto field=[&](const char* label,char* text,int& selection){
   ImGui::TextUnformatted(label);ImGui::SetNextItemWidth(-1);std::string key=std::string("##input")+label;
   if(ImGui::InputText(key.c_str(),text,160)){selection=-1;route={};map.set_route(&graph,route);show_alternatives=false;}
   if(selection<0&&std::strlen(text)>0){auto hits=graph.search(text);int count=0;
    for(int i:hits){ImGui::PushID(i);std::string name=graph.stations[i].name+" · "+graph.stations[i].line;
     if(ImGui::Selectable(name.c_str())){selection=i;std::snprintf(text,160,"%s",graph.stations[i].name.c_str());}ImGui::PopID();if(++count>=6)break;
    }
   }
   if(selection>=0)ImGui::TextDisabled("Seçili: %s · %s",graph.stations[selection].name.c_str(),graph.stations[selection].line.c_str());
  };
  field("NEREDEN",from_text,from);field("NEREYE",to_text,to);
  ImGui::RadioButton("En az durak",&mode,0);ImGui::SameLine();ImGui::RadioButton("En az aktarma",&mode,1);
  if(ImGui::Button("Rota Bul",{-1,35})){if(from>=0&&to>=0)calculate();}
  if(ImGui::Button("Rotaya Sığdır",{-1,30})&&route.found){fit=true;}
  if(ImGui::Button("Alternatif ara",{-1,30})&&route.found){show_alternatives=true;transit::Route best;for(const auto&s:route.steps){auto candidate=mode==0?graph.least_stops(from,to,s.edge):graph.least_transfers(from,to,s.edge);if(candidate.found&&(!best.found||(mode==0?candidate.stops<best.stops:candidate.transfers<best.transfers)))best=candidate;}if(best.found){route=best;map.set_route(&graph,route);fit=true;show_alternatives=false;}}
  if(show_alternatives)ImGui::TextWrapped("Bu kısıtlı ağda alternatif rota bulunamadı.");
  if(route.found)ImGui::Text("%d durak · %d aktarma",route.stops,route.transfers);
  else if(from>=0&&to>=0)ImGui::TextWrapped("Henüz rota yok veya bu kısıtlı ağda bağlantı bulunamadı.");
  ImGui::TextWrapped("Süre, bekleme ve tarife bilinmiyor. Canlı işletme durumu yok.");ImGui::TextWrapped("OSM ray geometrisi: karşı yönde şematik; aktarma yolu gösterilmiyor.");
  ImGui::End();
  ImGui::SetNextWindowPos({0,mh});ImGui::SetNextWindowSize({(float)width,bottom});ImGui::Begin("##itinerary",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
  ImGui::TextUnformatted("GÜZERGÂH · Bir bacağa tıklayarak haritada vurgulayın");ImGui::Separator();
  if(!route.found)ImGui::TextDisabled("Durak seçip Rota Bul'a basın.");
  else {for(int i=0;i<(int)route.steps.size();){const auto&st=route.steps[i];const auto&e=graph.edges[st.edge];if(e.kind=="transfer"){
    std::string label="Aktarma · "+graph.stations[st.from].name+" · "+graph.stations[st.from].line+" → "+graph.stations[st.to].line+" · süre bilinmiyor";
    ImGui::PushID(i);if(ImGui::Selectable(label.c_str()))focus_leg=i;ImGui::PopID();++i;continue;}
   int j=i;while(j+1<(int)route.steps.size()&&graph.edges[route.steps[j+1].edge].kind=="ride"&&graph.edges[route.steps[j+1].edge].line==e.line)++j;
   std::string label=e.line+" · "+graph.stations[st.from].name+" → "+graph.stations[route.steps[j].to].name+" · "+std::to_string(j-i+1)+" durak · süre bilinmiyor";
   ImGui::PushID(i);if(ImGui::Selectable(label.c_str()))focus_leg=i;ImGui::PopID();
   std::string stops="Duraklar: "+graph.stations[st.from].name;
   for(int k=i;k<=j;++k)stops+=" → "+graph.stations[route.steps[k].to].name;
   ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.65f,.70f,.75f,1.f));ImGui::TextWrapped("%s",stops.c_str());ImGui::PopStyleColor();i=j+1;
  }}ImGui::End();
  ImGui::SFML::Render(window);window.display();++frame;
  if(!screenshot.empty()&&frames>0&&frame>=frames){sf::Texture tex;tex.create(window.getSize().x,window.getSize().y);tex.update(window);if(!tex.copyToImage().saveToFile(screenshot))std::cerr<<"Screenshot yazılamadı\n";window.close();}
 }
 ImGui::SFML::Shutdown();return 0;
}
}
