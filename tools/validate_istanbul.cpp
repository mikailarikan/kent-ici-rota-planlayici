#include "istanbul/dataset.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
using nlohmann::json; namespace fs=std::filesystem;
static json read(const fs::path& p){std::ifstream f(p);if(!f)throw std::runtime_error("Açılamadı: "+p.string());json j;f>>j;return j;}
int main(int argc,char**argv){if(argc!=2){std::cerr<<"Kullanım: rotaist-validate-istanbul çıktı_dizini\n";return 2;}try{
 fs::path d=argv[1];rotaist::istanbul::ReviewBundle b{read(d/"stations.json"),read(d/"lines.json"),read(d/"line_stations.json"),read(d/"line_patterns.json"),read(d/"transfers.json"),read(d/"route_shapes.geojson"),read(d/"review_required.json")};
 rotaist::istanbul::validate_review_bundle(b);std::cout<<"Yapısal denetim başarılı; rota, kaynak lisansı, güncellik ve insan onayı doğrulanmış DEĞİL.\n";
 }catch(const std::exception&e){std::cerr<<"Denetim hatası: "<<e.what()<<'\n';return 1;}}
