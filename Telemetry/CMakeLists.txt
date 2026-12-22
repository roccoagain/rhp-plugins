cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(TELEMETRY VERSION 0.1.0 LANGUAGES C CXX OBJCXX OBJC)

rhp_plugin(Telemetry
    NAME "Telemetry"
    CODE Tlmy
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
