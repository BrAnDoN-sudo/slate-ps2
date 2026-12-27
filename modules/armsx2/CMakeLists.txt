cmake_minimum_required(VERSION 3.20)

add_library(core_armsx2 SHARED armsx2_adapter.cpp)
target_link_libraries(core_armsx2 PRIVATE slate_core_api)
set_target_properties(core_armsx2 PROPERTIES OUTPUT_NAME "core_armsx2")
