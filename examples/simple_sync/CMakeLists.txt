cmake_minimum_required(VERSION 3.16)
project(simple_sync C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT TARGET couchdb_sync_c)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../.." couchdb_sync_c-lib)
endif()

add_executable(simple_sync simple_sync.c ../common/config_file.c)
target_include_directories(simple_sync PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../common")
target_link_libraries(simple_sync PRIVATE couchdb_sync_c)
set_target_properties(simple_sync PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
