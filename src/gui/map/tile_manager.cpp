#include "tile_manager.hpp"
#include "nlohmann/json.hpp"
#include <curl/curl.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <system_error>
#include <ctime>
#include <cctype>

namespace fs = std::filesystem;
using json = nlohmann::json;
namespace rotaist::gui {
std::vector<TilePlacement> visible_tiles(const geo::Viewport& v) {
    std::vector<TilePlacement> out;
    if(v.width<=0 || v.height<=0 || !std::isfinite(v.center.x) || !std::isfinite(v.center.y)) return out;
    const int z=std::clamp((int)std::floor(v.zoom),0,20), n=1<<z;
    const double size=v.scale()/n;
    const double left=(v.center.x-v.width/(2*v.scale()))*n;
    const double top=(v.center.y-v.height/(2*v.scale()))*n;
    const int x0=std::max(0,(int)std::floor(left)), x1=std::min(n-1,(int)std::floor(left+v.width/size));
    const int y0=std::max(0,(int)std::floor(top)), y1=std::min(n-1,(int)std::floor(top+v.height/size));
    for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x)
        out.push_back({{z,x,y},(x-left)*size,(y-top)*size,size});
    std::stable_sort(out.begin(),out.end(),[&](const auto& a,const auto& b){
        auto d=[&](const auto& p){double x=p.x+p.size/2-v.width/2,y=p.y+p.size/2-v.height/2;return x*x+y*y;};return d(a)<d(b);});
    if(out.size()>256)out.resize(256); // hard bound on simultaneously visible tiles
    return out;
}
namespace {
struct Response { std::vector<unsigned char> body; std::map<std::string,std::string> headers; };
size_t write_cb(char* p,size_t s,size_t n,void* u) {auto& v=static_cast<Response*>(u)->body; size_t len=s*n; if(len>2097152 || v.size()+len>2097152)return 0;v.insert(v.end(),p,p+len);return len;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t"), b=s.find_last_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,b-a+1);}
size_t header_cb(char* p,size_t s,size_t n,void* u){size_t len=s*n;std::string line(p,len);auto k=line.find(':');if(k!=std::string::npos){std::string key=line.substr(0,k);std::transform(key.begin(),key.end(),key.begin(),[](unsigned char c){return (char)std::tolower(c);});static_cast<Response*>(u)->headers[key]=trim(line.substr(k+1));}return len;}
std::string expand(std::string u,TileKey k){for(auto kv:{std::pair<std::string,int>{"{z}",k.z},{"{x}",k.x},{"{y}",k.y}}){auto p=u.find(kv.first);if(p==std::string::npos)return {};u.replace(p,kv.first.size(),std::to_string(kv.second));}return u;}
std::string provider_hash(const std::string& s){unsigned long long h=14695981039346656037ull;for(unsigned char c:s){h^=c;h*=1099511628211ull;}std::ostringstream o;o<<std::hex<<h;return o.str();}
std::vector<unsigned char> read_bytes(const fs::path& p){std::ifstream f(p,std::ios::binary|std::ios::ate);if(!f)return {};auto len=f.tellg();if(len<=0 || len>2097152)return {};std::vector<unsigned char> bytes((std::size_t)len);f.seekg(0);if(!f.read((char*)bytes.data(),len))return {};return bytes;}
bool decode(const std::vector<unsigned char>& b,sf::Image& im){return !b.empty() && im.loadFromMemory(b.data(),b.size()) && im.getSize()==sf::Vector2u(256,256);}
std::time_t expiry(const Response& r,std::time_t now){
    auto it=r.headers.find("cache-control");
    if(it!=r.headers.end()) {std::string c=it->second;std::transform(c.begin(),c.end(),c.begin(),[](unsigned char x){return (char)std::tolower(x);});if(c.find("no-cache")!=std::string::npos)return now;auto p=c.find("max-age=");if(p!=std::string::npos){try {long age=std::stol(c.substr(p+8)); long elapsed=0;auto a=r.headers.find("age");if(a!=r.headers.end())elapsed=std::max(0L,std::stol(a->second));return now+std::max(0L,age-elapsed);}catch(...) {}}}
    auto e=r.headers.find("expires");if(e!=r.headers.end()){auto t=curl_getdate(e->second.c_str(),nullptr);if(t>=0)return t;}
    return now+7*24*60*60;
}
std::uintmax_t directory_size(const fs::path& root){std::uintmax_t size=0;std::error_code ec; if(!fs::exists(root,ec))return 0;for(fs::recursive_directory_iterator i(root,fs::directory_options::skip_permission_denied,ec),end;i!=end && !ec;i.increment(ec))if(i->is_regular_file(ec))size+=i->file_size(ec);return size;}
}
MapTileManager::MapTileManager(TileConfig c):cfg_(std::move(c)) {curl_global_init(CURL_GLOBAL_DEFAULT);worker_=std::thread(&MapTileManager::worker,this);}
MapTileManager::~MapTileManager(){{std::lock_guard<std::mutex> l(mu_);stopping_=true;queue_.clear();}cv_.notify_all();if(worker_.joinable())worker_.join();}
void MapTileManager::update(const std::vector<TilePlacement>& visible){
    ++frame_;current_.clear();for(const auto& p:visible) current_.insert(p.key);
    std::deque<Result> got; {std::lock_guard<std::mutex> l(mu_);got.swap(results_);for(const auto& r:got) pending_.erase(r.key);
        // Queued but no longer visible requests are discarded; in-flight may complete.
        for(auto it=queue_.begin();it!=queue_.end();) if(!current_.count(*it)){pending_.erase(*it);it=queue_.erase(it);}else ++it;
    }
    for(auto& r:got){if(r.ok){auto& e=textures_[r.key];if(e.texture.loadFromImage(r.image)){e.texture.setSmooth(true);e.last_used=frame_;e.expires=r.expires;e.transient=r.transient;e.stale=r.stale;}else textures_.erase(r.key);retry_.erase(r.key);} else {last_error_=r.error;retry_[r.key]=std::chrono::steady_clock::now()+std::chrono::seconds(15);}}
    for(auto it=textures_.begin();it!=textures_.end();) {
        bool expired=it->second.expires>0 && std::time(nullptr)>=it->second.expires;
        bool left_transient=it->second.transient && !current_.count(it->first);
        if(expired||left_transient) it=textures_.erase(it); else ++it;
    }
    for(const auto& p:visible){auto it=textures_.find(p.key);if(it!=textures_.end()){it->second.last_used=frame_;continue;}
        auto rt=retry_.find(p.key);if(rt!=retry_.end() && std::chrono::steady_clock::now()<rt->second)continue;
        std::lock_guard<std::mutex> l(mu_);if(pending_.insert(p.key).second)queue_.push_back(p.key);
    }
    cv_.notify_one();
    bool all_loaded=!current_.empty(); for(const auto& k:current_)if(!textures_.count(k))all_loaded=false;
    if(all_loaded)last_error_.clear();
    while(textures_.size()>std::max(cfg_.max_textures,current_.size())){auto victim=textures_.end();for(auto it=textures_.begin();it!=textures_.end();++it)if(!current_.count(it->first) && (victim==textures_.end()||it->second.last_used<victim->second.last_used))victim=it;if(victim==textures_.end())break;textures_.erase(victim);}
    for(auto it=retry_.begin();it!=retry_.end();) if(!current_.count(it->first))it=retry_.erase(it);else ++it;
}
const sf::Texture* MapTileManager::texture(TileKey k)const {auto it=textures_.find(k);return it==textures_.end()?nullptr:&it->second.texture;}
std::string MapTileManager::status() const {std::size_t loaded=0,stale=0;for(auto k:current_){auto it=textures_.find(k);if(it!=textures_.end()){++loaded;if(it->second.stale)++stale;}}return std::to_string(loaded)+"/"+std::to_string(current_.size())+" karo"+(cfg_.offline?" · çevrimdışı":"")+(current_.size()>=256?" · karo sınırı: 256":"")+(stale?" · eski önbellek":"")+(last_error_.empty()?"":" · "+last_error_);}
void MapTileManager::worker(){for(;;){TileKey k;{std::unique_lock<std::mutex> l(mu_);cv_.wait(l,[&]{return stopping_||!queue_.empty();});if(stopping_)return;k=queue_.front();queue_.pop_front();}Result r;try { r=load(k); } catch(const std::exception& e) { r.key=k; r.error=std::string("karo hatası: ")+e.what(); } catch(...) {r.key=k;r.error="karo hatası";} int delay=r.retry_seconds; {std::lock_guard<std::mutex> l(mu_);results_.push_back(std::move(r));}
        if(delay>0){std::unique_lock<std::mutex> l(mu_);if(cv_.wait_for(l,std::chrono::seconds(delay),[&]{return stopping_;}))return;}
    }}
MapTileManager::Result MapTileManager::load(TileKey key){
    Result result;result.key=key;
    const auto now=std::time(nullptr);fs::path root=fs::path(cfg_.cache_dir)/provider_hash(cfg_.url);
    fs::path base=root/std::to_string(key.z)/std::to_string(key.x)/std::to_string(key.y);
    fs::path png=base;png+=".png";fs::path meta=base;meta+=".json";
    json m=json::object();try{std::ifstream f(meta);if(f)f>>m;if(!m.is_object())m=json::object();}catch(...){m=json::object();}
    auto bytes=read_bytes(png);sf::Image cached;bool valid=decode(bytes,cached);
    std::time_t expires=m.value("expires",(std::int64_t)0);
    if(valid && now<expires){result.image=std::move(cached);result.ok=true;result.expires=expires;return result;}
    // A stale tile is usable on network failure only if the server explicitly
    // advertised stale-if-error, and did not demand revalidation.
    std::string stored_cc;
    if(m.contains("cache_control") && m["cache_control"].is_string())stored_cc=m["cache_control"].get<std::string>();
    long stale_seconds=0;auto stale_pos=stored_cc.find("stale-if-error=");
    if(stale_pos!=std::string::npos)try{stale_seconds=std::max(0L,std::stol(stored_cc.substr(stale_pos+15)));}catch(...){}
    bool may_stale=valid && expires>0 && now-expires<=stale_seconds && stale_seconds>0 &&
                   stored_cc.find("must-revalidate")==std::string::npos && stored_cc.find("no-cache")==std::string::npos;
    auto use_stale=[&](){result.image=std::move(cached);result.ok=true;result.stale=true;result.transient=true;};
    if(cfg_.offline){if(may_stale)use_stale();else result.error="çevrimdışı / geçerli önbellek yok";return result;}
    const std::string url=expand(cfg_.url,key);
    bool allowed=url.rfind("https://",0)==0 || (cfg_.allow_insecure_localhost && (url.rfind("http://127.0.0.1:",0)==0 || url.rfind("http://localhost:",0)==0));
    if(!allowed){result.error="güvensiz veya geçersiz sağlayıcı URL";return result;}
    CURL* h=curl_easy_init();if(!h){result.error="HTTP başlatılamadı";return result;}
    Response response;curl_slist* headers=nullptr;
    auto etag=m.value("etag",std::string()), modified=m.value("last_modified",std::string());
    if(valid&&!etag.empty() && etag.find_first_of("\r\n")==std::string::npos)headers=curl_slist_append(headers,("If-None-Match: "+etag).c_str());
    if(valid&&!modified.empty() && modified.find_first_of("\r\n")==std::string::npos)headers=curl_slist_append(headers,("If-Modified-Since: "+modified).c_str());
    curl_easy_setopt(h,CURLOPT_URL,url.c_str());curl_easy_setopt(h,CURLOPT_USERAGENT,cfg_.user_agent.c_str());
    curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT_MS,cfg_.connect_timeout_ms);curl_easy_setopt(h,CURLOPT_TIMEOUT_MS,cfg_.total_timeout_ms);
    curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,write_cb);curl_easy_setopt(h,CURLOPT_WRITEDATA,&response);curl_easy_setopt(h,CURLOPT_HEADERFUNCTION,header_cb);curl_easy_setopt(h,CURLOPT_HEADERDATA,&response);curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers);
    auto code=curl_easy_perform(h);long http=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&http);curl_slist_free_all(headers);curl_easy_cleanup(h);
    if(code!=CURLE_OK){if(may_stale)use_stale();else result.error=std::string("HTTP: ")+curl_easy_strerror(code);return result;}
    if(http==304 && valid){
        if(!response.headers.count("cache-control") && m.contains("cache_control") && m["cache_control"].is_string())response.headers["cache-control"]=m["cache_control"].get<std::string>();
        if(!response.headers.count("expires") && m.contains("expires_header") && m["expires_header"].is_string())response.headers["expires"]=m["expires_header"].get<std::string>();
        response.body=bytes;result.image=std::move(cached);}else if(http==200){if(!decode(response.body,result.image)){result.error="bozuk karo görüntüsü";return result;}}else{if(may_stale && http>=500 && http<=599)use_stale();else result.error="HTTP "+std::to_string(http);if(http==429||http==503){result.retry_seconds=60;auto h=response.headers.find("retry-after");if(h!=response.headers.end()){try{result.retry_seconds=(int)std::clamp(std::stol(h->second),60L,900L);}catch(...){}}}return result;}
    result.ok=true;
    std::string cc=response.headers.count("cache-control")?response.headers["cache-control"]:"";std::transform(cc.begin(),cc.end(),cc.begin(),[](unsigned char c){return (char)std::tolower(c);});
    result.expires=expiry(response,now);
    result.transient=cc.find("no-store")!=std::string::npos || cc.find("no-cache")!=std::string::npos || result.expires<=now;
    // Retain a just-delivered non-cacheable image briefly for display, then
    // revalidate if it remains visible, rather than issuing requests each frame.
    auto disk_expires=result.expires;
    if(result.transient)result.expires=now+15;
    if(cc.find("no-store")!=std::string::npos){std::error_code ec;fs::remove(png,ec);fs::remove(meta,ec);return result;}
    json next={{"expires",disk_expires}, {"etag", response.headers.count("etag")?response.headers["etag"]:etag}, {"last_modified",response.headers.count("last-modified")?response.headers["last-modified"]:modified}, {"cache_control",cc}, {"expires_header",response.headers.count("expires")?response.headers["expires"]:""}};
    try {
        // Never evict fresh cached tiles merely to make space; if full, skip writes.
        if(directory_size(fs::path(cfg_.cache_dir))+response.body.size()+1024 > cfg_.max_disk_bytes)return result;
        fs::create_directories(base.parent_path());fs::path tmp=png;tmp+=".tmp";{std::ofstream f(tmp,std::ios::binary|std::ios::trunc);f.write((const char*)response.body.data(),response.body.size());if(!f)return result;}std::error_code ec;fs::remove(png,ec);fs::rename(tmp,png);std::ofstream mf(meta,std::ios::trunc);mf<<next.dump();
    }catch(...){ /* cache unavailable; current tile remains renderable */ }
    return result;
}
}
