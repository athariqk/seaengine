add_executable(assetc)

target_sources(assetc PRIVATE
	"src/main.cpp"
    "src/asset_compiler.h"
    "src/asset_compiler.cpp"
	"src/asset_format_compiler.h"
	"src/backends/slang/slang_module_compiler.h"
    "src/backends/slang/slang_module_compiler.cpp"
    "src/backends/stb/stb_image_compiler.h"
    "src/backends/stb/stb_image_compiler.cpp"
    "src/backends/stb/stb_image_load.h"
    "src/backends/stb/stb_image_load.cpp"
    "src/backends/stb/stb_cubemap_compiler.h"
    "src/backends/stb/stb_cubemap_compiler.cpp"
    "src/backends/stb/stb_image_impl.cpp"
    "src/backends/truetype/truetype_font_compiler.h"
    "src/backends/truetype/truetype_font_compiler.cpp")

# Slang dynamic linking from VulkanSDK (Debug / Release)
find_path(
  SLANG_INCLUDE_DIR
  NAMES slang.h
  PATHS "$ENV{VULKAN_SDK}/Include/slang"
  NO_DEFAULT_PATH REQUIRED)
find_library(
  SLANG_LIBRARY
  NAMES slang-compiler slang
  PATHS "$ENV{VULKAN_SDK}/Lib"
  NO_DEFAULT_PATH REQUIRED)
find_file(
  SLANG_RUNTIME
  NAMES slang-compiler${CMAKE_SHARED_LIBRARY_SUFFIX}
        slang${CMAKE_SHARED_LIBRARY_SUFFIX}
  PATHS "$ENV{VULKAN_SDK}/Bin"
  NO_DEFAULT_PATH)
set(SLANG_RUNTIME
    "${SLANG_RUNTIME}"
    CACHE FILEPATH "Slang runtime DLL path")
add_library(slang::slang SHARED IMPORTED)
set_target_properties(
  slang::slang PROPERTIES IMPORTED_LOCATION "${SLANG_RUNTIME}"
                          IMPORTED_IMPLIB "${SLANG_LIBRARY}")
target_include_directories(slang::slang INTERFACE "${SLANG_INCLUDE_DIR}")
install(FILES "${SLANG_RUNTIME}" DESTINATION .)

target_link_libraries(assetc PUBLIC ncore slang::slang)

target_include_directories(assetc SYSTEM PUBLIC
	"${CMAKE_CURRENT_SOURCE_DIR}/src"
	"${CMAKE_CURRENT_SOURCE_DIR}/external/stb")

if(MSVC)
  # ncore.ico is found by llvm-rc via this include path, not a copied icon.
  set(_ncore_icon "${CMAKE_SOURCE_DIR}/ncore/platforms/win32/ncore.ico")
  target_sources(assetc PRIVATE "platforms/win32/assetc_res.rc")
  target_include_directories(assetc PRIVATE
                             "${CMAKE_SOURCE_DIR}/ncore/platforms/win32")
  set_source_files_properties("platforms/win32/assetc_res.rc"
                              PROPERTIES OBJECT_DEPENDS "${_ncore_icon}")
endif()
