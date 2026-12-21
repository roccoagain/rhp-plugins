cmake_minimum_required(VERSION 3.22)
project(FLINT VERSION 0.1.1 LANGUAGES C CXX OBJCXX OBJC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")
add_subdirectory(../JUCE JUCE)

juce_add_plugin(Flint
    COMPANY_NAME "Right Half-Plane"
    BUNDLE_ID com.righthalfplane.flint
    PLUGIN_MANUFACTURER_CODE Flnt   # never change: saved projects find the plugin by this and PLUGIN_CODE
    PLUGIN_CODE Flt1
    FORMATS AU VST3
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD FALSE
    PRODUCT_NAME "Flint")
target_sources(Flint PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(Flint PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Flint
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

include(../Common/PluginKit.cmake)
plugin_ui(Flint)
plugin_kit(Flint)
