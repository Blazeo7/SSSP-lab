cmake_minimum_required(VERSION 3.20)

project(shortest_path
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()
include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_subdirectory(backend)

add_executable(dijkstra_tests
    tests/algorithm/dijkstra.cpp
    backend/src/graph/Graph.cpp
)

target_include_directories(dijkstra_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/backend/include
)

target_link_libraries(dijkstra_tests PRIVATE GTest::gtest_main)

if(MSVC)
    target_compile_options(dijkstra_tests PRIVATE /W4 /permissive-)
else()
    target_compile_options(dijkstra_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(GoogleTest)
gtest_discover_tests(dijkstra_tests)
