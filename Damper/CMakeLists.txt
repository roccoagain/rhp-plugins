cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(DAMPER VERSION 0.1.3 LANGUAGES ${PLUGIN_LANGUAGES})

# It was called Balm at first. Saved projects find it by MAKER and CODE, so those stay.
rhp_plugin(Damper
    NAME "Damper"
    MAKER Balm
    CODE Blm1
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/GraphView.cpp)
