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
set(NCORE_ERRORS_CPP "${GENERATED_FILES_DIR}/ncore/core/errors.gen.cpp")
add_custom_command(
  OUTPUT "${NCORE_ERRORS_CPP}"
  COMMAND
    "${CMAKE_COMMAND}"
    "-DERRORS_HEADER=${CMAKE_CURRENT_SOURCE_DIR}/include/ncore/core/errors.h"
    "-DOUTPUT_FILE=${NCORE_ERRORS_CPP}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateErrorStrings.cmake"
  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/include/ncore/core/errors.h"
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

target_include_directories(ncore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/misc>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>)

# Code reflection
file(
  GLOB_RECURSE NCORE_PUBLIC_HEADERS
  LIST_DIRECTORIES false
  "${CMAKE_CURRENT_SOURCE_DIR}/include/ncore/*.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
generate_headers_reflection(ncore HEADERS ${NCORE_PUBLIC_HEADERS} FLAGS_FROM
                            "ncore/")

# Embedded resource build
find_program(SLANGC NAMES slangc HINTS "$ENV{SLANG_SDK}/bin" "$ENV{VULKAN_SDK}/Bin")
if(NOT SLANGC)
  message(FATAL_ERROR "NCORE: slangc not found (set SLANGC or add it to PATH)")
endif()
set(RESBUILD_PY "${CMAKE_CURRENT_SOURCE_DIR}/resbuild.py")
set(NCORE_RESBUILD_PATHS "misc" "shaders")  # folders with a resbuild.py recipe. **UPDATE THIS** if more is added
set(_resbuild_path_args "")
set(_resbuild_recipes "")
foreach(p IN LISTS NCORE_RESBUILD_PATHS)
  list(APPEND _resbuild_path_args --build-path "${p}")
  list(APPEND _resbuild_recipes "${CMAKE_CURRENT_SOURCE_DIR}/${p}/resbuild.py")
endforeach()
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${RESBUILD_PY}"
          --cmd list-outputs --outdir "${GENERATED_FILES_DIR}"
          ${_resbuild_path_args}
  OUTPUT_VARIABLE _resbuild_outputs
  COMMAND_ERROR_IS_FATAL ANY)
string(STRIP "${_resbuild_outputs}" _resbuild_outputs)
string(REPLACE "\n" ";" NCORE_RESBUILD_OUTPUTS "${_resbuild_outputs}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${RESBUILD_PY}" ${_resbuild_recipes})
add_custom_target(
  resbuild
  COMMAND ${CMAKE_COMMAND} -E env "SLANGC=${SLANGC}"
          "${Python3_EXECUTABLE}" "${RESBUILD_PY}"
          --cmd build --outdir "${GENERATED_FILES_DIR}"
          ${_resbuild_path_args}
  BYPRODUCTS ${NCORE_RESBUILD_OUTPUTS}
  COMMENT "Building embedded resources"
  VERBATIM)
add_dependencies(ncore resbuild)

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
