# ManiVault Studio Streamed Point Data

Header-only helpers for reading streamed ManiVault point data from plugins.

## CMake usage

Call `find_package(ManiVault COMPONENTS PointData CONFIG REQUIRED)` before making this dependency available, so the `ManiVault::PointData` target exists.

```cmake
include(FetchContent)

FetchContent_Declare(
    ManiVaultStudioStreamedPointData
    GIT_REPOSITORY https://github.com/sbvis/manivault-studio-streamed-point-data.git
    GIT_TAG <release-tag-or-commit>
)
FetchContent_MakeAvailable(ManiVaultStudioStreamedPointData)

target_link_libraries(MyPlugin PRIVATE ManiVaultStudio::StreamedPointData)
```

Include the helper with:

```cpp
#include <ManiVaultStudio/StreamedPointData.h>
```

Pin `GIT_TAG` to a release tag or commit hash so builds use a known version.