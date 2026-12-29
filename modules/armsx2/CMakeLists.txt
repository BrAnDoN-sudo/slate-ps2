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
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(SLATE_SDL2 QUIET IMPORTED_TARGET sdl2)
    endif()
    find_path(SLATE_VULKAN_INCLUDE_DIR vulkan/vulkan.h)
    if(TARGET PkgConfig::SLATE_SDL2)
        target_link_libraries(core_armsx2 PRIVATE PkgConfig::SLATE_SDL2)
        target_compile_definitions(core_armsx2 PRIVATE SLATE_LINUX_AUDIO=1)
        message(STATUS "core_armsx2: enabling Linux SDL2 audio sink")
        if(SLATE_VULKAN_INCLUDE_DIR)
            target_include_directories(core_armsx2 PRIVATE "${SLATE_VULKAN_INCLUDE_DIR}")
            target_compile_definitions(core_armsx2 PRIVATE SLATE_LINUX_VULKAN=1)
            message(STATUS "core_armsx2: enabling Linux SDL2+Vulkan presenter")
        endif()
    else()
        message(STATUS "core_armsx2: SDL2 not found; building headless presenter/audio stubs")
    endif()
endif()
set_target_properties(core_armsx2 PROPERTIES
    OUTPUT_NAME "core_armsx2"
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
