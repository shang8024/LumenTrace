# lumentrace.js and lumentrace.wasm
add_executable(lumentrace_web engine.cpp)
set_target_properties(lumentrace_web PROPERTIES OUTPUT_NAME lumentrace)
target_link_libraries(lumentrace_web PRIVATE lumentrace_core)
target_link_options(lumentrace_web PRIVATE
    -lembind
    -sMODULARIZE
    -sEXPORT_ES6
    -sENVIRONMENT=web,worker,node
    -sALLOW_MEMORY_GROWTH
    # The default, 64 KB, is little for rays that bounce many times.
    -sSTACK_SIZE=1MB
)
lumentrace_set_defaults(lumentrace_web)
