cmake_minimum_required(VERSION 3.20)
project(SlatePS2 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(SLATE_BUILD_TESTS "Build unit tests" ON)
option(SLATE_BUILD_HOST "Build desktop/CLI host launcher" ON)
option(SLATE_BUILD_STUB "Build diagnostic stub core module" ON)
option(SLATE_BUILD_ARMSX2 "Build ARMSX2 modular core (Phase 2)" OFF)
option(SLATE_BUILD_PCSX2 "Build PCSX2 modular core (Phase 3)" OFF)

add_subdirectory(core-api)
add_subdirectory(core-common)

if(SLATE_BUILD_STUB)
    add_subdirectory(modules/stub)
endif()

if(SLATE_BUILD_ARMSX2)
    add_subdirectory(modules/armsx2)
endif()

if(SLATE_BUILD_PCSX2)
    add_subdirectory(modules/pcsx2)
endif()

if(SLATE_BUILD_HOST)
    add_subdirectory(windows)
endif()

if(SLATE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
