set(size 32)
execute_process(
    COMMAND "${renderer}" "${size}" "${image}" --scene ambient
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

function(read_pixel column row result)
    math(EXPR offset "${header_length} + 3 * (${row} * ${size} + ${column})")
    file(READ "${image}" color OFFSET "${offset}" LIMIT 3 HEX)
    set(${result} "${color}" PARENT_SCOPE)
endfunction()

read_pixel(0 0 sky)
read_pixel(16 16 left_sphere)
read_pixel(20 17 right_sphere)
read_pixel(16 31 floor)
if(NOT sky STREQUAL "000000" OR NOT left_sphere STREQUAL "39b3d1" OR
   NOT right_sphere STREQUAL "bf7326" OR NOT floor STREQUAL "364052")
    message(FATAL_ERROR "Unexpected ambient pixels: sky=${sky}, left=${left_sphere}, right=${right_sphere}, floor=${floor}")
endif()
