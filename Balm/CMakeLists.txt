cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(BALM VERSION 0.1.1 LANGUAGES C CXX OBJCXX OBJC)

rhp_plugin(Balm
    NAME "Balm"
    MAKER Balm
    CODE Blm1
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/GraphView.cpp)
