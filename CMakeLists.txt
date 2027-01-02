cmake_minimum_required(VERSION 3.21)
project(MapTemplateManager LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# For PluginManifest.hpp. The release workflow sets it to the tag.
set(PLUGIN_VERSION "0.0.0-dev" CACHE STRING "Version of the plugin")
set(CMAKE_AUTOMOC ON)

# More modules go here and in target_link_libraries
find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Widgets)

add_library(MapTemplateManager MODULE
    include/Dxt1.hpp
    include/icons.hpp
    include/MapTemplateManager.hpp
    include/MapTemplateManagerWidget.hpp
    include/MapTemplates.hpp
    include/PluginManifest.hpp
    include/RLMMInterface.hpp
    include/TemplateIndex.hpp
    include/TemplateRepository.hpp
    include/TemplateTasks.hpp
    include/ToolkitPaths.hpp
    include/UdkFolder.hpp
    src/Dxt1.cpp
    src/icons.cpp
    src/MapTemplateManager.cpp
    src/MapTemplateManagerWidget.cpp
    src/MapTemplates.cpp
    src/TemplateIndex.cpp
    src/TemplateRepository.cpp
    src/TemplateTasks.cpp
    src/UdkFolder.cpp
)
target_include_directories(MapTemplateManager PRIVATE include)
target_compile_definitions(MapTemplateManager PRIVATE PLUGIN_VERSION="${PLUGIN_VERSION}")
target_link_libraries(MapTemplateManager PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Widgets)

install(TARGETS MapTemplateManager DESTINATION .)
