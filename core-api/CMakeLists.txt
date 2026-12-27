cmake_minimum_required(VERSION 3.20)

add_library(slate_core_api INTERFACE)
target_include_directories(slate_core_api INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
