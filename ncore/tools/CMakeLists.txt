add_subdirectory(common)
add_subdirectory(resource_compiler)
add_subdirectory(resource_server)

add_dependencies(ncore-resourced ncore-resourcec)
