# odeum_remote_play: remote play for embedding (spec/feature/remote-play-library.md) — window
# capture with Windows Graphics Capture, H.264 RTP fanned out to WebRTC viewers (libdatachannel), input into the
# window, ICE helpers. The public headers (include/odeum/remote_play) read as C++17, so a C++17
# host (Ergo Studio) can link it; the sources are built as C++20 like the rest of Odeum.
add_library(odeum_remote_play STATIC
  src/capture.cpp src/sdp.cpp src/ice.cpp src/keys.cpp src/quote.cpp src/rtp_receiver.cpp)
target_include_directories(odeum_remote_play PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)
target_compile_features(odeum_remote_play PRIVATE cxx_std_20 INTERFACE cxx_std_17)
target_link_libraries(odeum_remote_play PRIVATE nlohmann_json::nlohmann_json PUBLIC Threads::Threads)
if(WIN32)
  target_sources(odeum_remote_play PRIVATE src/input_windows.cpp src/capture_process_windows.cpp
    src/window_feed_windows.cpp src/window_bitmap_windows.cpp
    ../presenter/platform/windows/graphics_capture_source.cpp ../presenter/platform/windows/windows_text.cpp)
  target_link_libraries(odeum_remote_play PRIVATE ws2_32 user32 d3d11 dwmapi runtimeobject ole32)
else()
  target_sources(odeum_remote_play PRIVATE src/unsupported.cpp)
endif()
if(ODEUM_REMOTE_PLAY_WEBRTC)
  target_sources(odeum_remote_play PRIVATE src/stream_hub_rtc.cpp)
  target_link_libraries(odeum_remote_play PRIVATE datachannel)
  # libdatachannel's headers are third-party code: no warnings from them in our builds.
  target_include_directories(odeum_remote_play SYSTEM PRIVATE $<TARGET_PROPERTY:datachannel,INTERFACE_INCLUDE_DIRECTORIES>)
  target_compile_definitions(odeum_remote_play PUBLIC ODEUM_REMOTE_PLAY_HAS_WEBRTC)
else()
  target_sources(odeum_remote_play PRIVATE src/stream_hub_unavailable.cpp)
endif()
odeum_harden(odeum_remote_play EXPORTED)
add_library(Odeum::remote_play ALIAS odeum_remote_play)
