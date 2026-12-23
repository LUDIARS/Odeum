# Prepares the browser's on-device gaze assets (optional). Run from the repository root:
#   cmake -P native/runner/setup_gaze.cmake
# It downloads MediaPipe Tasks Vision 1.0.1 (Apache-2.0, the npm registry's archive) and the Face
# Landmarker float16 v1 model, checks both against the pinned hashes, and writes the nine files that
# app/gaze_assets.cpp serves. Nothing from the archive is executed here; no Node or npm is needed.
# Offline copies: ODEUM_GAZE_PACKAGE_PATH (tasks-vision-1.0.1.tgz) and ODEUM_GAZE_MODEL_PATH
# (face_landmarker.task); the same hashes apply. ODEUM_RUNNER_GAZE_ASSETS_DIR changes the output
# directory, as it does for odeum-runner (default: native/runner/web/gaze-assets).
cmake_minimum_required(VERSION 3.24)
set(package_url "https://registry.npmjs.org/@mediapipe/tasks-vision/-/tasks-vision-1.0.1.tgz")
# The integrity value of the package-lock.json that pinned this package before (sha512, as hex).
set(package_hash "aef444d8598067a671292c3bc2af9efa3403a4ddedd41fed0f6989cfd4a60336f59aca0391de1d328138c0087c677d149b43d0c0b887afd42da268665e4dda51")
set(model_url "https://storage.googleapis.com/mediapipe-models/face_landmarker/face_landmarker/float16/1/face_landmarker.task")
set(model_hash "64184e229b263107bc2b804c6625db1341ff2bb731874b0bcc2fe6544e0bc9ff")

if(NOT "$ENV{ODEUM_RUNNER_GAZE_ASSETS_DIR}" STREQUAL "")
  file(TO_CMAKE_PATH "$ENV{ODEUM_RUNNER_GAZE_ASSETS_DIR}" output)
  get_filename_component(output "${output}" ABSOLUTE)
else()
  set(output "${CMAKE_CURRENT_LIST_DIR}/web/gaze-assets")
endif()
# A temporary directory next to the output; removed at every end.
set(work "${output}.partial")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

function(fail message)
  file(REMOVE_RECURSE "${work}")
  message(FATAL_ERROR "Gaze preparation failed: ${message}")
endfunction()

# fetch(<name> <environment variable with a local copy> <url> <SHA256|SHA512> <hash> <file in work>)
function(fetch name local url algorithm expected file)
  if(NOT "$ENV{${local}}" STREQUAL "")
    file(TO_CMAKE_PATH "$ENV{${local}}" copy)
    if(NOT EXISTS "${copy}")
      fail("${local} does not exist: ${copy}")
    endif()
    file(COPY_FILE "${copy}" "${work}/${file}")
  else()
    file(DOWNLOAD "${url}" "${work}/${file}" STATUS status TIMEOUT 300 INACTIVITY_TIMEOUT 60 TLS_VERIFY ON)
    list(GET status 0 code)
    if(NOT code EQUAL 0)
      list(GET status 1 reason)
      fail("${name} download failed: ${reason}")
    endif()
  endif()
  file(${algorithm} "${work}/${file}" actual)
  if(NOT actual STREQUAL expected)
    fail("${name} checksum mismatch.")
  endif()
endfunction()

fetch("MediaPipe" ODEUM_GAZE_PACKAGE_PATH "${package_url}" SHA512 "${package_hash}" package.tgz)
fetch("Face model" ODEUM_GAZE_MODEL_PATH "${model_url}" SHA256 "${model_hash}" face_landmarker.task)

set(wasm_files
  vision_wasm_internal.js vision_wasm_internal.wasm
  vision_wasm_module_internal.js vision_wasm_module_internal.wasm
  vision_wasm_nosimd_internal.js vision_wasm_nosimd_internal.wasm)
set(members package/vision_bundle.mjs)
foreach(file IN LISTS wasm_files)
  list(APPEND members "package/wasm/${file}")
endforeach()
file(ARCHIVE_EXTRACT INPUT "${work}/package.tgz" DESTINATION "${work}" PATTERNS ${members})
foreach(member IN LISTS members)
  if(NOT EXISTS "${work}/${member}")
    fail("${member} is missing in the archive.")
  endif()
endforeach()

file(MAKE_DIRECTORY "${output}/wasm")
file(COPY_FILE "${work}/package/vision_bundle.mjs" "${output}/vision_bundle.mjs" ONLY_IF_DIFFERENT)
foreach(file IN LISTS wasm_files)
  file(COPY_FILE "${work}/package/wasm/${file}" "${output}/wasm/${file}" ONLY_IF_DIFFERENT)
endforeach()
file(WRITE "${output}/NOTICE.txt" "MediaPipe Tasks Vision 1.0.1, Google, Apache-2.0. https://github.com/google-ai-edge/mediapipe
Face Landmarker float16 v1. Camera inference runs on the device.
")
# The model last: the UI checks for it before it starts tracking.
file(RENAME "${work}/face_landmarker.task" "${output}/face_landmarker.task")
file(REMOVE_RECURSE "${work}")
message(STATUS "Odeum local gaze assets prepared: ${output}")
