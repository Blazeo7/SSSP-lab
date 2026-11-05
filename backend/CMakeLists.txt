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
