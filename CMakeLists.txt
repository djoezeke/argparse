# ===================================================================
# Copyright © 2025 Sackey Ezekiel Etrue
# Distributed under the terms of the MIT license.
# ===================================================================

cmake_minimum_required(VERSION 3.20)

#--------------------------------------------------------------------
# Project and version.
#--------------------------------------------------------------------

project(Argparse
    VERSION 0.2.0
    DESCRIPTION "Modern single-file C++ command line argument parser"
    HOMEPAGE_URL "https://github.com/djoezeke/Argparse"
    LANGUAGES CXX)

#--------------------------------------------------------------------
# Define Project-Wide Settings. 
#--------------------------------------------------------------------

# Check if this project is the main project
if (CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  set(ARGPARSE_IS_MAINPROJECT ON)
else()
  set(ARGPARSE_IS_MAINPROJECT OFF)
endif()

# Set default build to release
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release")
endif ()

# Compiler standard configuration.
if (NOT CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
elseif (CMAKE_CXX_STANDARD LESS 11)
    message(FATAL_ERROR "Argparse requires at least C++11. Please set CMAKE_CXX_STANDARD to 11 or higher.")
endif ()

#--------------------------------------------------------------------
# Define options for the library. 
#--------------------------------------------------------------------

option(ARGPARSER_BUILD_TESTS "Build the unit tests" ${ARGPARSE_IS_MAINPROJECT})
option(ARGPARSER_BUILD_EXAMPLES "Build the example programs" ${ARGPARSE_IS_MAINPROJECT})
option(ARGPARSER_BUILD_BENCHMARKS "Build the benchmarks (needs the tests' dependencies)" OFF)
option(ARGPARSER_RUN_BENCHMARKS "Register the Catch2 benchmarks with ctest" OFF)
option(ARGPARSER_BUILD_MODULE "Build the C++20 module: import argparse; (CMake 3.28+, Ninja or Visual Studio, Clang 17+ / GCC 15+ / MSVC)" OFF)
option(ARGPARSER_ENABLE_REFLECTION "Build the module and the reflection test with C++26 static reflection (GCC 16: -std=c++26 -freflection)" OFF)
option(ARGPARSER_INSTALL "Generate install rules" ${ARGPARSE_IS_MAINPROJECT})
option(ARGPARSER_PACKAGE "Package with CPack" ${ARGPARSE_IS_MAINPROJECT})

#--------------------------------------------------------------------
# Build library.
#--------------------------------------------------------------------

# Needed here, before the target: CMAKE_INSTALL_INCLUDEDIR is used by the target's include path.
include(GNUInstallDirs)

add_library(Argparse INTERFACE)
add_library(Argparse::Argparse ALIAS Argparse)

# The installed package exposes the target as Argparse::Argparse, matching
# the alias used by consumers that add this repository as a subdirectory.
set_target_properties(Argparse PROPERTIES EXPORT_NAME Argparse)

# The header works from C++11; newer standards switch on extra features. Do not force
# consumers to C++17 (this repository itself builds with C++17 by default, see above).
target_compile_features(Argparse INTERFACE cxx_std_11)
target_include_directories(Argparse INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)


# The example command-line tool (examples/forge) and its tests share one interface target.
# <argparse/cmdtool.hpp> needs C++17, so the target exists only for C++17 and later.
if((ARGPARSER_BUILD_TESTS OR ARGPARSER_BUILD_EXAMPLES) AND CMAKE_CXX_STANDARD GREATER_EQUAL 17)
    add_library(argparse_forge_lib INTERFACE)
    target_include_directories(argparse_forge_lib INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/examples/forge")
    target_link_libraries(argparse_forge_lib INTERFACE Argparse::Argparse)
    target_compile_features(argparse_forge_lib INTERFACE cxx_std_17)
endif()

# The module: `import argparse;`. It wraps the header (modules/argparse.cppm), so it is an
# optional extra: nothing else needs it, and the header keeps working on its own.
if(ARGPARSER_BUILD_MODULE)
    if(CMAKE_VERSION VERSION_LESS 3.28)
        message(FATAL_ERROR "ARGPARSER_BUILD_MODULE needs CMake 3.28 or newer (this is ${CMAKE_VERSION}).")
    endif()
    if(NOT CMAKE_GENERATOR MATCHES "Ninja|Visual Studio")
        message(FATAL_ERROR "ARGPARSER_BUILD_MODULE needs the Ninja or Visual Studio generator (this is ${CMAKE_GENERATOR}).")
    endif()
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 15)
        # GCC 14 does not emit the guard variable of a function-local static of an inline function
        # that lives in a header wrapped by a module, so a program that only imports it fails to link
        # (undefined reference to `guard variable for ...`). Six lines reproduce it; see the README.
        message(FATAL_ERROR "ARGPARSER_BUILD_MODULE needs GCC 15 or newer (GCC ${CMAKE_CXX_COMPILER_VERSION} has a module linkage bug), or Clang 17+.")
    endif()
    # With the project's minimum version of 3.20 CMake would scan only the module's own sources for
    # `import`; the tests (and anything else in this build) need to be scanned too.
    if(POLICY CMP0155)
        cmake_policy(SET CMP0155 NEW)
    endif()
    add_library(ArgparseModule)
    add_library(Argparse::Module ALIAS ArgparseModule)
    set_target_properties(ArgparseModule PROPERTIES EXPORT_NAME Module)
    target_sources(ArgparseModule PUBLIC
        FILE_SET CXX_MODULES
        BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/modules
        FILES ${CMAKE_CURRENT_SOURCE_DIR}/modules/argparse.cppm)
    # The module includes the header in its global module fragment, so it needs the header's
    # include path. A compiled interface must be read with the flags it was built with:
    # set CMAKE_CXX_STANDARD once for the whole build and the module and its users agree.
    target_link_libraries(ArgparseModule PUBLIC Argparse)
    # Repeated on the module itself: CMake 3.28 rebuilds an installed module in the consumer's
    # project from these directories, and does not take them from the linked Argparse target.
    target_include_directories(ArgparseModule PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
    target_compile_features(ArgparseModule PUBLIC cxx_std_20)
    if(ARGPARSER_ENABLE_REFLECTION)
        # The module then carries reflect_cli() as well. Its users must be built the same way, which
        # PUBLIC takes care of. The flags go on targets, not in CMAKE_CXX_FLAGS: GCC accepts -freflection
        # only together with -std=c++26, and CMake's compiler check does not pass that. They are spelled
        # out because CMake 3.28 has no cxx_std_26 feature for GCC.
        target_compile_options(ArgparseModule PUBLIC $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-std=gnu++26;-freflection>)
    endif()
endif()

#--------------------------------------------------------------------
# Add subdirectories.
#--------------------------------------------------------------------

if(ARGPARSER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(ARGPARSER_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

#--------------------------------------------------------------------
# Install target
#--------------------------------------------------------------------

if(ARGPARSER_INSTALL)
    install(TARGETS Argparse EXPORT ArgparseTargets)
	install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/
		DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
	)

    install(EXPORT ArgparseTargets
        FILE ArgparseTargets.cmake
        NAMESPACE Argparse::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Argparse")

    if(ARGPARSER_BUILD_MODULE)
        # Installed next to the header target as Argparse::Module; find_package(Argparse) picks it up
        # when it is there. The interface unit and its macros header are installed with it.
        install(TARGETS ArgparseModule
            EXPORT ArgparseModuleTargets
            ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            FILE_SET CXX_MODULES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/argparse/modules")
        install(EXPORT ArgparseModuleTargets
            FILE ArgparseModuleTargets.cmake
            NAMESPACE Argparse::
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Argparse"
            CXX_MODULES_DIRECTORY "argparse-modules")
    endif()

	include(CMakePackageConfigHelpers)
    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ArgparseConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/ArgparseConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Argparse")

    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/ArgparseConfig.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Argparse")
endif()

#--------------------------------------------------------------------
# Cpack Package
#--------------------------------------------------------------------

if(ARGPARSER_PACKAGE)
    if(WIN32 AND NOT CYGWIN)
        set(CPACK_GENERATOR NSIS ZIP)
    endif(WIN32 AND NOT CYGWIN)
    if(APPLE)
        set(CPACK_GENERATOR DragNDrop TGZ)
    endif(APPLE)
    if (UNIX AND NOT APPLE AND NOT WIN32)
        set(CPACK_GENERATOR DEB TGZ)
    endif (UNIX AND NOT APPLE AND NOT WIN32)

    # CPack packages the install tree, so packaging is useful whenever install
    # rules are enabled. Keep the native archive format for each release runner.
    set(CPACK_PACKAGE_NAME "Argparse")
    set(CPACK_PACKAGE_VENDOR "Sackey Ezekiel Etrue")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
    set(CPACK_PACKAGE_HOMEPAGE_URL "${PROJECT_HOMEPAGE_URL}")
    set(CPACK_PACKAGE_CONTACT "sackeyetrue@gmail.com")
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
    set(CPACK_PACKAGE_FILE_NAME
        "${CPACK_PACKAGE_NAME}-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}")
    set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}")
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)

    include(CPack)
endif()

#--------------------------------------------------------------------
# Uninstall target
#--------------------------------------------------------------------

if(NOT TARGET uninstall)
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cmake_uninstall.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
    IMMEDIATE @ONLY)

  add_custom_target(uninstall
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake)
endif()

# ===================================================================
