# Simulator plugin (optional): a simulated iPhone (its IMU, sent the way the SensorStream app sends it) that plugs into
# srf-simulator; the real SensorStreamNode connects to it. Built only where the srf-simulator target exists and is new
# enough to have sensors/phone_imu.hpp, so add this folder after srf-simulator:
#   add_subdirectory(<iphone-srf>/simulator ${CMAKE_CURRENT_BINARY_DIR}/iphone_srf_simulator)
# Adding it twice is safe.
if(TARGET srf_simulator::srf_simulator)
  get_target_property(_iphone_srf_simulator_dir srf_simulator::srf_simulator SOURCE_DIR)
endif()
if(TARGET iphone_srf::iphone_srf AND NOT TARGET iphone_srf_simulator AND EXISTS "${_iphone_srf_simulator_dir}/include/srf_simulator/sensors/phone_imu.hpp")
  add_library(iphone_srf_simulator STATIC src/simulated_sensor_stream.cpp)
  add_library(iphone_srf::simulator ALIAS iphone_srf_simulator)
  target_include_directories(iphone_srf_simulator PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(iphone_srf_simulator PUBLIC iphone_srf::iphone_srf srf_simulator::srf_simulator)
  target_compile_features(iphone_srf_simulator PUBLIC cxx_std_20)
  target_compile_options(iphone_srf_simulator PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(IPHONE_SRF_BUILD_TESTS AND TARGET iphone_srf_simulator AND NOT TARGET iphone_srf_simulator_tests)
  get_target_property(SRF_ENGINE_SOURCE_DIR srf_engine SOURCE_DIR)
  add_executable(iphone_srf_simulator_tests tests/test_simulated_sensor_stream.cpp ${SRF_ENGINE_SOURCE_DIR}/tests/test_main.cpp)
  target_include_directories(iphone_srf_simulator_tests PRIVATE ${SRF_ENGINE_SOURCE_DIR}/tests)
  target_link_libraries(iphone_srf_simulator_tests PRIVATE iphone_srf::simulator)
  target_compile_options(iphone_srf_simulator_tests PRIVATE -Wall -Wextra -Wpedantic)
  add_test(NAME iphone_srf_simulator_tests COMMAND iphone_srf_simulator_tests)
endif()
