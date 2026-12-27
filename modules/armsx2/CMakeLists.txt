cmake_minimum_required(VERSION 3.20)

add_library(core_armsx2 SHARED
    armsx2_adapter.cpp
    vk_presenter.cpp
    audio_sink_android.cpp
)
target_link_libraries(core_armsx2 PRIVATE slate_core_api)
if(ANDROID)
    target_link_libraries(core_armsx2 PRIVATE android aaudio log dl)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(core_armsx2 PRIVATE dl)
endif()
set_target_properties(core_armsx2 PROPERTIES
    OUTPUT_NAME "core_armsx2"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
