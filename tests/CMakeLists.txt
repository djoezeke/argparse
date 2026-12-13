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

#--------------------------------------------------------------------
# Basic Test Configures
#--------------------------------------------------------------------

# Build Catch2 in C++17 mode to enable C++17 features.
if(TARGET Catch2)
    target_compile_features(Catch2 PRIVATE cxx_std_17)
endif()

# Add the Catch2 CMake module path so CTest integration works.
list(APPEND CMAKE_MODULE_PATH "${ARGPARSE_CATCH2_DIR}/extras")

# Include Catch2 helper functions.
include(Catch)

# Ensure that Catch2 sources and headers are not analyzed by any tools.
set_target_properties(Catch2 PROPERTIES COMPILE_OPTIONS "" EXPORT_COMPILE_COMMANDS OFF UNITY_BUILD ON UNITY_BUILD_BATCH_SIZE 256)
set_target_properties(Catch2WithMain PROPERTIES EXPORT_COMPILE_COMMANDS OFF)
get_target_property(CATCH2_INCLUDE_DIRS Catch2 INTERFACE_INCLUDE_DIRECTORIES)
target_include_directories(Catch2 SYSTEM INTERFACE ${CATCH2_INCLUDE_DIRS})

#--------------------------------------------------------------------
# Add Test Function
#--------------------------------------------------------------------

# add a new target which is a test
# example: argparse_add_test(main-tests tests/Main.test.cpp Argparse::Argparse)
function(argparse_add_test target)
    cmake_parse_arguments(THIS "" "" "SOURCES;DEPENDS" ${ARGN})

    if(NOT THIS_SOURCES)
        message(FATAL_ERROR "argparse_add_test(${target}) requires SOURCES")
    endif()

    # set a source group for the source files
    source_group("" FILES ${THIS_SOURCES})

    # create the target
    add_executable(${target} ${THIS_SOURCES})

    target_include_directories(${target} PRIVATE ${ARGPARSE_INCLUDE_BUILD_DIR})

    # set the target's folder (for IDEs that support it, e.g. Visual Studio)
    set_target_properties(${target} PROPERTIES FOLDER "Tests")

    set_target_properties(${target} PROPERTIES
        VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} # set the Visual Studio startup path for debugging
        VS_DEBUGGER_COMMAND_ARGUMENTS "-b" # Break into debugger

        XCODE_GENERATE_SCHEME ON # Required to set arguments
        XCODE_SCHEME_ARGUMENTS "-b" # Break into debugger
    )

    # link the target to its dependencies
    target_link_libraries(${target} PRIVATE ${THIS_DEPENDS} Catch2::Catch2WithMain)

    # Delay test registration when cross compiling to avoid running crosscompiled app on host OS
    if(CMAKE_CROSSCOMPILING)
        set(CMAKE_CATCH_DISCOVER_TESTS_DISCOVERY_MODE PRE_TEST)
    endif()

    # Enable support for UTF-8 characters in source code
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8)
    endif()

    # Add the test
    catch_discover_tests(${target} WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR})
endfunction()

#--------------------------------------------------------------------
# Manually or Recursively add Tests
#--------------------------------------------------------------------

file(GLOB CPP_TEST_SRC CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.test.cpp")
argparse_add_test(argparse-cpp-tests
    SOURCES ${CPP_TEST_SRC}
    DEPENDS Argparse::Argparse
)

# ===================================================================
