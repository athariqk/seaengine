cmake_minimum_required(VERSION 4.3)

project(seaengine-project LANGUAGES C CXX)

enable_testing()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OBJECT_PATH_MAX 200)

option(SEAENGINE_ENABLE_ASAN "SeaEngine Project: Compile with Address Sanitizer" OFF)

set(CMAKE_CONFIGURATION_TYPES
    "Debug;Release;Dist"
    CACHE STRING "Configs" FORCE)

foreach(LANG C CXX EXE_LINKER SHARED_LINKER STATIC_LINKER MODULE_LINKER)
  set(CMAKE_${LANG}_FLAGS_DIST
      "${CMAKE_${LANG}_FLAGS_RELEASE}"
      CACHE STRING "${LANG} flags for Dist" FORCE)
endforeach()

# Compiler cache
find_program(SCCACHE sccache)
if(SCCACHE)
  set(CMAKE_C_COMPILER_LAUNCHER "${SCCACHE}")
  set(CMAKE_CXX_COMPILER_LAUNCHER "${SCCACHE}")
  message(STATUS "SeaEngine: sccache found — compiler caching enabled")
endif()

# for build scripts
find_package(Python3 COMPONENTS Interpreter REQUIRED)

# Find LLVM installation for ASAN runtime libraries.
if(SEAENGINE_ENABLE_ASAN)
  find_package(LLVM REQUIRED CONFIG)

  set(SE_ASAN_LINK_OPTIONS "")
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang"
     AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    set(_asan_rt_dir "${LLVM_INSTALL_PREFIX}/lib/windows")
    set(SE_ASAN_LINK_OPTIONS
        /libpath:${_asan_rt_dir}
        clang_rt.asan_dynamic-x86_64.lib
        -include:__asan_seh_interceptor
        -wholearchive:${_asan_rt_dir}/clang_rt.asan_dynamic_runtime_thunk-x86_64.lib
    )
    set(SE_ASAN_RUNTIME_PATH
        "${_asan_rt_dir}/clang_rt.asan_dynamic-x86_64.dll"
        CACHE STRING "Path to ASAN runtime DLL for post-build copy")
  endif()
endif()

if(MSVC)
  add_compile_definitions(_ITERATOR_DEBUG_LEVEL=0) # attempt to make debug MSVC
                                                   # builds faster
  add_compile_options(/utf-8)

  if(SEAENGINE_ENABLE_ASAN)
    set(_se_debug_flags "/Zi /Ob0 /Od")
    # clang-cl rejects /MDd with /fsanitize=address
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
  else()
    set(_se_debug_flags "/Zi /Ob0 /Od /RTC1")
    unset(CMAKE_MSVC_RUNTIME_LIBRARY CACHE) # clear a stale forced value
  endif()
  set(CMAKE_C_FLAGS_DEBUG "${_se_debug_flags}")
  set(CMAKE_CXX_FLAGS_DEBUG "${_se_debug_flags}")

  if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    add_compile_options(/W4 /wd4146 /wd4245 /wd5105 /Zc:preprocessor)
  else()
    add_compile_options(-Wno-unknown-argument -Wno-c++98-compat
                        -Wno-c++98-compat-pedantic)
  endif()
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  add_compile_options(-Wno-unknown-argument -Wno-c++98-compat
                      -Wno-c++98-compat-pedantic)
endif()

if(MINGW)
  message(STATUS "SeaEngine: MinGW detected — static linking libgcc/libstdc++")
  add_link_options(-static-libgcc -static-libstdc++)
endif()

set(OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin")

foreach(CONFIG Debug Release Dist)
  string(TOUPPER ${CONFIG} CONFIG_UPPER)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${OUTPUT_DIR}/${CONFIG}")
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${CONFIG_UPPER} "${OUTPUT_DIR}/${CONFIG}")
  set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${CONFIG_UPPER}
      "${CMAKE_BINARY_DIR}/lib/${CONFIG}")
endforeach()

include(scripts/functions.cmake)

add_subdirectory(tools/reflector) # ncore depends on this

# apply ASAN to targets except the reflector
if(SEAENGINE_ENABLE_ASAN)
  add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/fsanitize=address>)
  add_link_options(${SE_ASAN_LINK_OPTIONS})
endif()

add_subdirectory(ncore)
# add_subdirectory(eons-game)
add_subdirectory(seaengine)

# --- Offline asset pipeline ---
set(ASSET_SRC_DIR "${CMAKE_SOURCE_DIR}/seaengine/data")
set(ASSET_DATA_DIR "${OUTPUT_DIR}/$<CONFIG>/data")
file(GLOB_RECURSE _asset_sources CONFIGURE_DEPENDS "${ASSET_SRC_DIR}/*")

# Copy the ASAN runtime DLL next to the binaries.
# ncore-resourcec, ncore-tools, ncore and SeaEngine all share the same
# bin/$<CONFIG> directory, so one copy covers them all.
if(SEAENGINE_ENABLE_ASAN AND SE_ASAN_RUNTIME_PATH)
  if(NOT EXISTS "${SE_ASAN_RUNTIME_PATH}")
    message(
      WARNING
        "ASAN runtime DLL not found at ${SE_ASAN_RUNTIME_PATH} - ASAN builds will fail to start"
    )
  endif()
  add_custom_target(
    asan_runtime ALL
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${SE_ASAN_RUNTIME_PATH}" "$<TARGET_FILE_DIR:ncore>"
    COMMENT "Copying clang ASAN runtime DLL"
    VERBATIM)
  add_dependencies(ncore asan_runtime)
endif()

# --- Install rules ---
install(
  TARGETS ncore
  RUNTIME DESTINATION .
  ARCHIVE DESTINATION .
  LIBRARY DESTINATION .)
install(
  FILES $<TARGET_PDB_FILE:ncore>
  DESTINATION .
  OPTIONAL)

# install(TARGETS EonsPrototype RUNTIME DESTINATION .) install( FILES
# $<TARGET_PDB_FILE:EonsPrototype> DESTINATION . OPTIONAL)

# install(FILES eons-game/eons.ini DESTINATION .) install(DIRECTORY
# eons-game/assets/ DESTINATION assets)

install(TARGETS SeaEngine RUNTIME DESTINATION .)
install(
  FILES $<TARGET_PDB_FILE:SeaEngine>
  DESTINATION .
  OPTIONAL)
