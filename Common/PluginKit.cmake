# Shared build pieces for every plugin in this folder. In a plugin's CMakeLists.txt, after juce_add_plugin:
#   include(../Common/PluginKit.cmake)
#   plugin_ui(MyPlugin)                        # the shared look and controls in Common/UI
#   plugin_kit(MyPlugin LINK MyPluginExtras)   # LINK: any extra libraries the plugin links privately (binary data)
# Adds two console apps:
#   <Plugin>Tests   from Tests/Main.cpp, with Common/Kit on the include path (#include "Kit.h")
#   <Plugin>Render  plays a sound file through the plugin and reports what changed (Common/Kit/Render.cpp)
# Both see the plugin's Source and Tests folders, its compile definitions, and KIT_PLUGIN_DIR = the plugin folder.
set(PLUGIN_KIT_DIR "${CMAKE_CURRENT_LIST_DIR}")

# The shared look (Common/UI) and meters (Common/Dsp). Call plugin_ui(MyPlugin) after juce_add_plugin, then #include <Widgets.h> (or just <Look.h>).
function(plugin_ui target)
    juce_add_binary_data(${target}UIFonts HEADER_NAME UIFonts.h NAMESPACE fonts
        SOURCES "${PLUGIN_KIT_DIR}/UI/Fonts/GeistMono-Medium.otf" "${PLUGIN_KIT_DIR}/UI/Fonts/GeistMono-SemiBold.otf")
    set_target_properties(${target}UIFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_sources(${target} PRIVATE "${PLUGIN_KIT_DIR}/UI/Look.cpp" "${PLUGIN_KIT_DIR}/UI/Widgets.cpp" "${PLUGIN_KIT_DIR}/Plugin/Processor.cpp")
    target_include_directories(${target} PUBLIC "${PLUGIN_KIT_DIR}/UI" "${PLUGIN_KIT_DIR}/Dsp" "${PLUGIN_KIT_DIR}/Plugin")
    target_link_libraries(${target} PRIVATE ${target}UIFonts)
endfunction()

function(plugin_kit target)
    cmake_parse_arguments(KIT "" "" "LINK" ${ARGN})
    foreach(app ${target}Tests ${target}Render)
        juce_add_console_app(${app} PRODUCT_NAME "${app}")
        target_include_directories(${app} PRIVATE "${PLUGIN_KIT_DIR}/Kit" Source Tests $<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>)
        target_compile_definitions(${app} PRIVATE $<TARGET_PROPERTY:${target},COMPILE_DEFINITIONS> KIT_PLUGIN_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(${app} PRIVATE ${target} ${KIT_LINK})
    endforeach()
    target_sources(${target}Tests PRIVATE Tests/Main.cpp)
    target_sources(${target}Render PRIVATE "${PLUGIN_KIT_DIR}/Kit/Render.cpp")
endfunction()
