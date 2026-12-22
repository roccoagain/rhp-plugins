cmake_minimum_required(VERSION 3.22)
set(PLUGIN_MACOS 12.0)
include(../Common/PluginKit.cmake)
project(FLINT VERSION 0.1.1 LANGUAGES C CXX OBJCXX OBJC)

rhp_plugin(Flint
    NAME "Flint"
    MAKER Flnt
    CODE Flt1
    FORMATS AU VST3
    OPTIONS VST3_CATEGORIES Fx Dynamics
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
