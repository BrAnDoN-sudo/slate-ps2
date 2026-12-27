cmake_minimum_required(VERSION 3.20)

add_library(core_stub SHARED stub_core.cpp)
target_link_libraries(core_stub PRIVATE slate_core_api)
set_target_properties(core_stub PROPERTIES
    OUTPUT_NAME "core_stub"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
