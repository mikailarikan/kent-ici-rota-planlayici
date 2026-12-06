#include "istanbul/dataset.hpp"
#include "nlohmann/json.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using json=nlohmann::json; namespace fs=std::filesystem;
static json read(const char* p){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error(std::string("Açılamadı: ")+p);json j;f>>j;return j;}
static void write(const fs::path&p,const json&j){std::ofstream f(p,std::ios::binary|std::ios::trunc);if(!f)throw std::runtime_error("Yazılamadı: "+p.string());f<<j.dump(2)<<'\n';if(!f)throw std::runtime_error("Yazım hatası: "+p.string());}
int main(int argc,char**argv){if(argc!=4){std::cerr<<"Kullanım: rotaist-prepare-istanbul kaynak.json mapping.json çıktı_dizini\n";return 2;}try{
    auto b=rotaist::istanbul::prepare_review_bundle(read(argv[1]),read(argv[2]));fs::path dir=argv[3];
    // Do not overwrite either input if the caller chooses its directory.
    for(auto name:{"stations.json","lines.json","line_stations.json","line_patterns.json","transfers.json","route_shapes.geojson","review_required.json"}){
        auto out=fs::weakly_canonical(fs::absolute(dir/name));
        if(out==fs::weakly_canonical(fs::absolute(argv[1]))||out==fs::weakly_canonical(fs::absolute(argv[2])))throw std::runtime_error("Çıktı girdi dosyasıyla çakışıyor");
    }
    fs::create_directories(dir);write(dir/"stations.json",b.stations);write(dir/"lines.json",b.lines);write(dir/"line_stations.json",b.memberships);write(dir/"line_patterns.json",b.patterns);write(dir/"transfers.json",b.transfers);write(dir/"route_shapes.geojson",b.shapes);write(dir/"review_required.json",b.review);
    std::cout<<b.stations.at("stations").size()<<" geçici grup, "<<b.memberships.at("memberships").size()<<" üyelik; ROUTING READY: FALSE\n";
    std::cout<<"Lisansı doğrulanmamış kaynaktan türetilmiş dosyaları yeniden dağıtmayın.\n";
}catch(const std::exception&e){std::cerr<<"Hazırlama başarısız: "<<e.what()<<'\n';return 1;}}
