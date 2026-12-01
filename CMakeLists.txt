cmake_minimum_required(VERSION 3.20)

project(DoodleID LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(FetchContent)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(raylib)

add_compile_options(-Wall -Wextra)

find_package(Threads REQUIRED)

add_library(doodleid_nn src/nn/network.c)
target_include_directories(doodleid_nn PUBLIC src/nn)
target_link_libraries(doodleid_nn PUBLIC m)

add_library(doodleid_data src/data/dataset.c)
target_include_directories(doodleid_data PUBLIC src/data)
target_link_libraries(doodleid_data PUBLIC m)

add_library(doodleid_training src/training/training.c)
target_include_directories(doodleid_training PUBLIC src/training)
target_link_libraries(doodleid_training PUBLIC doodleid_nn doodleid_data)

add_library(doodleid_protocol src/protocol/protocol.c)
target_include_directories(doodleid_protocol PUBLIC src/protocol)

add_library(doodleid_app src/app/canvas.c src/app/dashboard.c)
target_include_directories(doodleid_app PUBLIC src/app)
target_link_libraries(doodleid_app PUBLIC raylib doodleid_data doodleid_nn)

add_executable(doodleid_server src/server/server.c)
target_link_libraries(doodleid_server PRIVATE doodleid_nn doodleid_data doodleid_protocol doodleid_app Threads::Threads)

add_executable(doodleid_client src/client/client.c)
target_link_libraries(doodleid_client PRIVATE doodleid_nn doodleid_data doodleid_training doodleid_protocol)

add_executable(doodleid_draw src/app/draw.c)
target_link_libraries(doodleid_draw PRIVATE doodleid_app)

add_executable(train_local tools/train_local.c)
target_link_libraries(train_local PRIVATE doodleid_nn doodleid_data doodleid_training)

enable_testing()

add_executable(test_network tests/test_network.c)
target_include_directories(test_network PRIVATE tests)
target_link_libraries(test_network PRIVATE doodleid_nn)
add_test(NAME network COMMAND test_network)

add_executable(test_protocol tests/test_protocol.c)
target_include_directories(test_protocol PRIVATE tests)
target_link_libraries(test_protocol PRIVATE doodleid_protocol Threads::Threads)
add_test(NAME protocol COMMAND test_protocol)

add_executable(test_dataset tests/test_dataset.c)
target_include_directories(test_dataset PRIVATE tests)
target_link_libraries(test_dataset PRIVATE doodleid_data)
add_test(NAME dataset COMMAND test_dataset)

set_tests_properties(network protocol dataset PROPERTIES TIMEOUT 30)
