cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(PITCHEDITOR VERSION 0.1.0 LANGUAGES C CXX OBJCXX OBJC)

rhp_plugin(PitchEditor
    NAME "Pitch Editor"
    CODE Ptch
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/NoteView.cpp)
