cmake_minimum_required(VERSION 3.16)
project(JEOLOTX_ENGINE LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(jeolotx INTERFACE)
target_include_directories(jeolotx INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/src/game
    ${CMAKE_CURRENT_SOURCE_DIR}/src/world
    ${CMAKE_CURRENT_SOURCE_DIR}/src/render
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui)

add_executable(worldgen apps/worldgen.cpp)
target_link_libraries(worldgen PRIVATE jeolotx)

add_executable(game apps/game.cpp)
target_link_libraries(game PRIVATE jeolotx)

add_executable(smoke tests/smoke.cpp)
target_link_libraries(smoke PRIVATE jeolotx)

enable_testing()
add_test(NAME smoke COMMAND smoke)
