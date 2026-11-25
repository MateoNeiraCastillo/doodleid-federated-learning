cmake_minimum_required(VERSION 3.20)

project(DoodleID LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra)

add_library(doodleid_nn src/nn/network.c)
target_include_directories(doodleid_nn PUBLIC src/nn)
target_link_libraries(doodleid_nn PUBLIC m)
