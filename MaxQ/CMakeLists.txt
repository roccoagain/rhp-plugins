cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0" CACHE STRING "")   # must come before project()
project(MAXQ VERSION 0.1.1 LANGUAGES C CXX OBJCXX OBJC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_subdirectory(../JUCE JUCE)

juce_add_plugin(MaxQ
    COMPANY_NAME "Right Half-Plane"
    BUNDLE_ID com.righthalfplane.maxq
    PLUGIN_MANUFACTURER_CODE Maxq   # never change: saved projects find the plugin by this and PLUGIN_CODE
    PLUGIN_CODE Mxq1
    FORMATS AU
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE
    PRODUCT_NAME "Max Q")
target_sources(MaxQ PRIVATE
    Source/PluginProcessor.cpp Source/UndoHistory.cpp Source/SavedState.cpp Source/FactoryPresets.cpp
    Source/PluginEditor.cpp
    Source/UI/AssistantView.cpp Source/UI/Chain.cpp Source/UI/Control.cpp Source/UI/Display.cpp Source/UI/DisplayViews.cpp
    Source/UI/Drawing.cpp Source/UI/Home.cpp Source/UI/Levels.cpp Source/UI/Macro.cpp
    Source/UI/ModulePages.cpp Source/UI/ViewData.cpp)
target_compile_definitions(MaxQ PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 MAXQ_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(MaxQ
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

include(../Common/PluginKit.cmake)
plugin_ui(MaxQ)
plugin_kit(MaxQ)
