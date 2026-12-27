cmake_minimum_required(VERSION 3.20)

add_executable(slate_host src/main.cpp)
target_link_libraries(slate_host PRIVATE slate_core_common slate_core_api)

if(UNIX AND NOT APPLE)
    target_link_libraries(slate_host PRIVATE dl)
endif()
