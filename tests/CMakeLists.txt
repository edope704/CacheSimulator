find_package(GTest QUIET)
if(NOT GTest_FOUND)
  include(FetchContent)
  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.17.0
  )
  # Prevent GoogleTest from overriding parent project compiler/linker settings on Windows
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)
endif()

include(GoogleTest)

set(UNIT_TEST_SOURCES
  unit/test_common.cpp
  unit/test_address_parts.cpp
  unit/test_main_memory.cpp
  unit/test_replacement.cpp
  unit/test_directly_mapped_cache.cpp
  unit/test_set_associative_cache.cpp
  unit/test_fully_associative_cache.cpp
)

set(SYSTEM_TEST_SOURCES
  system/test_memory_processor.cpp
)

function(configure_cache_test_target target_name)
  target_link_libraries(${target_name}
    PRIVATE
      cache_simulator
      GTest::gtest
      GTest::gtest_main
  )
  if(MSVC)
    target_compile_options(${target_name} PRIVATE /W4)
  else()
    target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

# Primary test targets respecting top-level ENABLE_CACHE_STATS / ENABLE_LOGGING options
add_executable(unit_tests ${UNIT_TEST_SOURCES})
configure_cache_test_target(unit_tests)
gtest_discover_tests(unit_tests
  TEST_PREFIX "unit."
  DISCOVERY_TIMEOUT 30
)

add_executable(system_tests ${SYSTEM_TEST_SOURCES})
configure_cache_test_target(system_tests)
gtest_discover_tests(system_tests
  TEST_PREFIX "system."
  DISCOVERY_TIMEOUT 30
)

# Dedicated target that always verifies compile-time stats and logging paths in CI
add_executable(cache_simulator_flags_tests
  ${UNIT_TEST_SOURCES}
  ${SYSTEM_TEST_SOURCES}
)
configure_cache_test_target(cache_simulator_flags_tests)
if(NOT ENABLE_CACHE_STATS)
  target_compile_definitions(cache_simulator_flags_tests PRIVATE ENABLE_CACHE_STATS)
endif()
if(NOT ENABLE_LOGGING)
  target_compile_definitions(cache_simulator_flags_tests PRIVATE ENABLE_LOGGING)
endif()
gtest_discover_tests(cache_simulator_flags_tests
  TEST_PREFIX "flags_enabled."
  DISCOVERY_TIMEOUT 30
)
