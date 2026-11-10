include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(shortest_path_backend)

file(GLOB_RECURSE BACKEND_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)
file(GLOB_RECURSE BACKEND_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.tpp
)

target_sources(shortest_path_backend PRIVATE
    ${BACKEND_SOURCES}
    ${BACKEND_HEADERS}
)

target_include_directories(shortest_path_backend PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(MSVC)
    target_compile_options(shortest_path_backend PRIVATE /W4 /permissive-)
else()
    target_compile_options(shortest_path_backend PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(dijkstra_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/algorithm/dijkstra.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/domain/graph/Graph.cpp
)

target_include_directories(dijkstra_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(dijkstra_tests PRIVATE GTest::gtest_main)

if(MSVC)
    target_compile_options(dijkstra_tests PRIVATE /W4 /permissive-)
else()
    target_compile_options(dijkstra_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(GoogleTest)
gtest_discover_tests(dijkstra_tests)
