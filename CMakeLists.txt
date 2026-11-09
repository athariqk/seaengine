cmake_minimum_required(VERSION 3.27)

project(seaengine-project LANGUAGES C CXX)

enable_testing()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OBJECT_PATH_MAX 200)

string(APPEND CMAKE_CXX_FLAGS " /std:c++20")

option(SE_ENABLE_ASAN "SeaEngine Project: Compile with Address Sanitizer" OFF)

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

# Find LLVM installation for ASAN runtime libraries.
if(SE_ENABLE_ASAN)
  find_package(LLVM REQUIRED CONFIG)

  set(SE_ASAN_LINK_OPTIONS "")
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    set(_asan_rt_dir "${LLVM_INSTALL_PREFIX}/lib/windows")
    set(SE_ASAN_LINK_OPTIONS
        /libpath:${_asan_rt_dir}
        clang_rt.asan_dynamic-x86_64.lib
        -include:__asan_seh_interceptor
        -wholearchive:${_asan_rt_dir}/clang_rt.asan_dynamic_runtime_thunk-x86_64.lib)
    set(CACHE{SE_ASAN_RUNTIME_PATH} TYPE STRING VALUE "${_asan_rt_dir}/clang_rt.asan_dynamic-x86_64.dll")
  endif()
endif()

if(MSVC)
  add_compile_definitions(_ITERATOR_DEBUG_LEVEL=0) ## attempt to make debug MSVC builds faster

  if(SE_ENABLE_ASAN)
    set(_se_debug_flags "/Zi /Ob0 /Od")
    # clang-cl rejects /MDd with /fsanitize=address
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
  else()
    set(_se_debug_flags "/Zi /Ob0 /Od /RTC1")
    unset(CMAKE_MSVC_RUNTIME_LIBRARY CACHE) # clear a stale forced value
  endif()
  set(CMAKE_C_FLAGS_DEBUG   "${_se_debug_flags}")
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

include(${CMAKE_SOURCE_DIR}/cmake/ReflectionGen.cmake)

add_subdirectory(tools/reflection_gen) # ncore depends on this

if(SE_ENABLE_ASAN)
  add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/fsanitize=address>)
  add_link_options(${SE_ASAN_LINK_OPTIONS})
endif()

add_subdirectory(ncore)
add_subdirectory(tools/resource_compiler)
#add_subdirectory(eons-game)
add_subdirectory(seaengine)

# --- Offline asset pipeline --------------------------------------------------
# Stages raw sources into the runtime output dir (skipping every file the
# pipeline compiles, so raw originals never ship) and compiles them to .bin
# there (see cmake/CompileAssets.cmake). This is the only step that writes
# assets/; runs every build, staleness checks keep no-op runs to a stat sweep.

set(_asset_asan_copy "")
if(SE_ENABLE_ASAN AND SE_ASAN_RUNTIME_PATH)
  set(_asset_asan_copy
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              "${SE_ASAN_RUNTIME_PATH}" "$<TARGET_FILE_DIR:resource_compiler>")
endif()

set(ASSET_SRC_DIRS
    "${CMAKE_SOURCE_DIR}/ncore/assets"
	#"${CMAKE_SOURCE_DIR}/eons-game/assets"
    "${CMAKE_SOURCE_DIR}/seaengine/assets")
add_custom_target(
  asset_pipeline ALL
  ${_asset_asan_copy}
  COMMAND
    ${CMAKE_COMMAND}
	-DASSET_COMPILER=$<TARGET_FILE:resource_compiler>
    -DBIN_DIR=$<TARGET_FILE_DIR:seaengine>
    "-DSRC_DIRS=${ASSET_SRC_DIRS}" -P
    ${CMAKE_SOURCE_DIR}/cmake/CompileAssets.cmake
  COMMENT "SeaEngine: compiling assets to .bin files"
  VERBATIM)
add_dependencies(asset_pipeline resource_compiler)
#add_dependencies(EonsPrototype asset_pipeline)
add_dependencies(seaengine asset_pipeline)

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

#install(TARGETS EonsPrototype RUNTIME DESTINATION .)
#install(
#  FILES $<TARGET_PDB_FILE:EonsPrototype>
#  DESTINATION .
#  OPTIONAL)

#install(FILES eons-game/eons.ini DESTINATION .)
#install(DIRECTORY eons-game/assets/ DESTINATION assets)

install(TARGETS seaengine RUNTIME DESTINATION .)
install(
  FILES $<TARGET_PDB_FILE:seaengine>
  DESTINATION .
  OPTIONAL)

install(FILES seaengine/seaengine.ini DESTINATION .)
install(DIRECTORY seaengine/assets/ DESTINATION assets)
