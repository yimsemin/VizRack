set(_vizrack_vst3_tag v3.8.1_build_84)
set(_vizrack_vst3_commit 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96)

# Older build directories can have an empty cache entry for the default path.
if(NOT VIZRACK_VST3_SDK_PATH)
    set(VIZRACK_VST3_SDK_PATH "${CMAKE_CURRENT_SOURCE_DIR}/external/vst3sdk")
endif()
get_filename_component(VIZRACK_VST3_SDK_ROOT "${VIZRACK_VST3_SDK_PATH}" ABSOLUTE)
if(NOT EXISTS "${VIZRACK_VST3_SDK_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "Restore the local VST3 SDK (${_vizrack_vst3_tag}) using the README build instructions.")
endif()

find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${VIZRACK_VST3_SDK_ROOT}" rev-parse HEAD
    RESULT_VARIABLE _vizrack_vst3_result OUTPUT_VARIABLE _vizrack_vst3_head
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _vizrack_vst3_result STREQUAL "0" OR NOT _vizrack_vst3_head STREQUAL _vizrack_vst3_commit)
    message(FATAL_ERROR "VIZRACK_VST3_SDK_PATH must point to the SDK at ${_vizrack_vst3_tag} (${_vizrack_vst3_commit}).")
endif()

execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${VIZRACK_VST3_SDK_ROOT}" submodule status --recursive
    RESULT_VARIABLE _vizrack_vst3_result OUTPUT_VARIABLE _vizrack_vst3_submodules)
if(NOT _vizrack_vst3_result STREQUAL "0" OR _vizrack_vst3_submodules MATCHES "(^|\n)[-+U]")
    message(FATAL_ERROR "Restore the pinned SDK submodules with git submodule update --init --recursive in the SDK checkout.")
endif()

set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)

add_subdirectory("${VIZRACK_VST3_SDK_ROOT}" "${CMAKE_BINARY_DIR}/vst3sdk" EXCLUDE_FROM_ALL)
