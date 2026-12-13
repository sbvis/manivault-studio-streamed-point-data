cmake_minimum_required(VERSION 3.22)
project(ManiVaultStudioStreamedPointData LANGUAGES CXX)

add_library(ManiVaultStudioStreamedPointData INTERFACE)
add_library(ManiVaultStudio::StreamedPointData ALIAS ManiVaultStudioStreamedPointData)

target_include_directories(ManiVaultStudioStreamedPointData
    INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(ManiVaultStudioStreamedPointData
    INTERFACE
        ManiVault::PointData
)

target_compile_features(ManiVaultStudioStreamedPointData INTERFACE cxx_std_20)