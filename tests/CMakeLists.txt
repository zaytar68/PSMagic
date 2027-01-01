cmake_minimum_required(VERSION 3.13)
project(ps5_adapter_host_tests C)
set(CMAKE_C_STANDARD 11)
enable_testing()

set(FW ${CMAKE_CURRENT_LIST_DIR}/../firmware/src)
if(MINGW)
    # MinGW-w64 GCC (Windows) ships no ASan/UBSan runtime. UBSan still works when every check
    # traps (no runtime needed): a hit ends the test with an illegal-instruction crash.
    # AddressSanitizer runs on macOS/Linux only.
    set(SANITIZE -fsanitize=undefined -fsanitize-undefined-trap-on-error)
    # C99 printf (%lld, %zu) instead of the old msvcrt one.
    add_compile_definitions(__USE_MINGW_ANSI_STDIO=1)
else()
    set(SANITIZE -fsanitize=address,undefined)
endif()
add_compile_options(-Wall -Wextra -Werror -Wno-unused-parameter ${SANITIZE} -fno-omit-frame-pointer)
add_link_options(${SANITIZE})
include_directories(${FW} ${FW}/../config ${CMAKE_CURRENT_LIST_DIR})

add_library(fwcore STATIC
    ${FW}/auth.c ${FW}/crc32.c ${FW}/devices.c ${FW}/diag.c
    ${FW}/g29.c ${FW}/hid_desc.c ${FW}/input_map.c ${FW}/ffb.c)

foreach(t test_hid_g29 test_input_routing test_auth test_diag test_ffb)
    add_executable(${t} ${t}.c)
    target_link_libraries(${t} fwcore)
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# G PRO trial build: its own code, and auth.c compiled as in that build.
add_executable(test_gpro test_gpro.c ${FW}/gpro.c ${FW}/gpro_desc.c ${FW}/auth.c ${FW}/crc32.c
    ${FW}/g29.c ${FW}/hid_desc.c ${FW}/ffb.c)
target_compile_definitions(test_gpro PRIVATE ADAPTER_GPRO=1)
add_test(NAME test_gpro COMMAND test_gpro)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME test_tools
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_LIST_DIR}/test_tools.py)
endif()
