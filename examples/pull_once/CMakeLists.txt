cmake_minimum_required(VERSION 3.16)
project(pull_once C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT TARGET couchdb_sync_c)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../.." couchdb_sync_c-lib)
endif()

add_executable(couchdb_sync_example pull_once.c ../common/config_file.c)
target_include_directories(couchdb_sync_example PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../common")
target_link_libraries(couchdb_sync_example PRIVATE couchdb_sync_c)
set_target_properties(couchdb_sync_example PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
