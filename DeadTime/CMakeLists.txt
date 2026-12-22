cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(DEADTIME VERSION 0.1.1 LANGUAGES C CXX OBJCXX OBJC)

rhp_plugin(DeadTime
    NAME "Dead Time"
    MAKER Dtme
    CODE Dtm1
    SOURCES
        Source/PluginProcessor.cpp
        Source/Pattern.cpp
        Source/Presets.cpp
        Source/PluginEditor.cpp
        Source/UI/CurveView.cpp)
