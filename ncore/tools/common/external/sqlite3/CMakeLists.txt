add_library(sqlite3 STATIC sqlite3.c sqlite3.h)

target_include_directories(sqlite3 PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>)

target_compile_definitions(sqlite3
                           PRIVATE SQLITE_OMIT_LOAD_EXTENSION SQLITE_THREADSAFE=1
                                   SQLITE_DEFAULT_MEMSTATUS=0
                                   _CRT_SECURE_NO_WARNINGS)

if(MSVC)
  target_compile_options(sqlite3 PRIVATE /W0)
else()
  target_compile_options(sqlite3 PRIVATE -w)
endif()
