# Xbox Series X|S Dev Mode UWP executable and MSIX layout staging (PT_XBOX_UWP=ON).
# Only uwp_main.cpp compiles with /ZW (C++/CX WinRT CoreWindow / HdmiDisplayInformation bridge),
# isolated in an OBJECT library at C++17 because MSVC forbids /ZW with /std:c++20 (error D8016).
# src/main.cpp, uwp_fs.cpp, uwp_net_log.cpp, and uwp_pkg_extract.cpp compile as pure ISO C++20.

add_library(pt_uwp_winrt OBJECT "${CMAKE_CURRENT_SOURCE_DIR}/uwp_main.cpp")
set_target_properties(pt_uwp_winrt PROPERTIES
  CXX_STANDARD 17
  CXX_STANDARD_REQUIRED ON)
target_include_directories(pt_uwp_winrt PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/generated")
add_dependencies(pt_uwp_winrt pt_build_id)
target_link_libraries(pt_uwp_winrt PRIVATE SDL3::SDL3-static)
if(MSVC)
  target_compile_options(pt_uwp_winrt PRIVATE /W3 /utf-8 /ZW /EHsc)
endif()

add_executable(pt WIN32
  "${CMAKE_SOURCE_DIR}/src/main.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_fs.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_net_log.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_dsu.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_pkg_extract.cpp"
  $<TARGET_OBJECTS:pt_uwp_winrt>)

target_include_directories(pt PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_BINARY_DIR}/generated")

# The Xbox entry point always starts the inbox D3D12 backend (Feature Level 11_0 / SM 6.4).
# This macro also wires rsettings.create_d3d12 and the D3D12 game hooks in src/main.cpp.
target_compile_definitions(pt PRIVATE SDL_MAIN_HANDLED PT_D3D12_GAME=1)

if(MSVC)
  target_compile_options(pt PRIVATE /W3 /utf-8 /EHsc)
  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    # Prevent MSBuild WindowsStore defaults from enabling /ZW on pure ISO C++20 translation units.
    set_source_files_properties(
      "${CMAKE_SOURCE_DIR}/src/main.cpp"
      "${CMAKE_CURRENT_SOURCE_DIR}/uwp_fs.cpp"
      "${CMAKE_CURRENT_SOURCE_DIR}/uwp_net_log.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_dsu.cpp"
      "${CMAKE_CURRENT_SOURCE_DIR}/uwp_pkg_extract.cpp"
      PROPERTIES COMPILE_OPTIONS "/ZW-")
    file(GLOB _pt_vs_assets "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.png")
    file(GLOB _pt_vs_icon_assets "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icons/*.png")
    set(_pt_vs_fonts
      "${CMAKE_SOURCE_DIR}/assets/fonts/Cinzel-SemiBold.ttf"
      "${CMAKE_SOURCE_DIR}/assets/fonts/NotoSans.ttf"
      "${CMAKE_SOURCE_DIR}/assets/fonts/PT-Body-Sans.ttf"
      "${CMAKE_SOURCE_DIR}/assets/fonts/PT-Code-Mono.ttf")
    target_sources(pt PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Package.appxmanifest"
      ${_pt_vs_assets} ${_pt_vs_icon_assets} ${_pt_vs_fonts})
    set_source_files_properties(${_pt_vs_assets} PROPERTIES
      VS_DEPLOYMENT_CONTENT 1
      VS_DEPLOYMENT_LOCATION "Assets")
    set_source_files_properties(${_pt_vs_icon_assets} PROPERTIES
      VS_DEPLOYMENT_CONTENT 1
      VS_DEPLOYMENT_LOCATION "Assets/icons")
    set_source_files_properties(${_pt_vs_fonts} PROPERTIES
      VS_DEPLOYMENT_CONTENT 1
      VS_DEPLOYMENT_LOCATION "fonts")
    set_target_properties(pt PROPERTIES
      VS_GLOBAL_GenerateAppxPackageOnBuild "false"
      VS_GLOBAL_AppxPackageSigningEnabled "false")
  endif()
endif()

# Enforce vccorlib(d).lib BEFORE msvcrt(d).lib so the C++/CX WinRT module initializer binds ahead of the CRT
# even when linking pure-C++20 static libraries (pt_engine, pt_gpu_d3d12, whisper, zlibstatic, pt_harfbuzz).
target_link_libraries(pt PRIVATE
  pt_gpu_d3d12
  pt_engine
  zlibstatic
  WindowsApp.lib
  # XAudio2 2.9 is the console's native mixer and the only audio path used on Xbox UWP; SDL's
  # WinRT WASAPI backend deadlocks the calling thread before it can return.
  xaudio2.lib
  vccorlib$<$<CONFIG:Debug>:d>.lib
  msvcrt$<$<CONFIG:Debug>:d>.lib)

if(MSVC)
  target_link_options(pt PRIVATE
    /APPCONTAINER
    /MANIFEST:NO
    /NODEFAULTLIB:vccorlib$<$<CONFIG:Debug>:d>.lib
    /NODEFAULTLIB:msvcrt$<$<CONFIG:Debug>:d>.lib
    /NODEFAULTLIB:libcmt$<$<CONFIG:Debug>:d>.lib)
endif()

add_dependencies(pt pt_build_id pt_version)
if(TARGET pt_shaders_d3d12)
  add_dependencies(pt pt_shaders_d3d12)
endif()
if(TARGET pt_data_pack)
  add_dependencies(pt pt_data_pack)
endif()
if(TARGET pt_voice_runtime)
  add_dependencies(pt pt_voice_runtime)
endif()

# Stage complete MSIX layout in ${CMAKE_BINARY_DIR}/AppxStage on every build of pt.
set(PT_APPX_STAGE_DIR "${CMAKE_BINARY_DIR}/AppxStage" CACHE PATH "Staged MSIX package layout directory")

add_custom_command(TARGET pt POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "${PT_APPX_STAGE_DIR}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${PT_APPX_STAGE_DIR}/Assets"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${PT_APPX_STAGE_DIR}/fonts"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${PT_APPX_STAGE_DIR}/licenses"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:pt>" "${PT_APPX_STAGE_DIR}/pt.exe"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/Package.appxmanifest" "${PT_APPX_STAGE_DIR}/AppxManifest.xml"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Assets" "${PT_APPX_STAGE_DIR}/Assets"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/fonts" "${PT_APPX_STAGE_DIR}/fonts"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${google_sbc_SOURCE_DIR}/LICENSE" "${PT_APPX_STAGE_DIR}/licenses/google-libsbc-Apache-2.0.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/ffx_fsr1/LICENSE.txt" "${PT_APPX_STAGE_DIR}/licenses/AMD-FSR1-MIT.txt"
  VERBATIM)

if(EXISTS "${CMAKE_SOURCE_DIR}/assets/survival")
  add_custom_command(TARGET pt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/survival" "${PT_APPX_STAGE_DIR}/survival"
    VERBATIM)
endif()

if(TARGET pt_shaders_d3d12)
  add_custom_command(TARGET pt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PT_SPIRV_DIR}" "${PT_APPX_STAGE_DIR}/shaders"
    VERBATIM)
endif()

if(TARGET pt_data_pack)
  add_custom_command(TARGET pt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${PT_DATA_PACK}" "${PT_APPX_STAGE_DIR}/extras.pak"
    VERBATIM)
endif()

if(EXISTS "${PT_VOICE_DIR}")
  add_custom_command(TARGET pt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${PT_VOICE_DIR}" "${PT_APPX_STAGE_DIR}/voice"
    VERBATIM)
endif()

if(EXISTS "${d3d12ma_SOURCE_DIR}/LICENSE.txt")
  add_custom_command(TARGET pt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${d3d12ma_SOURCE_DIR}/LICENSE.txt" "${PT_APPX_STAGE_DIR}/licenses/D3D12MemoryAllocator-MIT.txt"
    VERBATIM)
endif()

file(GLOB _pt_uwp_font_licenses CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/fonts/OFL-*.txt")
foreach(_lic ${_pt_uwp_font_licenses})
  get_filename_component(_lic_name "${_lic}" NAME)
  add_custom_command(TARGET pt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_lic}" "${PT_APPX_STAGE_DIR}/licenses/${_lic_name}"
    VERBATIM)
endforeach()
