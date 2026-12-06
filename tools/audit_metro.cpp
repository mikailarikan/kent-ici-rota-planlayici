#include "istanbul/catalog.hpp"
#include <fstream>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using nlohmann::json;
static json read(const char* path){std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error(std::string("Dosya açılamadı: ")+path);json j;f>>j;return j;}
static void write(const char* path,const json& j){std::ofstream f(path,std::ios::binary|std::ios::trunc);if(!f)throw std::runtime_error(std::string("Dosya yazılamadı: ")+path);f<<j.dump(2)<<'\n';if(!f)throw std::runtime_error("Yazma başarısız");}
int main(int argc,char**argv){
    if(argc!=5){std::cerr<<"Kullanım: rotaist-audit-metro kaynak.json mapping.json katalog.json inceleme.json\n";return 2;}
    try{
        namespace fs=std::filesystem;
        auto norm=[](const char* p){return fs::weakly_canonical(fs::absolute(p));};
        const auto in1=norm(argv[1]),in2=norm(argv[2]),out1=norm(argv[3]),out2=norm(argv[4]);
        if(out1==out2||out1==in1||out1==in2||out2==in1||out2==in2)throw std::runtime_error("Girdi ve çıktı yolları farklı olmalı");
        auto result=rotaist::istanbul::audit_catalog(read(argv[1]),read(argv[2]));write(argv[3],result.catalog);write(argv[4],result.review);
        std::cout<<result.review["source_records"]<<" üyelik, "<<result.review["line_count"]<<" hat, "<<result.review["provisional_station_groups"]<<" geçici grup; fiziksel istasyon sayısı değildir. Rota grafı üretilmedi.\n";
    }catch(const std::exception&e){std::cerr<<"Denetim başarısız: "<<e.what()<<'\n';return 1;}
}
