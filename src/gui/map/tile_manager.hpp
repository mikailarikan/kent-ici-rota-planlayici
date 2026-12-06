#pragma once
#include <SFML/Graphics.hpp>
#include <atomic>
#include <chrono>
#include <ctime>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include "../../geo/mercator.hpp"

namespace rotaist::gui {
struct TileKey {
    int z=0,x=0,y=0;
    bool operator<(const TileKey& b) const { if(z!=b.z)return z<b.z; if(x!=b.x)return x<b.x; return y<b.y; }
    bool operator==(const TileKey& b) const {return z==b.z && x==b.x && y==b.y;}
};
struct TilePlacement { TileKey key; double x,y,size; };
std::vector<TilePlacement> visible_tiles(const geo::Viewport& v);
struct TileConfig {
    std::string url = "https://tile.openstreetmap.org/{z}/{x}/{y}.png";
    std::string user_agent = "RotaIST/1.0 (SFML desktop route planner)";
    std::string cache_dir = "tile-cache";
    bool offline = false;
    bool allow_insecure_localhost = false; // test server only
    std::size_t max_disk_bytes = 256u*1024u*1024u;
    std::size_t max_textures = 256;
    long connect_timeout_ms=3000, total_timeout_ms=10000;
};
class MapTileManager {
public:
    explicit MapTileManager(TileConfig cfg);
    ~MapTileManager();
    MapTileManager(const MapTileManager&)=delete;
    MapTileManager& operator=(const MapTileManager&)=delete;
    // Called on render thread. Requests only current viewport; creates textures here.
    void update(const std::vector<TilePlacement>& visible);
    const sf::Texture* texture(TileKey key) const;
    std::string status() const;
private:
    struct Entry { sf::Texture texture; unsigned long long last_used=0; std::time_t expires=0; bool transient=false; bool stale=false; };
    struct Result { TileKey key; sf::Image image; bool ok=false; std::string error; std::time_t expires=0; bool transient=false; bool stale=false; int retry_seconds=0; };
    void worker();
    Result load(TileKey key);
    TileConfig cfg_;
    std::thread worker_;
    std::mutex mu_;
    std::condition_variable cv_;
    bool stopping_=false;
    std::deque<TileKey> queue_;
    std::set<TileKey> pending_;
    std::deque<Result> results_;
    std::map<TileKey,Entry> textures_;
    std::map<TileKey,std::chrono::steady_clock::time_point> retry_;
    std::set<TileKey> current_;
    unsigned long long frame_=0;
    std::string last_error_;
};
}
