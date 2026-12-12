#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"
#include <fstream>
#include <sstream>
#include <string>

namespace {
std::string read(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
std::size_t count(const std::string& haystack, const std::string& needle) {
    std::size_t n = 0, pos = 0;
    while ((pos = haystack.find(needle, pos)) != std::string::npos) { ++n; pos += needle.size(); }
    return n;
}
} // namespace

TEST_CASE("Single GUI: one window, one ImGui context, one main, one event loop") {
    const std::string main_gui = read("src/gui/main_gui.cpp");
    CHECK(count(main_gui, "sf::RenderWindow") == 1);
    CHECK(count(main_gui, "ImGui::SFML::Init") == 1);
    CHECK(count(main_gui, "ImGui::SFML::Shutdown") == 1);
    CHECK(count(main_gui, "int main(") == 1);
    CHECK(count(main_gui, "while (running && window.isOpen())") == 1);
    CHECK(count(main_gui, "while (window.pollEvent(e))") == 1);
}

TEST_CASE("real_gui is a panel component, not a second application") {
    const std::string real_gui = read("src/gui/real_gui.cpp");
    CHECK(count(real_gui, "sf::RenderWindow") == 0);
    CHECK(count(real_gui, "ImGui::SFML::Init") == 0);
    CHECK(count(real_gui, "ImGui::SFML::Shutdown") == 0);
    CHECK(count(real_gui, "while (") == 0);
    CHECK(count(real_gui, "int main(") == 0);
    const std::string header = read("src/gui/real_gui.hpp");
    CHECK(count(header, "run_real_gui") == 0);
}

TEST_CASE("Build wires the shared app layer and new regression tests") {
    const std::string cmake = read("CMakeLists.txt");
    CHECK(cmake.find("rotaist_app") != std::string::npos);
    CHECK(cmake.find("src/app/demo_provider.cpp") != std::string::npos);
    CHECK(cmake.find("src/app/transit_provider.cpp") != std::string::npos);
    CHECK(cmake.find("src/gui/unified_map.cpp") != std::string::npos);
    CHECK(cmake.find("test_app") != std::string::npos);
    CHECK(cmake.find("test_architecture") != std::string::npos);
}

TEST_CASE("GUI state consumes the shared RouteResult and OSM map is data-optional") {
    CHECK(read("src/gui/state.hpp").find("app::RouteResult") != std::string::npos);
    const std::string osm = read("src/gui/map/osm_map.cpp");
    CHECK(osm.find("metro_station_records") == std::string::npos);
    CHECK(osm.find("© OpenStreetMap contributors") != std::string::npos);
    const std::string main_gui = read("src/gui/main_gui.cpp");
    CHECK(main_gui.find("draw_profile_panel") != std::string::npos);
    CHECK(read("src/gui/real_gui.hpp").find("const app::RouteProvider&") != std::string::npos);
    CHECK(main_gui.find("--real --demo") != std::string::npos);
}
