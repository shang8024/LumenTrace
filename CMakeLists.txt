cmake_minimum_required(VERSION 3.25)

project(LumenTrace VERSION 0.1.0 LANGUAGES CXX)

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

include(CTest)
if(BUILD_TESTING)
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
