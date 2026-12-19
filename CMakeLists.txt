cmake_minimum_required(VERSION 3.20)
project(wt_cheat LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT MSVC)
    message(FATAL_ERROR "This project targets MSVC (x64) only.")
endif()

add_compile_definitions(
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
)

add_compile_options(/utf-8 /MP /permissive- /W3)

# ---------------------------------------------------------------------------
# ImGui
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
    imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.8.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)

# ---------------------------------------------------------------------------
# Shared code
# ---------------------------------------------------------------------------
add_library(wt_core STATIC
    src/mem/backend.cpp
    src/mem/byovd.cpp
    src/mem/pattern.cpp
    src/mem/process.cpp
    src/config/config.cpp
    src/game/sdk.cpp
    src/features/esp.cpp
    src/features/aimbot.cpp
    src/overlay/overlay.cpp
    src/menu/menu.cpp
)
target_include_directories(wt_core PUBLIC src)
target_link_libraries(wt_core PUBLIC imgui_lib d3d11 dxgi dwmapi psapi user32 gdi32 shell32)

# ---------------------------------------------------------------------------
# Cheat (windowed overlay)
# ---------------------------------------------------------------------------
add_executable(wt_cheat WIN32 src/main.cpp)
target_link_libraries(wt_cheat PRIVATE wt_core)

# ---------------------------------------------------------------------------
# Offset scanner / config verifier (console)
# ---------------------------------------------------------------------------
add_executable(wt_scan src/tools/scanner.cpp)
target_link_libraries(wt_scan PRIVATE wt_core)

# ---------------------------------------------------------------------------
# Copy runtime config next to binaries
# ---------------------------------------------------------------------------
foreach(tgt wt_cheat wt_scan)
    add_custom_command(TARGET ${tgt} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_SOURCE_DIR}/offsets.ini
            $<TARGET_FILE_DIR:${tgt}>/offsets.ini
    )
endforeach()
