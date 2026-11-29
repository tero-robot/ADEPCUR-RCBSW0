# Host-side unit tests for the hardware-independent core (lib/rover_core).
#
# These build with the *native* compiler (no ARM toolchain needed), so the
# protocol codec, service framework and motion logic can be verified on a PC:
#
#     cmake -S tests -B build-tests
#     cmake --build build-tests
#     ctest --test-dir build-tests --output-on-failure
#
cmake_minimum_required(VERSION 3.16)
project(rover_core_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

enable_testing()

set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../lib/rover_core)
file(GLOB CORE_SRC CONFIGURE_DEPENDS ${CORE_DIR}/src/*.c)

# The core compiles clean under -Werror: it is meant to be portable C11.
add_library(rover_core STATIC ${CORE_SRC})
target_include_directories(rover_core PUBLIC ${CORE_DIR}/include)
target_compile_options(rover_core PRIVATE -Wall -Wextra -Werror)

set(TESTS
    test_crc8
    test_frame
    test_command
    test_telemetry
    test_registry
    test_motion_control
    test_pipeline
    test_hover_link
    test_multilink
)

foreach(t ${TESTS})
    add_executable(${t} ${t}.c)
    target_link_libraries(${t} PRIVATE rover_core)
    target_include_directories(${t} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(${t} PRIVATE -Wall -Wextra)
    add_test(NAME ${t} COMMAND ${t})
endforeach()

# motion_control test uses fabsf()
target_link_libraries(test_motion_control PRIVATE m)
