cmake_minimum_required(VERSION 3.20)
project(ShivNexus_ARC_Cache CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0")

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")

include_directories(${PROJECT_SOURCE_DIR}/include)

add_library(arc_cache_lib
    src/arc_cache_impl.cpp
    src/hazard_pointers_impl.cpp
)

target_include_directories(arc_cache_lib PUBLIC
    ${PROJECT_SOURCE_DIR}/include
)

set_target_properties(arc_cache_lib PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/v1.14.0.zip
)

FetchContent_MakeAvailable(googletest)

enable_testing()

add_executable(arc_cache_tests
    tests/arc_cache_test.cpp
)

target_link_libraries(arc_cache_tests
    PRIVATE
    arc_cache_lib
    gtest
    gtest_main
)

set_target_properties(arc_cache_tests PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

add_test(
    NAME ARCCacheTests
    COMMAND arc_cache_tests
)

message(STATUS "Project configured successfully")
