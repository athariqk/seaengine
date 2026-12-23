add_subdirectory(sqlite3)
add_subdirectory(stb)

# libzip
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(BUILD_REGRESS OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_DOC OFF CACHE BOOL "" FORCE)
set(BUILD_OSSFUZZ OFF CACHE BOOL "" FORCE)
set(ENABLE_BZIP2 OFF CACHE BOOL "" FORCE)
set(ENABLE_LZMA OFF CACHE BOOL "" FORCE)
set(ENABLE_ZSTD OFF CACHE BOOL "" FORCE)
set(ENABLE_READLINE OFF CACHE BOOL "" FORCE)
set(ENABLE_COMMONCRYPTO OFF CACHE BOOL "" FORCE)
set(ENABLE_GNUTLS OFF CACHE BOOL "" FORCE)
set(ENABLE_OPENSSL OFF CACHE BOOL "" FORCE)
set(ENABLE_WINDOWS_CRYPTO OFF CACHE BOOL "" FORCE)
set(LIBZIP_DO_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(libzip)
if(TARGET zip)
  set_target_properties(zip PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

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

target_link_libraries(ncore-tools PUBLIC sqlite3 stb slang::slang)
target_link_libraries(ncore-tools PRIVATE libzip::zip)
