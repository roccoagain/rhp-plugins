cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "")   # must come before project()
project(DEADTIME VERSION 0.1.1 LANGUAGES C CXX OBJCXX OBJC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_subdirectory(../JUCE JUCE)

add_library(DeadTimeWarnings INTERFACE)   # linked last, so it wins: exact comparisons are meant
target_compile_options(DeadTimeWarnings INTERFACE -Wno-float-equal -Wno-implicit-int-float-conversion)
juce_add_plugin(DeadTime
    COMPANY_NAME "Right Half-Plane"
    BUNDLE_ID com.righthalfplane.deadtime
    PLUGIN_MANUFACTURER_CODE Dtme   # never change: saved projects find the plugin by this and PLUGIN_CODE
    PLUGIN_CODE Dtm1
    FORMATS AU
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE
    PRODUCT_NAME "Dead Time")
target_sources(DeadTime PRIVATE
    Source/PluginProcessor.cpp Source/Pattern.cpp Source/Presets.cpp Source/PluginEditor.cpp
    Source/UI/CurveView.cpp)
target_compile_definitions(DeadTime PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 DEADTIME_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(DeadTime
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags DeadTimeWarnings)   # no link-time optimisation: the plugin does not need it and builds stay quick

include(../Common/PluginKit.cmake)
plugin_ui(DeadTime)
plugin_kit(DeadTime)
