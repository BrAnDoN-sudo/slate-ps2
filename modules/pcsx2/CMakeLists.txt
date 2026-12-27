cmake_minimum_required(VERSION 3.20)

add_library(core_pcsx2 SHARED pcsx2_adapter.cpp)
target_link_libraries(core_pcsx2 PRIVATE slate_core_api)
set_target_properties(core_pcsx2 PROPERTIES OUTPUT_NAME "core_pcsx2")
