# Viewer plugins (core · Qt · web · terminal). Each library is built only where its srf-viz target exists, so this folder
# can be added from the driver's own CMakeLists (after srf-viz) or straight from an app viewer:
#   add_subdirectory(<iphone-srf>/viz ${CMAKE_CURRENT_BINARY_DIR}/iphone_srf_viz)
# Adding it twice is safe (the targets are defined once). See README "Viewer plugins".
#
# core/  — Qt · 터미널이 같이 쓰는 화면과 상관없는 모델 · 글 규칙 (iphone_srf::viz_core)
# qt/    — Qt 패널 (iphone_srf::viz_qt)   web/ — 웹 패널 (iphone_srf::viz_web)   tui/ — 터미널 화면 (iphone_srf::viz_tui)   tests/ — 시험
add_compile_definitions(IPHONE_SRF_LANG="${CMAKE_CURRENT_SOURCE_DIR}/../configs/lang")  # the texts: a plugin gives this folder to host.add_lang

if(TARGET srf_viz::core AND NOT TARGET iphone_srf_viz_core)
  add_library(iphone_srf_viz_core STATIC core/iphone_report.cpp)
  add_library(iphone_srf::viz_core ALIAS iphone_srf_viz_core)
  target_include_directories(iphone_srf_viz_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../include)  # iphone_srf/touch.hpp: 머리 파일뿐, 드라이버는 안 쓴다
  target_link_libraries(iphone_srf_viz_core PUBLIC srf_viz::core)
  target_compile_options(iphone_srf_viz_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(TARGET srf_viz::qt AND NOT TARGET iphone_srf_viz_qt)
  add_library(iphone_srf_viz_qt STATIC qt/iphone_srf_qt_plugin.cpp qt/iphone_view.cpp qt/touch_pad.cpp)
  add_library(iphone_srf::viz_qt ALIAS iphone_srf_viz_qt)
  set_target_properties(iphone_srf_viz_qt PROPERTIES AUTOMOC ON)
  target_include_directories(iphone_srf_viz_qt PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/qt)
  target_link_libraries(iphone_srf_viz_qt PUBLIC iphone_srf::viz_core srf_viz::qt)
endif()

if(TARGET srf_viz::web AND NOT TARGET iphone_srf_viz_web)
  add_library(iphone_srf_viz_web STATIC web/iphone_srf_web_plugin.cpp)
  add_library(iphone_srf::viz_web ALIAS iphone_srf_viz_web)
  target_include_directories(iphone_srf_viz_web PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/web)  # core/iphone_options.hpp
  target_link_libraries(iphone_srf_viz_web PUBLIC srf_viz::web)
  target_compile_definitions(iphone_srf_viz_web PRIVATE IPHONE_SRF_VIZ_WEB_WWW="${CMAKE_CURRENT_SOURCE_DIR}/../artifacts/viz/web")
  srf_viz_web_library(iphone_srf_viz_web)  # web/front/*.ts → ../artifacts/viz/web/iphone_srf.js
endif()

if(TARGET srf_viz::tui AND TARGET iphone_srf_viz_core AND NOT TARGET iphone_srf_viz_tui)
  add_library(iphone_srf_viz_tui STATIC tui/iphone_page.cpp tui/iphone_plugin.cpp)
  add_library(iphone_srf::viz_tui ALIAS iphone_srf_viz_tui)
  target_link_libraries(iphone_srf_viz_tui PUBLIC iphone_srf::viz_core srf_viz::tui)
  target_compile_options(iphone_srf_viz_tui PRIVATE -Wall -Wextra -Wpedantic)
  if(IPHONE_SRF_VIZ_BUILD_TESTS)
    get_target_property(_iphone_srf_viz_engine_dir srf_engine SOURCE_DIR)  # 엔진 시험 틀 (srf-engine/tests)
    add_executable(iphone_srf_viz_tests tests/test_iphone.cpp ${_iphone_srf_viz_engine_dir}/tests/test_main.cpp)
    target_include_directories(iphone_srf_viz_tests PRIVATE ${_iphone_srf_viz_engine_dir}/tests)
    target_link_libraries(iphone_srf_viz_tests PRIVATE iphone_srf::viz_tui)
    target_compile_options(iphone_srf_viz_tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME iphone_srf_viz_tests COMMAND iphone_srf_viz_tests)
  endif()
endif()
