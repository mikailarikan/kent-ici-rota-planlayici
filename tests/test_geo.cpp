#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "geo/mercator.hpp"
#include <limits>
using namespace rotaist::geo;
TEST_CASE("Istanbul WGS84 round-trip and reference") {
    GeoPoint in{41.0767734293,29.0136876237};
    Point world = world_from_wgs84(in); GeoPoint out = wgs84_from_world(world);
    CHECK(world.x == doctest::Approx(0.5805935767).epsilon(1e-8));
    CHECK(world.y > 0.37); CHECK(world.y < 0.38);
    CHECK(out.lat == doctest::Approx(in.lat).epsilon(1e-10));
    CHECK(out.lon == doctest::Approx(in.lon).epsilon(1e-10));
}
TEST_CASE("Projection bounds and invalid values") {
    CHECK(world_from_wgs84({90,0}).y == doctest::Approx(0).epsilon(1e-9));
    CHECK(world_from_wgs84({-90,0}).y == doctest::Approx(1).epsilon(1e-9));
    CHECK_THROWS(world_from_wgs84({91,0}));
    CHECK_THROWS(world_from_wgs84({0,181}));
    CHECK_THROWS(world_from_wgs84({std::numeric_limits<double>::quiet_NaN(),0}));
    CHECK_THROWS(wgs84_from_world({-1,0}));
}
TEST_CASE("Pan and zoom preserve map coordinate under anchor") {
    auto p = world_from_wgs84({40.990663811475805,29.02200761747134});
    Viewport v{p,800,600,12};
    auto before = v.to_screen(p); CHECK(before.x == doctest::Approx(400)); CHECK(before.y == doctest::Approx(300));
    v.pan(30,-20); auto moved = v.to_screen(p);
    CHECK(moved.x == doctest::Approx(430)); CHECK(moved.y == doctest::Approx(280));
    Point anchor{230,179}; auto a=v.to_world(anchor); v.zoom_at(anchor,15); auto b=v.to_world(anchor);
    CHECK(a.x == doctest::Approx(b.x).epsilon(1e-10)); CHECK(a.y == doctest::Approx(b.y).epsilon(1e-10));
    CHECK_THROWS(v.zoom_at(anchor,25)); CHECK(v.zoom == 15);
}
