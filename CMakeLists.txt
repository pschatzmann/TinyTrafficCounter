cmake_minimum_required(VERSION 3.14)

# TinyTrafficCounter is header-only. This file builds and runs the tests on the
# desktop (Linux/macOS/Windows), and optionally the example sketches:
#
#   cmake -S . -B build && cmake --build build && ctest --test-dir build
#
# Other CMake projects can use the library with add_subdirectory() and
# target_link_libraries(... TinyTrafficCounter).
project(TinyTrafficCounter VERSION 0.1.0 LANGUAGES C CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(TINYTRAFFIC_IS_TOP_LEVEL ON)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
    endif()
else()
    set(TINYTRAFFIC_IS_TOP_LEVEL OFF)
endif()

option(TINYTRAFFIC_BUILD_TESTS "Build the desktop tests" ${TINYTRAFFIC_IS_TOP_LEVEL})
option(TINYTRAFFIC_BUILD_EXAMPLES "Build the example sketches (fetches the Arduino Emulator)" OFF)
option(TINYTRAFFIC_SANITIZE "Build the tests with AddressSanitizer and UBSan" OFF)
option(TINYTRAFFIC_USE_TINYCAMERA "Build the tests and examples that need TinyCamera" ${TINYTRAFFIC_IS_TOP_LEVEL})

include(FetchContent)

# Header-only and without dependencies.
add_library(TinyTrafficCounter INTERFACE)
add_library(TinyTrafficCounter::TinyTrafficCounter ALIAS TinyTrafficCounter)
target_include_directories(TinyTrafficCounter INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(TinyTrafficCounter INTERFACE cxx_std_11)

# TinyCamera is only used by a test and by examples. A checkout next to this
# library (the usual Arduino layout) is preferred, otherwise it is fetched from
# GitHub.
if(TINYTRAFFIC_USE_TINYCAMERA AND NOT TARGET TinyCamera)
    # JPEG is not used, which saves another download.
    set(TINYCAMERA_USE_TINYJPEG OFF CACHE BOOL "Use TinyJPEG in TinyCamera")
    if(NOT FETCHCONTENT_SOURCE_DIR_TINYCAMERA AND
       EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../TinyCamera/CMakeLists.txt)
        get_filename_component(FETCHCONTENT_SOURCE_DIR_TINYCAMERA
            ${CMAKE_CURRENT_SOURCE_DIR}/../TinyCamera ABSOLUTE)
    endif()
    FetchContent_Declare(
        TinyCamera
        GIT_REPOSITORY https://github.com/pschatzmann/TinyCamera.git
        GIT_TAG        main
    )
    FetchContent_MakeAvailable(TinyCamera)
endif()

if(TINYTRAFFIC_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test/desktop)
endif()

if(TINYTRAFFIC_BUILD_EXAMPLES)
    if(NOT TARGET arduino_emulator)
        FetchContent_Declare(
            arduino_emulator
            GIT_REPOSITORY https://github.com/pschatzmann/Arduino-Emulator.git
            GIT_TAG        main
        )
        FetchContent_MakeAvailable(arduino_emulator)
    endif()
    add_subdirectory(examples)
endif()
