cmake_minimum_required(VERSION 3.21)
project(SeaTrain LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Self-contained .exe: the lab machine does not need the VC++ runtime installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_subdirectory(third_party)

add_executable(SeaTrain
    src/main.cpp
    src/app/App.h
    src/app/App.cpp)
target_include_directories(SeaTrain PRIVATE src)
target_link_libraries(SeaTrain PRIVATE glfw glad glm imgui stb miniaudio)
if(MSVC)
    target_compile_options(SeaTrain PRIVATE /W4 /utf-8 /permissive-)
else()
    target_compile_options(SeaTrain PRIVATE -Wall -Wextra)
endif()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/src PREFIX src FILES
    src/main.cpp src/app/App.h src/app/App.cpp)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT SeaTrain)
