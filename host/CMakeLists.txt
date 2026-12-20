# frank-mac — the desktop build (SDL2): cmake -S host -B build-host && cmake --build build-host
# SPDX-License-Identifier: GPL-2.0-only
cmake_minimum_required(VERSION 3.19)
project(frank_mac_host C)
set(CMAKE_C_STANDARD 11)

find_package(SDL2 REQUIRED)
include(${CMAKE_CURRENT_LIST_DIR}/../cmake/mac_variants.cmake)
mac_variants(MAC_OBJS)

add_executable(frank-mac-host host_sdl.c ../src/machines.c ../src/keymap.c ${MAC_OBJS})
target_include_directories(frank-mac-host PRIVATE ../src ${SDL2_INCLUDE_DIRS})
target_link_libraries(frank-mac-host ${SDL2_LIBRARIES})
target_compile_options(frank-mac-host PRIVATE -O2 -Wall)
