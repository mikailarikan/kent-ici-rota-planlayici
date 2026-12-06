#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include "app/demo_provider.hpp"
#include "app/transit_provider.hpp"
#include "gui/state.hpp"
#include "io/loader.hpp"
#include "service/editor.hpp"
#include "ds/deque.hpp"
#include <string>

using namespace rotaist;

namespace {
Network load_demo() {
    Network net = io::load_network("data");
    return net;
}
transit::TransitGraph load_real() { return transit::TransitGraph::load("data/transit"); }
} // namespace

TEST_CASE("Demo provider uses the shared RouteResult model") {
    Network net = load_demo();
    app::DemoRouteProvider provider(net);
    REQUIRE(provider.ready());
    const int f = net.stop_index_by_name("Levent");
    const int t = net.stop_index_by_name("Kadıköy");
    REQUIRE(f >= 0);
    REQUIRE(t >= 0);
    app::RouteOptions opt;
    opt.mode = QueryMode::Fast;
    auto routes = provider.routes(f, t, opt);
    REQUIRE(!routes.empty());
    const app::RouteResult& r = routes.front();
    CHECK(r.found);
    CHECK(r.profile == app::Profile::Demo);
    CHECK(r.time_known);
    CHECK_FALSE(r.overlay.geographic);
    CHECK(r.ride_segments > 0);
    CHECK(r.service_point_visits == r.ride_segments + 1);
    CHECK(r.overlay.legs.size() == r.legs.size());
    CHECK_FALSE(r.overlay.route.empty());
}

TEST_CASE("Real provider Esenler to Göztepe exposes honest counters") {
    auto graph = load_real();
    app::TransitRouteProvider provider(graph);
    REQUIRE(provider.ready());
    const int f = graph.find_id("M1B:910860019");
    const int t = graph.find_id("M4:7706814160");
    REQUIRE(f >= 0);
    REQUIRE(t >= 0);
    app::RouteOptions opt;
    opt.mode = QueryMode::FewestStops;
    auto routes = provider.routes(f, t, opt);
    REQUIRE(!routes.empty());
    const app::RouteResult& r = routes.front();
    CHECK(r.found);
    CHECK(r.profile == app::Profile::Real);
    CHECK(r.ride_segments == 14);
    CHECK(r.transfers == 2);
    CHECK(r.service_point_visits == 17);
    CHECK(r.unique_named_stations == 15);
    CHECK_FALSE(r.time_known);
    CHECK(r.time_note.find("Süre") != std::string::npos);
    CHECK(r.overlay.geographic);
    CHECK(r.overlay.has_start);
    CHECK(r.overlay.has_end);
    CHECK(r.overlay.route.size() > 250);
    CHECK(r.overlay.transfers.size() == 4);
    CHECK(r.legs.size() == r.overlay.legs.size());
    int ride_legs = 0, transfer_legs = 0;
    for (const app::RouteLeg& leg : r.legs) (leg.transfer ? transfer_legs : ride_legs)++;
    CHECK(transfer_legs == 2);
    CHECK(ride_legs == 3);
    for (const app::RouteLeg& leg : r.legs)
        if (!leg.transfer) CHECK(leg.ride_segments > 0);
}

TEST_CASE("Search separates Göztepe M4 from Göztepe Mahallesi M7") {
    auto graph = load_real();
    app::TransitRouteProvider provider(graph);
    auto hits = provider.search("goztepe", 10);
    bool m4 = false, m7 = false;
    for (const app::SearchHit& h : hits) {
        const app::PlaceInfo p = provider.place(h.place);
        if (p.line == "M4" && p.name == "Göztepe") m4 = true;
        if (p.line == "M7" && p.name == "Göztepe Mahallesi") m7 = true;
    }
    CHECK(m4);
    CHECK(m7);
    const int a = graph.find_id("M1B:910860019");
    const int m7id = graph.find_id("M7:7726686093");
    CHECK_FALSE(graph.least_stops(a, m7id).found);
}

TEST_CASE("Search normalizes Turkish case and punctuation for both profiles") {
    auto graph = load_real();
    app::TransitRouteProvider provider(graph);
    auto hits = provider.search("GÖZTEPE.", 10);
    CHECK_FALSE(hits.empty());
    bool m4 = false;
    for (const app::SearchHit& h : hits) {
        const app::PlaceInfo p = provider.place(h.place);
        if (p.line == "M4" && p.name == "Göztepe") m4 = true;
    }
    CHECK(m4);

    Network net = load_demo();
    app::DemoRouteProvider demo(net);
    auto demo_hits = demo.search("KADIKÖY", 10);
    CHECK_FALSE(demo_hits.empty());
}

TEST_CASE("Profile switch clears indices and results (isolation)") {
    gui::GuiState st;
    st.profile = app::Profile::Demo;
    st.select_origin(3, "A");
    st.select_dest(7, "B");
    st.has_result = true;
    st.routes.push_back(app::RouteResult{});
    st.switch_profile(app::Profile::Real);
    CHECK(st.profile == app::Profile::Real);
    CHECK(st.origin == -1);
    CHECK(st.dest == -1);
    CHECK(st.from_text.empty());
    CHECK(st.to_text.empty());
    CHECK(st.routes.empty());
    CHECK_FALSE(st.has_result);
    CHECK(st.mode == QueryMode::FewestStops);
    st.switch_profile(app::Profile::Demo);
    CHECK(st.mode == QueryMode::Fast);
}

TEST_CASE("Deque supports 0-1 BFS front/back operations") {
    ds::Deque<int> dq;
    dq.push_back(1);
    dq.push_front(0);
    dq.push_back(2);
    REQUIRE(dq.size() == 3);
    CHECK(dq.front() == 0);
    CHECK(dq.back() == 2);
    CHECK(dq.pop_front() == 0);
    CHECK(dq.pop_back() == 2);
    CHECK(dq.pop_front() == 1);
    CHECK(dq.empty());
}

TEST_CASE("Demo editor undo and redo remain available") {
    Network net = load_demo();
    REQUIRE(!net.lines.empty());
    NetworkEditor ed(net);
    const int line = 0;
    const int before = net.line_congestion[line];
    ed.set_line_congestion(net.lines[line].id, 2);
    CHECK(net.line_congestion[line] == 2);
    CHECK(ed.can_undo());
    CHECK(ed.undo());
    CHECK(net.line_congestion[line] == before);
    CHECK(ed.can_redo());
    CHECK(ed.redo());
    CHECK(net.line_congestion[line] == 2);
}
