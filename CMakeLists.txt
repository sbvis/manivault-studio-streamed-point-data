cmake_minimum_required(VERSION 3.22)
project(ManiVaultStudioStreamedPointData LANGUAGES CXX)

if(NOT TARGET ManiVault::PointData)
    find_package(ManiVault COMPONENTS PointData CONFIG REQUIRED)
endif()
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

# Opt-in PCA routines require Eigen; keep the base streaming utilities dependency-light.
function(manivault_studio_enable_streamed_point_data_pca)
    if(NOT TARGET Eigen3::Eigen)
        message(FATAL_ERROR "Eigen3::Eigen must be available to use streamed point-data PCA")
    endif()

    if(NOT TARGET ManiVaultStudio::StreamedPointDataPCA)
        add_library(ManiVaultStudioStreamedPointDataPCA INTERFACE)
        add_library(ManiVaultStudio::StreamedPointDataPCA ALIAS ManiVaultStudioStreamedPointDataPCA)
        target_link_libraries(ManiVaultStudioStreamedPointDataPCA
            INTERFACE ManiVaultStudio::StreamedPointData Eigen3::Eigen)
        target_compile_features(ManiVaultStudioStreamedPointDataPCA INTERFACE cxx_std_20)
    endif()
endfunction()
