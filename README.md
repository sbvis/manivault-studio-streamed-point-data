# ManiVault Studio Streamed Point Data

A header-only C++20 utility library for reading, copying, and summarizing ManiVault Studio PointData through its storage-neutral visitor API.

The helpers work with PointData's public row, column, and range visitors. Storage backend behavior and cache policy remain owned by ManiVault PointData.

## Features

- Decode all PointData scalar types from a storage-neutral access view.
- Access a value by row and column with bounds and representation checks.
- Fetch rows, columns, selected rows or columns, and rectangular ranges through visitor callbacks.
- Copy rows, columns, selected dimensions, and ranges into caller-owned contiguous containers.
- Copy with progress callbacks, checked size arithmetic, and bounded row-chunk copies.
- Compute one-pass summaries: count, NaN and nonzero counts, sum, mean, extrema, variance, and standard deviation.
- Merge partial statistics accumulators for parallel or partitioned processing.

## Memory and errors

Fetching invokes the PointData visitor and does not materialize the complete dataset in this library. A view and its data pointer are for use during the callback; do not retain the pointer after the callback unless the view's lifetime token is retained and the backend permits that use.

Whole-result copy helpers resize the caller's output to hold the requested values. That allocation is proportional to the requested result. For large datasets, use fetch visitors or copyRowsInChunks with a caller-selected value budget. A chunk is limited to that many values except when one row alone is wider than the budget. The library does not guess the machine's available memory or change PointData's cache policy. Size arithmetic is checked before resizing.

Invalid datasets and malformed access views produce standard C++ exceptions such as std::invalid_argument, std::out_of_range, std::length_error, and std::runtime_error. Allocation failures (std::bad_alloc) and exceptions from PointData or user callbacks propagate to the caller. Callers should handle these at an application boundary where recovery is possible; catching every exception inside the library would hide failures and may leave the caller with a partial output.

## Storage backends

The helpers use the Points facade and its storage-neutral visitors, so the same read, copy, and statistics calls work with dense, tiled, and sparse data. The core translates subset row IDs and applies its backend behavior. The library does not materialize a dense dataset just to fetch a range.

Backend conversion, runtime cache or tile configuration, capability checks, and project resource staging are owned by ManiVault PointData and the project resource service. Use the corresponding Points APIs when an application needs to change those policies. Tiled and sparse storage are read-only through the current core APIs; writable operations should use the core's supported mutation or conversion APIs. This library does not claim that a read-only backend can be mutated.

### Very large datasets on small-RAM machines

A dense dataset is already fully resident in memory. This helper cannot make that source representation out-of-core. For datasets larger than available RAM, use the tiled backend from import or conversion and set its cache limits through the core-owned configuration:

~~~cpp
mv::pointdata::storage::StorageBackendConfiguration storageConfig;
storageConfig.cacheCapacity = 2;
storageConfig.cacheCapacityBytes = 64u * 1024u * 1024u;
~~~

These values bound the decoded tile cache, not the entire process memory. Leave headroom for the application, the active tile or range, and any output. Process reads with fetch visitors, which use the backend-provided views, or use copyRowsInChunks with a value budget so the helper only creates a small output chunk at a time. Avoid whole-result copy helpers for data that cannot fit in memory. Project resource staging is configured by the project resource service and remains independent of these copy helpers.
## Portability

The implementation uses standard C++20 facilities and has no operating-system APIs or processor-specific instructions. It is intended for the Linux, macOS, and Windows toolchains supported by the ManiVault PointData dependency. A compiler and standard library with C++20 support are required; actual platform compatibility follows the selected ManiVault build.

## Requirements

- C++20
- ManiVault PointData and its exported CMake target ManiVault::PointData
- Qt 6 Core, Gui, Network, Widgets, and WebEngineWidgets components

## CMake

FetchContent is supported by CMake. Find ManiVault PointData, then fetch this repository at a pinned tag or commit:

~~~cmake
find_package(ManiVault COMPONENTS PointData CONFIG REQUIRED)

include(FetchContent)

FetchContent_Declare(
    ManiVaultStudioStreamedPointData
    GIT_REPOSITORY https://github.com/sbvis/manivault-studio-streamed-point-data.git
    GIT_TAG <release-tag-or-commit>
)
FetchContent_MakeAvailable(ManiVaultStudioStreamedPointData)

target_link_libraries(MyPlugin PRIVATE ManiVaultStudio::StreamedPointData)
~~~

Include the umbrella header:

~~~cpp
#include <ManiVaultStudio/StreamedPointData.h>
~~~

### Optional streaming PCA

PCA utilities are a separate opt-in target because they require Eigen:

~~~cmake
find_package(Eigen3 CONFIG REQUIRED)
manivault_studio_enable_streamed_point_data_pca()
target_link_libraries(MyPlugin PRIVATE ManiVaultStudio::StreamedPointDataPCA)
~~~

Include `<ManiVaultStudio/StreamedPointData/Reduction.h>` to use `pcaStream`. It reads input through a caller-provided row-block loader and returns the projected values in the caller's output vector. The result still requires `numRows * numComponents` floats. The current PCA implementation also limits its working matrix to 512 MiB and throws `std::length_error` when the selected dimension count exceeds that limit.

## Headers

- ManiVaultStudio/StreamedPointData/ValueAccess.h: scalar decoding and checked view access.
- ManiVaultStudio/StreamedPointData/Fetch.h: visitor-based reads without materializing a full result.
- ManiVaultStudio/StreamedPointData/Copy.h: output materialization and progress callbacks.
- ManiVaultStudio/StreamedPointData/Statistics.h: streaming summaries and mergeable accumulation.
- ManiVaultStudio/StreamedPointData/Reduction.h: optional Eigen-based streaming PCA.
- ManiVaultStudio/StreamedPointData.h: umbrella include.

## Formatting

C++ formatting uses the repository .clang-format and spaces for indentation. Run clang-format on changed C++ headers before committing. CI checks the committed headers with clang-format.
