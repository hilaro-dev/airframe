cmake_minimum_required(VERSION 3.20)

project(airframe VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# Disable unnecessary Raylib extras before fetching
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.7
    GIT_SHALLOW TRUE
)

FetchContent_Declare(
    rlimgui
    GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
    GIT_TAG Raylib_5_5
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(raylib imgui rlimgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
)

add_library(rlimgui STATIC
    ${rlimgui_SOURCE_DIR}/rlImGui.cpp
)
target_compile_definitions(rlimgui PUBLIC
    NO_FONT_AWESOME
)
target_include_directories(rlimgui PUBLIC
    ${rlimgui_SOURCE_DIR}
)
target_link_libraries(rlimgui PUBLIC
    raylib
    imgui
)

find_package(Threads REQUIRED)

add_executable(airframe
    src/main.cpp
    src/input/KeyboardInput.cpp
    src/input/SerialInput.cpp
    src/input/VisionUdpInput.cpp
    src/physics/FlightModel.cpp
    src/ui/FlightHud.cpp
    src/ui/GcsLayout.cpp
    src/world/CameraController.cpp
    src/world/WorldRenderer.cpp
)
target_include_directories(airframe PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(airframe PRIVATE
    rlimgui
    Threads::Threads
)
if(WIN32)
    target_link_libraries(airframe PRIVATE ws2_32)
endif()

if(MSVC)
    target_compile_options(airframe PRIVATE /W4)
else()
    target_compile_options(airframe PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_custom_command(TARGET airframe POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets
        $<TARGET_FILE_DIR:airframe>/assets
    COMMENT "Copying runtime font assets to output directory"
)
