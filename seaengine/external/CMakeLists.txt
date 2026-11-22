cmake_minimum_required(VERSION 3.16)

# FreeType (for ImGui font rasterization)
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
add_subdirectory(freetype)

# ImGui
add_library(
  ImGui STATIC
  imgui/imgui.h
  imgui/imgui.cpp
  imgui/imgui_draw.cpp
  imgui/imgui_tables.cpp
  imgui/imgui_widgets.cpp
  imgui/imgui_internal.h
  imgui/imstb_rectpack.h
  imgui/imstb_textedit.h
  imgui/imstb_truetype.h
  imgui/misc/cpp/imgui_stdlib.cpp
  imgui/misc/freetype/imgui_freetype.cpp
  $<$<CONFIG:Debug>:imgui/imgui_demo.cpp>)
target_include_directories(ImGui SYSTEM PUBLIC imgui)
target_include_directories(ImGui SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(ImGui PRIVATE cxx_std_17)
set_target_properties(ImGui PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(ImGui PUBLIC freetype)
target_compile_definitions(ImGui PUBLIC IMGUI_ENABLE_FREETYPE IMGUI_USER_CONFIG="imgui_config.h")

# ImGuizmo
set(IMGUIZMO_BUILD_EXAMPLE
    OFF
    CACHE BOOL "" FORCE)
add_subdirectory(imguizmo)
target_link_libraries(imguizmo PUBLIC ImGui)

# Link deps
target_link_libraries(SeaEngine PRIVATE ImGui imguizmo freetype)
