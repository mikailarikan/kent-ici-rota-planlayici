// Web Mercator helpers: WGS84 degrees -> unit world -> viewport pixels.
// This module is independent of the legacy schematic x/y map.
#pragma once
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace rotaist::geo {
constexpr double max_lat = 85.0511287798066;
constexpr double pi = 3.14159265358979323846;
struct GeoPoint { double lat, lon; };
struct Point { double x, y; };
inline Point world_from_wgs84(GeoPoint p) {
    if (!std::isfinite(p.lat) || !std::isfinite(p.lon) || p.lat < -90 || p.lat > 90 || p.lon < -180 || p.lon > 180)
        throw std::invalid_argument("Invalid WGS84 coordinate");
    const double lat = std::max(-max_lat, std::min(max_lat, p.lat)) * pi / 180.0;
    return {(p.lon + 180.0) / 360.0, (1.0 - std::asinh(std::tan(lat)) / pi) / 2.0};
}
inline GeoPoint wgs84_from_world(Point p) {
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || p.x < 0 || p.x > 1 || p.y < 0 || p.y > 1)
        throw std::invalid_argument("Invalid Mercator unit coordinate");
    return {std::atan(std::sinh(pi * (1.0 - 2.0 * p.y))) * 180.0 / pi, p.x * 360.0 - 180.0};
}
// World is not wrapped by this viewport. Center and scale are explicit, so callers
// can decide their own antimeridian policy. Zoom z gives 256*2^z pixels/world.
struct Viewport {
    Point center;
    double width, height, zoom;
    double scale() const {
        if (!std::isfinite(zoom) || zoom < 0 || zoom > 24) throw std::invalid_argument("Invalid zoom");
        return 256.0 * std::exp2(zoom);
    }
    Point to_screen(Point p) const { double s = scale(); return {(p.x-center.x)*s+width/2, (p.y-center.y)*s+height/2}; }
    Point to_world(Point p) const { double s = scale(); return {(p.x-width/2)/s+center.x, (p.y-height/2)/s+center.y}; }
    void pan(double dx, double dy) { double s = scale(); center.x -= dx/s; center.y -= dy/s; }
    void zoom_at(Point anchor, double new_zoom) {
        const Point before = to_world(anchor);
        Viewport next = *this; next.zoom = new_zoom; next.scale();
        const Point after = next.to_world(anchor);
        next.center.x += before.x-after.x; next.center.y += before.y-after.y;
        *this = next;
    }
};
// Fits every supplied station and geometry point to the usable map viewport.
inline bool fit_points(Viewport& v,const std::vector<GeoPoint>& points,double padding=48.,double min_zoom=2.,double max_zoom=19.) {
    if(points.empty() || v.width<=0 || v.height<=0) return false;
    double xmin=1,xmax=0,ymin=1,ymax=0;
    for(auto p:points){auto w=world_from_wgs84(p);xmin=std::min(xmin,w.x);xmax=std::max(xmax,w.x);ymin=std::min(ymin,w.y);ymax=std::max(ymax,w.y);}
    double pad=std::max(0.,std::min(padding,std::min(v.width,v.height)/2-1));
    double availw=std::max(1.,v.width-2*pad),availh=std::max(1.,v.height-2*pad);
    double dx=std::max(1e-12,xmax-xmin),dy=std::max(1e-12,ymax-ymin);
    double scale=std::min(availw/dx,availh/dy);
    v.center={(xmin+xmax)/2,(ymin+ymax)/2};v.zoom=std::clamp(std::log2(scale/256.),min_zoom,max_zoom);return true;
}
} // namespace rotaist::geo
