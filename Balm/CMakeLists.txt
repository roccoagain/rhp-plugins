cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "")   # must come before project()
project(BALM VERSION 0.1.1 LANGUAGES C CXX OBJCXX OBJC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_subdirectory(../JUCE JUCE)

add_library(BalmWarnings INTERFACE)   # linked last, so it wins: exact comparisons are meant
target_compile_options(BalmWarnings INTERFACE -Wno-float-equal -Wno-implicit-int-float-conversion)
juce_add_plugin(Balm
    COMPANY_NAME "Right Half-Plane"
    BUNDLE_ID com.righthalfplane.balm
    PLUGIN_MANUFACTURER_CODE Balm   # never change: saved projects find the plugin by this and PLUGIN_CODE
    PLUGIN_CODE Blm1
    FORMATS AU
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE
    PRODUCT_NAME "Balm")
target_sources(Balm PRIVATE
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/UI/GraphView.cpp)
target_compile_definitions(Balm PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 BALM_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(Balm
    PRIVATE juce::juce_audio_utils juce::juce_dsp "-framework Accelerate"
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags BalmWarnings)   # no link-time optimisation: the plugin does not need it and builds stay quick

include(../Common/PluginKit.cmake)
plugin_ui(Balm)
plugin_kit(Balm)
