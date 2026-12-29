# TekoEngine: the engine, the tuner of its evaluation, and the tests.
#
# Copyright (C) 2026 sigmamarko
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.16)
project(TekoEngine VERSION 1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(TEKO_NATIVE "Optimise for the build machine (-march=native)" ON)
option(TEKO_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
set(CMAKE_C_FLAGS_RELEASE "-O3 -DNDEBUG")
set(CMAKE_CXX_FLAGS_DEBUG "-O1 -g")
set(CMAKE_C_FLAGS_DEBUG "-O1 -g")

if(TEKO_NATIVE)
  add_compile_options(-march=native)
else()
  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag(-mpopcnt TEKO_HAS_POPCNT)
  if(TEKO_HAS_POPCNT)
    add_compile_options(-mpopcnt)
  endif()
endif()

if(TEKO_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Engine library
# ---------------------------------------------------------------------------
file(GLOB TEKO_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM TEKO_CORE_SOURCES ${CMAKE_SOURCE_DIR}/src/main.cpp)

# Syzygy tablebase probing (Fathom, MIT licence)
set(FATHOM_DIR ${CMAKE_SOURCE_DIR}/third_party/fathom)
if(EXISTS ${FATHOM_DIR}/tbprobe.c)
  add_library(fathom STATIC ${FATHOM_DIR}/tbprobe.c)
  target_include_directories(fathom PUBLIC ${FATHOM_DIR})
  target_compile_options(fathom PRIVATE -w)
  set(TEKO_HAS_FATHOM ON)
endif()

# Opening book: book/solid.txt is embedded into the binary at build time.
set(TEKO_BOOK_FILE ${CMAKE_SOURCE_DIR}/book/solid.txt)
set(TEKO_GENERATED_DIR ${CMAKE_BINARY_DIR}/generated)
if(EXISTS ${TEKO_BOOK_FILE})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${TEKO_BOOK_FILE})
  file(READ ${TEKO_BOOK_FILE} TEKO_BOOK_CONTENT)
else()
  set(TEKO_BOOK_CONTENT "")
endif()
configure_file(${CMAKE_SOURCE_DIR}/src/book_data.h.in ${TEKO_GENERATED_DIR}/book_data.h @ONLY)

add_library(teko_core STATIC ${TEKO_CORE_SOURCES})
target_include_directories(teko_core PUBLIC ${CMAKE_SOURCE_DIR}/src ${TEKO_GENERATED_DIR})
target_compile_options(teko_core PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-enum-enum-conversion)
target_link_libraries(teko_core PUBLIC Threads::Threads)
if(TEKO_HAS_FATHOM)
  target_link_libraries(teko_core PUBLIC fathom)
  target_compile_definitions(teko_core PUBLIC TEKO_HAS_FATHOM=1)
endif()

add_executable(teko ${CMAKE_SOURCE_DIR}/src/main.cpp)
target_link_libraries(teko PRIVATE teko_core)

# Texel tuner
if(EXISTS ${CMAKE_SOURCE_DIR}/tools/tune/tune.cpp)
  add_executable(teko-tune ${CMAKE_SOURCE_DIR}/tools/tune/tune.cpp)
  target_link_libraries(teko-tune PRIVATE teko_core)
  target_compile_options(teko-tune PRIVATE -Wno-deprecated-enum-enum-conversion)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
enable_testing()
file(GLOB TEKO_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/unit/*.cpp)
add_executable(teko_tests ${TEKO_TEST_SOURCES})
target_link_libraries(teko_tests PRIVATE teko_core)
target_compile_options(teko_tests PRIVATE -Wno-deprecated-enum-enum-conversion)
target_compile_definitions(teko_tests PRIVATE TEKO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

add_test(NAME unit COMMAND teko_tests --skip-slow)
add_test(NAME unit_slow COMMAND teko_tests --only-slow)
set_tests_properties(unit_slow PROPERTIES LABELS slow)

# Python tests (need python-chess; see requirements.txt)
if(EXISTS ${CMAKE_SOURCE_DIR}/.venv/bin/python)
  set(TEKO_PYTHON ${CMAKE_SOURCE_DIR}/.venv/bin/python CACHE FILEPATH "Python with python-chess")
else()
  find_package(Python3 COMPONENTS Interpreter)
  set(TEKO_PYTHON ${Python3_EXECUTABLE} CACHE FILEPATH "Python with python-chess")
endif()
if(TEKO_PYTHON)
  # one test per file, so that `ctest -j` runs them side by side
  file(GLOB TEKO_PYTHON_TESTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/python/test_*.py)
  foreach(file ${TEKO_PYTHON_TESTS})
    get_filename_component(name ${file} NAME_WE)
    string(REPLACE test_ python_ name ${name})
    add_test(NAME ${name} COMMAND ${TEKO_PYTHON} -m pytest -q ${file})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "TEKO_BIN=$<TARGET_FILE:teko>" LABELS python)
  endforeach()
  set_tests_properties(python_book PROPERTIES PROCESSORS 3)
  set_tests_properties(python_uci PROPERTIES RUN_SERIAL TRUE)  # it measures time
endif()
