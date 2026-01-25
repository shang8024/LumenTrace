# Render with the real executable and check that it wrote a PNG file.
#
#   cmake -Drenderer=<lumentrace> -Dscene=<scene file> -Dimage=<file to write>
#         -P cli_render.cmake

foreach(required renderer scene image)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "cli_render.cmake needs -D${required}=...")
    endif()
endforeach()

file(REMOVE "${image}")

execute_process(
    COMMAND "${renderer}" --scene "${scene}" --size 64 --output "${image}"
    RESULT_VARIABLE status
)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "lumentrace exited with status ${status}")
endif()
if(NOT EXISTS "${image}")
    message(FATAL_ERROR "lumentrace did not write ${image}")
endif()

# Every PNG file starts with these eight bytes.
file(READ "${image}" signature LIMIT 8 HEX)
if(NOT signature STREQUAL "89504e470d0a1a0a")
    message(FATAL_ERROR "${image} is not a PNG file")
endif()
