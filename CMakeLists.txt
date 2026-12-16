cmake_minimum_required(VERSION 3.20)

project(Argparse
    VERSION 0.2.0
    DESCRIPTION "Modern single-file C++ command line argument parser"
    HOMEPAGE_URL "https://github.com/djoezeke/argparse"
    LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(ARGPARSER_BUILD_TESTS "Build the Catch2 unit tests" OFF)
option(ARGPARSER_BUILD_BENCHMARKS "Build the Catch2 microbenchmarks (requires tests)" ON)
option(ARGPARSER_RUN_BENCHMARKS "Register the microbenchmarks with CTest (slow)" OFF)
option(ARGPARSER_BUILD_EXAMPLES "Build the example programs" OFF)
option(ARGPARSER_ENABLE_INSTALL "Generate install and CMake package rules" OFF)

add_library(argparse INTERFACE)
add_library(Argparse::Argparse ALIAS argparse)
add_library(argparse::argparse ALIAS argparse)

# The installed package exposes the target as Argparse::Argparse, matching
# the alias used by consumers that add this repository as a subdirectory.
set_target_properties(argparse PROPERTIES EXPORT_NAME Argparse)

target_compile_features(argparse INTERFACE cxx_std_17)
target_include_directories(argparse INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

# The canonical header is include/argparse/argparse.h. include/argparse.h is a
# forwarding header so both `#include "argparse.h"` and
# `#include "argparse/argparse.h"` work.
set(ARGPARSER_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/include/argparse/argparse.h")
set(ARGPARSER_FORWARDING_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/include/argparse.h")

if(ARGPARSER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(ARGPARSER_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(ARGPARSER_ENABLE_INSTALL)
    install(TARGETS argparse EXPORT ArgparseTargets)

    install(FILES "${ARGPARSER_HEADER}"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/argparse")
    install(FILES "${ARGPARSER_FORWARDING_HEADER}"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

    install(EXPORT ArgparseTargets
        FILE ArgparseTargets.cmake
        NAMESPACE Argparse::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Argparse")

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ArgparseConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/ArgparseConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Argparse")

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/ArgparseConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMajorVersion)

    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/ArgparseConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/ArgparseConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Argparse")

    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
        "${CMAKE_CURRENT_SOURCE_DIR}/Readme.md"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/doc/Argparse")

    # CPack packages the install tree, so packaging is useful whenever install
    # rules are enabled. Keep the native archive format for each release runner.
    set(CPACK_PACKAGE_NAME "argparse")
    set(CPACK_PACKAGE_VENDOR "Sackey Ezekiel Etrue")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
    set(CPACK_PACKAGE_HOMEPAGE_URL "${PROJECT_HOMEPAGE_URL}")
    set(CPACK_PACKAGE_CONTACT "sackeyetrue@gmail.com")
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/Readme.md")
    set(CPACK_PACKAGE_FILE_NAME
        "${CPACK_PACKAGE_NAME}-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}")
    set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}")
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)

    if(WIN32)
        set(CPACK_GENERATOR "ZIP")
    else()
        set(CPACK_GENERATOR "TGZ")
    endif()

    include(CPack)
endif()
