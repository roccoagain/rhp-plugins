cmake_minimum_required(VERSION 3.22)
include(../Common/PluginKit.cmake)
project(DESCANT VERSION 0.1.0 LANGUAGES C CXX OBJCXX OBJC)

rhp_plugin(Descant
    NAME "Descant"
    CODE Dscn
    OPTIONS
        AU_MAIN_TYPE kAudioUnitType_MusicEffect   # an effect that also takes MIDI notes
        NEEDS_MIDI_INPUT TRUE
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/Views.cpp)
