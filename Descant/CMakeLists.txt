cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "")   # must come before project()
project(DESCANT VERSION 0.1.0 LANGUAGES C CXX OBJCXX OBJC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_subdirectory(../JUCE JUCE)

add_library(DescantWarnings INTERFACE)   # linked last, so it wins: exact comparisons are meant
target_compile_options(DescantWarnings INTERFACE -Wno-float-equal -Wno-implicit-int-float-conversion)
juce_add_plugin(Descant
    COMPANY_NAME "Right Half-Plane"
    BUNDLE_ID com.righthalfplane.descant
    PLUGIN_MANUFACTURER_CODE Rhpl   # never change: saved projects find the plugin by this and PLUGIN_CODE
    PLUGIN_CODE Dscn
    FORMATS AU
    AU_MAIN_TYPE kAudioUnitType_MusicEffect   # an effect that also takes MIDI notes
    NEEDS_MIDI_INPUT TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PRODUCT_NAME "Descant")
target_sources(Descant PRIVATE
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/UI/Views.cpp)
target_compile_definitions(Descant PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 DESCANT_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(Descant
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags DescantWarnings)   # no link-time optimisation: the plugin does not need it and builds stay quick

include(../Common/PluginKit.cmake)
plugin_ui(Descant)
plugin_kit(Descant)
