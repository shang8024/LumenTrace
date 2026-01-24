cmake_minimum_required(VERSION 3.24)

project(LumenTrace VERSION 0.1.0 LANGUAGES C CXX)

option(LUMENTRACE_BUILD_TESTS "Build the LumenTrace tests" ON)
option(LUMENTRACE_LTO "Use link-time optimisation in release builds" ON)
option(LUMENTRACE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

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
    src/app/cli.cpp
    src/geometry/cylinder.cpp
    src/geometry/quad.cpp
    src/geometry/shape.cpp
    src/geometry/sphere.cpp
    src/image/image.cpp
    src/image/srgb.cpp
    src/io/files.cpp
    src/io/image_file.cpp
    src/io/png.cpp
    src/io/ppm.cpp
    src/io/scene_file.cpp
    src/math/transform.cpp
    src/render/integrator.cpp
    src/render/parallel.cpp
    src/render/renderer.cpp
    src/render/shading.cpp
    src/sampling/rng.cpp
    src/sampling/sampler.cpp
    src/scene/camera.cpp
    src/scene/presets.cpp
    src/scene/scene.cpp
    src/scene/texture.cpp
)
target_include_directories(lumentrace_core PUBLIC src)
target_link_libraries(lumentrace_core
    PUBLIC Threads::Threads
    PRIVATE nlohmann_json::nlohmann_json png_static
)
lumentrace_set_defaults(lumentrace_core)

add_executable(lumentrace src/app/main.cpp)
# On Windows the manifest lets a path have any characters. A MinGW linker takes
# it as a resource.
if(MSVC)
    target_sources(lumentrace PRIVATE src/app/lumentrace.manifest)
elseif(WIN32)
    target_sources(lumentrace PRIVATE src/app/lumentrace.rc)
endif()
target_link_libraries(lumentrace PRIVATE lumentrace_core)
lumentrace_set_defaults(lumentrace)

if(LUMENTRACE_BUILD_TESTS)
    enable_testing()

    add_executable(lumentrace_tests
        tests/test_camera.cpp
        tests/test_cli.cpp
        tests/test_glass.cpp
        tests/test_image.cpp
        tests/test_main.cpp
        tests/test_maps.cpp
        tests/test_math.cpp
        tests/test_optics.cpp
        tests/test_parallel.cpp
        tests/test_render.cpp
        tests/test_sampling.cpp
        tests/test_scene_file.cpp
        tests/test_shading.cpp
        tests/test_shading_normal.cpp
        tests/test_shapes.cpp
        tests/test_texture.cpp
    )
    target_link_libraries(lumentrace_tests PRIVATE lumentrace_core)
    target_compile_definitions(lumentrace_tests PRIVATE
        LUMENTRACE_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/golden"
        LUMENTRACE_SCENE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/scenes"
        LUMENTRACE_TEST_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/test-output"
    )
    lumentrace_set_defaults(lumentrace_tests)
    add_test(NAME unit COMMAND lumentrace_tests)

    # Run the real executable once per behaviour that main() owns.
    add_test(NAME cli.help COMMAND lumentrace --help)
    set_tests_properties(cli.help PROPERTIES PASS_REGULAR_EXPRESSION "Usage: lumentrace")

    add_test(NAME cli.unknown_option COMMAND lumentrace --unknown)
    set_tests_properties(cli.unknown_option PROPERTIES WILL_FAIL TRUE)

    add_test(NAME cli.render
        COMMAND "${CMAKE_COMMAND}"
            "-Drenderer=$<TARGET_FILE:lumentrace>"
            "-Dimage=${CMAKE_CURRENT_BINARY_DIR}/cli-render-$<CONFIG>.ppm"
            "-Dgolden=${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/shapes-64.ppm"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_render.cmake"
    )

    # No Windows code page but UTF-8 has all the characters of this file name.
    add_test(NAME cli.unicode_path
        COMMAND "${CMAKE_COMMAND}"
            "-Drenderer=$<TARGET_FILE:lumentrace>"
            "-Dimage=${CMAKE_CURRENT_BINARY_DIR}/cli-图像-ñ-$<CONFIG>.ppm"
            "-Dgolden=${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/shapes-64.ppm"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_render.cmake"
    )
endif()
