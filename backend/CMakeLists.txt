include(FetchContent)

# --- Dependencies -----------------------------------------------------------
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    SYSTEM
)

# HTTP server (single header). Plain HTTP only: no TLS / compression backends.
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    httplib
    URL https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.67.0.tar.gz
    SYSTEM
)

FetchContent_Declare(
    json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    SYSTEM
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest httplib json)

# Benchmark repetitions run on pinned worker threads.
find_package(Threads REQUIRED)

function(sp_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# --- Core library: domain + application + api (everything except main) -----
file(GLOB_RECURSE BACKEND_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
)
list(REMOVE_ITEM BACKEND_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)

file(GLOB_RECURSE BACKEND_HEADERS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.tpp
)

add_library(sp_core STATIC ${BACKEND_SOURCES} ${BACKEND_HEADERS})
target_include_directories(sp_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(sp_core PUBLIC httplib::httplib nlohmann_json::nlohmann_json Threads::Threads)
sp_set_warnings(sp_core)

# --- Server executable -----------------------------------------------------
add_executable(shortest_path_backend ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
target_link_libraries(shortest_path_backend PRIVATE sp_core)
sp_set_warnings(shortest_path_backend)

# --- Tests -----------------------------------------------------------------
file(GLOB_RECURSE BACKEND_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp
)

add_executable(backend_tests ${BACKEND_TEST_SOURCES})
target_link_libraries(backend_tests PRIVATE sp_core GTest::gtest_main)
sp_set_warnings(backend_tests)

include(GoogleTest)
gtest_discover_tests(backend_tests)
