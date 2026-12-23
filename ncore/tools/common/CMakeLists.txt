add_library(ncore-tools SHARED)

target_link_libraries(ncore-tools PUBLIC ncore)

set_target_properties(ncore-tools PROPERTIES DEFINE_SYMBOL NCTOOLS_EXPORTS)

if(WIN32)
  target_compile_definitions(ncore-tools PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
endif()

add_subdirectory(external)
add_subdirectory(include)
add_subdirectory(src)

generate_headers_reflection(ncore-tools FLAGS_FROM "ncore/tools/common/")
