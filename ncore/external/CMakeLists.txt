# Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
# This file is subject to the license terms in the LICENSE file
# found in the top-level directory of this distribution.
# File: ncore/external/CMakeLists.txt

# NCORE engine vendored libraries

# SDL3
set(SDL_TEST_LIBRARY
    OFF
    CACHE BOOL "" FORCE)
add_subdirectory(sdl)

# mimalloc
add_subdirectory(mimalloc)
set(MI_SECURE
    ON
    CACHE BOOL "" FORCE)
set(MI_BUILD_SHARED
    OFF
    CACHE BOOL "" FORCE)
set(MI_BUILD_TESTS
    OFF
    CACHE BOOL "" FORCE)
set(MI_BUILD_OBJECT
    OFF
    CACHE BOOL "" FORCE)
set(MI_OVERRIDE
    OFF
    CACHE BOOL "" FORCE)

# Vendored libraries build static by default. Diligent's third-party targets
# read this variable, so it must stay set before add_subdirectory(diligent-core).
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

# PhysicsFS
set(PHYSFS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(PHYSFS_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(PHYSFS_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
# PhysFS declares cmake_minimum_required(VERSION 3.0), which CMake 4 rejects.
# Raise the floor just for its configure pass instead of patching the vendored
# CMakeLists.txt.
set(_ncore_saved_policy_version_minimum "${CMAKE_POLICY_VERSION_MINIMUM}")
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(physfs)
set(CMAKE_POLICY_VERSION_MINIMUM "${_ncore_saved_policy_version_minimum}")
unset(_ncore_saved_policy_version_minimum)
if(TARGET physfs-static)
  # physfs-static only sets PHYSFS_STATIC PRIVATE; consumers on Windows need it
  # too, otherwise physfs.h declares the API as __declspec(dllexport).
  target_compile_definitions(physfs-static PUBLIC PHYSFS_STATIC)
  set_target_properties(physfs-static PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

# Flecs
set(FLECS_SHARED
    OFF
    CACHE BOOL "" FORCE)

option(
  NCORE_STATIC_DEPS
  "Use static linking for SDL, Diligent, and Slang (single-exe distribution)"
  OFF)

if(NCORE_STATIC_DEPS)
  # All static
  set(SDL_STATIC
      ON
      CACHE BOOL "" FORCE)
  set(SDL_SHARED
      OFF
      CACHE BOOL "" FORCE)
  set(DILIGENT_VK_SUFFIX "-static")
  set(SDL_TARGET SDL3::SDL3-static)
else()
  # All dynamic (default Debug/Release)
  set(SDL_STATIC
      OFF
      CACHE BOOL "" FORCE)
  set(SDL_SHARED
      ON
      CACHE BOOL "" FORCE)
  set(DILIGENT_VK_SUFFIX "-shared")
  set(SDL_TARGET SDL3::SDL3-shared)
endif()
add_subdirectory(flecs)

# DiligentCore
set(DILIGENT_BUILD_TESTS
    OFF
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_FORMAT_VALIDATION
    ON
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_METAL
    ON
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_WEBGPU
    ON
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_DIRECT3D11
    ON
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_DIRECT3D12
    ON
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_OPENGL
    ON
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_SUPER_RESOLUTION
    ON
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_HLSL
    ON
    CACHE BOOL "" FORCE)
set(DILIGENT_NO_GLSLANG
    ON
    CACHE BOOL "" FORCE)
if(SEAENGINE_ENABLE_ASAN)
  set(DILIGENT_SANITIZER address CACHE STRING "" FORCE)
else()
  set(DILIGENT_SANITIZER "" CACHE STRING "" FORCE)
endif()
add_subdirectory(diligent-core)
if(SEAENGINE_ENABLE_ASAN AND TARGET Diligent-GraphicsEngineVk-shared)
  target_link_options(Diligent-GraphicsEngineVk-shared PRIVATE ${SE_ASAN_LINK_OPTIONS})
endif()
# The ASAN Debug config uses the release CRT (/MD), which cannot link the
# CRT-debug-heap calls (_CrtSetDbgFlag, _malloc_dbg) that Diligent's
# BuildSettings enables via _DEBUG. Drop the _DEBUG/DEBUG defines from their
# interface — Diligent's own debug paths key off DILIGENT_DEBUG and
# DILIGENT_DEVELOPMENT (separate interface), so nothing is lost, and
# _ITERATOR_DEBUG_LEVEL stays consistent across all static libs.
if(TARGET Diligent-BuildSettings)
  set_property(
    TARGET Diligent-BuildSettings
    PROPERTY INTERFACE_COMPILE_DEFINITIONS
            "$<$<CONFIG:Release>:NDEBUG>")
endif()

# Tracy
if(NCORE_ENABLE_TRACY)
  set(TRACY_ENABLE ON CACHE BOOL "" FORCE)
  set(TRACY_ON_DEMAND OFF CACHE BOOL "" FORCE)   # must stay OFF to match OD0
  set(TRACY_CALLSTACK 16 CACHE STRING "" FORCE)
  target_compile_definitions(flecs_static PUBLIC FLECS_PERF_TRACE)
  add_subdirectory(tracy EXCLUDE_FROM_ALL)
  target_link_libraries(ncore PRIVATE TracyClient)
endif()

# nflibs
add_subdirectory(nflibs)

# Tests
add_subdirectory(catch2 EXCLUDE_FROM_ALL)

target_link_libraries(
  ncore
  PRIVATE mimalloc-static
          ${SDL_TARGET}
          physfs-static
          flecs::flecs_static
		  nflibs
          Diligent-Common
          Diligent-GraphicsEngineVk${DILIGENT_VK_SUFFIX}
          Diligent-GraphicsEngineVkInterface
          Diligent-GraphicsTools
          Diligent-GraphicsAccessories
          Diligent-ShaderTools)

target_include_directories(
  ncore SYSTEM
  PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/sdl/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/flecs/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/diligent-core/ThirdParty/Vulkan-Headers/include"
)

# Install runtime DLLs (dynamic-only)
if(NOT NCORE_STATIC_DEPS)
  install(FILES $<TARGET_FILE:${SDL_TARGET}> DESTINATION .)
  install(FILES $<TARGET_FILE:Diligent-GraphicsEngineVk-shared> DESTINATION .)
endif()

# Silence vendored code, and treat vendor include dirs as SYSTEM when ncore
# (or anything else) consumes them. `-w`/`/w` only affects compiling the
# vendor target's own sources. SYSTEM TRUE is what stops Clang -Werror from
# firing on mimalloc.h / Diligent headers included from ncore .cpp files.
function(nc_silence_targets dir)
  get_directory_property(_subs DIRECTORY ${dir} SUBDIRECTORIES)
  foreach(_s ${_subs})
    nc_silence_targets(${_s})
  endforeach()
  get_directory_property(_targets DIRECTORY ${dir} BUILDSYSTEM_TARGETS)
  foreach(_t ${_targets})
    get_target_property(_type ${_t} TYPE)
    if(_type STREQUAL "UTILITY" OR _type STREQUAL "ALIAS")
      continue()
    endif()
    get_target_property(_imported ${_t} IMPORTED)
    if(_imported)
      continue()
    endif()

    set_property(TARGET ${_t} PROPERTY SYSTEM TRUE)

    if(_type STREQUAL "INTERFACE_LIBRARY")
      continue()
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
      target_compile_options(${_t} PRIVATE -w)
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
      target_compile_options(${_t} PRIVATE /w)
    endif()
  endforeach()
endfunction()
nc_silence_targets(${CMAKE_CURRENT_SOURCE_DIR})
