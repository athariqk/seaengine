add_executable(ncore-resourcec)

target_sources(ncore-resourcec PRIVATE "main.cpp")

target_link_libraries(ncore-resourcec PUBLIC ncore-tools)

if(MSVC)
  # ncore.ico is found by llvm-rc via this include path, not a copied icon.
  set(_ncore_icon "${CMAKE_SOURCE_DIR}/ncore/platforms/win32/ncore.ico")
  target_sources(ncore-resourcec PRIVATE "platforms/win32/resc_res.rc")
  target_include_directories(ncore-resourcec PRIVATE
                             "${CMAKE_SOURCE_DIR}/ncore/platforms/win32")
  set_source_files_properties("platforms/win32/resc_res.rc"
                              PROPERTIES OBJECT_DEPENDS "${_ncore_icon}")
endif()
