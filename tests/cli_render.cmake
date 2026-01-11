# Render with the real executable and compare the file with a reference image.
#
#   cmake -Drenderer=<lumentrace> -Dimage=<file to write> -Dgolden=<reference>
#         -P cli_render.cmake

foreach(required renderer image golden)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "cli_render.cmake needs -D${required}=...")
    endif()
endforeach()

file(REMOVE "${image}")

execute_process(
    COMMAND "${renderer}" --scene shapes --size 64 --output "${image}"
    RESULT_VARIABLE status
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "lumentrace exited with status ${status}")
endif()
if(NOT EXISTS "${image}")
    message(FATAL_ERROR "lumentrace did not write ${image}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E compare_files "${image}" "${golden}"
    RESULT_VARIABLE difference
)
if(NOT difference EQUAL 0)
    message(FATAL_ERROR "${image} differs from ${golden}")
endif()
