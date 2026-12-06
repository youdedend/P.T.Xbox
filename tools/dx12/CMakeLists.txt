cmake_minimum_required(VERSION 3.24)
project(pt_host_spirv_to_hlsl LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(PT_SPIRV_CROSS_COMMIT 6c09849fe88c48eaed08413aa022aaa136a3a057)
if(NOT DEFINED SPIRV_CROSS_SOURCE_DIR)
  cmake_policy(SET CMP0169 OLD)
  FetchContent_Declare(spirv_cross
    URL https://github.com/KhronosGroup/SPIRV-Cross/archive/${PT_SPIRV_CROSS_COMMIT}.zip
    URL_HASH SHA256=6114250b398aa30d3f77840e868b1dcdf2537ecc3f70ed0a754f0907e8889d49)
  FetchContent_Populate(spirv_cross)
  set(SPIRV_CROSS_SOURCE_DIR "${spirv_cross_SOURCE_DIR}")
endif()

add_executable(pt_spirv_to_hlsl
  "${CMAKE_CURRENT_SOURCE_DIR}/spirv_to_hlsl.cpp"
  "${SPIRV_CROSS_SOURCE_DIR}/spirv_cfg.cpp"
  "${SPIRV_CROSS_SOURCE_DIR}/spirv_cross.cpp"
  "${SPIRV_CROSS_SOURCE_DIR}/spirv_cross_parsed_ir.cpp"
  "${SPIRV_CROSS_SOURCE_DIR}/spirv_glsl.cpp"
  "${SPIRV_CROSS_SOURCE_DIR}/spirv_hlsl.cpp"
  "${SPIRV_CROSS_SOURCE_DIR}/spirv_parser.cpp")
target_include_directories(pt_spirv_to_hlsl PRIVATE "${SPIRV_CROSS_SOURCE_DIR}")
if(MSVC)
  target_compile_options(pt_spirv_to_hlsl PRIVATE /w /EHsc)
else()
  target_compile_options(pt_spirv_to_hlsl PRIVATE -w)
endif()
