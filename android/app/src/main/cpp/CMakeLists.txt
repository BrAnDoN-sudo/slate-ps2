cmake_minimum_required(VERSION 3.22.1)
project(slate_jni LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(SLATE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)

add_subdirectory("${SLATE_ROOT}/core-api" "${CMAKE_CURRENT_BINARY_DIR}/core-api")
add_subdirectory("${SLATE_ROOT}/core-common" "${CMAKE_CURRENT_BINARY_DIR}/core-common")

add_library(slate_jni SHARED slate_jni.cpp)
target_link_libraries(slate_jni PRIVATE
    slate_core_api
    slate_core_common
    android
    log
    dl
)
