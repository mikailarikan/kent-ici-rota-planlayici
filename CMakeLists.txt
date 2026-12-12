# ============================================================================
# RotaİST — Kent İçi Rota ve Hat Planlayıcı
# CMake yapılandırması: çekirdek kütüphane + CLI + GUI + birim testleri.
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build -j2
#   ctest --test-dir build --output-on-failure
#
# Seçenekler:
#   -DROTAIST_BUILD_GUI=ON/OFF    (SFML+ImGui; SFML yoksa otomatik atlanır)
#   -DROTAIST_BUILD_TESTS=ON/OFF
# ============================================================================
cmake_minimum_required(VERSION 3.16)
project(RotaIST VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Derleme türü" FORCE)
endif()

option(ROTAIST_BUILD_GUI   "SFML + Dear ImGui grafik arayüzünü derle" ON)
option(ROTAIST_BUILD_TESTS "doctest birim testlerini derle"            ON)

# Windows: min/max makroları ve gereksiz windows.h içeriğini kapat.
if(WIN32)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Derleyiciye göre uyarı bayrakları (MSVC: /utf-8 Türkçe kaynaklar için şart).
function(rotaist_warnings tgt)
  if(MSVC)
    target_compile_options(${tgt} PRIVATE /utf-8 /W3)
  else()
    target_compile_options(${tgt} PRIVATE -Wall -Wextra)
  endif()
endfunction()

# --- Çekirdek kütüphane: elle yazılmış DS + model + algoritma + I/O + servis ---
add_library(rotaist_core STATIC
  src/model/network.cpp
  src/io/loader.cpp
  src/algo/dijkstra.cpp
  src/algo/bfs.cpp
  src/service/planner.cpp
  src/service/editor.cpp
  src/service/bench.cpp
  src/service/search.cpp
)
target_include_directories(rotaist_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
rotaist_warnings(rotaist_core)

# Faz 2: güvenli, çevrimdışı veri denetimi; rota grafı üretmez.
add_library(rotaist_istanbul_catalog STATIC src/istanbul/catalog.cpp src/istanbul/dataset.cpp)
target_include_directories(rotaist_istanbul_catalog PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
rotaist_warnings(rotaist_istanbul_catalog)
add_executable(rotaist-audit-metro tools/audit_metro.cpp)
target_link_libraries(rotaist-audit-metro PRIVATE rotaist_istanbul_catalog)
rotaist_warnings(rotaist-audit-metro)
add_executable(rotaist-prepare-istanbul tools/prepare_istanbul.cpp)
target_link_libraries(rotaist-prepare-istanbul PRIVATE rotaist_istanbul_catalog)
rotaist_warnings(rotaist-prepare-istanbul)
add_executable(rotaist-validate-istanbul tools/validate_istanbul.cpp)
target_link_libraries(rotaist-validate-istanbul PRIVATE rotaist_istanbul_catalog)
rotaist_warnings(rotaist-validate-istanbul)

# Çevrimdışı OSM yer/adres indeksi (data/places/places.tsv). Grafa bağlı
# değildir; yalnız arama ve konum eşlemesi yapar.
add_library(rotaist_places STATIC src/places/place_index.cpp)
target_include_directories(rotaist_places PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
rotaist_warnings(rotaist_places)

# Faz 3: demo Network'ten bağımsız, açık kenarlı gerçek MVP grafı.
# Ayrıca İstanbul geneli çok modlu ağ modeli ve yönlendirme çekirdeği.
add_library(rotaist_transit STATIC
  src/transit/transit.cpp
  src/transit/network.cpp
)
target_include_directories(rotaist_transit PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
rotaist_warnings(rotaist_transit)
add_executable(rotaist-transit tools/transit_route.cpp)
target_link_libraries(rotaist-transit PRIVATE rotaist_transit)
rotaist_warnings(rotaist-transit)

# Ortak uygulama katmanı: demo ve gerçek MVP, tek RouteProvider sözleşmesi.
add_library(rotaist_app STATIC
  src/app/demo_provider.cpp
  src/app/transit_provider.cpp
  src/app/full_provider.cpp
  src/app/unified_search.cpp
)
target_link_libraries(rotaist_app PUBLIC rotaist_core rotaist_transit rotaist_places)
target_include_directories(rotaist_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
rotaist_warnings(rotaist_app)

# --- Komut satırı arayüzü ---
add_executable(rotaist-cli src/cli/main.cpp)
target_link_libraries(rotaist-cli PRIVATE rotaist_core)
if(WIN32)
  target_link_libraries(rotaist-cli PRIVATE shell32)  # CommandLineToArgvW
endif()
rotaist_warnings(rotaist-cli)

# Kontrollü çevrimdışı kaynak dönüştürücü (yeni ağ üretmez).
add_executable(rotaist-import-metro tools/import_metro.cpp)
target_include_directories(rotaist-import-metro PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
rotaist_warnings(rotaist-import-metro)

# --- Birim testleri (doctest) ---
if(ROTAIST_BUILD_TESTS)
  enable_testing()
  add_executable(test_transit tests/test_transit.cpp)
  target_include_directories(test_transit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_transit PRIVATE rotaist_transit)
  rotaist_warnings(test_transit)
  add_test(NAME test_transit COMMAND test_transit WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  add_executable(test_app tests/test_app.cpp)
  target_include_directories(test_app PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_app PRIVATE rotaist_app)
  rotaist_warnings(test_app)
  add_test(NAME test_app COMMAND test_app WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  add_executable(test_network tests/test_network.cpp)
  target_include_directories(test_network PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_network PRIVATE rotaist_app)
  rotaist_warnings(test_network)
  add_test(NAME test_network COMMAND test_network WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  add_executable(test_data_quality tests/test_data_quality.cpp)
  target_include_directories(test_data_quality PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_data_quality PRIVATE rotaist_app)
  rotaist_warnings(test_data_quality)
  add_test(NAME test_data_quality COMMAND test_data_quality WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  # Aşama 5.1: yönlendirme maliyeti, servis takvimi ve senaryo regresyonları.
  add_executable(test_routing tests/test_routing.cpp)
  target_include_directories(test_routing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_routing PRIVATE rotaist_app)
  rotaist_warnings(test_routing)
  add_test(NAME test_routing COMMAND test_routing WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  # Aşama 5.1: kaynaklı geometrinin bütün duraklarla tutarlılığı.
  add_executable(test_geometry tests/test_geometry.cpp)
  target_include_directories(test_geometry PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_geometry PRIVATE rotaist_app)
  rotaist_warnings(test_geometry)
  add_test(NAME test_geometry COMMAND test_geometry WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  add_executable(test_architecture tests/test_architecture.cpp)
  target_include_directories(test_architecture PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  rotaist_warnings(test_architecture)
  add_test(NAME test_architecture COMMAND test_architecture WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  # Aşama 7: tarih doğrulama, uzamsal durak katmanı ve GUI durum modeli.
  add_executable(test_ui_model tests/test_ui_model.cpp)
  target_include_directories(test_ui_model PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_ui_model PRIVATE rotaist_app)
  rotaist_warnings(test_ui_model)
  add_test(NAME test_ui_model COMMAND test_ui_model WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  # Aşama 9: OSM yer/adres indeksi, birleşik arama ve konumdan konuma rota.
  add_executable(test_places tests/test_places.cpp)
  target_include_directories(test_places PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_places PRIVATE rotaist_app)
  rotaist_warnings(test_places)
  add_test(NAME test_places COMMAND test_places WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME cli_transit
           COMMAND rotaist-transit data/transit M1B:910860019 M4:7706814160)
  set_tests_properties(cli_transit PROPERTIES
           WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
           PASS_REGULAR_EXPRESSION "14 sürüş segmenti, 2 aktarma, 17 servis noktası ziyareti")
  add_executable(test_istanbul_catalog tests/test_istanbul_catalog.cpp)
  target_include_directories(test_istanbul_catalog PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
  target_link_libraries(test_istanbul_catalog PRIVATE rotaist_istanbul_catalog)
  rotaist_warnings(test_istanbul_catalog)
  add_test(NAME test_istanbul_catalog COMMAND test_istanbul_catalog)
  foreach(t test_ds test_model test_algo test_service test_search test_geo)
    add_executable(${t} tests/${t}.cpp)
    target_link_libraries(${t} PRIVATE rotaist_core)
    target_include_directories(${t} PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
    rotaist_warnings(${t})
    add_test(NAME ${t} COMMAND ${t}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  endforeach()
endif()

# --- Grafik arayüz (SFML 2.6 + Dear ImGui + imgui-sfml) ---
if(ROTAIST_BUILD_GUI)
  find_package(SFML 2.6 COMPONENTS graphics window system QUIET)
  if(SFML_FOUND)
    find_package(OpenGL REQUIRED)
    find_package(CURL REQUIRED)
    find_package(Threads REQUIRED)
    add_executable(rotaist-gui
      src/gui/main_gui.cpp
      src/gui/real_gui.cpp
      src/gui/self_test.cpp
      src/gui/map_view.cpp
      src/gui/unified_map.cpp
      src/gui/map/osm_map.cpp
      src/gui/map/tile_manager.cpp
      third_party/imgui/imgui.cpp
      third_party/imgui/imgui_draw.cpp
      third_party/imgui/imgui_tables.cpp
      third_party/imgui/imgui_widgets.cpp
      third_party/imgui-sfml/imgui-SFML.cpp
    )
    target_include_directories(rotaist-gui PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui
      ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui-sfml
    )
    target_link_libraries(rotaist-gui PRIVATE
      rotaist_app sfml-graphics sfml-window sfml-system OpenGL::GL CURL::libcurl Threads::Threads)
    if(WIN32)
      target_link_libraries(rotaist-gui PRIVATE psapi)   # öz-test bellek ölçümü
    endif()
    rotaist_warnings(rotaist-gui)
    if(ROTAIST_BUILD_TESTS)
      add_executable(test_tiles tests/test_tiles.cpp src/gui/map/tile_manager.cpp)
      target_include_directories(test_tiles PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/third_party ${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest)
      target_link_libraries(test_tiles PRIVATE sfml-graphics sfml-window sfml-system CURL::libcurl Threads::Threads)
      rotaist_warnings(test_tiles)
      if(UNIX AND NOT APPLE)
        find_program(XVFB_RUN_EXECUTABLE xvfb-run)
        if(XVFB_RUN_EXECUTABLE)
          add_test(NAME test_tiles COMMAND ${XVFB_RUN_EXECUTABLE} -a $<TARGET_FILE:test_tiles>)
        else()
          message(STATUS "Karo testlerini çalıştırmak için X ekranı veya xvfb-run gerekir; test otomatik kaydedilmedi.")
        endif()
      else()
        add_test(NAME test_tiles COMMAND test_tiles)
      endif()
    endif()
    message(STATUS "RotaİST: GUI etkin (SFML ${SFML_VERSION}).")
  else()
    message(WARNING "RotaİST: SFML 2.6 bulunamadı — GUI atlanıyor (CLI/testler etkilenmez).")
  endif()
endif()

message(STATUS "RotaİST ${PROJECT_VERSION} — derleme türü: ${CMAKE_BUILD_TYPE}")
