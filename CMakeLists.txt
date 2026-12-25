cmake_minimum_required(VERSION 3.16)
project(GraphBoard VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Option to statically link the C/C++ runtime into a single standalone executable.
option(GRAPHBOARD_STATIC_RUNTIME "Link runtime statically for a standalone binary" ON)

if (GRAPHBOARD_STATIC_RUNTIME AND MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

find_package(Threads REQUIRED)

add_library(graphboard_core STATIC
    src/core/Json.cpp
    src/document/Document.cpp
    src/document/Command.cpp
    src/document/Persistence.cpp
    src/graph/KnowledgeGraph.cpp
    src/graph/ForceLayout.cpp
    src/whiteboard/Whiteboard.cpp
    src/tools/ToolModules.cpp
    src/app/Application.cpp
)

target_include_directories(graphboard_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(graphboard_core PUBLIC Threads::Threads)

if (MSVC)
    target_compile_options(graphboard_core PRIVATE /W4 /utf-8)
    target_compile_definitions(graphboard_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(graphboard_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if (WIN32)
    add_executable(graphboard src/main.cpp src/gui/Win32Gui.cpp)
    target_compile_definitions(graphboard PRIVATE UNICODE _UNICODE)
    target_link_libraries(graphboard PRIVATE graphboard_core comdlg32 gdi32 user32)
    if (MSVC)
        target_compile_options(graphboard PRIVATE /W4 /utf-8)
    endif()
else()
    add_executable(graphboard src/main.cpp)
    target_link_libraries(graphboard PRIVATE graphboard_core)
endif()

if (GRAPHBOARD_STATIC_RUNTIME AND MINGW)
    target_link_options(graphboard PRIVATE -static -static-libgcc -static-libstdc++)
endif()

enable_testing()
add_executable(test_graphboard tests/test_graphboard.cpp)
target_link_libraries(test_graphboard PRIVATE graphboard_core)
if (GRAPHBOARD_STATIC_RUNTIME AND MINGW)
    target_link_options(test_graphboard PRIVATE -static -static-libgcc -static-libstdc++)
endif()
add_test(NAME GraphBoardUnitTests COMMAND test_graphboard)
