# NCORE engine library TODO: separate into dedicated project in the future

# option(BUILD_SHARED_LIBS "Build using shared libraries" ON)

add_library(ncore SHARED)

string(TOLOWER "${CMAKE_BUILD_TYPE}" NCORE_BUILD_NAME)

set(NCORE_NAME "NCORE Engine")
set(NCORE_SHORT_NAME "ncore")

set(NCORE_VERSION_MAJOR 0)
set(NCORE_VERSION_MINOR 1)
set(NCORE_VERSION_PATCH 0)

option(NCORE_ENABLE_PCH
       "NCORE: Enable Precompiled Headers performance optimization" ON)
option(NCORE_ENABLE_TRACY "NCORE: Enable Tracy profiler instrumentation" OFF)

if(NCORE_ENABLE_PCH)
  target_precompile_headers(ncore PRIVATE "include/pch.h")
endif()

if(NCORE_ENABLE_TRACY)
  target_compile_definitions(ncore PRIVATE NCORE_ENABLE_TRACY=1 TRACY_ENABLE=1)
  message(STATUS "NCORE: Tracy profiler ENABLED")
else()
  message(STATUS "NCORE: Tracy profiler disabled")
endif()

if(WIN32)
  # dbghelp: PDB symbolization for the ASAN leak reporter
  target_link_libraries(ncore PRIVATE Dbghelp.lib)
endif()

# todo: add this back later set_property(TARGET ncore PROPERTY UNITY_BUILD ON)
# set_property(TARGET ncore PROPERTY UNITY_BUILD_MODE BATCH)

target_compile_definitions(ncore PRIVATE "_CRT_SECURE_NO_WARNINGS")

if(SEAENGINE_ENABLE_ASAN)
  # this will cause mimalloc bypass, which routes to ASAN-tracked malloc
  # instead.
  target_compile_definitions(ncore PRIVATE -DNCORE_ASAN=1)
endif()

# Public because ncore's public headers (e.g. utils/assert.h) branch on them, so every
# consumer that includes those headers must see the same build configuration.
target_compile_definitions(ncore PUBLIC $<$<CONFIG:Debug>:NC_DEBUG=1>
                                        $<$<CONFIG:Dist>:NC_DIST=1>)

set_target_properties(
  ncore PROPERTIES DEBUG_POSTFIX "_d" VS_DEBUGGER_WORKING_DIRECTORY
                                      "$<TARGET_FILE_DIR:ncore>")

if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
  target_compile_options(ncore PRIVATE /GR- /w14701 /w14703 /utf-8)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  target_compile_options(
    ncore
    PRIVATE -Wall
            -Wextra
            -Werror
            -Wconversion
            -Wdouble-promotion
            -Wuninitialized
            -Wno-unused-parameter
            -Wno-unused-function
            -Wno-sign-conversion
            -Wno-padded
            -Wno-global-constructors
            -Wno-unsafe-buffer-usage
            -Wno-switch-default
            -Wno-invalid-offsetof
            -Wno-switch-enum
            -Wno-nonportable-system-include-path
            -Wno-lifetime-safety-intra-tu-suggestions
            -Wno-lifetime-safety-invalidation
            # false positive: early error-returns next to an NRVO candidate
            # (llvm/llvm-project#158594)
            -Wno-nrvo
			-Wno-c23-extensions
            -fsanitize=undefined
            -fsanitize-trap)
endif()

set(GENERATED_FILES_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")

file(MAKE_DIRECTORY ${GENERATED_FILES_DIR})
configure_file("misc/version.h.in" "${GENERATED_FILES_DIR}/version.h")

# Error to message strings, generated from the Error enum in errors.h
set(NCORE_ERRORS_CPP "${GENERATED_FILES_DIR}/ncore/foundation/errors.gen.cpp")
add_custom_command(
  OUTPUT "${NCORE_ERRORS_CPP}"
  COMMAND
    "${CMAKE_COMMAND}"
    "-DERRORS_HEADER=${CMAKE_CURRENT_SOURCE_DIR}/include/ncore/foundation/errors.h"
    "-DOUTPUT_FILE=${NCORE_ERRORS_CPP}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateErrorStrings.cmake"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/include/ncore/foundation/errors.h"
          "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateErrorStrings.cmake"
  COMMENT "Generating errors.gen.cpp"
  VERBATIM)
target_sources(ncore PRIVATE "${NCORE_ERRORS_CPP}")

if(MSVC)
  target_sources(ncore PRIVATE "platforms/win32/ncore.natvis" "platforms/win32/ncore_res.rc")
  target_include_directories(ncore PRIVATE "platforms/win32")
  target_compile_definitions(ncore PRIVATE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
endif()

add_subdirectory(external)
add_subdirectory(include)
add_subdirectory(src)
add_subdirectory(tests EXCLUDE_FROM_ALL)
add_subdirectory(tools)

target_include_directories(ncore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/misc>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>)

# Code reflection
generate_headers_reflection(ncore FLAGS_FROM "ncore/" IGNORE "ncore.hpp")

# Embeddable resources build
add_resbuild(ncore
  PATHS misc include/shaders
  OUTDIR "${GENERATED_FILES_DIR}"
  OUTPUTS_VAR NCORE_RESBUILD_OUTPUTS)
add_dependencies(ncore ncore_resbuild)

# Copy runtime DLLs alongside ncore target in the build tree
if(NOT NCORE_STATIC_DEPS)
  add_custom_command(
    TARGET ncore
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:SDL3::SDL3-shared>" "$<TARGET_FILE_DIR:ncore>"
    COMMAND
      ${CMAKE_COMMAND} -E copy_if_different
      "$<TARGET_FILE:Diligent-GraphicsEngineVk-shared>"
      "$<TARGET_FILE_DIR:ncore>"
    COMMENT "Copying runtime DLLs (SDL3, Diligent)")
  if(SLANG_RUNTIME)
    add_custom_command(
      TARGET ncore
      POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SLANG_RUNTIME}"
              "$<TARGET_FILE_DIR:ncore>")
  endif()
endif()

# DOCUMENTATION ## bits adapted from
# https://devblogs.microsoft.com/cppblog/clear-functional-c-documentation-with-sphinx-breathe-doxygen-cmake/

# doxygen
find_package(Doxygen REQUIRED)

if(DOXYGEN_FOUND)
  set(DOXYGEN_INPUT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen)
  set(DOXYGEN_OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/docs/doxygen)

  file(MAKE_DIRECTORY ${DOXYGEN_OUTPUT_DIR})
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/misc/Doxyfile.in
                 ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile @ONLY)
  add_custom_target(
    Doxygen
    ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Generating API documentation with Doxygen")
endif()

# sphinx
set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake" ${CMAKE_MODULE_PATH})
find_package(Sphinx REQUIRED)

if(SPHINX_FOUND)
  add_custom_target(
    Sphinx ALL
    COMMAND
      ${SPHINX_EXECUTABLE} -b html
      -Dbreathe_projects.NCORE=${DOXYGEN_OUTPUT_DIR}/xml
      ${CMAKE_CURRENT_SOURCE_DIR}/docs/sphinx
      ${CMAKE_CURRENT_BINARY_DIR}/docs/sphinx
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Generating documentation with Sphinx")
endif()
