cmake_minimum_required(VERSION 3.24)
project(pt_uwp_host_tests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
if(NOT DEFINED ZLIB_SOURCE_DIR)
  set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
  set(ZLIB_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(zlib
    GIT_REPOSITORY https://github.com/madler/zlib.git
    GIT_TAG v1.3.2
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(zlib)
else()
  set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
  set(ZLIB_INSTALL OFF CACHE BOOL "" FORCE)
  add_subdirectory("${ZLIB_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/zlib" EXCLUDE_FROM_ALL)
endif()

set(PT_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

add_executable(uwp_pkg_extract_test
  "${PT_REPO_ROOT}/uwp/uwp_pkg_extract.cpp"
  "${PT_REPO_ROOT}/tests/uwp_pkg_extract_test.cpp")

target_include_directories(uwp_pkg_extract_test PRIVATE
  "${PT_REPO_ROOT}/uwp")

target_link_libraries(uwp_pkg_extract_test PRIVATE zlibstatic)

if(MSVC)
  target_compile_definitions(uwp_pkg_extract_test PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(uwp_pkg_extract_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(uwp_pkg_extract_test PRIVATE -Wall -Wextra -Werror)
endif()

# The DXGI adapter accept/skip rule that decided the Xbox Series S startup failure (build 2bcd9bc):
# pure data on DXGI_ADAPTER_DESC1, so it is proven on the CI host without a GPU or a D3D12 device.
add_executable(d3d12_adapter_select_test
  "${PT_REPO_ROOT}/tests/uwp_host/d3d12_adapter_select_test.cpp")

target_include_directories(d3d12_adapter_select_test PRIVATE
  "${PT_REPO_ROOT}/src")

if(MSVC)
  target_compile_definitions(d3d12_adapter_select_test PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_compile_options(d3d12_adapter_select_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(d3d12_adapter_select_test PRIVATE -Wall -Wextra -Werror)
endif()

# D3D12 fence status is platform-independent. Keep the device-removed UINT64_MAX sentinel
# from accidentally being treated as a completed retirement value.
add_executable(d3d12_fence_status_test
  "${PT_REPO_ROOT}/tests/uwp_host/d3d12_fence_status_test.cpp")

target_include_directories(d3d12_fence_status_test PRIVATE
  "${PT_REPO_ROOT}/src")

if(MSVC)
  target_compile_options(d3d12_fence_status_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(d3d12_fence_status_test PRIVATE -Wall -Wextra -Werror)
endif()

# Aspect-preserving Xbox launcher background at 720p/1080p/4K and non-16:9.
add_executable(xbox_ui_layout_test "${PT_REPO_ROOT}/tests/uwp_host/xbox_ui_layout_test.cpp")
target_include_directories(xbox_ui_layout_test PRIVATE "${PT_REPO_ROOT}/src")
if(MSVC)
  target_compile_options(xbox_ui_layout_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(xbox_ui_layout_test PRIVATE -Wall -Wextra -Werror)
endif()

add_executable(dsu_protocol_test "${PT_REPO_ROOT}/tests/uwp_host/dsu_protocol_test.cpp")
target_include_directories(dsu_protocol_test PRIVATE "${PT_REPO_ROOT}/src")
if(MSVC)
  target_compile_options(dsu_protocol_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(dsu_protocol_test PRIVATE -Wall -Wextra -Werror)
endif()

# Exercise the real pinned Dear ImGui Selectable clipping behavior without a GPU.
if(NOT DEFINED IMGUI_SOURCE_DIR)
  FetchContent_Declare(imgui_host
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.92.9b-docking
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(imgui_host)
  set(IMGUI_SOURCE_DIR "${imgui_host_SOURCE_DIR}")
endif()
add_library(imgui_host_test_lib STATIC
  "${IMGUI_SOURCE_DIR}/imgui.cpp" "${IMGUI_SOURCE_DIR}/imgui_draw.cpp"
  "${IMGUI_SOURCE_DIR}/imgui_widgets.cpp" "${IMGUI_SOURCE_DIR}/imgui_tables.cpp")
target_include_directories(imgui_host_test_lib PUBLIC "${IMGUI_SOURCE_DIR}")
add_executable(xbox_imgui_layout_test "${PT_REPO_ROOT}/tests/uwp_host/xbox_imgui_layout_test.cpp")
target_include_directories(xbox_imgui_layout_test PRIVATE "${PT_REPO_ROOT}/src")
target_link_libraries(xbox_imgui_layout_test PRIVATE imgui_host_test_lib)
if(MSVC)
  target_compile_options(xbox_imgui_layout_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(xbox_imgui_layout_test PRIVATE -Wall -Wextra -Werror)
endif()

add_executable(xbox_launch_policy_test "${PT_REPO_ROOT}/tests/uwp_host/xbox_launch_policy_test.cpp")
target_include_directories(xbox_launch_policy_test PRIVATE "${PT_REPO_ROOT}/src")
if(MSVC)
  target_compile_options(xbox_launch_policy_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(xbox_launch_policy_test PRIVATE -Wall -Wextra -Werror)
endif()

# MSVC's C++20 std::format lets the host test compile the actual settings I/O
# without pulling in the renderer, SDL or the Xbox platform libraries.
if(MSVC)
  add_executable(xbox_settings_roundtrip_test
    "${PT_REPO_ROOT}/tests/settings_roundtrip_test.cpp"
    "${PT_REPO_ROOT}/tests/uwp_host/settings_host_stubs.cpp"
    "${PT_REPO_ROOT}/src/engine/platform/settings.cpp"
    "${PT_REPO_ROOT}/src/engine/platform/graphics_presets.cpp")
  target_include_directories(xbox_settings_roundtrip_test PRIVATE "${PT_REPO_ROOT}/src")
  target_compile_options(xbox_settings_roundtrip_test PRIVATE /utf-8 /EHsc)
endif()

add_executable(xbox_concept_test "${PT_REPO_ROOT}/tests/uwp_host/xbox_concept_test.cpp")
target_include_directories(xbox_concept_test PRIVATE "${PT_REPO_ROOT}/src")
target_link_libraries(xbox_concept_test PRIVATE imgui_host_test_lib)
if(MSVC)
  target_compile_options(xbox_concept_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(xbox_concept_test PRIVATE -Wall -Wextra -Werror)
endif()

add_executable(xbox_performance_test "${PT_REPO_ROOT}/tests/uwp_host/xbox_performance_test.cpp")
target_include_directories(xbox_performance_test PRIVATE "${PT_REPO_ROOT}/src")
if(MSVC)
  target_compile_options(xbox_performance_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(xbox_performance_test PRIVATE -Wall -Wextra -Werror)
endif()

add_executable(xbox_async_log_queue_test "${PT_REPO_ROOT}/tests/uwp_host/xbox_async_log_queue_test.cpp")
target_include_directories(xbox_async_log_queue_test PRIVATE "${PT_REPO_ROOT}/src")
if(MSVC)
  target_compile_options(xbox_async_log_queue_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(xbox_async_log_queue_test PRIVATE -Wall -Wextra -Werror)
endif()

add_executable(xbox_log_policy_test "${PT_REPO_ROOT}/tests/uwp_host/xbox_log_policy_test.cpp")
target_include_directories(xbox_log_policy_test PRIVATE "${PT_REPO_ROOT}/src")
if(MSVC)
  target_compile_options(xbox_log_policy_test PRIVATE /W4 /WX /utf-8 /EHsc)
else()
  target_compile_options(xbox_log_policy_test PRIVATE -Wall -Wextra -Werror)
endif()
