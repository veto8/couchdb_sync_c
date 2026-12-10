cmake_minimum_required(VERSION 3.16)
project(test_api C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT TARGET couchdb_sync_c)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../.." couchdb_sync_c-lib)
endif()

enable_testing()

add_executable(test_api test_api.c)
target_link_libraries(test_api PRIVATE couchdb_sync_c)
set_target_properties(test_api PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
add_test(NAME api COMMAND test_api)
