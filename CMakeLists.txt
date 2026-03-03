cmake_minimum_required(VERSION 3.24)

project(LumenTrace VERSION 0.1.0 LANGUAGES C CXX)

option(LUMENTRACE_BUILD_TESTS "Build the LumenTrace tests" ON)
option(LUMENTRACE_BUILD_BENCHMARKS "Build the program that measures the speed of LumenTrace" OFF)
option(LUMENTRACE_LTO "Use link-time optimisation in release builds" ON)
option(LUMENTRACE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# The libraries need this too, so it comes before them.
if(EMSCRIPTEN)
    add_compile_options(-fwasm-exceptions)
    add_link_options(-fwasm-exceptions)
endif()

# The first configure downloads the libraries from their authors, and stops if
# a file is not the one expected.
include(FetchContent)

# zlib is the compression inside PNG files. OVERRIDE_FIND_PACKAGE hands this
# copy to libpng when it looks for zlib.
set(ZLIB_BUILD_SHARED OFF)
set(ZLIB_BUILD_TESTING OFF)
set(ZLIB_INSTALL OFF)
FetchContent_Declare(ZLIB
    URL https://github.com/madler/zlib/releases/download/v1.4/zlib-1.4.tar.xz
    URL_HASH SHA256=4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    OVERRIDE_FIND_PACKAGE
)
FetchContent_MakeAvailable(ZLIB)
add_library(ZLIB::ZLIB ALIAS zlibstatic)

# libpng is the reference library for PNG files. Without awk it takes the
# settings that come with it. With awk it works out its own, and can mix in
# those of a zlib that is installed on the computer.
set(AWK OFF)
set(PNG_SHARED OFF)
set(PNG_FRAMEWORK OFF)
set(PNG_TESTS OFF)
set(PNG_TOOLS OFF)
set(SKIP_INSTALL_ALL ON)
FetchContent_Declare(libpng
    URL https://downloads.sourceforge.net/project/libpng/libpng16/1.6.59/libpng-1.6.59.tar.xz
    URL_HASH SHA256=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
)
FetchContent_MakeAvailable(libpng)

# JSON for Modern C++ parses scene files.
set(JSON_BuildTests OFF)
set(JSON_Install OFF)
set(JSON_SystemInclude ON)
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
)
FetchContent_MakeAvailable(nlohmann_json)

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
    add_executable(lumentrace_benchmark_bvh tools/benchmark_bvh.cpp)
    target_link_libraries(lumentrace_benchmark_bvh PRIVATE lumentrace_core)
    lumentrace_set_defaults(lumentrace_benchmark_bvh)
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
