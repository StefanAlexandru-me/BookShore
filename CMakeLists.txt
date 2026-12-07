cmake_minimum_required(VERSION 3.20)
project(BookShore LANGUAGES CXX)

# Use C++17 across all platforms (desktop and Android NDK)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# ------------------------------------------------------------------------------
# 1. Fetch and build SDL3 automatically (no manual installation required)
# ------------------------------------------------------------------------------
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)

# On desktop, build SDL3 as a static library so the executable runs out-of-the-box
# without needing to copy SDL3 shared libraries/DLLs next to the binary.
if(NOT ANDROID)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()

FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        release-3.2.8
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(SDL3)

# ------------------------------------------------------------------------------
# 2. Fetch Dear ImGui and build it with the SDL3 + SDL_Renderer3 backends
# ------------------------------------------------------------------------------
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.9
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui PUBLIC SDL3::SDL3)

# ------------------------------------------------------------------------------
# 3. BookShore Application Target (Desktop executable or Android shared library)
# ------------------------------------------------------------------------------
set(BOOKSHORE_SOURCES
    src/main.cpp
    src/vault.cpp
    src/parser.cpp
    src/ui.cpp
)

if(ANDROID)
    # Android NDK packages SDL3 apps as a shared library loaded by SDLActivity
    add_library(BookShore SHARED ${BOOKSHORE_SOURCES})
else()
    add_executable(BookShore ${BOOKSHORE_SOURCES})
endif()

target_include_directories(BookShore PRIVATE src)
target_link_libraries(BookShore PRIVATE imgui SDL3::SDL3)

# Enable helpful compiler warnings while keeping output clean
if(MSVC)
    target_compile_options(BookShore PRIVATE /W3)
else()
    target_compile_options(BookShore PRIVATE -Wall -Wextra)
endif()
