# D3D12 shaders (Windows, option PT_D3D12_SHADERS, docs/d3d12-shaders.md): every shaders/*.vert|frag|comp goes
#   glslc -DPT_D3D12 -> SPIR-V -> SPIRV-Cross (tools/dx12/spirv_to_hlsl.cpp) -> HLSL SM 6.6 -> DXC -> DXIL -> dxv
# into build/<dir>/shaders/<name>.dxil, with the resources the shader uses (class, set, binding, register space, register, count) in
# <name>.dxil.json next to it, which the D3D12 backend checks its root signature against (docs/rhi.md). The Vulkan SPIR-V rules (CMakeLists.txt)
# are untouched: tools/spv_hash.py compares them with a manifest. Intermediates are in build/<dir>/d3d12_work.
#
# Tools, hash-pinned and fetched like the other dependencies (FETCHCONTENT_SOURCE_DIR_DXC and _SPIRV_CROSS point at a local copy):
#   SPIRV-Cross  KhronosGroup commit 6c09849f (tag vulkan-sdk-1.4.357.0, the one shipped with the Vulkan SDK that builds the game's
#                SPIR-V), compiled into pt_spirv_to_hlsl here
#   DXC          microsoft/DirectXShaderCompiler v1.9.2609, dxc_2026_09_29.zip: dxc.exe, dxcompiler.dll, dxil.dll, dxv.exe
# tools/dx12/fetch_tools.py holds the same pins for a build outside CMake. To update a pin, change URL and SHA-256 here and there.
include(FetchContent)

if(PT_XBOX_UWP)
  set(_pt_default_sm "64")
else()
  set(_pt_default_sm "66")
endif()
set(PT_D3D12_SHADER_MODEL "${_pt_default_sm}" CACHE STRING "HLSL shader model of the DXIL, 66 = 6.6, 64 = 6.4 (Xbox UWP raster)")
string(SUBSTRING "${PT_D3D12_SHADER_MODEL}" 1 1 PT_D3D12_SM_MINOR)
set(PT_SPIRV_CROSS_COMMIT 6c09849fe88c48eaed08413aa022aaa136a3a057)
FetchContent_Declare(spirv_cross URL https://github.com/KhronosGroup/SPIRV-Cross/archive/${PT_SPIRV_CROSS_COMMIT}.zip
  URL_HASH SHA256=6114250b398aa30d3f77840e868b1dcdf2537ecc3f70ed0a754f0907e8889d49)
FetchContent_Declare(dxc URL https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.9.2609/dxc_2026_09_29.zip
  URL_HASH SHA256=ad31b1fc8443175d204f77a611fdb3ef2ec42759bdc2f1167368de24a4a7e7f1)
FetchContent_Populate(spirv_cross)
FetchContent_Populate(dxc)

if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "ARM64|arm64|aarch64")
  set(PT_DXC_BIN_DIR "${dxc_SOURCE_DIR}/bin/arm64")
else()
  set(PT_DXC_BIN_DIR "${dxc_SOURCE_DIR}/bin/x64")
endif()
foreach(tool dxc.exe dxv.exe dxcompiler.dll dxil.dll)
  if(NOT EXISTS "${PT_DXC_BIN_DIR}/${tool}")
    message(FATAL_ERROR "D3D12 shaders: ${PT_DXC_BIN_DIR}/${tool} is missing from the DXC package (configure with -DPT_D3D12_SHADERS=OFF to skip)")
  endif()
endforeach()

set(PT_SPIRV_TO_HLSL_EXECUTABLE "" CACHE FILEPATH "Prebuilt host pt_spirv_to_hlsl executable for cross/WindowsStore builds")
if(WINDOWS_STORE AND NOT PT_SPIRV_TO_HLSL_EXECUTABLE)
  # An /APPCONTAINER binary cannot run on the build host (0xc0000279): build a native Win32 host tool automatically.
  set(_pt_host_tool_dir "${CMAKE_BINARY_DIR}/host_spirv_to_hlsl")
  message(STATUS "Building host Win32 pt_spirv_to_hlsl in ${_pt_host_tool_dir}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${CMAKE_SOURCE_DIR}/tools/dx12" -B "${_pt_host_tool_dir}"
            "-DSPIRV_CROSS_SOURCE_DIR=${spirv_cross_SOURCE_DIR}"
    RESULT_VARIABLE _pt_host_cfg_rc)
  if(NOT _pt_host_cfg_rc EQUAL 0)
    message(FATAL_ERROR "Failed to configure host pt_spirv_to_hlsl (rc=${_pt_host_cfg_rc})")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${_pt_host_tool_dir}" --config Release
    RESULT_VARIABLE _pt_host_bld_rc)
  if(NOT _pt_host_bld_rc EQUAL 0)
    message(FATAL_ERROR "Failed to build host pt_spirv_to_hlsl (rc=${_pt_host_bld_rc})")
  endif()
  find_program(_pt_auto_spirv_to_hlsl NAMES pt_spirv_to_hlsl pt_spirv_to_hlsl.exe
    PATHS "${_pt_host_tool_dir}/Release" "${_pt_host_tool_dir}" NO_DEFAULT_PATH REQUIRED)
  set(PT_SPIRV_TO_HLSL_EXECUTABLE "${_pt_auto_spirv_to_hlsl}" CACHE FILEPATH "Prebuilt host pt_spirv_to_hlsl executable for cross/WindowsStore builds" FORCE)
endif()

if(PT_SPIRV_TO_HLSL_EXECUTABLE)
  set(PT_SPIRV_TO_HLSL_CMD "${PT_SPIRV_TO_HLSL_EXECUTABLE}")
  set(PT_SPIRV_TO_HLSL_DEP "${PT_SPIRV_TO_HLSL_EXECUTABLE}")
else()
  # the SPIR-V -> HLSL translator: the SPIRV-Cross sources it needs, compiled without their warnings
  set(PT_SPIRV_CROSS_SOURCES
    ${spirv_cross_SOURCE_DIR}/spirv_cfg.cpp
    ${spirv_cross_SOURCE_DIR}/spirv_cross.cpp
    ${spirv_cross_SOURCE_DIR}/spirv_cross_parsed_ir.cpp
    ${spirv_cross_SOURCE_DIR}/spirv_glsl.cpp
    ${spirv_cross_SOURCE_DIR}/spirv_hlsl.cpp
    ${spirv_cross_SOURCE_DIR}/spirv_parser.cpp)
  add_executable(pt_spirv_to_hlsl tools/dx12/spirv_to_hlsl.cpp ${PT_SPIRV_CROSS_SOURCES})
  target_include_directories(pt_spirv_to_hlsl PRIVATE ${spirv_cross_SOURCE_DIR})
  target_compile_options(pt_spirv_to_hlsl PRIVATE /w /EHsc)
  set_target_properties(pt_spirv_to_hlsl PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/d3d12_tools")
  set(PT_SPIRV_TO_HLSL_CMD pt_spirv_to_hlsl)
  set(PT_SPIRV_TO_HLSL_DEP pt_spirv_to_hlsl)
endif()

set(PT_D3D12_WORK_DIR ${CMAKE_BINARY_DIR}/d3d12_work)
# spirv-opt -O --preserve-interface in place of glslc -O: a fragment shader keeps the inputs it declares but does not read, so its
# DXIL input signature has the vertex shader's registers (D3D12 matches every semantic's register between the stages; without the
# unused TEXCOORD0, subsurface.frag's SV_Position moved to register 0 and its pipeline with fullscreen.vert failed)
get_filename_component(PT_GLSLC_DIR ${Vulkan_GLSLC_EXECUTABLE} DIRECTORY)
find_program(PT_SPIRV_OPT NAMES spirv-opt spirv-opt.exe HINTS ${PT_GLSLC_DIR} ENV VULKAN_SDK PATH_SUFFIXES Bin bin REQUIRED)
set(PT_DXIL_OUTPUTS)
set(PT_DXC_EXTRA_FLAGS)
if(PT_XBOX_UWP)
  list(APPEND PT_DXC_EXTRA_FLAGS -WX)
endif()
foreach(shader ${PT_SHADERS})
  get_filename_component(name ${shader} NAME)
  if(PT_D3D12_SHADER_MODEL LESS 65 AND name MATCHES "^(rt_|pt_|xr_|reflect_.*_rt\\.frag$|gbuffer_pt\\.frag$|light_(rt|full|contact)\\.frag$)")
    continue()
  endif()
  get_filename_component(ext ${shader} LAST_EXT)
  if(ext STREQUAL ".vert")
    set(stage vs)
    set(flip --flip-y)  # Vulkan clip space has Y down, D3D up
  elseif(ext STREQUAL ".frag")
    set(stage ps)
    set(flip)
  else()
    set(stage cs)
    set(flip)
  endif()
  set(spv ${PT_D3D12_WORK_DIR}/${name}.spv)
  set(hlsl ${PT_D3D12_WORK_DIR}/${name}.hlsl)
  set(dxil ${PT_SPIRV_DIR}/${name}.dxil)
  set(json ${PT_SPIRV_DIR}/${name}.dxil.json)
  add_custom_command(OUTPUT ${dxil} BYPRODUCTS ${json}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${PT_D3D12_WORK_DIR}
    COMMAND ${Vulkan_GLSLC_EXECUTABLE} --target-env=vulkan1.3 -DPT_D3D12 -MD -MF ${spv}.d -MT ${dxil} ${shader} -o ${spv}.raw
    COMMAND ${PT_SPIRV_OPT} --target-env=vulkan1.3 -O --preserve-interface ${spv}.raw -o ${spv}
    COMMAND ${PT_SPIRV_TO_HLSL_CMD} ${spv} ${hlsl} --sm ${PT_D3D12_SHADER_MODEL} ${flip} --json ${json}
    COMMAND ${PT_DXC_BIN_DIR}/dxc.exe -nologo ${PT_DXC_EXTRA_FLAGS} -T ${stage}_6_${PT_D3D12_SM_MINOR} -E main -Fo ${dxil} ${hlsl}
    COMMAND ${PT_DXC_BIN_DIR}/dxv.exe ${dxil}
    DEPENDS ${shader} ${PT_SPIRV_TO_HLSL_DEP} DEPFILE ${spv}.d VERBATIM)
  list(APPEND PT_DXIL_OUTPUTS ${dxil})
endforeach()
add_custom_target(pt_shaders_d3d12 ALL DEPENDS ${PT_DXIL_OUTPUTS})
