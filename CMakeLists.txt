cmake_minimum_required(VERSION 3.25)

project(LumenTrace VERSION 0.1.0 LANGUAGES CXX)

option(LUMENTRACE_BUILD_TESTS "Build the LumenTrace tests" ON)
option(LUMENTRACE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# Give one of the project's own targets its language level and warnings.
function(lumentrace_set_defaults target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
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

# New code goes into a library that the tests link. The program below still
# builds from the original sources until the library can replace them.
add_library(lumentrace_core STATIC
    src/geometry/quad.cpp
    src/geometry/shape.cpp
    src/geometry/sphere.cpp
    src/io/ppm.cpp
    src/math/transform.cpp
    src/render/image.cpp
    src/render/integrator.cpp
    src/render/renderer.cpp
    src/scene/camera.cpp
    src/scene/presets.cpp
    src/scene/scene.cpp
)
target_include_directories(lumentrace_core PUBLIC src)
lumentrace_set_defaults(lumentrace_core)

add_executable(lumentrace
    src/main.cpp
    src/camera.cpp
    src/object.cpp
    src/render.cpp
    src/scene.cpp
    src/utils.cpp
)
target_compile_features(lumentrace PRIVATE cxx_std_20)
set_target_properties(lumentrace PROPERTIES CXX_EXTENSIONS OFF)

if(MSVC)
    target_compile_options(lumentrace PRIVATE /W4)
else()
    target_compile_options(lumentrace PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(LUMENTRACE_BUILD_TESTS)
    enable_testing()

    add_executable(lumentrace_tests
        tests/test_camera.cpp
        tests/test_image.cpp
        tests/test_main.cpp
        tests/test_math.cpp
        tests/test_render.cpp
        tests/test_shapes.cpp
    )
    target_link_libraries(lumentrace_tests PRIVATE lumentrace_core)
    target_compile_definitions(lumentrace_tests PRIVATE
        LUMENTRACE_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/golden"
        LUMENTRACE_TEST_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/test-output"
    )
    lumentrace_set_defaults(lumentrace_tests)
    add_test(NAME unit COMMAND lumentrace_tests)

    add_test(NAME cli.help COMMAND lumentrace --help)
    set_tests_properties(cli.help PROPERTIES PASS_REGULAR_EXPRESSION "Usage: lumentrace")

    add_test(NAME cli.unknown_option COMMAND lumentrace --unknown)
    set_tests_properties(cli.unknown_option PROPERTIES WILL_FAIL TRUE)

    add_test(NAME render.sphere
        COMMAND "${CMAKE_COMMAND}"
            "-Drenderer=$<TARGET_FILE:lumentrace>"
            "-Dimage=${CMAKE_CURRENT_BINARY_DIR}/sphere-smoke-$<CONFIG>.ppm"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_sphere.cmake"
    )

    add_test(NAME render.ambient_scene
        COMMAND "${CMAKE_COMMAND}"
            "-Drenderer=$<TARGET_FILE:lumentrace>"
            "-Dimage=${CMAKE_CURRENT_BINARY_DIR}/scene-smoke-$<CONFIG>.ppm"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_scene.cmake"
    )

    add_executable(lumentrace_geometry_test
        tests/check_geometry.cpp
        src/object.cpp
        src/scene.cpp
        src/utils.cpp
    )
    target_compile_features(lumentrace_geometry_test PRIVATE cxx_std_20)
    target_include_directories(lumentrace_geometry_test PRIVATE src)
    add_test(NAME geometry.affine_and_closest_hit COMMAND lumentrace_geometry_test)
endif()
