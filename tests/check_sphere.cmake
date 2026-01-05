set(size 32)
execute_process(
    COMMAND "${renderer}" "${size}" "${image}"
    COMMAND_ERROR_IS_FATAL ANY
)

set(header "P6\n${size} ${size}\n255\n")
string(LENGTH "${header}" header_length)
file(READ "${image}" actual_header LIMIT "${header_length}" HEX)
string(HEX "${header}" expected_header)
if(NOT actual_header STREQUAL expected_header)
    message(FATAL_ERROR "Unexpected PPM header")
endif()

file(SIZE "${image}" actual_size)
math(EXPR expected_size "${header_length} + 3 * ${size} * ${size}")
if(NOT actual_size EQUAL expected_size)
    message(FATAL_ERROR "Unexpected PPM file size")
endif()

file(READ "${image}" corner OFFSET "${header_length}" LIMIT 3 HEX)
math(EXPR center_offset "${header_length} + 3 * (${size} / 2 * ${size} + ${size} / 2)")
file(READ "${image}" center OFFSET "${center_offset}" LIMIT 3 HEX)
if(NOT corner STREQUAL "000000" OR NOT center STREQUAL "ffffff")
    message(FATAL_ERROR "Expected a black corner and a white center")
endif()
