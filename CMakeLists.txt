cmake_minimum_required(VERSION 3.22)
project(ManiVaultStudioStreamedPointData LANGUAGES CXX)

find_package(ManiVault COMPONENTS PointData CONFIG REQUIRED)
find_package(Qt6 COMPONENTS Core Gui Network Widgets WebEngineWidgets CONFIG REQUIRED)

add_library(ManiVaultStudioStreamedPointData INTERFACE)
add_library(ManiVaultStudio::StreamedPointData ALIAS ManiVaultStudioStreamedPointData)

target_include_directories(ManiVaultStudioStreamedPointData
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${ManiVault_INCLUDE_DIR}"
)

target_link_libraries(ManiVaultStudioStreamedPointData
    INTERFACE
        ManiVault::PointData
        Qt6::Core
        Qt6::Gui
        Qt6::Network
        Qt6::Widgets
        Qt6::WebEngineWidgets
)

target_compile_features(ManiVaultStudioStreamedPointData INTERFACE cxx_std_20)
