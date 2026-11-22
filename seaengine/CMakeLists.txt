add_executable(SeaEngine)

string(TOLOWER "${CMAKE_BUILD_TYPE}" SEAENGINE_BUILD_NAME)

set(SEAENGINE_NAME "SeaEngine")
set(SEAENGINE_SHORT_NAME "sea")

set(SEAENGINE_VERSION_MAJOR 0)
set(SEAENGINE_VERSION_MINOR 1)
set(SEAENGINE_VERSION_PATCH 0)
set(SEAENGINE_VERSION_IDENTIFIER "dev")

target_sources(
  SeaEngine
  PRIVATE "src/main.cpp"
  PRIVATE "src/version.h"
          "src/editor/editor.h"
          "src/editor/editor.cpp"
          "src/editor/editor_factory.h"
          "src/editor/editor_factory.cpp"
          "src/editor/editor_components.h"
          "src/editor/editor_components.cpp"
          "src/editor/editor_selection.h"
          "src/editor/editor_selection.cpp"
          "src/editor/editor_bootstrap.h"
          "src/editor/editor_bootstrap.cpp"
          "src/editor/panels/editor_panel.h"
          "src/editor/panels/editor_panel.cpp"
          "src/editor/panels/toolbar_panel.h"
          "src/editor/panels/toolbar_panel.cpp"
          "src/editor/panels/scene_tree_panel.h"
          "src/editor/panels/scene_tree_panel.cpp"
          "src/editor/panels/inspector_panel.h"
          "src/editor/panels/inspector_panel.cpp"
          "src/editor/panels/assets_panel.h"
          "src/editor/panels/assets_panel.cpp"
          "src/editor/panels/console_panel.h"
          "src/editor/panels/console_panel.cpp"
          "src/editor/inspector/inspector_plugin.h"
          "src/editor/inspector/property_draw_context.h"
          "src/editor/inspector/property_drawer_db.h"
          "src/editor/inspector/property_drawer_db.cpp"
          "src/editor/inspector/property_grid.h"
          "src/editor/inspector/property_grid.cpp"
          "src/editor/inspector/drawers/color_drawer.h"
          "src/editor/inspector/drawers/color_drawer.cpp"
          "src/editor/inspector/drawers/math_drawer.h"
          "src/editor/inspector/drawers/math_drawer.cpp"
          "src/editor/inspector/drawers/resource_drawer.h"
          "src/editor/inspector/drawers/resource_drawer.cpp"
          "src/editor/inspector/plugins/material_inspector.h"
          "src/editor/inspector/plugins/material_inspector.cpp"
          "src/editor/inspector/widgets/scalar_widgets.h"
          "src/editor/inspector/widgets/scalar_widgets.cpp"
          "src/editor/inspector/widgets/vector_widgets.h"
          "src/editor/inspector/widgets/vector_widgets.cpp"
          "src/editor/io/asset_paths.h"
          "src/editor/io/asset_paths.cpp"
          "src/editor/io/editor_assets.h"
          "src/editor/io/editor_assets.cpp"
          "src/editor/io/asset_importer.h"
          "src/editor/io/asset_importer.cpp"
          "src/editor/io/thumbnail_cache.h"
          "src/editor/io/thumbnail_cache.cpp"
          "src/editor/plugins/gui_plugin.h"
          "src/editor/plugins/gui_plugin.cpp"
          "src/editor/fs/utils.h"
          "src/editor/fs/utils.cpp"
          "src/editor/backends/imgui/imgui_style.h"
          "src/editor/backends/imgui/imgui_utils.h"
		  "src/scenes/components.h"
          "src/scenes/main_scene.h"
          "src/scenes/main_scene.cpp"
          "src/tests/test_compute_shader.h"
          "src/tests/test_compute_shader.cpp"
          "src/water/water_sim.h"
          "src/water/water_sim.cpp"
          "src/water/water_mesh.h"
          "src/water/water_mesh.cpp"
          "src/water/wave_cascade_params.h"
          "src/water/wave_generator.h"
          "src/water/wave_generator.cpp")

configure_file("misc/version.h.in" "${CMAKE_CURRENT_BINARY_DIR}/generated/version.h")

if(MSVC)
  target_sources(SeaEngine PRIVATE "platforms/win32/seaengine_res.rc" "platforms/win32/resource.h")
  target_include_directories(SeaEngine PRIVATE "platforms/win32")
  target_compile_definitions(SeaEngine PRIVATE -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
endif()

target_include_directories(SeaEngine PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_CURRENT_BINARY_DIR}")

target_link_libraries(SeaEngine PRIVATE ncore)

add_subdirectory(external)

set_target_properties(
  SeaEngine
  PROPERTIES
    DEBUG_POSTFIX "_d"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:SeaEngine>"
    VS_DEBUGGER_ENVIRONMENT
    "ASAN_OPTIONS=malloc_context_size=2:quarantine_size_mb=32:thread_local_quarantine_size_kb=512:halt_on_error=0;ASAN_SYMBOLIZER_PATH=C:/tools/LLVM/bin/llvm-symbolizer.exe"
)

target_compile_definitions(SeaEngine PRIVATE $<$<CONFIG:Debug>:DEBUG=1>
                                             $<$<CONFIG:Dist>:DIST=1>)

# No console window for non-debug builds
set_target_properties(
  SeaEngine
  PROPERTIES WIN32_EXECUTABLE
             $<AND:$<PLATFORM_ID:Windows>,$<NOT:$<CONFIG:Debug,RelWithDebInfo>>>
)

# Fix MSVC entry point for non-debug builds
target_link_options(
  SeaEngine
  PRIVATE
  $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<NOT:$<CONFIG:Debug,RelWithDebInfo>>>:/ENTRY:mainCRTStartup>
)

if(SEAENGINE_ENABLE_ASAN)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang"
     AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    if(EXISTS "${SE_ASAN_RUNTIME_PATH}")
      add_custom_command(
        TARGET SeaEngine
        POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${SE_ASAN_RUNTIME_PATH}" "$<TARGET_FILE_DIR:SeaEngine>"
        COMMENT "SeaEngine: copying ASAN runtime DLL file")
    else()
      message(
        WARNING
          "SeaEngine: ASAN runtime DLL not found at ${SE_ASAN_RUNTIME_PATH} — Debug builds will fail to start"
      )
    endif()
  endif()
endif()

# Copy the (single unified) config file (used for both Explore Mode (default)
# and --editor).
add_custom_command(
  TARGET SeaEngine
  POST_BUILD
  COMMAND
    "${CMAKE_COMMAND}" -E copy_if_different
    "${CMAKE_SOURCE_DIR}/SeaEngine/misc/settings.cfg"
    "$<TARGET_FILE_DIR:SeaEngine>/settings.cfg"
  COMMENT "SeaEngine: copying settings.cfg file"
  VERBATIM)

# Reflection code generation — covers both the core SeaEngine sources and the
# editor sources (editor code is always compiled in as plain sources).
file(
  GLOB_RECURSE SE_HEADERS
  LIST_DIRECTORIES false
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")

generate_headers_reflection(SeaEngine HEADERS ${SE_HEADERS} FLAGS_FROM
                            "seaengine/src")
