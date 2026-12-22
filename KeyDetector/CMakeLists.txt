cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(KEYDETECTOR VERSION 0.1.0 LANGUAGES C CXX OBJCXX OBJC)

rhp_plugin(KeyDetector
    NAME "Key Detector"
    CODE Kydt
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
