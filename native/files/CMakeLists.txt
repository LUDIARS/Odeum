# odeum_files: replaces operator files so that a crash leaves the old contents or the new.
add_library(odeum_files STATIC replace_file.cpp)
if(WIN32)
  target_sources(odeum_files PRIVATE replace_file_windows.cpp)
else()
  target_sources(odeum_files PRIVATE replace_file_posix.cpp)
endif()
target_include_directories(odeum_files PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
odeum_harden(odeum_files)
