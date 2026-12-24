# ===================================================================
# Copyright © 2025 Sackey Ezekiel Etrue
# Distributed under the terms of the MIT license.
# ===================================================================

include(FetchContent)

# The Catch2 suite and the compile-time schema test are written for C++17. Below that only the plain
# programs are built (they cover C++11 and C++14 themselves), and Catch2 is not downloaded.
if(NOT CMAKE_CXX_STANDARD OR CMAKE_CXX_STANDARD GREATER_EQUAL 17)
    set(ARGPARSE_TESTS_CXX17 ON)
else()
    set(ARGPARSE_TESTS_CXX17 OFF)
    message(STATUS "Argparse tests: C++${CMAKE_CXX_STANDARD}, building the plain tests only (the Catch2 suite and the schema test need C++17)")
endif()

option(ARGPARSER_USE_SYSTEM_CATCH2 "Use an installed Catch2 instead of FetchContent" OFF)
set(ARGPARSER_CATCH2_SOURCE_DIR "" CACHE PATH
    "Path to a local Catch2 checkout (takes precedence over downloading Catch2)")

if(NOT ARGPARSE_TESTS_CXX17)
    # no Catch2
elseif(ARGPARSER_CATCH2_SOURCE_DIR)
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

if(ARGPARSE_TESTS_CXX17)
    include(Catch)
endif()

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

# Add a test that is a plain program: it prints its own checks and returns non-zero on failure.
# example: argparse_add_plain_test(feature-test SOURCES Feature.test.cpp DEPENDS Argparse::Argparse ARGS --quick)
function(argparse_add_plain_test target)
    cmake_parse_arguments(THIS "" "" "SOURCES;DEPENDS;INCLUDES;ARGS" ${ARGN})

    if(NOT THIS_SOURCES)
        message(FATAL_ERROR "argparse_add_plain_test(${target}) requires SOURCES")
    endif()

    add_executable(${target} ${THIS_SOURCES})
    set_target_properties(${target} PROPERTIES FOLDER "Tests")
    target_link_libraries(${target} PRIVATE ${THIS_DEPENDS})
    if(THIS_INCLUDES)
        target_include_directories(${target} PRIVATE ${THIS_INCLUDES})
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8)
    endif()
    add_test(NAME ${target} COMMAND ${target} ${THIS_ARGS})
endfunction()

#--------------------------------------------------------------------
# Test targets.
#--------------------------------------------------------------------

# Catch2 unit tests: the behaviour of the parser (C++17 and later).
if(ARGPARSE_TESTS_CXX17)
    argparse_add_test(argparse_tests
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Unittest.test.cpp"
        DEPENDS Argparse::Argparse)
endif()

# Plain programs: features, the compile-time schema, the command-tool framework.
argparse_add_plain_test(argparse_feature_tests
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Feature.test.cpp"
    DEPENDS Argparse::Argparse)

if(ARGPARSE_TESTS_CXX17)
    argparse_add_plain_test(argparse_schema_tests
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Schema.test.cpp"
        DEPENDS Argparse::Argparse)
endif()

# expected's monadic functions and move-only callbacks (plain C++11; the C++23 part is gated).
argparse_add_plain_test(argparse_cxx23_tests
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Cxx23.test.cpp"
    DEPENDS Argparse::Argparse)

# byte sizes, durations, paths and enums with names.
argparse_add_plain_test(argparse_values_tests
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Values.test.cpp"
    DEPENDS Argparse::Argparse)

# lazy value ranges and the declarative option table.
argparse_add_plain_test(argparse_tables_tests
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Tables.test.cpp"
    DEPENDS Argparse::Argparse)

# std::format and std::print support; the C stream overloads run in every standard.
argparse_add_plain_test(argparse_format_tests
    SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Format.test.cpp"
    DEPENDS Argparse::Argparse)

# C++26 static reflection: reflect_cli() and the argparse::attr annotations (a P2996 compiler is needed).
if(ARGPARSER_ENABLE_REFLECTION)
    argparse_add_plain_test(argparse_reflect_tests
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Reflect.test.cpp"
        DEPENDS Argparse::Argparse)
    target_compile_options(argparse_reflect_tests PRIVATE $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-std=gnu++26;-freflection>)
    # The test exits with 77 when the compiler turns out not to support reflection.
    set_tests_properties(argparse_reflect_tests PROPERTIES SKIP_RETURN_CODE 77)
endif()

# import argparse; plus a translation unit built from the plain header, linked together.
if(TARGET Argparse::Module)
    argparse_add_plain_test(argparse_module_tests
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Module.test.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/units/ModuleMixed.cpp"
        DEPENDS Argparse::Module
        INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/units")
endif()

if(TARGET argparse_forge_lib)
    # cmdtool needs C++17; the example it is tested through is built only then.
    argparse_add_plain_test(argparse_cmdtool_tests
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Cmdtool.test.cpp"
        DEPENDS argparse_forge_lib)
endif()

# Compile-fail checks: wrong command tables must be rejected by the compiler.
if(TARGET argparse_forge_lib AND UNIX)
    add_test(NAME argparse_cmdtool_errors
        COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/scripts/cmdtool_errors.sh"
                "${CMAKE_CXX_COMPILER}" "${PROJECT_SOURCE_DIR}/include")
endif()

#--------------------------------------------------------------------
# Benchmarks (off by default).
#--------------------------------------------------------------------

if(ARGPARSER_BUILD_BENCHMARKS AND ARGPARSE_TESTS_CXX17)
    argparse_add_test(argparse_benchmarks
        NO_DISCOVERY
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/Benchmarks.test.cpp"
        DEPENDS Argparse::Argparse)

    if(ARGPARSER_RUN_BENCHMARKS)
        catch_discover_tests(argparse_benchmarks
            TEST_SPEC "[!benchmark]"
            EXTRA_ARGS --benchmark-samples 10
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endif()

    # Verifies each optimization against the original parser and prints the metrics.
    argparse_add_plain_test(argparse_bench_verify
        SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/units/bench_verify.cpp"
        DEPENDS Argparse::Argparse
        ARGS test)
    set_tests_properties(argparse_bench_verify PROPERTIES LABELS "benchmark")

    # What the compile-time command table and lazy construction buy (prints a table).
    if(TARGET argparse_forge_lib)
        add_executable(argparse_registry_bench "${CMAKE_CURRENT_SOURCE_DIR}/units/RegistryBench.cpp")
        set_target_properties(argparse_registry_bench PROPERTIES FOLDER "Benchmarks")
        target_link_libraries(argparse_registry_bench PRIVATE argparse_forge_lib)
    endif()
endif()

# ===================================================================
