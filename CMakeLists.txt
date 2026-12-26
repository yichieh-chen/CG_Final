cmake_minimum_required(VERSION 3.21)
project(SeaTrain LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Self-contained .exe: the lab machine does not need the VC++ runtime installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_subdirectory(third_party)

file(GLOB_RECURSE SEATRAIN_SOURCES CONFIGURE_DEPENDS src/*.h src/*.cpp)
list(REMOVE_ITEM SEATRAIN_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)

# Everything but main(), so that tests can link the same code.
add_library(seatrain_lib STATIC ${SEATRAIN_SOURCES})
target_include_directories(seatrain_lib PUBLIC src)
# Only for the file that needs it, so that a compiler cache can share all others between working copies.
set_source_files_properties(src/core/Assets.cpp PROPERTIES COMPILE_DEFINITIONS "SEATRAIN_SOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\"")
target_link_libraries(seatrain_lib PUBLIC glfw glad glm imgui stb miniaudio)
if(WIN32)
    target_link_libraries(seatrain_lib PUBLIC imm32) # input methods
endif()
if(MSVC)
    target_compile_options(seatrain_lib PUBLIC /W4 /utf-8 /permissive-)
    target_compile_definitions(seatrain_lib PUBLIC NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(seatrain_lib PUBLIC -Wall -Wextra)
endif()

add_executable(SeaTrain src/main.cpp)
target_link_libraries(SeaTrain PRIVATE seatrain_lib)
if(MSVC)
    target_sources(SeaTrain PRIVATE src/SeaTrain.manifest) # folders may have names in any language
endif()
# Keep the executable's folder complete, so it can be copied and handed in as is.
add_custom_command(TARGET SeaTrain POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:SeaTrain>/assets)
if(WIN32)
    add_custom_command(TARGET SeaTrain POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/src/benchmark.bat $<TARGET_FILE_DIR:SeaTrain>)
endif()

enable_testing()
file(GLOB SEATRAIN_TESTS CONFIGURE_DEPENDS tests/test_*.cpp)
foreach(test_source ${SEATRAIN_TESTS})
    get_filename_component(test_name ${test_source} NAME_WE)
    add_executable(${test_name} ${test_source})
    target_link_libraries(${test_name} PRIVATE seatrain_lib)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/src PREFIX src FILES ${SEATRAIN_SOURCES})
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT SeaTrain)
