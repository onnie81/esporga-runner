# Copyright © 2026 Danele Murua
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)
project(esporga_runner C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(EXT ${CMAKE_CURRENT_SOURCE_DIR}/externals)
if (NOT EXISTS ${EXT}/lodepng/lodepng.cpp)
    message(FATAL_ERROR "externals missing: git submodule update --init --recursive")
endif()

add_executable(esporga_runner src/esporga_runner.cpp ${EXT}/lodepng/lodepng.cpp)
target_include_directories(esporga_runner PRIVATE ${EXT}/lodepng ${EXT}/libretro-common/include
    ${EXT}/Vulkan-Headers/include)
target_link_libraries(esporga_runner PRIVATE ${CMAKE_DL_LIBS})

if (ANDROID)
    target_link_libraries(esporga_runner PRIVATE log)
    if (ANDROID_ABI STREQUAL "arm64-v8a")
        add_subdirectory(${EXT}/libadrenotools adrenotools)
        target_link_libraries(esporga_runner PRIVATE adrenotools)
        target_compile_definitions(esporga_runner PRIVATE ESPORGA_ADRENOTOOLS)
    endif()
    set_target_properties(esporga_runner PROPERTIES OUTPUT_NAME libesporga_runner SUFFIX .so)
endif()

if (WIN32)
    target_sources(esporga_runner PRIVATE windows/esporga_runner.rc)
    set_source_files_properties(windows/esporga_runner.rc PROPERTIES OBJECT_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/windows/esporga_runner.manifest)
    target_include_directories(esporga_runner PRIVATE windows)
    target_link_libraries(esporga_runner PRIVATE winmm)
    target_link_options(esporga_runner PRIVATE -static)
endif()
