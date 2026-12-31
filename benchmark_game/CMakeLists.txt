cmake_minimum_required(VERSION 3.10)
project(BenchMarkApp)

set(CMAKE_CXX_STANDARD 17)

find_package(SDL2 REQUIRED)
include_directories(${SDL2_INCLUDE_DIRS})

add_executable(benchmark main.cpp)

# SDL2_ttf eklendi
target_link_libraries(benchmark ${SDL2_LIBRARIES} SDL2_mixer SDL2_image SDL2_ttf)