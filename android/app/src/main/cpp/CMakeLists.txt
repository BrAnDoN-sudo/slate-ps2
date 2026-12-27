cmake_minimum_required(VERSION 3.22.1)
project(slate_jni LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(SLATE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)

option(SLATE_BUILD_STUB "Bundle Slate Diagnostic Core (libcore_stub.so)" ON)

add_subdirectory("${SLATE_ROOT}/core-api" "${CMAKE_CURRENT_BINARY_DIR}/core-api")
add_subdirectory("${SLATE_ROOT}/core-common" "${CMAKE_CURRENT_BINARY_DIR}/core-common")
if(SLATE_BUILD_STUB)
    add_subdirectory("${SLATE_ROOT}/modules/stub" "${CMAKE_CURRENT_BINARY_DIR}/modules-stub")
endif()
add_subdirectory("${SLATE_ROOT}/modules/armsx2" "${CMAKE_CURRENT_BINARY_DIR}/modules-armsx2")

add_library(slate_jni SHARED slate_jni.cpp)
# Required for Android 15/16 16K-page kernels (matches upstream ARMSX2).
target_link_options(slate_jni PRIVATE "-Wl,-z,max-page-size=16384")
if(SLATE_BUILD_STUB)
    target_link_options(core_stub PRIVATE "-Wl,-z,max-page-size=16384")
endif()
target_link_options(core_armsx2 PRIVATE "-Wl,-z,max-page-size=16384")
target_link_libraries(slate_jni PRIVATE
    slate_core_api
    slate_core_common
    android
    log
    dl
)
