cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(CLUTCH VERSION 0.2.0 LANGUAGES ${PLUGIN_LANGUAGES})

# It was called Dead Time at first. Saved projects find it by MAKER and CODE, so those stay.
rhp_plugin(Clutch
    NAME "Clutch"
    MAKER Dtme
    CODE Dtm1
    SOURCES
        Source/PluginProcessor.cpp
        Source/Pattern.cpp
        Source/Presets.cpp
        Source/PluginEditor.cpp
        Source/UI/CurveView.cpp)
