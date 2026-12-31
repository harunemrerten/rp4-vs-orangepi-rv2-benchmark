cmake_minimum_required(VERSION 3.13)
project(testbench LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Iki kart icin de ayni optimizasyon: -march burada BILEREK verilmez, Buildroot arac zinciri belirler.
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(SDL2_IMAGE REQUIRED IMPORTED_TARGET SDL2_image)
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
pkg_check_modules(DRM REQUIRED IMPORTED_TARGET libdrm)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
add_executable(testbench ${SOURCES})
target_include_directories(testbench PRIVATE src)
target_compile_options(testbench PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
target_link_libraries(testbench PRIVATE PkgConfig::SDL2 PkgConfig::SDL2_IMAGE PkgConfig::ALSA PkgConfig::DRM Threads::Threads)
# Bellek dongusu libc memcpy'sine donusmesin (bkz. ram_load.cpp)
set_source_files_properties(src/bench/ram_load.cpp PROPERTIES COMPILE_OPTIONS "-fno-tree-loop-distribute-patterns")

install(TARGETS testbench DESTINATION opt/testbench)
install(DIRECTORY assets config DESTINATION opt/testbench)
