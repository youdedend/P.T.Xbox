include(FetchContent)
cmake_policy(SET CMP0169 OLD)
set(FETCHCONTENT_QUIET ON)

if(PT_XBOX_UWP)
  option(PT_D3D12_SHADERS "Translate the shaders to DXIL (GLSL -> SPIR-V -> SPIRV-Cross -> DXC) for the D3D12 backend" ON)
  if(PT_D3D12_SHADERS)
    # Zero Vulkan SDK requirement: only standalone glslc (shaderc) is needed to compile GLSL -> SPIR-V before SPIRV-Cross -> DXC.
    find_program(Vulkan_GLSLC_EXECUTABLE NAMES glslc glslc.exe HINTS ENV VULKAN_SDK PATH_SUFFIXES Bin bin REQUIRED)
  endif()
else()
  find_package(Vulkan REQUIRED COMPONENTS glslc)
endif()
find_package(Threads REQUIRED)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
if(PT_XBOX_UWP)
  # SternXD/SDL3-uwp (XboxEmulationHub/SDL3-UWP) branch uwp-3.4.16: CoreWindow, Windows.Gaming.Input, WASAPI and Xbox HDMI mode query
  FetchContent_Declare(sdl3 GIT_REPOSITORY https://github.com/SternXD/SDL3-uwp.git GIT_TAG ddd5d4f99a26ac95d4620ccf489c07fcf5f08636)
else()
  FetchContent_Declare(sdl3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git GIT_TAG release-3.4.16 GIT_SHALLOW TRUE)
endif()

set(ZLIB_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZLIB_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(zlib GIT_REPOSITORY https://github.com/madler/zlib.git GIT_TAG v1.3.2 GIT_SHALLOW TRUE)

if(NOT PT_XBOX_UWP)
  FetchContent_Declare(volk GIT_REPOSITORY https://github.com/zeux/volk.git GIT_TAG 1.4.350 GIT_SHALLOW TRUE)
  FetchContent_Declare(vma GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git GIT_TAG v3.4.0 GIT_SHALLOW TRUE)
endif()
FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.3 GIT_SHALLOW TRUE)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.92.9b-docking GIT_SHALLOW TRUE)
FetchContent_Declare(stb GIT_REPOSITORY https://github.com/nothings/stb.git GIT_TAG master GIT_SHALLOW TRUE)
FetchContent_Declare(lua51 URL https://www.lua.org/ftp/lua-5.1.5.tar.gz
  URL_HASH SHA256=2640fc56a795f29d28ef15e13c34a47e223960b0240e8cb0a82d9b0738695333)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
if(PT_XBOX_UWP)
  # The UWP build patches vendored sources at configure time (SDL WASAPI waits, ImGui backends).
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  # SternXD/SDL3-uwp compiles its WinRT backend with /ZW (C++/CX), which requires /std:c++17 (MSVC D8016 forbids /std:c++20 + /ZW).
  # Disable desktop HIDAPI (which probes cfgmgr32.dll via LoadLibraryA); Xbox controllers use Windows.Gaming.Input (WGI).
  set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
  # The joystick/gamepad subsystem is what compiles SDL's WGI driver. Turning it off does not fail
  # the build -- SDL_InitSubSystem(SDL_INIT_GAMEPAD) still "succeeds" and simply enumerates nothing,
  # which is exactly how the console reported "0 gamepads connected" with no error anywhere.
  set(SDL_JOYSTICK ON CACHE BOOL "" FORCE)
  FetchContent_Populate(sdl3)
  file(READ "${sdl3_SOURCE_DIR}/src/timer/windows/SDL_systimer.c" _pt_sdl_timer)
  string(REPLACE "        HMODULE module = GetModuleHandle(TEXT(\"kernel32.dll\"));\n        if (module) {"
    "#ifdef SDL_PLATFORM_WINRT\n        pCreateWaitableTimerExW = &CreateWaitableTimerExW;\n        pSetWaitableTimer = &SetWaitableTimer;\n        initialized = true;\n#else\n        HMODULE module = GetModuleHandle(TEXT(\"kernel32.dll\"));\n        if (module) {"
    _pt_sdl_timer "${_pt_sdl_timer}")
  string(REPLACE "        if (!initialized) {\n            return NULL;\n        }"
    "#endif\n        if (!initialized) {\n            return NULL;\n        }"
    _pt_sdl_timer "${_pt_sdl_timer}")
  file(WRITE "${sdl3_SOURCE_DIR}/src/timer/windows/SDL_systimer.c" "${_pt_sdl_timer}")
  # WASAPI on Xbox UWP: ActivateAudioInterfaceAsync does not always complete for playback
  # endpoints, and SDL waits on it with no timeout -- on the management thread, while the game
  # thread is blocked in SDL_OpenAudioDevice(). That wedges the whole process right after
  # "audio: opening playback". tools/dx12/patch_sdl3_uwp_audio.py bounds those waits so a stuck
  # activation degrades to silent playback instead of a hang.
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/dx12/patch_sdl3_uwp_audio.py"
            --input "${sdl3_SOURCE_DIR}/src/audio/wasapi/SDL_wasapi_winrt.cpp"
            --out "${sdl3_SOURCE_DIR}/src/audio/wasapi/SDL_wasapi_winrt.cpp"
    RESULT_VARIABLE _pt_sdl_audio_patch_rc)
  if(NOT _pt_sdl_audio_patch_rc EQUAL 0)
    message(FATAL_ERROR "Failed to bound the WinRT WASAPI waits in SDL_wasapi_winrt.cpp (rc=${_pt_sdl_audio_patch_rc})")
  endif()
  file(READ "${sdl3_SOURCE_DIR}/src/joystick/SDL_steam_virtual_gamepad.c" _pt_sdl_steam)
  string(REPLACE "#ifdef SDL_PLATFORM_WIN32\n    WCHAR *wFile = WIN_UTF8ToStringW(file);"
    "#if defined(SDL_PLATFORM_WIN32) && !defined(SDL_PLATFORM_WINRT)\n    WCHAR *wFile = WIN_UTF8ToStringW(file);"
    _pt_sdl_steam "${_pt_sdl_steam}")
  file(WRITE "${sdl3_SOURCE_DIR}/src/joystick/SDL_steam_virtual_gamepad.c" "${_pt_sdl_steam}")

  set(_pt_prev_cxx_standard "${CMAKE_CXX_STANDARD}")
  set(CMAKE_CXX_STANDARD 17)
  add_subdirectory(${sdl3_SOURCE_DIR} ${sdl3_BINARY_DIR})
  FetchContent_MakeAvailable(zlib)
  set_target_properties(SDL3-static PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
  set(CMAKE_CXX_STANDARD "${_pt_prev_cxx_standard}")
else()
  FetchContent_MakeAvailable(sdl3 zlib)
endif()

# The DS4's Bluetooth speaker consumes SBC frames, not its USB headset PCM endpoint.
FetchContent_Declare(google_sbc URL https://github.com/google/libsbc/archive/6e505650145c9973d08a0bdd5e5f5e1914305e40.tar.gz
  URL_HASH SHA256=fbb2e0b15d3f6717016bd61db26c134fe9c7231cc748d525714f0a2bca02177d)
FetchContent_Populate(google_sbc)
# Upstream places C11 alignas after int16_t, which is not valid in C++. Keep the same ABI with standard placement.
file(READ ${google_sbc_SOURCE_DIR}/include/sbc.h PT_SBC_HEADER)
string(REPLACE "int16_t alignas(sizeof(int))" "alignas(sizeof(int)) int16_t" PT_SBC_HEADER "${PT_SBC_HEADER}")
file(WRITE ${CMAKE_BINARY_DIR}/generated/pt-sbc/sbc.h "${PT_SBC_HEADER}")
# compute_scale_factors already visits both dual channels. The extra call visits a nonexistent third channel and
# overwrites the stack. Keep the pinned upstream sources intact; compile this narrow correction in a generated copy.
file(READ ${google_sbc_SOURCE_DIR}/src/sbc.c PT_SBC_SOURCE)
string(REPLACE "    if (frame->mode == SBC_MODE_DUAL_CHANNEL)\n        compute_scale_factors(frame, sb_samples + 1, scale_factors + 1);"
  "    /* P.T. fix: compute_scale_factors above already processed both dual channels. */" PT_SBC_SOURCE "${PT_SBC_SOURCE}")
string(REPLACE "#define SBC_CLZ(n) __builtin_clz(n)"
  "#if defined(_MSC_VER) && !defined(__clang__)\n#include <intrin.h>\nstatic __forceinline int pt_sbc_clz_u32(unsigned int x) { unsigned long i = 0; _BitScanReverse(&i, x); return 31 - (int)i; }\n#define SBC_CLZ(n) pt_sbc_clz_u32((unsigned int)(n))\n#else\n#define SBC_CLZ(n) __builtin_clz(n)\n#endif"
  PT_SBC_SOURCE "${PT_SBC_SOURCE}")
file(WRITE ${CMAKE_BINARY_DIR}/generated/pt-sbc/sbc.c "${PT_SBC_SOURCE}")
add_library(pt_sbc STATIC ${CMAKE_BINARY_DIR}/generated/pt-sbc/sbc.c ${google_sbc_SOURCE_DIR}/src/bits.c)
target_include_directories(pt_sbc PUBLIC ${CMAKE_BINARY_DIR}/generated/pt-sbc)
target_include_directories(pt_sbc PRIVATE ${google_sbc_SOURCE_DIR}/src)

# whisper.cpp (MIT) for the true end's word (formats/voice.md), CPU only. pt.exe stays x86-64 SSE2: whisper and ggml
# are DLLs in voice/ that VoiceRecognizer loads at run time, and the CPU code is ggml's per-CPU variants
# (ggml-cpu-x64, -sse42, -sandybridge, -haswell, -skylakex, ... DLLs), of which ggml loads the best the CPU runs.
FetchContent_Declare(whisper URL https://github.com/ggml-org/whisper.cpp/archive/refs/tags/v1.9.4.tar.gz
  URL_HASH SHA256=57e280cee375ab02425b806ad5146b99f6eb9357e3c2b31357c8a6af2e2e44ae)
FetchContent_Populate(whisper)
set(PT_VOICE_DIR ${CMAKE_BINARY_DIR}/voice)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
if(PT_XBOX_UWP)
  # AppContainer forbids LoadLibraryW/LoadLibraryExW of loose DLLs and RegOpenKeyEx/SetThreadAffinityMask:
  # link whisper + ggml + ggml-cpu statically tuned for Xbox Series X|S AMD Zen 2 (AVX2 + FMA + F16C + BMI2).
  file(READ "${whisper_SOURCE_DIR}/ggml/src/ggml-cpu/ggml-cpu.cpp" _pt_ggml_cpu_cpp)
  string(REPLACE "#elif defined(_WIN32)\n        HKEY hKey;" "#elif defined(_WIN32) && !defined(PT_XBOX_UWP)\n        HKEY hKey;" _pt_ggml_cpu_cpp "${_pt_ggml_cpu_cpp}")
  file(WRITE "${whisper_SOURCE_DIR}/ggml/src/ggml-cpu/ggml-cpu.cpp" "${_pt_ggml_cpu_cpp}")
  file(READ "${whisper_SOURCE_DIR}/ggml/src/ggml-cpu/ggml-cpu.c" _pt_ggml_cpu_c)
  string(REPLACE "m = SetThreadAffinityMask(h, m);" "m = 1; (void)h; (void)bitmask;" _pt_ggml_cpu_c "${_pt_ggml_cpu_c}")
  string(REPLACE "#if _WIN32_WINNT >= 0x0602\n        THREAD_POWER_THROTTLING_STATE t;" "#if _WIN32_WINNT >= 0x0602 && !defined(PT_XBOX_UWP)\n        THREAD_POWER_THROTTLING_STATE t;" _pt_ggml_cpu_c "${_pt_ggml_cpu_c}")
  file(WRITE "${whisper_SOURCE_DIR}/ggml/src/ggml-cpu/ggml-cpu.c" "${_pt_ggml_cpu_c}")

  set(GGML_BACKEND_DL OFF CACHE BOOL "" FORCE)
  set(GGML_CPU_ALL_VARIANTS OFF CACHE BOOL "" FORCE)
  set(GGML_AVX ON CACHE BOOL "" FORCE)
  set(GGML_AVX2 ON CACHE BOOL "" FORCE)
  set(GGML_FMA ON CACHE BOOL "" FORCE)
  set(GGML_F16C ON CACHE BOOL "" FORCE)
  set(GGML_BMI2 ON CACHE BOOL "" FORCE)
else()
  set(GGML_BACKEND_DL ON CACHE BOOL "" FORCE)
  set(GGML_CPU_ALL_VARIANTS ON CACHE BOOL "" FORCE)
endif()
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_CCACHE OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(WHISPER_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
if(APPLE)
  # CPU only on macOS too (docs/macos.md): ggml would add its Metal and Accelerate backends by default
  set(GGML_METAL OFF CACHE BOOL "" FORCE)
  set(GGML_BLAS OFF CACHE BOOL "" FORCE)
endif()
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
if(PT_XBOX_UWP)
  set(BUILD_SHARED_LIBS OFF)
  add_subdirectory(${whisper_SOURCE_DIR} ${whisper_BINARY_DIR} EXCLUDE_FROM_ALL)
  foreach(lib whisper ggml ggml-base ggml-cpu)
    if(TARGET ${lib})
      target_compile_definitions(${lib} PRIVATE PT_XBOX_UWP=1)
    endif()
  endforeach()
else()
  set(BUILD_SHARED_LIBS ON)
  add_subdirectory(${whisper_SOURCE_DIR} ${whisper_BINARY_DIR} EXCLUDE_FROM_ALL)
  unset(BUILD_SHARED_LIBS)
endif()
add_custom_target(pt_voice_runtime)
add_dependencies(pt_voice_runtime whisper)
if(NOT PT_XBOX_UWP)
  # whisper.cpp names its own output folder (bin); the DLLs go to voice/ next to the models
  foreach(lib whisper ggml ggml-base)
    set_target_properties(${lib} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PT_VOICE_DIR} LIBRARY_OUTPUT_DIRECTORY ${PT_VOICE_DIR})
    if(NOT WIN32)
      # plain libwhisper.so (macOS: .dylib) files (no version symlinks to package) that find each other in voice/
      set_property(TARGET ${lib} PROPERTY VERSION)
      set_property(TARGET ${lib} PROPERTY SOVERSION)
      if(APPLE)
        set_target_properties(${lib} PROPERTIES BUILD_RPATH "@loader_path")
      else()
        set_target_properties(${lib} PROPERTIES BUILD_RPATH "$ORIGIN")
      endif()
    endif()
  endforeach()
  # ggml gives clang-cl only the MSVC /arch switch of a variant, which leaves out the instruction sets its intrinsics
  # need; each variant DLL is loaded only on a CPU that has them all (its ggml_backend_score)
  set(PT_GGML_VARIANT_FLAGS
    "sse42|-msse4.2"
    "sandybridge|-msse4.2 -mavx"
    "haswell|-msse4.2 -mavx -mavx2 -mfma -mf16c -mbmi2"
    "skylakex|-msse4.2 -mavx -mavx2 -mfma -mf16c -mbmi2 -mavx512f -mavx512cd -mavx512vl -mavx512dq -mavx512bw"
    "cannonlake|-msse4.2 -mavx -mavx2 -mfma -mf16c -mbmi2 -mavx512f -mavx512cd -mavx512vl -mavx512dq -mavx512bw -mavx512vbmi"
    "cascadelake|-msse4.2 -mavx -mavx2 -mfma -mf16c -mbmi2 -mavx512f -mavx512cd -mavx512vl -mavx512dq -mavx512bw -mavx512vnni"
    "icelake|-msse4.2 -mavx -mavx2 -mfma -mf16c -mbmi2 -mavx512f -mavx512cd -mavx512vl -mavx512dq -mavx512bw -mavx512vbmi -mavx512vnni"
    "alderlake|-msse4.2 -mavx -mavx2 -mfma -mf16c -mbmi2 -mavxvnni")
  # the Apple silicon variants (apple_m1, apple_m2_m3, apple_m4) are MODULE libraries, libggml-cpu-apple_m4.so even on macOS
  foreach(variant x64 sse42 sandybridge ivybridge piledriver haswell skylakex cannonlake cascadelake icelake cooperlake zen4 alderlake sapphirerapids
      apple_m1 apple_m2_m3 apple_m4)
    if(TARGET ggml-cpu-${variant})
      add_dependencies(pt_voice_runtime ggml-cpu-${variant})
      set_target_properties(ggml-cpu-${variant} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PT_VOICE_DIR} LIBRARY_OUTPUT_DIRECTORY ${PT_VOICE_DIR})
      if(APPLE)
        # dyld finds libggml-base.dylib through the variant's own rpath, not through the copy already loaded
        set_target_properties(ggml-cpu-${variant} PROPERTIES BUILD_RPATH "@loader_path")
      endif()
    endif()
  endforeach()
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND MSVC)
    # the SSE and AVX paths of arch/x86/quants.c pass block pointers as char pointers, an error by default in clang 20
    foreach(variant x64 sse42 sandybridge haswell skylakex cannonlake cascadelake icelake alderlake)
      if(TARGET ggml-cpu-${variant})
        target_compile_options(ggml-cpu-${variant} PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wno-error=incompatible-pointer-types>)
      endif()
    endforeach()
    foreach(entry ${PT_GGML_VARIANT_FLAGS})
      string(REPLACE "|" ";" parts "${entry}")
      list(GET parts 0 variant)
      list(GET parts 1 flags)
      if(TARGET ggml-cpu-${variant})
        separate_arguments(flags NATIVE_COMMAND "${flags}")
        list(TRANSFORM flags PREPEND "/clang:")
        target_compile_options(ggml-cpu-${variant} PRIVATE ${flags})
      endif()
    endforeach()
  endif()
endif()
set(PT_WHISPER_INCLUDE_DIRS ${whisper_SOURCE_DIR}/include ${whisper_SOURCE_DIR}/ggml/include)

option(PT_DOWNLOAD_VOICE_MODELS "Download Whisper/Silero voice models into voice/ at configure time" ON)
if(PT_DOWNLOAD_VOICE_MODELS)
  # The models next to pt.exe in voice/: Whisper base.en (OpenAI, MIT) quantized to q5_1 by the whisper.cpp project, the
  # larger small.en q5_1 as the second opinion for short utterances the first model did not take for the word, and the
  # Silero VAD v6.2.0 (MIT) in ggml form; the notices go with them
  foreach(entry
      "ggml-base.en-q5_1.bin|https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en-q5_1.bin|4baf70dd0d7c4247ba2b81fafd9c01005ac77c2f9ef064e00dcf195d0e2fdd2f"
      "ggml-small.en-q5_1.bin|https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-small.en-q5_1.bin|bfdff4894dcb76bbf647d56263ea2a96645423f1669176f4844a1bf8e478ad30"
      "ggml-silero-v6.2.0.bin|https://huggingface.co/ggml-org/whisper-vad/resolve/main/ggml-silero-v6.2.0.bin|2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987")
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 name)
    list(GET parts 1 url)
    list(GET parts 2 hash)
    set(target ${PT_VOICE_DIR}/${name})
    if(EXISTS ${target})
      file(SHA256 ${target} existing)
    else()
      set(existing "")
    endif()
    if(NOT existing STREQUAL hash)
      file(DOWNLOAD ${url} ${target} EXPECTED_HASH SHA256=${hash} STATUS pt_voice_status)
      list(GET pt_voice_status 0 pt_voice_code)
      if(NOT pt_voice_code EQUAL 0)
        file(REMOVE ${target})
        message(FATAL_ERROR "cannot download the voice model ${name}: ${pt_voice_status}")
      endif()
    endif()
  endforeach()
endif()
configure_file(${whisper_SOURCE_DIR}/LICENSE ${PT_VOICE_DIR}/licenses/whisper.cpp-MIT.txt COPYONLY)
file(COPY ${CMAKE_SOURCE_DIR}/third_party/voice_notices/ DESTINATION ${PT_VOICE_DIR}/licenses)
foreach(stale cmudict-en-us.dict en-us vosk)
  file(REMOVE_RECURSE ${PT_VOICE_DIR}/${stale})
endforeach()
if(NOT PT_XBOX_UWP)
  FetchContent_Populate(volk)
  FetchContent_Populate(vma)
endif()
FetchContent_Populate(glm)
FetchContent_Populate(imgui)
FetchContent_Populate(lua51)
FetchContent_Populate(stb)
# zstd (BSD, docs/licenses/zstd-BSD.txt), its decompressor only: the DLSS 5 install unpacks the RTX 20, 30 and 40 GPU code of the
# community runtime with it (src/engine/render/upscale/neural_native.cpp)
FetchContent_Declare(zstd URL https://github.com/facebook/zstd/releases/download/v1.5.7/zstd-1.5.7.tar.gz
  URL_HASH SHA256=eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3)
FetchContent_Populate(zstd)
file(GLOB ZSTD_SOURCES ${zstd_SOURCE_DIR}/lib/common/*.c ${zstd_SOURCE_DIR}/lib/decompress/*.c)

file(GLOB LUA51_SOURCES ${lua51_SOURCE_DIR}/src/*.c)
list(FILTER LUA51_SOURCES EXCLUDE REGEX ".*/(lua|luac|print)\\.c$")

set(PT_THIRDPARTY_VULKAN_SOURCES)
if(NOT PT_XBOX_UWP)
  list(APPEND PT_THIRDPARTY_VULKAN_SOURCES
    ${volk_SOURCE_DIR}/volk.c
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
endif()

# Xbox UWP: ImGui's SDL3 backend asserts (compiled out in Release) that its platform data
# exists and then dereferences it; a null there is a 0xC0000005 write at ~0x18 in the
# event pump right after startup. The UWP build compiles a patched copy with a real null
# check (tools/dx12/patch_imgui_sdl3_uwp.py) and keeps the upstream file for desktop.
if(PT_XBOX_UWP)
  set(_pt_imgui_sdl3_uwp_dir "${CMAKE_BINARY_DIR}/generated/imgui_sdl3_uwp")
  execute_process(
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/dx12/patch_imgui_sdl3_uwp.py"
            --input "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
            --out-dir "${_pt_imgui_sdl3_uwp_dir}"
    RESULT_VARIABLE _pt_imgui_sdl3_patch_rc)
  if(NOT _pt_imgui_sdl3_patch_rc EQUAL 0)
    message(FATAL_ERROR "Failed to generate the AppContainer-hardened imgui_impl_sdl3_uwp.cpp (rc=${_pt_imgui_sdl3_patch_rc})")
  endif()
  set(PT_IMGUI_SDL3_SOURCE "${_pt_imgui_sdl3_uwp_dir}/imgui_impl_sdl3_uwp.cpp")
else()
  set(PT_IMGUI_SDL3_SOURCE "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp")
endif()

add_library(pt_thirdparty STATIC
  ${PT_THIRDPARTY_VULKAN_SOURCES}
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/imgui_demo.cpp
  ${PT_IMGUI_SDL3_SOURCE}
  ${LUA51_SOURCES}
  ${ZSTD_SOURCES})
target_include_directories(pt_thirdparty PUBLIC
  ${zstd_SOURCE_DIR}/lib
  ${glm_SOURCE_DIR}
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
  ${lua51_SOURCE_DIR}/src
  ${stb_SOURCE_DIR})
if(NOT PT_XBOX_UWP)
  target_include_directories(pt_thirdparty PUBLIC
    ${volk_SOURCE_DIR}
    ${vma_SOURCE_DIR}/include)
  target_compile_definitions(pt_thirdparty PUBLIC VK_NO_PROTOTYPES IMGUI_IMPL_VULKAN_USE_VOLK)
else()
  target_compile_definitions(pt_thirdparty PUBLIC VK_NO_PROTOTYPES IMGUI_DISABLE_WIN32_FUNCTIONS)
  set_source_files_properties(${PT_IMGUI_SDL3_SOURCE}
    PROPERTIES COMPILE_DEFINITIONS "WINAPI_FAMILY=WINAPI_FAMILY_APP;__WINRT__=1")
  # Pure ISO C Lua 5.1 inside Xbox AppContainer (disables LUA_DL_DLL LoadLibraryA and _popen):
  set_source_files_properties(${LUA51_SOURCES}
    PROPERTIES COMPILE_DEFINITIONS "LUA_ANSI")
  target_link_libraries(pt_thirdparty PUBLIC whisper)
endif()
# the decompressor's C build alone (its x86-64 assembly is for GCC and Clang)
target_compile_definitions(pt_thirdparty PRIVATE ZSTD_DISABLE_ASM)
if(WIN32 AND NOT PT_XBOX_UWP)
  target_compile_definitions(pt_thirdparty PUBLIC VK_USE_PLATFORM_WIN32_KHR)
elseif(APPLE)
  # VkPhysicalDevicePortabilitySubsetFeaturesKHR (MoltenVK, src/engine/render/vk_context.cpp) is in the headers' beta part
  target_compile_definitions(pt_thirdparty PUBLIC VK_ENABLE_BETA_EXTENSIONS)
endif()
if(PT_XBOX_UWP)
  target_link_libraries(pt_thirdparty PUBLIC SDL3::SDL3-static zlibstatic)
else()
  target_link_libraries(pt_thirdparty PUBLIC Vulkan::Headers SDL3::SDL3-static zlibstatic)
endif()
if(NOT WIN32 OR PT_XBOX_UWP)
  # Unicode text shaping for the added languages (src/engine/ui/unicode_font_harfbuzz.cpp); desktop Windows uses Uniscribe,
  # while UWP/Xbox AppContainer forbids usp10.dll so it shapes text with HarfBuzz + stb_truetype.
  FetchContent_Declare(harfbuzz GIT_REPOSITORY https://github.com/harfbuzz/harfbuzz.git GIT_TAG 14.6.0 GIT_SHALLOW TRUE)
  FetchContent_Populate(harfbuzz)
  add_library(pt_harfbuzz STATIC ${harfbuzz_SOURCE_DIR}/src/harfbuzz.cc)
  target_include_directories(pt_harfbuzz PUBLIC ${harfbuzz_SOURCE_DIR}/src)
  if(PT_XBOX_UWP)
    target_compile_definitions(pt_harfbuzz PRIVATE WINAPI_FAMILY=WINAPI_FAMILY_APP HB_NO_OPEN)
  endif()
  if(MSVC)
    target_compile_options(pt_harfbuzz PRIVATE /w /GR-)
  else()
    target_compile_options(pt_harfbuzz PRIVATE -w -fno-exceptions -fno-rtti)
  endif()
  target_link_libraries(pt_thirdparty PUBLIC pt_harfbuzz)
endif()
if(MSVC)
  target_compile_options(pt_thirdparty PRIVATE /w)
endif()

FetchContent_Declare(ogg GIT_REPOSITORY https://github.com/xiph/ogg.git GIT_TAG v1.3.5 GIT_SHALLOW TRUE)
FetchContent_Declare(vorbis GIT_REPOSITORY https://github.com/xiph/vorbis.git GIT_TAG v1.3.7 GIT_SHALLOW TRUE)
FetchContent_Populate(ogg)
FetchContent_Populate(vorbis)

set(PT_WWISE_CODEBOOKS_DIR ${CMAKE_BINARY_DIR}/_deps/ww2ogg)
set(PT_WWISE_CODEBOOKS_BIN ${PT_WWISE_CODEBOOKS_DIR}/packed_codebooks_aoTuV_603.bin)
set(PT_WWISE_CODEBOOKS_C ${PT_WWISE_CODEBOOKS_DIR}/wwise_codebooks.c)
if(NOT EXISTS ${PT_WWISE_CODEBOOKS_BIN})
  file(DOWNLOAD https://raw.githubusercontent.com/hcs64/ww2ogg/master/packed_codebooks_aoTuV_603.bin ${PT_WWISE_CODEBOOKS_BIN}
    EXPECTED_HASH SHA256=00a93eab267d281401b1efd54e888a2e183299b9e6c446c48d09f701a89d9d27 STATUS pt_codebooks_status)
  list(GET pt_codebooks_status 0 pt_codebooks_code)
  if(NOT pt_codebooks_code EQUAL 0)
    file(REMOVE ${PT_WWISE_CODEBOOKS_BIN})
    message(FATAL_ERROR "cannot download the Wwise Vorbis codebook library: ${pt_codebooks_status}")
  endif()
endif()
if(NOT EXISTS ${PT_WWISE_CODEBOOKS_C} OR ${PT_WWISE_CODEBOOKS_BIN} IS_NEWER_THAN ${PT_WWISE_CODEBOOKS_C})
  file(READ ${PT_WWISE_CODEBOOKS_BIN} pt_codebooks_hex HEX)
  string(LENGTH "${pt_codebooks_hex}" pt_codebooks_hex_length)
  math(EXPR pt_codebooks_size "${pt_codebooks_hex_length} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," pt_codebooks_bytes "${pt_codebooks_hex}")
  file(WRITE ${PT_WWISE_CODEBOOKS_C}
    "#include <stddef.h>\nconst unsigned char pt_wwise_codebooks[] = {${pt_codebooks_bytes}};\nconst size_t pt_wwise_codebooks_size = ${pt_codebooks_size};\n")
endif()

set(PT_VORBIS_SOURCES)
foreach(name mdct smallft block envelope window lsp lpc analysis synthesis psy info floor1 floor0 res0 mapping0 registry codebook
    sharedbook lookup bitrate)
  list(APPEND PT_VORBIS_SOURCES ${vorbis_SOURCE_DIR}/lib/${name}.c)
endforeach()
add_library(pt_vorbis STATIC ${ogg_SOURCE_DIR}/src/bitwise.c ${ogg_SOURCE_DIR}/src/framing.c ${PT_VORBIS_SOURCES} ${PT_WWISE_CODEBOOKS_C})
target_include_directories(pt_vorbis PUBLIC ${ogg_SOURCE_DIR}/include ${vorbis_SOURCE_DIR}/include PRIVATE ${vorbis_SOURCE_DIR}/lib)
if(NOT WIN32)
  # ogg's own build generates this header outside Windows; the sources are compiled directly here
  file(WRITE "${CMAKE_BINARY_DIR}/generated/ogg-config/ogg/config_types.h"
    "#ifndef __CONFIG_TYPES_H__\n#define __CONFIG_TYPES_H__\n#include <stdint.h>\ntypedef int16_t ogg_int16_t;\ntypedef uint16_t ogg_uint16_t;\ntypedef int32_t ogg_int32_t;\ntypedef uint32_t ogg_uint32_t;\ntypedef int64_t ogg_int64_t;\ntypedef uint64_t ogg_uint64_t;\n#endif\n")
  target_include_directories(pt_vorbis PUBLIC "${CMAKE_BINARY_DIR}/generated/ogg-config")
endif()
if(MSVC)
  target_compile_options(pt_vorbis PRIVATE /w)
endif()
target_link_libraries(pt_thirdparty PUBLIC pt_vorbis)
