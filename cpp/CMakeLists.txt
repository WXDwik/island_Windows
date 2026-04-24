cmake_minimum_required(VERSION 3.20)

add_executable(island_2_0 WIN32
  src/main.cpp
  src/EventBridge.cpp
  src/IslandWindow.cpp
)

target_include_directories(island_2_0 PRIVATE src)
target_compile_features(island_2_0 PRIVATE cxx_std_17)
target_compile_definitions(island_2_0 PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

target_link_libraries(island_2_0 PRIVATE
  user32
  gdi32
  msimg32
  ws2_32
)
