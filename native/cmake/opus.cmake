# libopus, pinned to the v1.5.2 release commit like libdatachannel. Its CMake package is
# installed together with odeum_sender so OdeumConfig.cmake can find it.
include_guard(GLOBAL)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE ${ODEUM_BUILD_SENDER} CACHE BOOL "" FORCE)
FetchContent_Declare(opus GIT_REPOSITORY https://github.com/xiph/opus.git
  GIT_TAG ddbe48383984d56acd9e1ab6a090c54ca6b735a6)
# libopus registers its test drivers whenever BUILD_TESTING is on; they are not built here.
set(ODEUM_SAVED_BUILD_TESTING ${BUILD_TESTING})
set(BUILD_TESTING OFF)
FetchContent_MakeAvailable(opus)
odeum_harden_third_party(opus)
# libopus passes no SSE4.1 flag when CMake says MSVC, which is right for cl; clang-cl needs it to use
# the intrinsics. libopus still picks these functions at run time, after checking the CPU.
if(MSVC AND CMAKE_C_COMPILER_ID STREQUAL "Clang")
  get_target_property(ODEUM_OPUS_SOURCES opus SOURCES)
  list(FILTER ODEUM_OPUS_SOURCES INCLUDE REGEX "sse4_1\\.c$")
  list(TRANSFORM ODEUM_OPUS_SOURCES PREPEND "${opus_SOURCE_DIR}/")
  set_source_files_properties(${ODEUM_OPUS_SOURCES} DIRECTORY ${opus_SOURCE_DIR} PROPERTIES COMPILE_OPTIONS -msse4.1)
endif()
set(BUILD_TESTING ${ODEUM_SAVED_BUILD_TESTING})
