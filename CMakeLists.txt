cmake_minimum_required(VERSION 3.14)
project(cache_simulator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ENABLE_CACHE_STATS "Enable compile-time cache hit-rate tracking" OFF)
option(ENABLE_LOGGING "Enable compile-time verbose cache logging" OFF)

add_library(cache_simulator INTERFACE)
target_include_directories(cache_simulator
  INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(cache_simulator INTERFACE cxx_std_20)

if(ENABLE_CACHE_STATS)
  target_compile_definitions(cache_simulator INTERFACE ENABLE_CACHE_STATS)
endif()

if(ENABLE_LOGGING)
  target_compile_definitions(cache_simulator INTERFACE ENABLE_LOGGING)
endif()

add_executable(demo
  src/demo.cpp
)
target_link_libraries(demo PRIVATE cache_simulator)

add_executable(hitrate_test
  src/hitrate_test.cpp
)
target_link_libraries(hitrate_test PRIVATE cache_simulator)
target_compile_definitions(hitrate_test PRIVATE ENABLE_CACHE_STATS)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
