# Xbox Series X|S Dev Mode UWP executable and MSIX layout staging (PT_XBOX_UWP=ON).
# Only uwp_main.cpp compiles with /ZW (C++/CX WinRT CoreWindow / HdmiDisplayInformation bridge);
# src/main.cpp, uwp_fs.cpp, uwp_net_log.cpp, and uwp_pkg_extract.cpp compile as pure ISO C++20.

add_executable(pt WIN32
  "${CMAKE_SOURCE_DIR}/src/main.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_main.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_fs.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_net_log.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/uwp_pkg_extract.cpp")

target_include_directories(pt PRIVATE
  "${CMAKE_SOURCE_DIR}/src"
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_BINARY_DIR}/generated")

target_compile_definitions(pt PRIVATE SDL_MAIN_HANDLED)

if(MSVC)
  target_compile_options(pt PRIVATE /W3 /utf-8 /EHsc)
  set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/uwp_main.cpp" PROPERTIES
    COMPILE_OPTIONS "/ZW;/EHsc")
  if(CMAKE_GENERATOR MATCHES "Visual Studio")
    # Prevent MSBuild WindowsStore defaults from enabling /ZW on pure ISO C++20 translation units.
    set_source_files_properties(
      "${CMAKE_SOURCE_DIR}/src/main.cpp"
      "${CMAKE_CURRENT_SOURCE_DIR}/uwp_fs.cpp"
      "${CMAKE_CURRENT_SOURCE_DIR}/uwp_net_log.cpp"
      "${CMAKE_CURRENT_SOURCE_DIR}/uwp_pkg_extract.cpp"
      PROPERTIES COMPILE_OPTIONS "/ZW-")
    file(GLOB _pt_vs_assets "${CMAKE_CURRENT_SOURCE_DIR}/Assets/*.png")
    target_sources(pt PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Package.appxmanifest" ${_pt_vs_assets})
    set_source_files_properties(${_pt_vs_assets} PROPERTIES
      VS_DEPLOYMENT_CONTENT 1
      VS_DEPLOYMENT_LOCATION "Assets")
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
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/Package.appxmanifest" "${PT_APPX_STAGE_DIR}/Package.appxmanifest"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Assets" "${PT_APPX_STAGE_DIR}/Assets"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets/fonts" "${PT_APPX_STAGE_DIR}/fonts"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${google_sbc_SOURCE_DIR}/LICENSE" "${PT_APPX_STAGE_DIR}/licenses/google-libsbc-Apache-2.0.txt"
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

file(GLOB _pt_uwp_font_licenses CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/assets/fonts/OFL-*.txt")
foreach(_lic ${_pt_uwp_font_licenses})
  get_filename_component(_lic_name "${_lic}" NAME)
  add_custom_command(TARGET pt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_lic}" "${PT_APPX_STAGE_DIR}/licenses/${_lic_name}"
    VERBATIM)
endforeach()
