cmake_minimum_required(VERSION 4.3)

project(seaengine-project LANGUAGES C CXX)

enable_testing()

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OBJECT_PATH_MAX 200)

string(APPEND CMAKE_CXX_FLAGS " /std:c++latest")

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

# generate_headers_reflection(<target>
#     HEADERS <absolute-header-path>...
#     [FLAGS_FROM <regex>]   # which compile_commands entry to steal flags from
#     [GEN_DIR <dir>])       # default: ${CMAKE_CURRENT_BINARY_DIR}/generated/reflections
function(generate_headers_reflection target)
    cmake_parse_arguments(ARG "" "FLAGS_FROM;GEN_DIR" "HEADERS" ${ARGN})

    if(NOT ARG_HEADERS)
        message(FATAL_ERROR "generate_headers_reflection(${target}): HEADERS is required")
    endif()

    if(NOT ARG_FLAGS_FROM)
        set(ARG_FLAGS_FROM "ncore/src/")
    endif()

    if(NOT ARG_GEN_DIR)
        set(ARG_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/reflections")
    endif()

    set(headers_list "${ARG_GEN_DIR}/${target}_headers.txt")
    set(impl_file "${ARG_GEN_DIR}/reflection_impl.cpp")
    set(_reflection_py "${CMAKE_SOURCE_DIR}/scripts/generate_reflection.py")

    file(MAKE_DIRECTORY "${ARG_GEN_DIR}")

    set(_headers_content "")
    foreach(_header IN LISTS ARG_HEADERS)
        string(APPEND _headers_content "${_header}\n")
    endforeach()
    set(_need_write TRUE)
    if(EXISTS "${headers_list}")
        file(READ "${headers_list}" _prev)
        if(_prev STREQUAL _headers_content)
            set(_need_write FALSE)
        endif()
    endif()
    if(_need_write)
        file(WRITE "${headers_list}" "${_headers_content}")
    endif()

    add_custom_command(
        OUTPUT "${impl_file}"
        COMMAND ${Python3_EXECUTABLE}
                "${_reflection_py}"
                generate
                --headers-file "${headers_list}"
                --source-dir "${CMAKE_SOURCE_DIR}"
                --gen-dir "${ARG_GEN_DIR}"
                --compile-commands "${CMAKE_BINARY_DIR}/compile_commands.json"
                --flags-from "${ARG_FLAGS_FROM}"
                --cppreflector "$<TARGET_FILE:cppreflector>"
        DEPENDS
            ${ARG_HEADERS}
            "${headers_list}"
            "${_reflection_py}"
            cppreflector
            "${CMAKE_BINARY_DIR}/compile_commands.json"
        COMMENT "Generating C++ reflection for ${target}"
		USES_TERMINAL
        VERBATIM
    )

    target_sources(${target} PRIVATE "${impl_file}")
    target_include_directories(${target} PRIVATE "${ARG_GEN_DIR}")
endfunction()

add_subdirectory(tools/cpp_reflector) # ncore depends on this

# apply ASAN to targets except the cpp_reflector
if(SEAENGINE_ENABLE_ASAN)
  add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/fsanitize=address>)
  add_link_options(${SE_ASAN_LINK_OPTIONS})
endif()

add_subdirectory(ncore)
add_subdirectory(tools/asset_compiler)
# add_subdirectory(eons-game)
add_subdirectory(seaengine)

# --- Offline asset pipeline --------------------------------------------------
# Compiles each top-level folder under SRC_DIRS into ${BIN_DIR}/data/<folder>.pak
# and writes data/manifest.txt.
set(ASSET_SRC_DIR "${CMAKE_SOURCE_DIR}/seaengine/data")
set(ASSET_DATA_DIR "${OUTPUT_DIR}/$<CONFIG>/data")
file(GLOB _pack_dirs LIST_DIRECTORIES true CONFIGURE_DEPENDS "${ASSET_SRC_DIR}/*")
set(_paks "")
set(_manifest "")
foreach(dir IN LISTS _pack_dirs)
  if(NOT IS_DIRECTORY "${dir}")
    continue()
  endif()
  get_filename_component(name "${dir}" NAME)
  if(name MATCHES "^\\.")
    continue()
  endif()

  file(GLOB_RECURSE _srcs CONFIGURE_DEPENDS "${dir}/*")
  set(pak "${ASSET_DATA_DIR}/${name}.pak")

  add_custom_command(
    OUTPUT "${pak}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${ASSET_DATA_DIR}"
    COMMAND assetc --pack ${name}.pak --root "${dir}" --outdir "${ASSET_DATA_DIR}" --quiet
    WORKING_DIRECTORY "${OUTPUT_DIR}/$<CONFIG>"
    DEPENDS assetc ncore ${_srcs}
    COMMENT "Packing ${name}/ -> ${name}.pak"
    VERBATIM)

  list(APPEND _paks "${pak}")
  string(APPEND _manifest "${name}.pak\n")
endforeach()
# Written only if the content changed, so it never dirties anything
file(GENERATE OUTPUT "${ASSET_DATA_DIR}/manifest.txt" CONTENT "${_manifest}")
add_custom_target(asset_pipeline ALL DEPENDS ${_paks})
# add_dependencies(EonsPrototype asset_pipeline)
add_dependencies(SeaEngine asset_pipeline)

set(_asset_asan_copy "")
if(SEAENGINE_ENABLE_ASAN AND SE_ASAN_RUNTIME_PATH)
  set(_asset_asan_copy
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SE_ASAN_RUNTIME_PATH}"
      "$<TARGET_FILE_DIR:assetc>")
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

install(FILES seaengine/settings.cfg DESTINATION .)
install(DIRECTORY seaengine/assets/ DESTINATION assets)
