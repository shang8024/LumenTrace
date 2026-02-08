cmake_minimum_required(VERSION 3.24)

project(LumenTrace VERSION 0.1.0 LANGUAGES C CXX)

option(LUMENTRACE_BUILD_TESTS "Build the LumenTrace tests" ON)
option(LUMENTRACE_BUILD_BENCHMARKS "Build the programs that measure LumenTrace" ON)
option(LUMENTRACE_LTO "Use link-time optimisation in release builds" ON)
option(LUMENTRACE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# The libraries need this too, so it comes before them.
if(EMSCRIPTEN)
    add_compile_options(-fwasm-exceptions)
    add_link_options(-fwasm-exceptions)
endif()

include(cmake/dependencies.cmake)
find_package(Threads REQUIRED)

# Not every compiler has link-time optimisation.
set(lumentrace_lto OFF)
if(LUMENTRACE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT lumentrace_lto LANGUAGES CXX)
endif()

# Give one of the project's own targets its language level, optimisation and
# warnings.
function(lumentrace_set_defaults target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    set_target_properties(${target} PROPERTIES
        CXX_EXTENSIONS OFF
        INTERPROCEDURAL_OPTIMIZATION_RELEASE ${lumentrace_lto}
    )
    if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # With several parts, MinGW warns that it works on one at a time.
        target_link_options(${target} PRIVATE -flto-partition=one)
    endif()
    if(MSVC)
        # C4324 warns about the bytes that alignas adds.
        target_compile_options(${target} PRIVATE /W4 /wd4324 /permissive-)
        if(LUMENTRACE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        # -ffp-contract=off keeps a * b + c as two rounded steps, so every
        # compiler and processor gives the same pixels.
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
            -ffp-contract=off)
        if(LUMENTRACE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# Everything except main() lives in a library, so the tests link the same
# code the program runs.
add_library(lumentrace_core STATIC
    src/cli.cpp
    src/core/image.cpp
    src/core/sampler.cpp
    src/core/transform.cpp
    src/io/files.cpp
    src/io/image_file.cpp
    src/io/scene_file.cpp
    src/render/integrator.cpp
    src/render/parallel.cpp
    src/render/path_integrator.cpp
    src/render/renderer.cpp
    src/scene/bvh.cpp
    src/scene/camera.cpp
    src/scene/scene.cpp
    src/scene/shape.cpp
    src/scene/texture.cpp
)
target_include_directories(lumentrace_core PUBLIC src)
target_link_libraries(lumentrace_core
    PUBLIC Threads::Threads
    PRIVATE nlohmann_json::nlohmann_json png_static
)
lumentrace_set_defaults(lumentrace_core)

# Emscripten builds the renderer as a module for web pages, and nothing else.
if(EMSCRIPTEN)
    add_subdirectory(web)
    return()
endif()

add_executable(lumentrace src/main.cpp)
# On Windows the manifest lets a path have any characters. A MinGW linker takes
# it as a resource.
if(MSVC)
    target_sources(lumentrace PRIVATE src/lumentrace.manifest)
elseif(WIN32)
    target_sources(lumentrace PRIVATE src/lumentrace.rc)
endif()
target_link_libraries(lumentrace PRIVATE lumentrace_core)
lumentrace_set_defaults(lumentrace)

if(LUMENTRACE_BUILD_BENCHMARKS)
    add_executable(lumentrace_bench_bvh bench/bvh.cpp)
    target_link_libraries(lumentrace_bench_bvh PRIVATE lumentrace_core)
    lumentrace_set_defaults(lumentrace_bench_bvh)
endif()

if(LUMENTRACE_BUILD_TESTS)
    enable_testing()

    add_executable(lumentrace_tests
        tests/test_bvh.cpp
        tests/test_camera.cpp
        tests/test_cli.cpp
        tests/test_glass.cpp
        tests/test_image.cpp
        tests/test_main.cpp
        tests/test_maps.cpp
        tests/test_math.cpp
        tests/test_optics.cpp
        tests/test_parallel.cpp
        tests/test_path.cpp
        tests/test_render.cpp
        tests/test_sampling.cpp
        tests/test_scene_file.cpp
        tests/test_shading.cpp
        tests/test_shading_normal.cpp
        tests/test_shapes.cpp
        tests/test_texture.cpp
    )

    # The render test compares a picture of every scene with the one that Blender made
    # of it. A debug build takes minutes to render them, so only optimised builds run it.
    add_executable(lumentrace_reference_test tests/test_main.cpp tests/test_reference.cpp)

    foreach(target lumentrace_tests lumentrace_reference_test)
        target_link_libraries(${target} PRIVATE lumentrace_core)
        target_compile_definitions(${target} PRIVATE
            LUMENTRACE_SCENE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/scenes"
            LUMENTRACE_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/reference"
            LUMENTRACE_TEST_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/test-output"
        )
        lumentrace_set_defaults(${target})
    endforeach()
    add_test(NAME unit COMMAND lumentrace_tests)
    add_test(NAME reference COMMAND lumentrace_reference_test
        CONFIGURATIONS Release RelWithDebInfo MinSizeRel)

    # Run the real executable once per behaviour that main() owns.
    add_test(NAME cli.help COMMAND lumentrace --help)
    set_tests_properties(cli.help PROPERTIES PASS_REGULAR_EXPRESSION "Usage: lumentrace")

    add_test(NAME cli.unknown_option COMMAND lumentrace --unknown)
    set_tests_properties(cli.unknown_option PROPERTIES WILL_FAIL TRUE)

    add_test(NAME cli.render
        COMMAND "${CMAKE_COMMAND}"
            "-Drenderer=$<TARGET_FILE:lumentrace>"
            "-Dscene=${CMAKE_CURRENT_SOURCE_DIR}/scenes/shapes.json"
            "-Dimage=${CMAKE_CURRENT_BINARY_DIR}/cli-render-$<CONFIG>.png"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_render.cmake"
    )

    # No Windows code page but UTF-8 has all the characters of this file name.
    add_test(NAME cli.unicode_path
        COMMAND "${CMAKE_COMMAND}"
            "-Drenderer=$<TARGET_FILE:lumentrace>"
            "-Dscene=${CMAKE_CURRENT_SOURCE_DIR}/scenes/shapes.json"
            "-Dimage=${CMAKE_CURRENT_BINARY_DIR}/cli-图像-ñ-$<CONFIG>.png"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_render.cmake"
    )
endif()
