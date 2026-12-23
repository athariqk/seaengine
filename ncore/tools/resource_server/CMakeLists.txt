add_executable(ncore-resourced
	src/main.cpp
	src/resource_server.h
	src/resource_server.cpp
	src/resource_worker.h
	src/resource_worker.cpp
)

target_include_directories(ncore-resourced PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/)
target_link_libraries(ncore-resourced ncore-tools)

if(MSVC)
  # ncore.ico is found by llvm-rc via this include path, not a copied icon.
  set(_ncore_icon "${CMAKE_SOURCE_DIR}/ncore/platforms/win32/ncore.ico")
  target_sources(ncore-resourced PRIVATE "platforms/win32/resd_res.rc")
  target_include_directories(ncore-resourced PRIVATE
                             "${CMAKE_SOURCE_DIR}/ncore/platforms/win32")
  set_source_files_properties("platforms/win32/resd_res.rc"
                              PROPERTIES OBJECT_DEPENDS "${_ncore_icon}")
endif()

generate_headers_reflection(ncore-resourced FLAGS_FROM "ncore/tools/resource_server")
