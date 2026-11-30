cmake_minimum_required(VERSION 3.21)
project(terraforge VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TF_ENABLE_X11 "Build the optional X11 presentation backend (Linux)" ON)
option(TF_BUILD_TESTS "Build TerraForge unit tests" ON)

# ---------------------------------------------------------------------------
# Core: header-only, dependency free.
# ---------------------------------------------------------------------------
add_library(tf_core INTERFACE)
target_include_directories(tf_core INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)

# ---------------------------------------------------------------------------
# Render: thin RHI + software backend, X11 is optional.
# ---------------------------------------------------------------------------
add_library(tf_render STATIC src/SoftwareRHI.cpp)
target_include_directories(tf_render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(tf_render PUBLIC tf_core)

if(TF_ENABLE_X11 AND UNIX AND NOT APPLE)
    find_package(X11)
    if(X11_FOUND)
        target_sources(tf_render PRIVATE src/X11Window.cpp)
        target_compile_definitions(tf_render PUBLIC TF_ENABLE_X11=1)
        target_link_libraries(tf_render PUBLIC X11::X11)
        message(STATUS "TerraForge: X11 backend enabled")
    else()
        message(WARNING "TerraForge: X11 not found, building headless")
    endif()
else()
    message(STATUS "TerraForge: headless build (TF_ENABLE_X11=${TF_ENABLE_X11})")
endif()

# ---------------------------------------------------------------------------
# Applications
# ---------------------------------------------------------------------------
add_executable(tf_tile_view apps/tile_view.cpp)
target_link_libraries(tf_tile_view PRIVATE tf_render tf_core)

add_custom_target(tf_m0_preview
    COMMAND tf_tile_view --width 128 --height 128 --scale 3 --seed 1337
            --terrain classic --headless --grid --out ${CMAKE_BINARY_DIR}/terraforge_m0.png
    DEPENDS tf_tile_view
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Generating Milestone 0 terrain preview (classic generator)")

add_custom_target(tf_m1_preview
    COMMAND tf_tile_view --width 256 --height 256 --scale 2 --seed 1337
            --terrain full --headless --out ${CMAKE_BINARY_DIR}/terraforge_m1.png
    DEPENDS tf_tile_view
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Generating Milestone 1 terrain preview (erosion + rivers)")

add_executable(tf_visual apps/tf_visual.cpp)
target_link_libraries(tf_visual PRIVATE tf_render tf_core)

add_custom_target(tf_m2_preview
    COMMAND tf_visual --headless --out-prefix ${CMAKE_BINARY_DIR}/terraforge_m2_
            --scale 1
    DEPENDS tf_visual
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Generating Milestone 2 day/night and isometric previews")

add_executable(tf_god_sim apps/tf_god_sim.cpp)
target_link_libraries(tf_god_sim PRIVATE tf_render tf_core)

add_custom_target(tf_m6_preview
    COMMAND tf_god_sim --headless --width 128 --height 128 --scale 2
            --seed 1337 --out ${CMAKE_BINARY_DIR}/terraforge_m6.png
            --report ${CMAKE_BINARY_DIR}/terraforge_m6_report.txt
    DEPENDS tf_god_sim
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Generating Milestone 6 scripted vertical-slice snapshot")


# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(TF_BUILD_TESTS)
    enable_testing()
    add_executable(tf_core_tests tests/core_tests.cpp)
    target_link_libraries(tf_core_tests PRIVATE tf_core)
    add_test(NAME tf_core_tests COMMAND tf_core_tests)

    foreach(extra_test terrain_tests visual_tests visual_integration_tests sim_tests
                    politics_tests border_tests lod_tests save_tests god_tests)
        if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/${extra_test}.cpp)
            add_executable(tf_${extra_test} tests/${extra_test}.cpp)
            target_link_libraries(tf_${extra_test} PRIVATE tf_core)
            add_test(NAME tf_${extra_test} COMMAND tf_${extra_test})
        endif()
    endforeach()
endif()
