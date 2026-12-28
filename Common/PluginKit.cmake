# Everything a plugin's build shares. A plugin's CMakeLists.txt is:
#   cmake_minimum_required(VERSION 3.22)
#   include(../Common/PluginKit.cmake)      # before project(): it sets the oldest macOS the plugin runs on
#   project(MYPLUGIN VERSION 0.1.0 LANGUAGES ${PLUGIN_LANGUAGES})
#   rhp_plugin(MyPlugin NAME "My Plugin" CODE Abcd SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
# Optional: MAKER (manufacturer code, for plugins from before Rhpl), FORMATS (default AU and VST3, and only VST3 on Windows), and OPTIONS: anything else
# juce_add_plugin takes. For another macOS version, set PLUGIN_MACOS before the include.
# MAKER and CODE never change: saved projects find the plugin by them.
#
# Besides the plugin it makes two console apps:
#   <Plugin>Tests   from Tests/Main.cpp, with Common/Kit on the include path (#include "Kit.h")
#   <Plugin>Render  plays a sound file through the plugin and reports what changed (Common/Kit/Render.cpp)
# Both see the plugin's Source and Tests folders, its compile definitions, and KIT_PLUGIN_DIR = the plugin folder.
set(PLUGIN_KIT_DIR "${CMAKE_CURRENT_LIST_DIR}")
if(NOT PLUGIN_MACOS)
    # The oldest one GitHub has a Mac for, so the installer can be tried on it (.github/workflows/macos.yml).
    set(PLUGIN_MACOS 15.0)
endif()
# FORCE: project() stores a value of its own, which would win over this one in build folders that already exist.
set(CMAKE_OSX_DEPLOYMENT_TARGET "${PLUGIN_MACOS}" CACHE STRING "" FORCE)
if(WIN32)
    set(PLUGIN_LANGUAGES C CXX)
    # Puts Microsoft's runtime inside the plugin, so nobody has to install it.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    set(PLUGIN_LANGUAGES C CXX OBJCXX OBJC)
endif()

function(rhp_plugin target)
    cmake_parse_arguments(P "" "NAME;CODE;MAKER" "SOURCES;FORMATS;OPTIONS" ${ARGN})
    if(NOT P_MAKER)
        set(P_MAKER Rhpl)
    endif()
    if(NOT P_FORMATS)
        if(WIN32)
            set(P_FORMATS VST3)
        else()
            set(P_FORMATS AU VST3)
        endif()
    endif()
    if(NOT "AU_MAIN_TYPE" IN_LIST P_OPTIONS)
        list(APPEND P_OPTIONS AU_MAIN_TYPE kAudioUnitType_Effect)
    endif()
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    add_subdirectory(../JUCE JUCE)

    string(TOLOWER ${target} id)
    juce_add_plugin(${target}
        PRODUCT_NAME "${P_NAME}"
        COMPANY_NAME "Right Half-Plane"
        BUNDLE_ID com.righthalfplane.${id}
        PLUGIN_MANUFACTURER_CODE ${P_MAKER}
        PLUGIN_CODE ${P_CODE}
        FORMATS ${P_FORMATS}
        COPY_PLUGIN_AFTER_BUILD FALSE
        ${P_OPTIONS})

    # The shared look (Common/UI), processor code (Common/Plugin) and DSP (Common/Dsp).
    juce_add_binary_data(${target}UIFonts HEADER_NAME UIFonts.h NAMESPACE fonts
        SOURCES "${PLUGIN_KIT_DIR}/UI/Fonts/GeistMono-Medium.otf" "${PLUGIN_KIT_DIR}/UI/Fonts/GeistMono-SemiBold.otf")
    set_target_properties(${target}UIFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_sources(${target} PRIVATE ${P_SOURCES}
        "${PLUGIN_KIT_DIR}/UI/Look.cpp" "${PLUGIN_KIT_DIR}/UI/Widgets.cpp" "${PLUGIN_KIT_DIR}/Plugin/Processor.cpp")
    target_include_directories(${target} PUBLIC "${PLUGIN_KIT_DIR}/UI" "${PLUGIN_KIT_DIR}/Dsp" "${PLUGIN_KIT_DIR}/Plugin")
    target_compile_definitions(${target} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)

    # Linked last, so it wins: exact comparisons are meant.
    add_library(${target}Warnings INTERFACE)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(${target}Warnings INTERFACE -Wno-float-equal -Wno-implicit-int-float-conversion)
    endif()
    # No link-time optimisation: the plugins do not need it and builds stay quick.
    target_link_libraries(${target}
        PRIVATE ${target}UIFonts juce::juce_audio_utils juce::juce_dsp "$<$<PLATFORM_ID:Darwin>:-framework Accelerate>"
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags ${target}Warnings)

    foreach(app ${target}Tests ${target}Render)
        juce_add_console_app(${app} PRODUCT_NAME "${app}")
        target_include_directories(${app} PRIVATE "${PLUGIN_KIT_DIR}/Kit" Source Tests $<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>)
        target_compile_definitions(${app} PRIVATE $<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS> KIT_PLUGIN_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(${app} PRIVATE ${target})
    endforeach()
    target_sources(${target}Tests PRIVATE Tests/Main.cpp)
    target_sources(${target}Render PRIVATE "${PLUGIN_KIT_DIR}/Kit/Render.cpp")
endfunction()
