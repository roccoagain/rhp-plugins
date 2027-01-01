cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(DIOPTER VERSION 0.1.0 LANGUAGES ${PLUGIN_LANGUAGES})

rhp_plugin(Diopter
    NAME "Diopter"
    CODE Dipt
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/Lens.cpp)
