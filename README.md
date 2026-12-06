<div align="center">

# P.T. Xbox — Native Xbox Series X|S Dev Mode UWP Port

**Native Direct3D 12 UWP (`Windows.Xbox` / `Windows.Universal`) port of P.T. for Xbox Series X|S Retail Dev Mode.**  
**Built on [Hallway Engine by LoreanXavier](https://github.com/LoreanXavier/pt-pc) (`v1.1.2`).**

</div>

---

## Xbox Series X|S UWP Overview

**P.T. Xbox** adapts upstream [`LoreanXavier/pt-pc`](https://github.com/LoreanXavier/pt-pc) (`v1.1.2`) to run natively inside the **Xbox Series X|S Retail Dev Mode** UWP `AppContainer` (`CMAKE_SYSTEM_NAME=WindowsStore`, `10.0`, `x64`, `WINAPI_FAMILY_APP`) with zero emulation and zero proprietary GDK dependencies:

- **Pure Inbox Direct3D 12 (`SM 6.4`, Zero Vulkan / Agility SDK):** Uses the inbox Xbox OS `d3d12.dll` + `dxgi.dll` (`CreateSwapChainForCoreWindow`), Feature Level `11_0` + Shader Model `6.4` across all 66 raster and compute shaders (`glslc` -> `spirv-opt` -> `pt_spirv_to_hlsl` -> `dxc.exe -WX` -> `dxv.exe`), with zero `D3D12Core.dll`, zero `VirtualAlloc`, and zero `vulkan-1.dll`.
- **4K / 120 Hz & Native HDR10 (`BT.2020 PQ`):** Queries `HdmiDisplayInformation::GetForCurrentView()` and `GetGamingDeviceModelInformation` (`Xbox Series X` / `Xbox Series S`) for true physical HDMI resolution, 120 Hz refresh rate, and HDR10 (`DXGI_FORMAT_R10G10B10A2_UNORM` + `DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020`).
- **Xbox PLM Fast-Boot (`<225 ms` Frame-0 Present):** Activates `CoreWindow`, initializes D3D12, and presents Frame 0 immediately upon launch before spawning background asset discovery or extraction, preventing Xbox Process Lifetime Management (`0x8027025A`) launch timeouts.
- **In-Process C++20 PS4 fPKG Extractor (`uwp/uwp_pkg_extract.cpp`):** Self-contained ISO C++20 + `zlib` reader for PS4 `CNT` fake PKGs (RSA-2048, AES-128-CBC/XTS, `PFSC` 64 KB block decompression, outer/inner PFS traversal) with a live 60 Hz controller-friendly ImGui progress screen.
- **Static AMD Zen 2 Whisper Voice Recognition:** Compiles `whisper.cpp` + `ggml-cpu` statically with `AVX2 + FMA + F16C + BMI2` for Xbox headset/controller microphone input (`DeviceCapability Name="microphone"`), with controller fallback if no mic is connected.
- **HarfBuzz + `stb_truetype` Multilingual Shaping:** Full Unicode shaping across all 14 supported languages inside `AppContainer` without `usp10.dll` or `gdi32.dll`.
- **Live LAN TCP Telemetry (`uwp/uwp_net_log.cpp`):** Streams real-time engine logs (with 256-line ring-buffer replay on connect) over TCP port `9000` (`9001..9009` fallback) for debugging Retail Dev Mode builds from any PC on the LAN.

---

## Supplying Your Own P.T. Game Files on Xbox

This repository contains **zero Konami / Kojima Productions game assets**. On first launch on Xbox Series X|S, `BootstrapGameAssets` searches for your own dump of **P.T. (`CUSA01127`)** in the following order:

1. **Internal Xbox SSD (`LocalState\game`):**
   - Upload `chunk1.psarc`, `texture.qar`, and `pathid_list_ps4.bin` (or `pt.dat`) via **Xbox Device Portal -> File Explorer -> `LocalAppData\PTPort.Xbox\LocalState\game`**, **or** upload your PS4 fake PKG (`*.pkg`) into `LocalState\` and P.T. Xbox will extract it to `LocalState\game` automatically on first boot.
2. **USB Drive (`D:\` .. `Z:\`):**
   - Plug in a USB drive formatted for media containing either:
     - Pre-extracted files in `\PT\game`, `\PT`, `\CUSA01127`, or `\game` (automatically copied to the Xbox internal NVMe SSD under `LocalState\game` on first boot), **or**
     - A PS4 fake PKG (`*.pkg`) in `\` or `\PT\` (automatically decrypted/extracted to `LocalState\game` on first boot).

> Store-encrypted retail PKGs tied to a PSN license (`rif`) cannot be decrypted; use a dump or fake PKG created from your own console.

---

## Building & Packaging the Xbox MSIX (Windows x64)

### Prerequisites
- **Visual Studio 2022** with:
  - *Desktop development with C++* (`MSVC v143 x64`)
  - *Universal Windows Platform development* (`C++ (v143) Universal Windows Platform tools` + Windows 10/11 SDK)
- **CMake 3.28+** and **Ninja** (or Visual Studio generator)
- **Python 3.10+**
- Standalone **`glslc.exe`** and **`spirv-opt.exe`** on `PATH` (from `shaderc` / `spirv-tools`; **no LunarG Vulkan SDK installation is required**)

### 1. One-Command Build, AppContainer Audit & Signed MSIX
From PowerShell:
```powershell
# Builds host tools, compiles PT_XBOX_UWP (WindowsStore 10.0 x64 + 66 SM 6.4 DXIL shaders),
# audits PE32+ imports, bundles UWP VCLibs, packs dist\P.T.Xbox_1.1.2.0_x64.msix, and signs it:
pwsh -File scripts/package-msix.ps1 -Config Release
```

### 2. Manual Ninja WindowsStore Build
From a Visual Studio UWP x64 prompt (`vcvarsall.bat x64 uwp`):
```bat
cmake -S tools/dx12 -B build-host-dx12 -G "Visual Studio 17 2022" -A x64
cmake --build build-host-dx12 --config Release

cmake -S . -B build-uwp -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_SYSTEM_NAME=WindowsStore ^
  -DCMAKE_SYSTEM_VERSION=10.0 ^
  -DPT_XBOX_UWP=ON ^
  -DPT_DOWNLOAD_VOICE_MODELS=ON ^
  -DPT_SPIRV_TO_HLSL_EXECUTABLE="%CD%\build-host-dx12\Release\pt_spirv_to_hlsl.exe"
cmake --build build-uwp --target pt --parallel
```

### 3. Host Unit Tests & Static AppContainer Import Audit
```powershell
# Verify pure-C++20 PS4 fPKG crypto/PFS/PFSC extractor:
cmake -S tests/uwp_host -B build-host-tests -A x64
cmake --build build-host-tests --config Release
.\build-host-tests\Release\uwp_pkg_extract_test.exe

# Verify PE32+ AppContainer auditor & Package.appxmanifest / PNG dimensions:
python tests/audit_uwp_imports_test.py -v
python scripts/audit-uwp-imports.py build-uwp/AppxStage/pt.exe --stage-dir build-uwp/AppxStage --expect-shader-count 66
```

---

## Deploying to Xbox Series X|S Retail Dev Mode

1. Put your Xbox Series X|S into **Xbox Dev Mode** and note the Xbox Device Portal address shown on screen (e.g. `https://192.168.1.50:11443`).
2. **Option A — Automated CLI Deployment + Live Log Tailing:**
   ```powershell
   pwsh -File scripts/deploy-xbox.ps1 `
     -XboxIp 192.168.1.50 `
     -Username "<DevPortalUser>" -Password "<DevPortalPass>" `
     -Launch -TailLogs
   ```
3. **Option B — Browser Upload via Xbox Device Portal:**
   - Open `https://<XboxIp>:11443` in your browser.
   - Under **My games & apps -> Add**, select `dist\P.T.Xbox_1.1.2.0_x64.msix`.
   - When prompted for a signing certificate or optional file, attach `dist\PTPortDev.cer` (only required once per certificate).
4. **Live TCP Logs Anytime:**
   ```powershell
   nc <XboxIp> 9000
   ```

---

## Upstream PC Port (`Windows`, `Linux`, `macOS`)

All desktop targets (`Vulkan 1.3` + desktop `DirectX 12` Agility SDK) from upstream [`LoreanXavier/pt-pc`](https://github.com/LoreanXavier/pt-pc) remain intact when `PT_XBOX_UWP=OFF` (the default on desktop Windows, Linux, and macOS):

- **Windows Desktop:** `tools\build_pt.bat release`
- **Linux:** `cmake -G Ninja -B build/linux -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build/linux --target pt`
- **macOS:** `cmake -G Ninja -B build/macos -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build/macos --target pt`

---

## Credits & License

Built on **Hallway Engine by [LoreanXavier](https://github.com/LoreanXavier/pt-pc)**.

The engine and port code are licensed under the **GNU General Public License v3.0 or later** ([`LICENSE`](LICENSE)) with the attribution terms in [`ADDITIONAL-TERMS.md`](ADDITIONAL-TERMS.md):

- Anything built on Hallway Engine must keep its copyright notices and show **"Built on Hallway Engine by LoreanXavier"** with a link to [`https://github.com/LoreanXavier/pt-pc`](https://github.com/LoreanXavier/pt-pc) in its credits or about screen.
- Changes to the engine must be published under the same license.
- Linking with the NVIDIA DLSS, Intel XeSS and DirectX Agility SDKs is allowed.

P.T. is the work of Kojima Productions and is owned by Konami. This project is not affiliated with, endorsed by, or connected to either of them, and contains none of their proprietary game assets. Third-party notices are in [`NOTICE`](NOTICE) and `licenses/`.
