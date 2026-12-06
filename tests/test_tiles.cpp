#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "gui/map/tile_manager.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <thread>
#include <chrono>
#if !defined(_WIN32)
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <atomic>
#endif
using namespace rotaist::gui;
namespace fs=std::filesystem;
TEST_CASE("Istanbul tile geometry and viewport") {
    rotaist::geo::Viewport v{rotaist::geo::world_from_wgs84({41.025,28.98}),800,500,11};
    auto t=visible_tiles(v); REQUIRE(!t.empty());
    int x=(int)std::floor(v.center.x*(1<<11)),y=(int)std::floor(v.center.y*(1<<11));
    CHECK(x==1188); CHECK(y==767);
    bool found=false;for(auto p:t)if(p.key.x==x&&p.key.y==y&&p.key.z==11)found=true;CHECK(found);
    rotaist::geo::Point a{211,183}; auto before=v.to_world(a);v.zoom_at(a,14);auto after=v.to_world(a);
    CHECK(before.x==doctest::Approx(after.x));CHECK(before.y==doctest::Approx(after.y));
    auto p=v.to_screen(before);v.pan(20,30);auto q=v.to_screen(before);CHECK(q.x-p.x==doctest::Approx(20));CHECK(q.y-p.y==doctest::Approx(30));
}
#if !defined(_WIN32)
#include <sys/select.h>
struct Mock {
    int sock=-1,port=0; std::thread thread; std::atomic<bool> stop{false};std::atomic<int> calls{0}, conditional{0};std::vector<char> png;
    explicit Mock(const std::vector<char>& b):png(b){
        sock=socket(AF_INET,SOCK_STREAM,0);REQUIRE(sock>=0);int on=1;setsockopt(sock,SOL_SOCKET,SO_REUSEADDR,&on,sizeof on);
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);a.sin_port=0;
        REQUIRE(bind(sock,(sockaddr*)&a,sizeof a)==0);socklen_t n=sizeof a;getsockname(sock,(sockaddr*)&a,&n);port=ntohs(a.sin_port);REQUIRE(listen(sock,16)==0);
        thread=std::thread([this]{while(!stop){fd_set f;FD_ZERO(&f);FD_SET(sock,&f);timeval tv{0,100000};if(select(sock+1,&f,nullptr,nullptr,&tv)<=0)continue;int c=accept(sock,nullptr,nullptr);if(c<0)continue;char buf[4096]={};int n=recv(c,buf,sizeof(buf)-1,0);if(n>0){++calls;std::string req(buf,n);bool slow=req.find("/slow/")!=std::string::npos, bad=req.find("/bad/")!=std::string::npos, error=req.find("/error/")!=std::string::npos;
            bool revalidate=req.find("/revalidate/")!=std::string::npos, nostore=req.find("/nostore/")!=std::string::npos, nocache=req.find("/nocache/")!=std::string::npos;
            bool cond=req.find("If-None-Match: \"mock\"")!=std::string::npos;if(cond)++conditional;
            if(slow)std::this_thread::sleep_for(std::chrono::milliseconds(350));
            std::string body=bad?"not-a-png":std::string(png.begin(),png.end());
            std::string cc=nostore?"no-store":nocache?"no-cache":revalidate?(cond?"max-age=604800":"max-age=0"):"max-age=604800";
            bool not_modified=revalidate&&cond;
            std::string hdr=error?"HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n":(not_modified?"HTTP/1.1 304 Not Modified\r\n":"HTTP/1.1 200 OK\r\n")+std::string("Cache-Control: ")+cc+"\r\nETag: \"mock\"\r\nContent-Length: "+std::to_string(not_modified?0:body.size())+"\r\nConnection: close\r\n\r\n";
            send(c,hdr.data(),hdr.size(),MSG_NOSIGNAL);if(!error&&!not_modified)send(c,body.data(),body.size(),MSG_NOSIGNAL);}close(c);}});
    }
    ~Mock(){stop=true;thread.join();close(sock);}
    std::string url(const char* kind){return "http://127.0.0.1:"+std::to_string(port)+"/"+kind+"/{z}/{x}/{y}.png";}
};
static bool wait_tile(MapTileManager& m,const std::vector<TilePlacement>& v,int ms){auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);while(std::chrono::steady_clock::now()<end){m.update(v);if(m.texture(v[0].key))return true;std::this_thread::sleep_for(std::chrono::milliseconds(10));}return false;}
static std::vector<char> fake_png(){auto p=fs::temp_directory_path()/"rotaist-test-tile.png";sf::Image image;image.create(256,256,sf::Color::Green);REQUIRE(image.saveToFile(p.string()));std::ifstream in(p,std::ios::binary);std::vector<char> b((std::istreambuf_iterator<char>(in)),{});fs::remove(p);return b;}
TEST_CASE("Local mock: duplicate requests, disk cache and offline revisit"){
    Mock server(fake_png());auto cache=fs::temp_directory_path()/"rotaist-test-cache";fs::remove_all(cache);
    TileConfig cfg;cfg.url=server.url("ok");cfg.allow_insecure_localhost=true;cfg.cache_dir=cache.string();
    std::vector<TilePlacement> v{{{11,1188,767},0,0,256}};
    {MapTileManager m(cfg);CHECK(wait_tile(m,v,4000));for(int i=0;i<50;++i)m.update(v);CHECK(server.calls==1);}
    int calls=server.calls;cfg.offline=true;{MapTileManager m(cfg);CHECK(wait_tile(m,v,2000));}CHECK(server.calls==calls);fs::remove_all(cache);
}
TEST_CASE("Local mock: HTTP error, corrupt image and timeout do not produce texture"){
    Mock server(fake_png());auto cache=fs::temp_directory_path()/"rotaist-test-errors";fs::remove_all(cache);
    TileConfig cfg;cfg.allow_insecure_localhost=true;cfg.cache_dir=cache.string();cfg.total_timeout_ms=100;cfg.connect_timeout_ms=100;
    std::vector<TilePlacement> v{{{11,1188,767},0,0,256}};
    for(auto kind:{"error","bad","slow"}){cfg.url=server.url(kind);MapTileManager m(cfg);CHECK_FALSE(wait_tile(m,v,700));CHECK(m.texture(v[0].key)==nullptr);CHECK(m.status().find("karo")!=std::string::npos);}
    fs::remove_all(cache);
}
#endif

#if !defined(_WIN32)
TEST_CASE("Conditional 304, no-cache, no-store and disk bound") {
    Mock server(fake_png());auto cache=fs::temp_directory_path()/"rotaist-test-policies";fs::remove_all(cache);
    TileConfig cfg;cfg.allow_insecure_localhost=true;cfg.cache_dir=cache.string();
    std::vector<TilePlacement> v{{{11,1188,767},0,0,256}};
    cfg.url=server.url("revalidate");{MapTileManager m(cfg);CHECK(wait_tile(m,v,2000));}
    {MapTileManager m(cfg);CHECK(wait_tile(m,v,2000));}CHECK(server.conditional==1);
    int calls=server.calls;cfg.offline=true;{MapTileManager m(cfg);CHECK(wait_tile(m,v,2000));}CHECK(server.calls==calls);
    cfg.offline=false;cfg.url=server.url("nocache");{MapTileManager m(cfg);CHECK(wait_tile(m,v,2000));}
    cfg.offline=true;{MapTileManager m(cfg);CHECK_FALSE(wait_tile(m,v,300));}
    cfg.offline=false;cfg.url=server.url("nostore");{MapTileManager m(cfg);CHECK(wait_tile(m,v,2000));}
    cfg.offline=true;{MapTileManager m(cfg);CHECK_FALSE(wait_tile(m,v,300));}
    cfg.offline=false;cfg.url=server.url("disklimit");cfg.max_disk_bytes=1;{MapTileManager m(cfg);CHECK(wait_tile(m,v,2000));}
    cfg.offline=true;{MapTileManager m(cfg);CHECK_FALSE(wait_tile(m,v,300));}
    fs::remove_all(cache);
}
#endif
