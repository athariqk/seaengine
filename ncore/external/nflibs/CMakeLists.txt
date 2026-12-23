# nflibs - public domain C99 utility libraries (https://github.com/jobtalle/nflibs)
# Vendored under ncore/external/nflibs. Each library is a single .c file with
# its interface inlined; nflibs.h is the merged convenience header.
# File: ncore/external/nflibs/CMakeLists.txt

project(nflibs LANGUAGES C)

set(NFLIBS_SOURCES
  nf_config_data.c
  nf_json_parser.c
  nf_memory_tracker.c
  nf_string_table.c)

add_library(nflibs STATIC ${NFLIBS_SOURCES} nflibs.h)
add_library(nflibs::nflibs ALIAS nflibs)

target_include_directories(nflibs PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>)

# nf_memory_tracker.c / nf_string_table.c call strlen()/strcmp() without
# including <string.h> (they rely on <memory.h> pulling it in on some
# platforms). Newer Clang promotes that to a hard error, so force-include the
# header instead of patching the vendored sources.
set(NFLIBS_FORCE_INCLUDES
  $<$<C_COMPILER_FRONTEND_VARIANT:MSVC>:/FIstring.h>
  $<$<C_COMPILER_FRONTEND_VARIANT:GNU>:-include;string.h>)

target_compile_options(nflibs PRIVATE ${NFLIBS_FORCE_INCLUDES})

set(NFLIBS_LANGUAGE_SETTINGS
  C_STANDARD 99
  C_STANDARD_REQUIRED OFF
  C_EXTENSIONS OFF)

set_target_properties(nflibs PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  ${NFLIBS_LANGUAGE_SETTINGS})

if(MSVC)
  target_compile_definitions(nflibs PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# The libraries store their unit tests in the same .c files, gated behind
# NFXX_UNIT_TEST (NFCD_, NFJP_, NFMT_, NFST_). Defining one builds that
# library's main() and would clash with the shared static library, so tests
# are opt-in and built as separate executables instead.
option(NFLIBS_BUILD_TESTS "Build nflibs self-test executables" OFF)
if(NFLIBS_BUILD_TESTS)
  set(NFLIBS_TEST_NAMES
    nf_config_data
    nf_json_parser
    nf_memory_tracker
    nf_string_table)
  set(NFLIBS_TEST_DEFINES
    NFCD_UNIT_TEST
    NFJP_UNIT_TEST
    NFMT_UNIT_TEST
    NFST_UNIT_TEST)

  foreach(name define IN ZIP_LISTS NFLIBS_TEST_NAMES NFLIBS_TEST_DEFINES)
    add_executable(${name}_test ${name}.c)
    target_include_directories(${name}_test PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${name}_test PRIVATE ${define})
    target_compile_options(${name}_test PRIVATE ${NFLIBS_FORCE_INCLUDES})
    set_target_properties(${name}_test PROPERTIES ${NFLIBS_LANGUAGE_SETTINGS})
  endforeach()
endif()
