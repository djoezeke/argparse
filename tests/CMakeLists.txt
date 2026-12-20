# ===================================================================
# Copyright © 2025 Sackey Ezekiel Etrue
# Distributed under the terms of the MIT license.
# ===================================================================

include(FetchContent)

option(ARGPARSER_USE_SYSTEM_CATCH2 "Use an installed Catch2 instead of FetchContent" OFF)
set(ARGPARSER_CATCH2_SOURCE_DIR "" CACHE PATH
    "Path to a local Catch2 checkout (takes precedence over downloading Catch2)")

if(ARGPARSER_CATCH2_SOURCE_DIR)
    add_subdirectory("${ARGPARSER_CATCH2_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/Catch2")
    list(APPEND CMAKE_MODULE_PATH "${ARGPARSER_CATCH2_SOURCE_DIR}/extras")
elseif(ARGPARSER_USE_SYSTEM_CATCH2)
    find_package(Catch2 3 REQUIRED)
else()
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.8.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

include(Catch)

# Build tests with the same language level promised by the library.
if(TARGET Catch2)
    target_compile_features(Catch2 PRIVATE cxx_std_17)
endif()

if(CMAKE_CROSSCOMPILING)
    set(CMAKE_CATCH_DISCOVER_TESTS_DISCOVERY_MODE PRE_TEST)
endif()

#--------------------------------------------------------------------
# Test Function
#--------------------------------------------------------------------

# Add a new catch2 test target.
# example: argparse_add_test(main-test
#                     SOURCES Sample.test.cpp
#                     DEPENDS Argparse::Argparse)
function(argparse_add_test target)
    cmake_parse_arguments(THIS "NO_DISCOVERY" "" "SOURCES;DEPENDS" ${ARGN})

    if(NOT THIS_SOURCES)
        message(FATAL_ERROR "argparse_add_test(${target}) requires SOURCES")
    endif()

    # set a source group for the source files
    source_group("" FILES ${THIS_SOURCES})

    # create the target
    add_executable(${target} ${THIS_SOURCES})

    set_target_properties(${target} PROPERTIES
        FOLDER "Tests"
        VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} # set the Visual Studio startup path for debugging
        VS_DEBUGGER_COMMAND_ARGUMENTS "-b" # Break into debugger

        XCODE_GENERATE_SCHEME ON # Required to set arguments
        XCODE_SCHEME_ARGUMENTS "-b" # Break into debugger
    )

    target_link_libraries(${target} PRIVATE ${THIS_DEPENDS} Catch2::Catch2WithMain)

    # Enable support for UTF-8 characters in source code
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8)
    endif()

    if(NOT THIS_NO_DISCOVERY)
        catch_discover_tests(${target}
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
endfunction()

#--------------------------------------------------------------------
# Manually or recursively add test targets.
#--------------------------------------------------------------------

argparse_add_test(argparse_tests
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Unittest.test.cpp"
    DEPENDS argparse)

if(ARGPARSER_BUILD_BENCHMARKS)
    argparse_add_test(argparse_benchmarks
        NO_DISCOVERY
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Benchmarks.test.cpp"
        DEPENDS argparse)

    if(ARGPARSER_RUN_BENCHMARKS)
        catch_discover_tests(argparse_benchmarks
            TEST_SPEC "[!benchmark]"
            EXTRA_ARGS --benchmark-samples 10
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
endif()

# ===================================================================
