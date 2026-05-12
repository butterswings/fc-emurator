cmake_minimum_required(VERSION 3.20)

# cpu_test – runs nestest.nes and compares output against the reference log.
# Usage: cmake -DNESTEST_ROM=path/to/nestest.nes -DNESTEST_LOG=path/to/nestest.log
#        ctest --output-on-failure

add_executable(cpu_test cpu_test.cpp)
target_link_libraries(cpu_test PRIVATE nes_core)
target_include_directories(cpu_test PRIVATE ${CMAKE_SOURCE_DIR}/src)

if(EXISTS "${NESTEST_ROM}" AND EXISTS "${NESTEST_LOG}")
    add_test(
        NAME cpu_nestest
        COMMAND cpu_test "${NESTEST_ROM}" "${NESTEST_LOG}"
    )
endif()
