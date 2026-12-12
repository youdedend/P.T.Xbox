# GitHub Actions UWP CI First-Try-Green Playbook

Distilled from **50+ real failed `windows-latest` GitHub Actions UWP runs** across `BloodborneXbox`, `GR2TOXBOX`, `P.T.Xbox`, and `DemonSoulsXbox`, plus real CI fixes mined from **`Cosmo/KytyPS5`**, **`Cosmo/gow3_xbox`**, **`XboxEmulationHub/XBSX2`**, **`XboxEmulationHub/dusklight-uwp`**, and **`XboxEmulationHub/xbsx2-windows-dependencies`**. Apply all 22 before your very first CI push so builds go green on Attempt #1.

---

## 1. Packaging, Manifest & Signing Traps (`makeappx` / `signtool` / PowerShell)

1. **Stage manifest as `AppxManifest.xml` (NEVER `Package.appxmanifest`):**
   - `makeappx pack /d <stage> /p out.msix` requires the file inside `<stage>` to be named **`AppxManifest.xml`**. Keeping the source file as `Package.appxmanifest` is fine, but copy it to `<stage>\AppxManifest.xml`.
2. **Strict `AppxManifest.xml` XML element ordering & capability namespaces:**
   - Top-level order: `<Identity>`, `<Properties>`, `<Dependencies>`, `<Resources>`, `<Applications>`, `<Capabilities>`.
   - Inside `<Capabilities>`: foundation `<Capability>` first (`internetClient`, `privateNetworkClientServer`, `codeGeneration`), then `<uap:Capability>` (`removableStorage`), then `<rescap:Capability>` last (`broadFileSystemAccess`, `expandedResources`). `makeappx` rejects `privateNetworkClientServer` if placed under `uap:Capability`!
3. **Explicitly select `\x64\` SDK tools (NEVER blind `-Recurse`):**
   - `Get-ChildItem "$sdkRoot\bin" -Recurse -Filter makeappx.exe` frequently picks `arm64` or `x86` binaries!
   - Always resolve `"$sdkRoot\bin\$sdkVersion\x64\makeappx.exe"` and `"...\x64\signtool.exe"`.
4. **Never let PowerShell pipes swallow `$LASTEXITCODE`:**
   - `& makeappx ... | Tee-Object` can mask `makeappx`'s real exit code or truncate its error output.
   - Run with `Start-Process -Wait -PassThru -RedirectStandardOutput ... -RedirectStandardError ...` (or redirect `*>&1` to a log file, check `$LASTEXITCODE`, and print the last 100 lines on failure).
5. **`signtool` `/td` trap & Publisher match:**
   - NEVER pass `/td sha256` without `/tr <timestamp-url>` — `signtool` fails with exit code 1 when `/td` is given without a timestamp server!
   - For self-signed Dev Mode packages: `signtool sign /v /fd SHA256 /f <pfx> /p <pw> <msix>`.
   - The `.pfx` Subject (`CN=...`) MUST match `AppxManifest.xml` `<Identity Publisher="CN=...">` **byte-for-byte**.
6. **Verify certificates via DER, NOT `openssl x509 -text` grep:**
   - OpenSSL 3 text formatting differs across Linux/Windows runners. Parse DER directly (PowerShell `X509Certificate2` or Python `cryptography`) when auditing a committed `.pfx`/`.cer`.
7. **Locate `dumpbin.exe` via `vswhere.exe`:**
   - Never hardcode Visual Studio paths on `windows-latest`. Use `vswhere.exe -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`.

---

## 2. Compiler, Linker & Third-Party UWP Import Traps (`MSVC` / `clang-cl` / `/ZW`)

8. **Compile `/ZW` (C++/CX) files as C++17, NEVER C++20:**
   - MSVC `/ZW` (`SDL3-uwp` WinRT sources, C++/CX `uwp_main.cpp`) fails under `/std:c++20`. Set per-file or per-target `/std:c++17` on `/ZW` translation units while keeping the rest of the project C++20.
9. **Audit known third-party `WINAPI_FAMILY_APP` / `LoadLibraryA` leaks upfront:**
   - **Dear ImGui (`imgui_impl_sdl3.cpp`):** Calls desktop `ShowWindow` (`LNK2019: __imp_ShowWindow`) unless guarded with `#if !defined(WINAPI_FAMILY) || WINAPI_FAMILY == WINAPI_FAMILY_DESKTOP_APP`.
   - **Lua 5.1:** Imports `LoadLibraryA` unless compiled with **`-DLUA_ANSI`** on UWP.
   - **SDL3 HIDAPI:** Disable desktop HIDAPI (`LoadLibraryA`) on UWP builds.
   - **Networking:** Guard out `GetBestRoute` and other desktop-only `iphlpapi` calls on UWP.
10. **Always define `NOMINMAX` and `_CRT_SECURE_NO_WARNINGS` globally on Windows/UWP:**
    - Prevents `std::min`/`std::max` macro collisions and `C4996` (`getenv`, `fopen`) fatal warnings under `/WX`.
11. **C vs C++ linkage & C-stub hygiene:**
    - Put `extern "C"` on any entry point or POSIX shim symbol shared between `.c` and `.cpp` (`ds_boot_main`, `uwp_fs.c`, `vm_base`).
    - Never use `nullptr` in `.c` files (`NULL` instead); always `#include <stdint.h>` in C shims.
    - Never leave unused static helpers when `-Werror,-Wunused-function` is enabled, and verify every new test target links all required include dirs (e.g., Boost).
12. **Do NOT export `DllGetActivationFactory` / `WINRT_GetActivationFactory` from an `.exe`:**
    - Passing a `.def` file with `DllGetActivationFactory` to an `.exe` UWP app causes `lld-link: undefined symbol`. `.exe` UWP apps activate via `CoreApplication::Run(winrt::make<ViewSource>())`.
13. **Wide-string `...FromAppW` APIs:**
    - `CreateFile2FromAppW` and friends take `const wchar_t*` — keep wide helpers (`AccessModeToWStr`) distinct from narrow POSIX helpers (`AccessModeToStr`).

---

## 3. Shaders, Ninja & Local Pre-Check Traps

14. **HLSL SM 6.4 (`dxc`) has `mad()`, NOT `fma()`:**
    - `dxc -T *_6_4 -HV 2021 -WX` rejects `fma(a, b, c)` (`error: no matching function for call to 'fma'`). Use `mad(a, b, c)` or explicit `a * b + c`.
    - Pre-compile all HLSL shaders with Linux `dxc` locally BEFORE pushing to `windows-latest`.
15. **Maximize CI signal per run (`-k 0`, `sccache`, local precheck):**
    - Always run Ninja with **`-k 0`** in CI so a single run reports **EVERY** compile error at once instead of stopping at file #1 and wasting 5+ CI rounds.
    - Set `SCCACHE_DIR` in step `env:` (not broken workflow-level expressions) and cache dependencies.
    - Run a fast local precheck (`syntax_check.sh` / `local_precheck.sh` with `-Werror` + host unit tests + Linux `dxc` + grep checks) BEFORE pushing to GitHub Actions.

---

## 4. Community Xbox UWP CI Fixes (`KytyPS5`, `gow3_xbox`, `XBSX2`, `dusklight-uwp`, `xbsx2-windows-dependencies`)

16. **Org/Repo Actions Allowlist Failures (`XboxEmulationHub/dusklight-uwp` run `25832947045`):**
    - Pinning bleeding-edge third-party actions (e.g., `actions/checkout@v6`, `actions/upload-artifact@v7`, `mozilla-actions/sccache-action`) fails immediately on restricted orgs or standard runners.
    - Stick to widely allowed **`actions/checkout@v4`**, **`actions/upload-artifact@v4`**, and **`actions/cache@v4`** (or install `sccache` directly via a PowerShell download step).
17. **GitHub Release Tag Lexicographical Sorting & Overwrite Races (`Cosmo/gow3_xbox` `5f72fd8`, `XboxEmulationHub/xbsx2-windows-dependencies` `d837ab2`):**
    - GitHub sorts release tags lexicographically — zero-pad the 4th timestamp field (`HHMM`) to 4 digits in the Git tag (e.g., `v0.1.20261206.0819`), while keeping `AppxManifest.xml` `Version` **free of leading zeros** (`makeappx` rejects leading zeros in version quads).
    - When deleting and recreating a rolling release tag in CI, **`Start-Sleep -Seconds 10`** after `gh release delete` before `gh release create`, or GitHub's API races and fails with a duplicate/stale tag error.
18. **Never Spawn Detached Child Shells for Dependency Builds in CI (`XboxEmulationHub/xbsx2-windows-dependencies` `ffd43b4`, `03b8004`, `19fc1c9`):**
    - Spawning detached build shells (`Start-Process` without `-Wait` / background subshells) hides stdout/stderr and causes silent CI timeouts.
    - Always execute build scripts synchronously in the current shell, quote all PowerShell path variables (`"$var"`), and never mix bash syntax (`&&`, `$VAR`) into a PowerShell step.
19. **Runner & Visual Studio Version Drift (`Cosmo/KytyPS5` `3c62269`, `XboxEmulationHub/xbsx2-windows-dependencies` `6a4efb8`):**
    - Never hardcode `C:\Program Files\Microsoft Visual Studio\2022\Enterprise` — GitHub runners migrate (`windows-2022` → `windows-2025-vs2026`).
    - Always locate Visual Studio, `vcvars64.bat`, `msbuild.exe`, and `dumpbin.exe` dynamically via `vswhere.exe -latest -property installationPath`.
20. **Minimal MSIX & Release ZIP Packaging (`Cosmo/KytyPS5` `893b035` + Zero-PC Phone Rule):**
    - Strip duplicate/unneeded `.pdb`s, static `.lib`s, headers, and host test binaries from the MSIX staging folder before `makeappx pack` so packages stay small and fast to sideload over Device Portal.
    - **Release `.zip` rule:** Every user-facing release `.zip` MUST contain **ONLY**: (1) the signed `.msix`/`.appx` installer, (2) required `Dependencies/*.appx` (e.g., VCLibs, if any), and (3) the matching `.cer` certificate (only when needed for first-time trust). Upload `.pdb` symbols, build logs, and test reports as **separate** CI artifacts — NEVER bloat the release `.zip` with them.
21. **Mesa Dozen (`vulkan_dzn.dll`) Delay-Load Shim for UWP (`Cosmo/gow3_xbox` `.github/workflows/xbox.yml`):**
    - When building Mesa Dozen for UWP with MSVC, pass `['/DELAYLOAD:user32.dll', '/DELAYLOAD:gdi32.dll', '/DELAYLOAD:shell32.dll', '/DELAYLOAD:version.dll', 'delayimp.lib']` so AppContainer static import audits (`dumpbin /DEPENDENTS`) pass cleanly.
22. **Pre-Built Heavy Dependencies via Cache / Dedicated Deps Releases (`Cosmo/KytyPS5` `65dcdc1`, `XboxEmulationHub/XBSX2` `487e047`):**
    - Fetch and cache heavy dependencies (`glslang`, `FidelityFX SDK`, `FFmpeg`, `LLVM`) once via `actions/cache@v4` or a dedicated prebuilt deps release repo triggered by `repository_dispatch` so main UWP CI stays under 5–10 minutes instead of hitting runner timeouts.
23. **Fast 2–4 Minute Iteration on 4-Core `windows-latest` Runners (`sccache` + `/Z7` + No Dev LTO):**
    - Install `sccache` (direct download, avoiding org-blocked third-party actions) and cache `SCCACHE_DIR` with `actions/cache@v4` (save/restore key on branch + OS).
    - **Critical MSVC/clang-cl trap:** Pass **`/Z7`** (embedded debug info), NEVER `/Zi`, or `sccache` silently misses every single translation unit!
    - Keep Whole-Program LTO (`/GL` / `-flto` / ThinLTO) **OFF** on `arena/*` / dev test branches (enable LTO only on tagged final releases) — saves 3–8 minutes per link.
    - Gate non-Xbox desktop jobs (e.g., `win64-d3d12`) to `main`/tags or path filters so Xbox UWP iteration pushes don't waste runner time rebuilding desktop binaries.
    - **Local/dev loops get the same discipline** (it is where most 10-minutes-twice waste lives): never clean after a failure, re-run incrementally, retry only the failed stage — `references/build-iteration-protocol.md`.
24. **Where `vcruntime140_app.dll` / `msvcp140_app.dll` Actually Live on `windows-latest` (`DemonSoulsXbox` `47753885005` / `47754062330`):**
    - On newer `windows-latest` runners (VS 18 / 2025), `VC\Redist\MSVC` has **no** `*_app.dll` files and the SDK often lacks `Microsoft.VCLibs.x64.14.00.appx`.
    - Fall back to copying `vcruntime140_app.dll`, `vcruntime140_1_app.dll`, and `msvcp140_app.dll` directly from the installed Store VCLibs package: `C:\Program Files\WindowsApps\Microsoft.VCLibs.140.00_*_x64__8wekyb3d8bbwe\`.
25. **Missing Symbols When Dropping `kernel32.lib` for `WindowsApp.lib` (`DemonSoulsXbox` `47754268842`):**
    - Passing `/NODEFAULTLIB:kernel32.lib` + `WindowsApp.lib` (required to eliminate desktop `KERNEL32.dll` imports) drops desktop-only symbols like `ConvertThreadToFiber` and `GetActiveProcessorGroupCount`.
    - Guard `GetActiveProcessorGroupCount()` to return `1` on Xbox UWP (single processor group) and fail-close/stub `ConvertThreadToFiber` on UWP.
26. **Empty Separate PDB Symbols Artifact in `Release` Builds (`P.T.Xbox` `47759571531`):**
    - Plain `CMAKE_BUILD_TYPE=Release` emits **no `.pdb` files** on MSVC/clang-cl, causing separate `symbols` artifact uploads to be empty!
    - Always pass `/Z7` (or `/Zi`) + linker `/DEBUG` (keeps full Release optimization while generating `.pdb`s for crash symbolication and working with `sccache`).
27. **Never Hardcode Guessed VCLibs `.appx` Filenames in Bundle Allowlists (`GR2TOXBOX` `47754106560`):**
    - Match bundled dependency packages by pattern (`Microsoft.VCLibs*.appx`) rather than hardcoding `Microsoft.VCLibs.140.00.UWPDesktop.appx` vs `Microsoft.VCLibs.x64.14.00.appx`.
28. **C++/WinRT `error: function 'begin' with deduced return type cannot be used before it is defined` (`DemonSoulsXbox` `47903593737`):**
    - Range-for iterating WinRT `IVectorView` collections (such as `Gamepad::Gamepads()`) requires `#include <winrt/Windows.Foundation.Collections.h>` explicitly.
29. **Win32 `winnt.h` Memory Macro Collisions Hidden by Linux CI Stubs (`GR2TOXBOX` `548a09d`):**
    - `FillMemory`, `ZeroMemory`, `CopyMemory`, and `MoveMemory` are 3-arg preprocessor macros in `<winnt.h>` and collide with C++ method names on MSVC while compiling cleanly on Linux. Declare all four macros in Linux UWP stub headers (`windows.h`) so host prechecks catch collisions before a 30-minute Windows CI run.
30. **UWP `ALLOW_TEARING` Provenance Audit (`P.T.Xbox` `5cc5a49`):**
    - Gate `TearingSupported()` to return `false` under UWP so NO presenter (`dxgi_presenter`, `fsr_fg`, `xefg`, `sl_dlssg`) can accidentally pass `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` or `DXGI_PRESENT_ALLOW_TEARING` to a `CoreWindow` swapchain.
31. **Reproduce Xbox Series S 5,120 MiB RAM Ceiling on PC/CI (`jadyx`):**
    - Launch local Windows UWP test runs inside a Windows Job Object with `JOB_OBJECT_LIMIT_PROCESS_MEMORY = 5120 MiB` (`SetInformationJobObject`) to catch OOMs and Mesa `ralloc` NULL crashes *before* deploying to Series S (note: dedicated PC VRAM still differs from Xbox UMA, so keep ~400–640 MiB headroom).
32. **Multi-Agent Branch Handoff Hygiene (`DemonSoulsXbox`, `BloodborneXbox`):**
    - When a new agent starts on a fresh `arena/*` branch, ALWAYS check `git branch -r` / latest `arena/*` branch and merge it (`git fetch origin <prev-branch> && git merge origin/<prev-branch> --no-edit`) before writing code — otherwise the new agent silently branches from stale `main` and drops days of prior fixes.
33. **Always Publish a Rolling GitHub Pre-Release (Not Just Actions Artifacts):**
    - Phone-only Xbox testers cannot easily download buried GitHub Actions artifacts. Give the UWP workflow `permissions: contents: write` and automatically publish the minimal `.zip` (signed `.msix`/`.appx` + required `Dependencies` + `.cer` only — no `.pdb`/logs) as a rolling **Pre-release** (`gh release create "Xbox-Pre-release-$(date -u +%Y%m%d)-${GITHUB_SHA::7}" <minimal.zip> --prerelease --target "$GITHUB_SHA"`) on every green build.
34. **Cut UWP GitHub Actions CI Time by ~50% via Parallel Prechecks, Shallow Checkouts & Tool Caching (`GR2TOXBOX` `3d12245`, Run `48136235682` — 15 min → 6–7 min):**
    - Run fast Linux `source-guard` / `host-regressions` jobs **in parallel** with `xbox-uwp-msix` (do NOT block the Windows runner waiting for Linux prechecks to finish first), while keeping the final `release` job gated on `needs: [source-guard, xbox-uwp-msix]`.
    - Pass `fetch-depth: 1` to `actions/checkout@v4` so Windows runners don't clone full git history every run.
    - Cache pinned `LLVM/clang-cl` and `Microsoft.Windows.CppWinRT` NuGet packages via `actions/cache@v4` so full-recomp builds don't re-download toolchains on every push.
35. **Private Full-Recomp Builds on Public Repositories — Legal & Secret Hygiene (`DemonSoulsXbox` `uwp-port.yml`):**
    - Never upload a `full` static-recompilation `.msix` (containing compiled copyrighted game code) to a **public** GitHub Pre-release!
    - On public repos, gate `publish-rolling-prerelease` so public releases publish ONLY `hardware-dry-run` / clean emulator binaries, while `full` private-secret builds (`RECOMP_EBOOT_URL` / `RECOMP_ARCHIVE_URL`) stay strictly in authenticated workflow artifacts (or publish to a Pre-release ONLY when `repo.private === true`). Always suppress raw compiler diagnostics on `full` builds so guest strings never leak into public CI logs.
36. **Post-Pack MSIX Size & Top-Files Contents Audit Gate in CI (`P.T.Xbox` `1.1.47.0`, `GR2TOXBOX` `6ca5242`):**
    - Immediately after `makeappx pack`, inspect the archive (`unzip -l` / PowerShell `[IO.Compression.ZipFile]`), print the top 15 largest members, and fail CI if any `.pdb`, `.map`, `.lib`, or unexpected oversized asset (e.g., duplicate AI voice models or unused CJK fonts) snuck into the `.msix` or release `.zip`.






