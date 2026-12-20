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

option(ARGPARSER_BUILD_TESTS "Build the Catch2 unit tests" ${MYJSON_IS_TOP_LEVEL})
option(ARGPARSER_BUILD_EXAMPLES "Build the example programs" ${MYJSON_IS_TOP_LEVEL})
option(ARGPARSER_INSTALL "Generate install rules" ${MYJSON_IS_TOP_LEVEL})
option(ARGPARSER_PACKAGE "Package with Cpack" ${MYJSON_IS_TOP_LEVEL})

#--------------------------------------------------------------------
# Build library.
#--------------------------------------------------------------------

add_library(Argparse INTERFACE)
add_library(Argparse::Argparse ALIAS Argparse)

# The installed package exposes the target as Argparse::Argparse, matching
# the alias used by consumers that add this repository as a subdirectory.
set_target_properties(Argparse PROPERTIES EXPORT_NAME Argparse)

target_compile_features(Argparse INTERFACE cxx_std_17)
target_include_directories(Argparse INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)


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
    include(GNUInstallDirs)

    install(TARGETS Argparse EXPORT ArgparseTargets)
	install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/
		DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
	)

    install(EXPORT ArgparseTargets
        FILE ArgparseTargets.cmake
        NAMESPACE Argparse::
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Argparse")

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
