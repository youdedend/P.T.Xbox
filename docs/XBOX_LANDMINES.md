# Xbox Series X|S Dev Mode (UWP) — Mandatory Pre-Flight Gates, 70 Verified Hardware Landmines & P.T.Xbox Lessons

> **MANDATORY FOR ALL CONTRIBUTORS & AI AGENTS:** Read this entire checklist before writing or shipping any Xbox UWP code. Every rule below was verified on real **Xbox Series S / Series X Developer Mode** hardware. **Not every rule applies to every port class** — run the intake (`references/port-intake.md`, `scripts/xbox_port_intake.py`) and use `references/port-class-matrix.md` to slice the applicable subset (e.g. W^X rules only matter for JIT/dynarec ports; the D3D12 list only for native D3D12/Dozen/dawn lanes). The Gate A/B/C text below is mirrored from `SKILL.md` §0 (canonical) — edit it there and run `python3 scripts/sync_gates.py --write`.

---

## Zero-Crash v1 & First-Launch Pre-Flight Gates

### Gate A — App Startup Survival (Zero Crash Before Frame 1)
1. **Line-1 write-through boot log:** Open append-only `LocalState\<app>_boot.log` (`CreateFile2FromAppW` + `WriteFile` + `FlushFileBuffers`) on line 1 of `WinMain`/`wWinMain`, wrapped in SEH + `winrt::hresult_error`/`Platform::Exception^` + `std::exception` handlers, BEFORE SDL/D3D12/window init. **Full logging contract from build #1** (`references/logging-and-diagnostics.md`): `XLOG_HR` no-silent-failure discipline, crash handlers, Device Portal crash dumps ON.
2. **Safe WinRT entry + heap allocation:** Always `winrt::make<T>()` (never stack-allocated `winrt::implements`) or `[Platform::MTAThread]` in C++/CX; heap-allocate `App`/emulator state (`std::make_unique`) to avoid overflowing the 1 MiB UWP main-thread stack.
3. **Present Frame 1 first:** Activate `CoreWindow` and present Frame 1 **before** any USB scan, asset loading, or shader warming (beats Xbox's ~250 ms PLM activation watchdog).
4. **Compile-time D3D12 wiring `#error`:** Add `#if defined(<UWP_MACRO>) && !defined(<D3D12_MACRO>) #error ... #endif` so D3D12 factories can never silently compile out.
5. **Startup D3D12 self-test:** On init, verify FL 11.0 / SM 6.4, non-null `pAdapter` passed to `D3D12MA::CreateAllocator` (with `ALLOCATOR_FLAG_NONE` fallback), and a 1-dispatch compute + fence round-trip before touching guest code.
6. **Automated CI binary/import audit:** Fail CI if any packaged `.exe`/`.dll` imports desktop `VCRUNTIME140.dll` (must be `VCRUNTIME140_APP.dll` / `/MD`), forbidden desktop DLLs, or misses required packaged DLLs (`dxil.dll`, `SDL3.dll`, VCLibs).
7. **In-place upgrade signing from Build #1:** Commit ONE stable Dev Mode test `.pfx` (preferring GitHub Secrets if set) + auto-increment `Package.appxmanifest` `Version` via `0.1.${{ github.run_number }}.0`.

### Gate B — First-Content-Launch Survival (Zero Crash Entering the App's Primary Content)
*(Class-conditional: items 2–3 apply when the port runs guest code / JIT or manages large guest memory; item 4 applies to the native D3D12 / Dozen / dawn lanes — for D3D11/ANGLE/engine lanes substitute the D3D11 guard set. Slice rules per port class via `references/port-class-matrix.md`.)*
1. **Leaf-first `CreateDirectories`:** Create leaf first; recurse to parent ONLY on `ERROR_PATH_NOT_FOUND` (never walk from drive root `Q:\Users\...`).
2. **Unit-tested central W^X helper:** Every post-seal hook, detour, relocation, or patcher goes through `VirtualProtectFromApp(PAGE_READWRITE)` → write → `FlushInstructionCache` → `VirtualProtectFromApp(PAGE_EXECUTE_READ)`. Zero `PAGE_EXECUTE_READWRITE` anywhere; verify with a host unit test + grep gate in CI.
3. **Unit-tested 5,120 MiB memory clamp:** Clamp guest memory cleanly to Xbox's 5,120 MiB pool AND test BOTH `new_size < old_size` and `new_size == old_size` (equal-ceiling no-shrink) in host unit tests.
4. **Hardwired Xbox D3D12 (`SraKmd_arden`) guards:** Zero `CreateReservedResource`/`UpdateTileMappings` on buffers (use 32 MiB slabs), zero `GetCachedBlob()`, zero `CreatePipelineLibrary()`, `bSupportsLogicOp = false`, no 96-bit RGB32 textures, no constant-alpha blend factors, swapchain ≤ `3840×2160`, compute LDS ≤ 32 KiB, bounded 1.5–2s GPU fence waits.
5. **Zero I/O under mutexes & zero cross-thread GPU/copy deadlocks:** Snapshot under mutex, write/rename unlocked; present thread never runs guest copies; copy threads never wait on GPU thread.
6. **Auto-scan `D:\DevelopmentFiles` + USB** and validate folder writability before saving caches.

### Gate C — First-Try-Green GitHub Actions UWP CI Gate (Zero Wasted Runs)
*(Full 36-item catalog in `references/ci-uwp-failure-playbook.md` — includes lessons from `KytyPS5`, `gow3_xbox`, `XBSX2`, `dusklight-uwp`, `xbsx2-windows-dependencies`)*
1. Stage manifest strictly as **`AppxManifest.xml`** (strict XML order: `Identity`→`Properties`→`Dependencies`→`Resources`→`Applications`→`Capabilities`, `<rescap:Capability>` last).
2. Explicitly select **`...\x64\{makeappx,signtool}.exe`** (never blind `-Recurse`), find VS/`dumpbin` via `vswhere`, never pass `signtool /td` without `/tr`, and never let PowerShell pipes swallow `$LASTEXITCODE`.
3. Compile `/ZW` files as **C++17** (never C++20), define **`NOMINMAX`** + **`_CRT_SECURE_NO_WARNINGS`**, build Lua 5.1 with **`-DLUA_ANSI`**, guard ImGui `ShowWindow` + SDL3 HIDAPI `LoadLibraryA`, and use HLSL **`mad()`** (not `fma()`).
4. Pin standard actions (`@v4`), never spawn detached build shells in CI, strip duplicate PDBs/`.lib`s before `makeappx`, keep every release `.zip` strictly minimal (**ONLY** `.msix`/`.appx` + required `Dependencies` + `.cer` when needed; keep logs/PDBs in separate artifacts), `sleep` between release delete/create, and run Ninja with **`-k 0`** + local precheck BEFORE pushing.

---

## 70 Verified Live Xbox Series S/X Hardware Landmines

1. **C++/WinRT `CoreApplication::Run` stack fastfail:** Never pass a stack-allocated `winrt::implements` (`GameViewSource{}`) — always `winrt::make<T>()`. In C++/CX (`/ZW`), always annotate `WinMain` with `[Platform::MTAThread]`.
2. **D3D12MA v3 `pAdapter` & `SetResource(nullptr)` bugs:** `D3D12MA::CreateAllocator` requires non-null `pAdapter` (`IDXGIAdapter*`) or returns `E_INVALIDARG`. Never call `allocation->SetResource(nullptr)` when `ppvResource == nullptr`; use the two-reference pattern (`IID_PPV_ARGS(&raw)`). Fall back from `ALLOCATOR_FLAG_DEFAULT_POOLS_NOT_ZEROED` to `ALLOCATOR_FLAG_NONE`.
3. **Post-seal strict W^X write fault:** Once guest `.text` is sealed to `PAGE_EXECUTE_READ`, every post-load hook/relocation/patcher must unseal (`RW`) → write → `FlushInstructionCache` → reseal (`RX`).
4. **Xbox D3D12 driver (`umd12ddi_arden` / `SraKmd_arden`) traps:**
   - Never use `CreateReservedResource` + `UpdateTileMappings` on D3D12 buffers (use compact 32 MiB committed slabs + fence-deferred retirement; free replaced arenas).
   - Never call `ID3D12PipelineState::GetCachedBlob()` OR `CreatePipelineLibrary()` (both cause device removed).
   - Never create 96-bit RGB32 textures (widen to 128-bit), constant-alpha blend factors (`E_INVALIDARG`), swapchains > `3840×2160`, `bSupportsLogicOp = true`, or compute LDS > 32 KiB.
   - CPU-write small BC texture array layers (GPU copy bug); avoid D3D12 predication.
   - 64-lane waves & SM 6.4 helper lanes: mask 32-lane programs to their half-wave; exclude helper lanes from `S_WQM` `EXEC` words or waterfall loops hang the GPU.
   - Never wait `INFINITE` on GPU fences (1.5–2s timeout, check `GetDeviceRemovedReason()`, halt guest GPU on hang). Never treat `UINT64_MAX` as completed retirement.
   - `DXGI_ERROR_WAS_STILL_DRAWING` from `Present(1, DXGI_PRESENT_DO_NOT_WAIT)` is normal vsync pacing — never log as `gpu hung` or spam logs.
5. **No disk I/O under mutexes & no cross-thread GPU/copy deadlocks:** Snapshot under mutex, release, then write/rename. Present thread never runs guest copies; copy threads never wait on GPU thread.
6. **AppContainer `CreateDirectories` ancestor-walk trap:** Create leaf first; recurse to parent only on `ERROR_PATH_NOT_FOUND`.
7. **1 MiB UWP main-thread stack & zero-log silent boot death:** Heap-allocate large structs; open flushed `LocalState\<app>_boot.log` on line 1 with SEH + WinRT + C++ exception capture.
8. **`clang-cl` + Store CMake traps:** Never put UWP compile definitions only inside `elseif(MSVC)` (`clang-cl` enters `if(Clang)` first). Never pass `/experimental:c11atomics` to `clang-cl`. UCRT lacks POSIX 2-arg `mkdir` and `ftruncate`. Verify `VCRUNTIME140_APP.dll`.
9. **In-place MSIX/APPX upgrades (never wipe `LocalState`):** Auto-increment `Package.appxmanifest` `Version` (`0.1.${{ github.run_number }}.0`). Never regenerate a random `New-SelfSignedCertificate` per CI run; prefer GitHub Secrets, falling back to ONE committed Dev Mode test `.pfx` (OpenSSL PKCS#12 `-certpbe PBE-SHA1-3DES -keypbe PBE-SHA1-3DES -macalg sha1`, Code Signing EKU `1.3.6.1.5.5.7.3.3`).
10. **Branch hygiene:** Always fast-forward from the latest verified `arena/*` branch — never branch from stale `main`.
11. **Pre-clamped memory maps:** Guard shrink logic with `if (new_size < old_size)` and `it != map.end()` so equal-size console ceilings never assert.
12. **Compile-time D3D12 factory wiring guard:** `#if defined(<UWP_MACRO>) && !defined(<D3D12_MACRO>) #error ... #endif`.
13. **Xbox threading & audio timing:** Pin GPU thread to its own core (SMT sibling idle), guest threads at normal priority, GPU/interrupt threads above normal. For guest sleeps ≥ 2 OS ticks, sleep 1 tick early then yield. Queue Windows APC signals to a dispatcher thread instead of spawning threads in APC.
14. **Precompile ordering & ubershader caps:** Build largest pipelines first (and on idle GPU core) before gameplay; cap ubershader texgen/dual-src/early-depth permutations on Xbox.
15. **ATRAC9 & storage hygiene:** Pad split ATRAC9 decode buffers with 16 spare bytes; retry transient USB save writes for up to 2s; auto-discover `D:\DevelopmentFiles` in addition to USB.
16. **NEVER enable `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` / `DXGI_PRESENT_ALLOW_TEARING` on Xbox UWP `CoreWindow` swapchains (`P.T.Xbox` live Series S):** Toggling VSync OFF with tearing triggers instant `0x887A0005` → `0x887A0007` (`DXGI_ERROR_DEVICE_RESET`) on `SraKmd_arden`. Always return `false` from `TearingSupported()` on UWP and toggle VSync solely via `Present(sync_interval, 0)` (`1` vs `0`) without destroying/recreating the swapchain.
17. **SDL3 WASAPI deadlocks indefinitely on Xbox UWP — use native XAudio2 2.9 (`P.T.Xbox` live Series S):** `WASAPI_ProxyToManagementThread` waits unbounded on `task_complete_sem` even if inner activation waits are bounded. Always route Xbox UWP audio through native **XAudio2 2.9** (`xaudio2.lib`, opens in ~43 ms).
18. **Whole-console Xbox Series S lockup from uncapped guest threads, `cp-backlog`, & self-blocking watchdogs (`BloodborneXbox` live Series S):** Never expose 100% of logical cores to guest thread pools (`sched_getaffinity` / `SetThreadAffinityMask`). Reserve **2 OS/UI/Watchdog cores** (`Core 0` for `TIME_CRITICAL` lock-free watchdog + separate dead-man switch, `Core 1` for UI/Present), clamp guest threads to `<= 4` cores on Series S, cap `cp-backlog <= 2`, and NEVER call blocking USB `FlushFileBuffers` inside the watchdog thread itself (skip USB mirror during emergency exit).
19. **WinRT `FolderPicker` is unreliable on Xbox Dev Mode — use a built-in 10-foot USB Folder Browser:** Enumerate `E:\`, `D:\`, and `LocalState` directly with `FindFirstFileExFromAppW` / `CreateFile2FromAppW`, accept **ANY custom folder** chosen by the user (never enforce a rigid hardcoded directory name), and persist the selected path atomically in `LocalState`.
20. **Device Portal 0-byte / locked log downloads (`DemonSoulsXbox` live Series S):** Always open boot/runtime logs with `FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE` and flush per line so Device Portal can download them cleanly while the app is still running.
21. **`boost::icl::interval_set::size()` is byte cardinality, NOT interval count (`GR2TOXBOX` live Series S):** Calling `.size()` on a 2 GiB guest region returns `2,147,483,648` and triggers a 14 TB `std::bad_alloc`! Always use `.iterative_size()` or `separate_interval_set` / fixed arrays.
22. **DRED returns EMPTY (`0 command lists`) on `SraKmd_arden` AND adds 2–5% overhead (`jadyx` live Series X|S):** Keep DRED **OFF** by default (`dred=0`, opt-in only) and maintain your own lightweight 128-entry CPU submit ring (fence, PSO/shader hashes, ops) to diagnose `0x887A0006` (`DXGI_ERROR_DEVICE_HUNG`).
23. **Destroying D3D12 `Scheduler`/`Renderer` after `0x887A0006` crashes inside `umd12ddi_arden.dll+0x30363` (`jadyx` live Series X|S):** After a GPU hang or `DEVICE_REMOVED`, NEVER run normal D3D12 allocator/command-list destructors — flush logs and `TerminateProcess` cleanly! Also NEVER treat `GetCompletedValue() == UINT64_MAX` as completed retirement.
24. **`CreateCommittedResource` hitches (`438.7 ms` → `12.4 ms`, 35× faster with Placed Texture Pools) (`jadyx`):** Every `CreateCommittedResource` creates an implicit heap + residency. Use `CreatePlacedResource` inside 64 MiB DEFAULT pools (separating Normal vs RT/DS for Resource Heap Tier 1), collect retired ranges BEFORE growing new heaps, and allocate compact aligned heaps under `>4,600 MiB` memory pressure.
25. **Lazy RTV/DSV & special SRV creation (`-96.2%` CPU view hitch) (`jadyx`):** Only create RTV/DSV for attachment views (not shader-only views), and lazily materialize 3D-as-2D-array SRVs on first shader use (`68.3 ms` → `2.6 ms` for 724 views).
26. **Xbox D3D12 Sampler, InputLayout, & Command-List Reset traps (`jadyx` live Series X|S):**
    - Samplers MUST enforce `MaxLOD >= MinLOD` on Xbox Series.
    - Unaligned `RGBA8_UNORM` vertex attributes (e.g. offset 14) fail `CreateInputLayout` — split into two `RG8_UNORM` elements (offsets 14 & 16) without repacking buffers.
    - Graphics & Compute share `SetPipelineState` on a command list; centralize PSO tracking and clear BOTH PSO cache and `SetDescriptorHeaps` after every `CommandList->Reset()`.
27. **Mesa `spirv_to_dxil` NULL-deref (`spirv_to_dxil+0x403d`) & OOM NULL-deref (`util/ralloc.c`) (`jadyx`):** Mesa unconditionally dereferences `debug_options` and `logger` (always pass zero-initialized structs, NEVER `nullptr`), and under `<100 MiB` RAM headroom (`5045/5120 MiB`) `ralloc` returns `NULL` inside `CompilePipeline` — reclaim retired heaps BEFORE shader compilation!
28. **Pressing `B` on Xbox controller closes the entire UWP app unless `BackRequested` is handled (`TTT2-UWP`):** On Xbox UWP, `B` fires `SystemNavigationManager::BackRequested` and terminates the app if unhandled. Always register `SystemNavigationManager::GetForCurrentView().BackRequested([](auto&&, auto&& a){ a.Handled(true); })` on startup!
29. **`GetFinalPathNameByHandle()` returns empty string on Xbox UWP & AppContainer cannot inspect junctions above `LocalState` (`TTT2-UWP`):** Skip reparse-point/attribute checks on ancestor directories above `LOCALAPPDATA` (`Q:\Users\...`), and never rely on `GetFinalPathNameByHandle()` on Xbox.
30. **4 background shader warm-up workers starve gameplay on Xbox Dev Mode (`TTT2-UWP`):** Dev Mode exposes 4 physical cores / 8 threads; 4 warm-up workers drop games to 30 FPS even when frames are ready. During active gameplay, cap background shader/asset warm-up to **1 thread at `THREAD_PRIORITY_IDLE`**.
31. **`LocalState` (`Q:`) has limited free space — store large multi-hundred-MB caches on USB (`E:`) (`rpcs3-xbox`):** Put heavy shader/recompiled-code caches on the drive with the most free space (typically the user's USB drive `E:\`) with graceful fallback to `LocalState`.
32. **5 GB Memory-Pressure Survival Pattern (`Cemu-UWP`):** Under memory pressure: (a) evict cold textures, (b) split large uploads & submit early, (c) retry failed texture allocations after evicting cold textures, (d) throttle concurrent pipeline compiles near the limit, and (e) call `HeapCompact()` on the process heap.
33. **Reinstalls can reset App Mode (1 GB) vs Game Mode (5 GB) — enable global Dev Home toggle (`Tiramisu` / `rpcs3-xbox`):** Instruct users to turn ON `Settings → Dev Home → "Treat UWP apps as games by default"` once so reinstalled packages never silently revert to the 1 GB App Mode cap!
34. **Zero-VCLibs Static CRT Option (`TTT2-UWP`) & Native Xbox On-Screen Keyboard (`CoreTextEditContext` + `InputPane`):** Linking with static CRT (`/MT` + `/NODEFAULTLIB` + `WindowsApp.lib`) eliminates the `Microsoft.VCLibs.x64.14.00.appx` activation dependency completely; for text entry, use `CoreTextEditContext` + `InputPane` with an in-app controller keyboard fallback.
35. **`CoreWindow` ALWAYS lies `1920×1080` at 4K & 200% default UWP scaling breaks input (`PPSSPP`, `microsoft-ui-xaml#9231`):** Call `ApplicationViewScaling::TrySetDisableLayoutScaling(true)` on Xbox (`Windows.Xbox`) and query `HdmiDisplayInformation::GetCurrentDisplayMode()` for true 4K output resolution.
36. **`WebView2` on Xbox UWP NEVER receives Gamepad API input (`WebView2Feedback#4366`, `Cartridge`):** Any WebView2-based UWP shell must poll `Windows.Gaming.Input.Gamepad` natively in C++ and forward state to JS at 60 Hz.
37. **Fastmem section aliasing double-counts against Xbox's 5,120 MiB commit limit (`jadyx` live Series X|S):** Full 4 GiB section-aliased fastmem hits `ERROR_NOT_ENOUGH_MEMORY` above ~0.5 GiB DRAM on Series; prefer private demand-commit or clean page-table JIT on Xbox UWP.
38. **Every tiny `CreateCommittedResource` wastes at least 64 KiB (`jadyx`):** Never allocate thousands of 256 B – 4 KiB buffers/textures as committed resources on Xbox D3D12 — sub-allocate from shared pools/rings or `CreatePlacedResource`.
39. **Crash-handler re-entrancy & RSP stack-bounds guard (`Cemu-UWP` / `Eden-UWP`):** Guard SEH/VEH crash loggers with an atomic re-entrancy flag and ONLY scan the stack when `RSP` lies within the thread's TEB stack bounds (prevents recursive crash-in-crash that wipes the log).
40. **Clamp shader precompiler threads to `<= 2` on Xbox (`Dolphin` `XboxUberShaderWorkarounds.cpp`):** Never spawn `hardware_concurrency()` shader compiler threads on Xbox UWP — clamping `MAX_COMPILER_THREADS = 2` prevents overwhelming `SraKmd_arden`.
41. **Call `IDXGIDevice3::Trim()` AND `IXAudio2::StopEngine()` on `Suspending` (`Resuming` -> `StartEngine()`):** Failing to `Trim()` before completing the PLM `Suspending` deferral causes Xbox OS to terminate the app instead of suspending cleanly; stopping/restarting XAudio2 prevents post-Guide audio glitches/hangs.
42. **`R11G11B10_FLOAT` HDR target `NaN`/`Inf` bloom corruption (`jadyx`):** Unsanitized `NaN`/`Inf` outputs written to `R11G11B10_FLOAT` HDR targets spread black/white boxes across the entire screen during post-processing — clamp/sanitize shader outputs (`isfinite`).
43. **D3D12 has zero native `ASTC` support — decode on GPU compute to `BC3` (`jadyx`):** CPU-decoding ASTC to `RGBA8` causes huge frame hitches and 4× VRAM bloat under Xbox's 5,120 MiB ceiling; transcode ASTC on GPU compute straight to `BC3`.
44. **Never bundle >4 GB inside MSIX (`osslsigncode` limit) & NEVER auto-rescan USB on a 30s timer (`Tiramisu`):** `osslsigncode` fails above 4 GB (keep game dumps on USB/`LocalState`), and background 30s USB rescans freeze the launcher — rescan ONLY on startup or explicit `[X] Rescan`.
45. **Use `LoadPackagedLibrary(L"...", 0)` for bundled DLLs (`dxil.dll`, `spirv_to_dxil.dll`, `vulkan_dzn.dll`):** Standard desktop `LoadLibraryEx` search paths fail inside Xbox AppContainer; `LoadPackagedLibrary` loads package-root DLLs reliably and passes UWP import audits.
46. **In-App Canary Heap Guard (`rpcs3-xbox` `uwp_heap_guard.cpp`):** Since Xbox Dev Mode has no Page Heap or reliable debugger, test builds can wrap `operator new/delete` with a 48-byte magic header + 16-byte `0xA5` tail canary to catch heap corruption at the exact culprit's `delete` and write exe-relative stack offsets to `LocalState/heap_guard.log`.
47. **Live D3D12 Object & UMA Memory Accountant (`rpcs3-xbox` `uwp_d3d12_watch.cpp`):** Because Xbox D3D12 allocations share the 5 GB UMA pool and appear only as anonymous private memory in `VirtualQuery`, instrumenting D3D12 resource/heap/PSO/descriptor/command-allocator creation gives instant leak & VRAM visibility inside the Debug Menu without PIX.
48. **`GetModuleHandle` is forbidden in UWP — walk `PEB->Ldr->InMemoryOrderModuleList` (`rpcs3-xbox` `uwp_lazyresolve.c`):** For optional runtime lookups of already-loaded DLLs (with `kernelbase.dll` fallback), walking the PEB loader list avoids forbidden desktop imports.
49. **Zero-PC On-Console GitHub Updater + Phone QR LAN Handoff (`Tiramisu`):** Apps can check GitHub Releases directly on Xbox, download the new `.msix` + `.cer` to `LocalState\update\`, and display a QR code to `http://<xbox-ip>:<port>/update` so phone-only users grab and sideload via Device Portal in seconds.
50. **sRGB RTV View on `R8G8B8A8_UNORM` `CoreWindow` Backbuffers + `ResizeTarget(0, 0)` Guard (`Tiramisu`):** Flip-model `CoreWindow` swapchains require `UNORM` buffer format, so create a `DXGI_FORMAT_R8G8B8A8_UNORM_SRGB` RTV view when blitting linear-to-sRGB to prevent washed-out gamma; also ignore `ResizeTarget(0, 0)` so zero-sized calls never collapse the viewport.
51. **Mesa 26.2.5 Dozen (`vulkan_dzn.dll`) Xbox GPU Patch Checklist (`nirally/Vitox`):** Porting Vulkan engines via Mesa Dozen onto `SraKmd_arden` requires explicit handling for four Xbox GPU quirks: 16-bit shader precision, aligned vertex inputs (repack unaligned vertex streams before D3D12 IA), depth-surface handling, and PSO compatibility.
52. **Offline Stateful D3D12 COM Mock + Automated Log-Signature Triage (`xanstomper/Tiramisu`):** Running a lightweight stateful COM mock on Linux catches D3D12 recording/state bugs in seconds without console access, and matching known crash/stall signatures automatically speeds up phone-to-Xbox log triage.
53. **Edge-Triggered Controller Debounce on Screen Transitions (`skitzellez/xemu-uwp` `ea117ae` + live `BloodborneXbox`):** Pressing `A` to open a dialog/browser will immediately confirm/close the newly opened screen on Frame 1 unless UI navigation uses strict rising-edge detection (`now && !prev`) and **latches held buttons (`prev = current_held`, NEVER `prev = 0`!)** on every screen/tab transition — setting `prev = 0` does the exact opposite and re-triggers held `LB`/`RB` at 60 Hz! Add a `150–160 ms` cooldown on `LB`/`RB` tab switches.
54. **Non-Overlapping HUD Zones (`nirally/Vitox`):** Pin save/trophy/status notifications to top-left while keeping FPS/RAM/CPU telemetry in top-right so notifications never cover performance stats.
55. **Explicit HLE Import / NID Gating (`nirally/Vitox`):** Never silently ignore unimplemented guest console imports (PS3/PS4/Vita NIDs) — route through an explicit dispatch table that logs the exact missing symbol and fails cleanly instead of causing silent downstream memory corruption.
56. **DirectWrite `0x8007067D` (`ERROR_CROSS_PARTITION_VIOLATION`) on Packaged Fonts (live `DemonSoulsXbox`):** Passing a raw file path to a custom `IDWriteFontFileLoader` causes DirectWrite to reopen the TTF from outside the AppContainer partition during `EndDraw()`, failing with `0x8007067D`. Load packaged TTFs via `CreateFile2FromAppW` into **in-memory `IDWriteFontFileStream` buffers** and use an isolated `IDWriteFactory2` local-only font fallback.
57. **Never Hold `gpu_mutex` Across Disk I/O or PSO Compilation + Keep Watchdog ≤3.5s (live `BloodborneXbox`):** Holding `gpu_mutex` during 200+ MiB shader-cache reads or `Create*PipelineState` starves `Present()` for >3.5s and trips the watchdog, while raising the watchdog to 10s lets Xbox Dev Mode hard-freeze the console before recovery. Release `gpu_mutex` around file I/O and thread-safe PSO creation, return immediately if `Present()`'s `try_lock_for(25ms)` fails (NEVER touch `command_list_`/`EndFrame()` unlocked!), and keep the hard watchdog ≤3,500 ms.
58. **D3D12 ImGui Multi-Frame VB/IB Ring Buffering & Per-Cmd `ImTextureID` Binding (live `GR2TOXBOX`):** With 3 frames in flight, sharing a single upload vertex/index buffer causes stretched diagonal triangle spikes across the UI (CPU overwrites vertices while the GPU rasterizes frame N-1) — always allocate 3 per-frame VB/IB slices gated by frame fences. Also bind every `ImDrawCmd`'s actual `GetTexID()` SRV slot (not slot 0 / font atlas), otherwise background key art (`pic1.png`) and Kenney button icons render as the giant ImGui font atlas!
59. **`AddVectoredExceptionHandler` Returns `NULL` in UWP AppContainer (live `DemonSoulsXbox`):** Never treat `AddVectoredExceptionHandler == NULL` as a fatal boot error on Xbox UWP. For fixed-RAM consoles (e.g., PS3's 512 MiB RAM), reserve the virtual window with `VirtualAllocFromApp(..., MEM_RESERVE, PAGE_NOACCESS)` and explicitly `MEM_COMMIT` active regions in ≤64 MiB RW chunks instead of relying on demand-commit VEH faults.
60. **Shared `stdout` + `stderr` Runtime Log Handle (`win32=32` `ERROR_SHARING_VIOLATION`, live `DemonSoulsXbox`):** Opening the same `LocalState\runtime.log` twice for `stdout` and `stderr` fails with `win32=32`. Open ONE `CreateFile2FromAppW` handle with `FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE` (bootstrapping missing UWP console streams against `NUL` first), then duplicate that single fd into both `stdout` and `stderr` via `_dup2`.
61. **Native XAudio2 2.9 Static Link + `CoInitializeEx(COINIT_MULTITHREADED)` on Worker Threads (live `P.T.Xbox` & `DemonSoulsXbox`):** Never dynamically `LoadLibrary("xaudio2_9.dll")` on Xbox UWP (fails silently in AppContainer). Link directly against Windows SDK `xaudio2.lib`, call `CoInitializeEx(nullptr, COINIT_MULTITHREADED)` on any background thread before `XAudio2Create`, and call `StopEngine()`/`StartEngine()` on PLM Suspend/Resume.
62. **Never Call `ExecuteCommandLists()` Per 4-Byte / 8-Byte Upload Write (`SraKmd_arden` WDDM Storm, live `BloodborneXbox`):** Calling `ExecuteCommandLists()` + `Signal()` for every 4-byte/8-byte GPU label/memory write floods the DIRECT queue with thousands of `DxgkDdiSubmitCommand` IOCTLs/sec, forcing GPU pipeline drains and per-submission `COMMON` state decay and causing 200+ ms `Present()` spikes. Coalesce micro-writes into the open command list and return `SubmittedValue()` (so waiters wait on `SubmittedValue() + 1` and flush only on `FenceWait`, `Dispatch`, `Draw`, `Present`, or batch cap).
63. **Async Ring-Buffered USB Logging & Event-Cached `Gamepad::Gamepads` on Xbox UWP ASTA (live `BloodborneXbox` + Microsoft Learn):** Never call synchronous `FlushFileBuffers()` to a USB stick (`E:\`) on every runtime log line while the game streams assets from the same USB stick, and never poll `Gamepad::Gamepads()` or `MemoryManager::AppMemoryUsage()` every frame on the `CoreWindow` ASTA thread. Drain runtime logs asynchronously on a low-priority background thread (flushing immediately on errors/crashes), cache `Gamepad` instances via `GamepadAdded`/`GamepadRemoved`, pin all `std::thread` workers off OS/UI cores `0–1`, and track lock-free `ui_loop_phase` around every UI loop step.
64. **64 KiB VEH Demand-Commit for >4 GiB PS4/PS5 Direct Memory + `ProtectHost` & Base-Address Traps (live `GR2TOXBOX` `48fd0ae`/`d7ab318`/`e21a7ae`):** When a PS4/PS5 title allocates `>4 GiB` direct memory (e.g., Gravity Rush 2's `4,454 MiB`) inside Xbox Series S's `5,120 MiB` cap, keep the base virtual layout (`5,056 MiB`) as `MEM_RESERVE`, eagerly commit only small ranges (`≤ 4 MiB`), and demand-commit larger ranges on first touch in **64 KiB chunks** via an allocation-free `DemandCommitTable` inside a Vectored Exception Handler (`VirtualAllocFromApp`). Resolve `AddVectoredExceptionHandler` from `KernelBase.dll` using official `WindowsApp.lib` APIs ONLY (`VirtualQuery(&VirtualQuery, &mbi, sizeof(mbi))` → `mbi.AllocationBase` + `GetProcAddress` via `api-ms-win-core-libraryloader-l1-2-0.dll`) so desktop `kernel32.dll` is never imported. **Two live traps caught on Series S:** (a) calling `VirtualProtectFromApp` (`ProtectHost`) on an uncommitted ELF/PRX segment (e.g., `eboot.bin` `.data`) fails with `ERROR_INVALID_ADDRESS` unless `ProtectHost` commits or updates the demand-commit table first; (b) using a 64 GiB `USER_MIN` (`0x1000000000ULL`) as the demand-commit lower bound silently excludes PS4 pools at `0x200000000..0x500000000` (causing eager commit + OOM) — use the actual early guest base (`0x100000000ULL`).
65. **D3D11On12 Overlay First-Frame `PRESENT → RENDER_TARGET` Barrier & Text-Free Frame 1 (live `DemonSoulsXbox` `19fc65d`):** Wrapping a D3D12 swapchain backbuffer for D3D11On12/D2D/DWrite with `InState = PRESENT` and `OutState = PRESENT` triggers silent draw failure or device loss on Xbox Series S. Explicitly transition `PRESENT → RENDER_TARGET` before D3D11On12 acquisition (returning to `PRESENT` on release), protect allocator reuse and Overlay→Game handoff with per-buffer fences, resync `GetCurrentBackBufferIndex()` after overlay teardown and at each frame start, render **Frame 1 text-free** (beating the activation watchdog), disable system-font fallback, and load packaged `.ttf` fonts via `FromApp`-backed DirectWrite memory streams and scan USB/drives only *after* Frame 1 succeeds.
66. **Emergency Crash / GPU-Hang USB Mirror Blindspot & Per-Process Log Rotation (live `BloodborneXbox` `8e86447` & `DemonSoulsXbox` `465f99b`):** Even with an async 256 KiB ring-buffered logger (#63), if `EmergencyExitOnGpuHang` drains only to `LocalState` without writing to the USB mirror (`LogEmergencyWriteMirror`), or if `LastChanceFilter` resolves helpers from `kernel32.dll` instead of `KernelBase.dll`, a hard freeze/TDR leaves the USB log abruptly truncated on the last line with zero diagnosis. Always drain the async ring to BOTH `LocalState` and a bounded emergency USB mirror write on GPU hang/crash, resolve `KernelBase.dll` via `VirtualQuery(&VirtualQuery, ...)`, and rotate startup logs (`boot.log → boot_prev.log`, `runtime.log → runtime_prev.log`) once at process startup via `FromApp` APIs (never on resume or export).
67. **Static PS3/Cell Recompilation (`ps3recomp`) on Xbox UWP — SPU Enablement & `musttail` (`DemonSoulsXbox` `465f99b`):** Static recompilation fits Xbox UWP cleanly (zero JIT/W^X, PS3's `512 MiB` RAM fits easily inside `5,120 MiB`), but building with `-DPORT_ENABLE_SPU=OFF` blocks SPU-heavy titles (audio, physics, RSX command dispatch). Wire BOTH PPU (`ppu_loader.py` → `ppu_lifter.py`) AND SPU (`build_spu_workloads.py --merge-chunks --constructor` + `spu_dispatch_mt.c` compiled with `clang-cl` `musttail` + `DS_AVX2=ON` for Zen 2) alongside `SPU_INTERP_UNLIFTED=1` fallback, bundle `d3dcompiler_47.dll` in the MSIX root if the RSX D3D12 backend calls `D3DCompile` at runtime, and target native `30 FPS` first (`DES_FPS=30`).
68. **Vendored D3D12 Backend `GetCompletedValue() == UINT64_MAX` Trap (`DemonSoulsXbox` `rsx_d3d12_backend.c`):** Vendored upstream D3D12 renderers frequently check `GetCompletedValue(fence) < fence_value` without checking `completed == UINT64_MAX`. Because `UINT64_MAX < fence_value` is `false`, a real Xbox TDR / `DEVICE_REMOVED` is silently misclassified as "GPU finished!" instead of logging `GetDeviceRemovedReason()` and halting. Audit every `GetCompletedValue()` call in vendored renderers too, not only the UWP shell.
69. **Unintended MSIX Bloat From Bundled AI/Voice Models & Unused CJK Fonts (`P.T.Xbox` `1.1.47.0` — 283 MB MSIX audit):** Always inspect the packed `.msix` (`unzip -l *.msix | sort -k1 -n -r | head -15`). A 283 MB MSIX that looked like `.pdb` bloat actually contained **250 MB (80%) of two redundant Whisper voice models** (`ggml-small.en-q5_1.bin` 190 MB + `ggml-base.en-q5_1.bin` 60 MB) plus 18 MB of `NotoSansSC.ttf` while the `.exe` was only 14 MB. Ship at most ONE quantized voice model (or load optional models from `D:\DevelopmentFiles` / USB on demand) and strip unused CJK fonts so Device Portal sideloads stay fast.
70. **Launcher `TickLauncher()` 3-State Enum (`GR2TOXBOX` `6ca5242`):** Never return a single `bool` (`false` = exit) from a UWP launcher tick loop for both "user pressed Launch" and "user/OS requested Stop" — pressing A on Home or Safe Mode will cleanly exit the process instead of entering scene attachment / guest boot. Always return an explicit 3-state enum (`Continue`, `LaunchRequested`, `Stopped`) and unit-test both Home and Safe Mode launch paths.


## P.T.Xbox-specific lesson 1 — Adapter enumeration on the console GPU (`SraKmd_arden` reports 128 MiB, not a desktop GPU)

**Symptom (verified on Xbox Series S, build `2bcd9bc`):** `pt_boot.log` reaches `app.renderer.Init`, then
`DeviceImpl::Init bridge_.Create failed: no hardware adapter has a DirectX 12 device at feature level 0xb000` after 6 ms.

- The console GPU **does** support D3D12 FL 11_0 (`0xb000`) and SM 6.4; what differs from a desktop card is `DXGI_ADAPTER_DESC1`:
  `DedicatedVideoMemory` ≈ **128 MiB** (UMA — the real budget is `SharedSystemMemory`, unlocked to 5,120 MiB by
  `expandedResources`), and no desktop-only features (DXR, SM 6.5+, mesh shaders, enhanced barriers, LogicOp).
- **Never** filter adapters by `DedicatedVideoMemory`/VRAM minimums, `VendorId == 0x1414`, or desktop capability tiers.
  Skip only `DXGI_ADAPTER_FLAG_SOFTWARE` and the exact Microsoft Basic Render Driver pair (`0x1414:0x008c`).
- `EnumAdapterByGpuPreference` is not a reliable oracle under UWP on Xbox: run a plain `CreateDXGIFactory2(0, ...)` +
  `EnumAdapters1` walk as a **second pass**, then `D3D12CreateDevice(nullptr, ...)` on the default adapter as the last resort
  (devices are per-adapter singletons, so this cannot double-create).
- Log **every** enumerated adapter (`idx`, source, `Description`, `VendorId`, `DeviceId`, `SubSysId`, `Revision`,
  `DedicatedVideoMemory`, `SharedSystemMemory`, `DedicatedSystemMemory`, `Flags`, `LUID`) plus the exact
  `D3D12CreateDevice` `HRESULT` and verdict (`selected`/`skipped`) into `LocalState\pt_boot.log`. A rejected adapter that leaves
  no trace costs a full hardware round trip.
- Keep `D3D_FEATURE_LEVEL_11_0` as the minimum: it is the lowest level `D3D12CreateDevice` accepts and it refuses nothing the
  console can run (the device keeps the adapter's own highest level; query extras with `CheckFeatureSupport`).

## P.T.Xbox-specific lesson 2 — ImGui's D3D12 backend fails *lazily*, and its asserts are no-ops in Release

**Symptom (verified on Xbox Series S, build `f921ef8`):** `pt_boot.log` ends at
`boot: audio devices 0.079 s (driver wasapi)`, then `~100 ms` later the app dies with
`SEH exception code=0xc0000005`, `RIP` inside the module. Audio is *not* the culprit: `devices::Start` is
synchronous on UWP and the actual playback device is opened much later, on the game loop's
`audio_device_pending` frame. The crash lands in the **first bootstrap status frame** — the first time
ImGui and its D3D12 backend actually draw.

Two compounding defects in `imgui_impl_dx12.cpp` (upstream, all versions through 1.92.x):

1. `ImGui_ImplDX12_NewFrame()` calls `ImGui_ImplDX12_CreateDeviceObjects()` on the **first frame**, not at
   `Init()`. Its factory line is
   `::CreateDXGIFactory1(IID_PPV_ARGS(&bd->pdxgiFactory)); IM_ASSERT(hr == S_OK);`
   and the *very next* statement calls `bd->pdxgiFactory->CheckFeatureSupport(...)`. A failed factory is a
   null dereference (read at a small offset ⇒ `0xC0000005`). Create DXGI factories with
   `CreateDXGIFactory2(0, ...)` on UWP — that is what the engine's own device code does, and it works.
2. Every later failure (root signature, PSO, command allocator/list, fence, event) only `IM_ASSERT`s.
   `IM_ASSERT` compiles to nothing in Release, so `CreateDeviceObjects()` returns `true` with
   `pTexCmdAllocator`/`pTexCmdList` still **null**. The first font-atlas upload is then
   `bd->pTexCmdAllocator->Reset()` — another `0xC0000005`, and the one that matches the observed timing.

Fixes applied in `tools/dx12/patch_imgui_dx12_uwp.py` (generates the UWP copy at configure time):
convert all 13 failure sites to logged `return false`, add `deviceObjectsFailed`, and make
`RenderDrawData()` a no-op when the backend is half-initialized. `d3d12_imgui.cpp` reads the new
`ImGui_ImplDX12_UwpDeviceObjectsState()` / `LastFailure()` / `LastFailureHr()` exports and logs the exact
failing step to `pt_boot.log`.

**General rules:** never treat a third-party backend's `Init()` success as proof that its device objects
exist when creation is lazy; never rely on `IM_ASSERT` for control flow in a Release Xbox build (it is
compiled out — a "checked" failure becomes a null dereference); `extern "C"` exports referenced from
another TU must live **outside** any unnamed namespace or they get internal linkage.

**Related (same class of bug, also patched):** `imgui_impl_sdl3.cpp`'s `ImGui_ImplSDL3_ProcessEvent()`
asserts `bd != nullptr` and then dereferences `bd->WantUpdateMonitors` / `bd->WantUpdateGamepadsList`
**before** any real null check. `tools/dx12/patch_imgui_sdl3_uwp.py` turns that into a genuine early
`return false`; `cmake/Dependencies.cmake` compiles the hardened copy for `PT_XBOX_UWP` only.

**Crash triage:** the SEH filter now logs `RVA = RIP - GetModuleHandleW(nullptr)`, the faulting address,
and `access=read|write|execute`, plus the `pt::uwp::LastStep()` breadcrumb. With the **separate**
`P.T.Xbox-UWP-x64-symbols` artifact (PDBs, never inside the sideload ZIP) an RVA maps straight to a line.

## P.T.Xbox-specific lesson 3 — A silently-blank ImGui screen: the lazy backend is never given a frame

**Symptom (verified on Xbox Series S, build `47760411341`):** zero crashes and a locked 60.0 FPS for
150 s, but the TV stayed solid black. `pt_boot.log` showed `first bootstrap status frame ... enter`,
`bootstrap status frame presented enter`, then nothing. No crash, no error, no UI.

**Cause:** the bootstrap status loop called `ImGui_ImplSDL3_NewFrame()` but never
`app.renderer.ImGuiNewFrame()`. The D3D12 backend creates its root signatures, PSOs, font texture
and texture-upload command list inside `ImGui_ImplDX12_NewFrame()` → `CreateDeviceObjects()`, which
runs **lazily on the first NewFrame**. Without that call `pPipelineStateLinear` stays null and
`ImGui_ImplDX12_RenderDrawData()` returns immediately on every frame: 60 FPS of nothing.

The landmine-17 hardening turned a hard crash into this silent no-op — better, but still invisible.
**A guard that prevents a crash must also report itself.** Hence the paired diagnostics added here:
the frame-1 dump logs `DisplaySize`, `CmdLists`, `Vtx`, `Idx`, `device_objects_state`,
`last_failure`, and the HRESULT unconditionally.

**Rules:**
- Every place that draws ImGui must call `Renderer::ImGuiNewFrame()` before `ImGui::NewFrame()`.
  There are three such sites; a new one that forgets it renders a black screen with no error.
- A pure-black clear is indistinguishable from "nothing is being presented". The pre-game bootstrap
  loop sets `Renderer::SetBootstrapClear(true)`, which clears to `ThemeTokens::background`
  (`#0E0D0C`-ish warm slate) instead of black, and is switched back off before gameplay.
- If a "keep it safe" early-return hides real work, log the reason once — otherwise the next hardware
  report is a black screen with a clean 60 FPS and no way to tell why.

## P.T.Xbox-specific lesson 4 — A bootstrap asset scan that waits silently for minutes

**Symptom (same run):** `BootstrapGameAssets` produced no log lines for 150 s.

**Cause:** scan progress was written only into the mutex-protected `BootstrapProgress` struct that
the status screen reads. With no game files present the scan simply found nothing, returned a failure
result, and the loop retried every 3 s — forever, invisibly.

**Fixes:** every probe now writes to `pt_boot.log` (`bootstrap scan: start; LocalState=...`,
per-candidate `found/no game files in ...`, per-drive `scanned drive ...`, per-file
`copy ok/FAILED <name> <MB> in <s>`, and a terminal `NOTHING FOUND - waiting for the user to
upload ...`). Automatic rescan backs off 3 s → 15 s, and a 20 s heartbeat logs the live stage so
"nothing in the log" is never ambiguous again.

**Also fixed:** `D:\DevelopmentFiles` — the Xbox Device Portal "Development Files" location that
Gate B requires — was never searched. It is now probed per drive (before the plain drive roots) for
both pre-extracted `game` folders and `.pkg` packages; it is the most likely place a package is
dropped instead of `LocalState`.

## P.T.Xbox-specific lesson 5 — `audio: opening playback` hangs the process (unbounded WinRT WASAPI wait)

**Symptom (verified on Xbox Series S, build `81d4c48`):** after the entire game loaded and
`run: game loop enter`, the log stopped dead at

```
audio: playback devices: 'Digital Output (Virtual Audio Device)' (2 ch, system default)
audio: opening playback (surround requested: false, preferred channels: 2)
```

No fault, no exception, no further output — the process was alive but wedged.

**Cause.** SDL3's WinRT audio backend activates endpoints with `ActivateAudioInterfaceAsync` and
then blocks on a semaphore with **no timeout**:

```cpp
void SDL_WasapiActivationHandler::WaitForCompletion() {
    SDL_WaitSemaphore(completion_semaphore);   // forever
}
handler.Get()->WaitForCompletion();            // called on the management thread
```

The caller is the `SDLWASAPIMgmt` thread while the game's main thread is blocked inside
`SDL_OpenAudioDevice()`. On Xbox, `ActivateAudioInterfaceAsync` does not reliably complete for
playback endpoints, so the callback never fires and *both* threads wait forever. The same
unbounded wait exists in `SDL_WasapiDeviceEventHandler::WaitForCompletion` (enumeration).

**Fix.** `tools/dx12/patch_sdl3_uwp_audio.py` (applied to the vendored SDL at configure time)
bounds all three waits: activation 5 s, enumeration 2 s. A timeout makes
`SDL_OpenAudioDevice()` return 0 with `SDL_SetError`, which the port already handles by logging
"no playback device, offline rendering only" and continuing without sound. `audio_engine.cpp` now
also logs how long each device open took, so a near-miss is visible as a duration.

**Bounding the wait is only half the fix.** Two follow-on hazards, both of which turn a hang into
a crash *or* leave the failure unobservable:

1. **Do not destroy the semaphore on a timeout.** On timeout the WinRT callback is still queued,
   and `ActivateCompleted` will call `SDL_SignalSemaphore(completion_semaphore)` on another
   thread. Freeing it in the timeout path is a use-after-free on the console. The patch only
   destroys and NULLs the semaphore when the wait actually completed; a timed-out handler leaks
   one semaphore per failed activation, which is the correct trade.
2. **Do not read the async result after a timeout.** `async->GetActivateResult(...)` on an
   operation that has not finished reads a half-built client. The patch returns
   `SDL_SetError(...)` immediately, so `SDL_OpenAudioDevice()` fails and the port falls back to
   offline rendering.

The failure is also made *visible*: `audio_engine.cpp` logs the open duration, so a near-miss
appears as a multi-second gap instead of silence. With `surround == false` the probe order is
`{2, 0, 0}` -- one attempt, so the worst case is a single bounded wait, not a slow cascade.

**Rule:** any blocking wait on a console is a hang waiting to happen. Bound it, make the failure
path degrade to silence rather than stopping the process, and never free the primitive a late
callback will signal.

## P.T.Xbox-specific lesson 6 — Blank 13 px ImGui UI, missing controller input, and a scanner that never looked deep

**Symptom (from the TV screenshot of `81d4c48`):** a tiny 13 px bitmap font with `?` where
em-dashes should be, one huge empty dark box, no controller buttons, and a 15 s rescan loop that
never let the user choose a folder. Drives were only probed at their roots.

**Fixes and current Xbox UI rules:**
- **Font:** load the bundled Source Sans 3 body font before the first ImGui atlas build, with Cinzel
  for display headings and Source Code Pro reserved for paths/logs. Keep the Noto Sans fallback
  where present and finally fall back to `AddFontDefault()`. Use ASCII-only bootstrap text so a
  missing font can never turn punctuation into `?`.
- **Depth:** `ScanForGameData(depth)` walks LocalState, every drive, and every
  `<drive>\DevelopmentFiles` up to 3 levels, so `E:\PT`, `E:\XStation\...` and
  `D:\DevelopmentFiles\<anything>` are found without copying 1.3 GB into `LocalState\game`.
  `BootstrapGameAssets` falls back to it when the shallow anchors miss.
- **Persisted choice:** save the selected game-data path as `game_dir=` in the `[xbox]` section of
  `pt.ini` (other sections are copied through untouched) and honour it on the next boot. Selection
  is based on game-file validation, never a required folder name.
- **Built-in browser (no WinRT `FolderPicker`):** Xbox Dev Mode's brokered picker is unreliable.
  Enumerate LocalState and removable-storage roots (at minimum `D:\\` and `E:\\`) directly with
  `FindFirstFileExFromAppW` through the AppContainer-safe filesystem helper. Let the player browse
  any custom directory, show game-data validation badges and per-root free space, and persist the
  selected path atomically. Keep auto-discovery as a fallback, not as the only way to choose data.
- **10-foot layout:** use the 5% TV safe area, large rows, generous card/button padding, a readable
  status area, and high-contrast text. Use the bundled CC0 Xbox Series Double prompt sprites
  (`A/B/X/Y`, `LB/RB`, D-pad, `View/Menu`, `LS/RS`) without stretching pill-shaped prompts. Keep
  exactly one unified bottom controller-hint bar rather than repeating hints inside cards.
- **Actions:** show `(A) Open`, `(Y) Select folder`, `(B) Back`, and a refresh action in the browser;
  preserve `(A) Browse`, `(X) Rescan`, and an explicit `Exit` menu item on Home. B returns from the
  browser/settings/diagnostics pages and never exits directly from Home. Gamepad and keyboard
  navigation must both work.

## P.T.Xbox-specific lesson 7 — Bounding the waits inside the management thread is not enough (XAudio2 replaces WASAPI)

**Symptom (verified on Xbox Series S, build `5d249ba`):** the game loaded completely and entered
`run: game loop enter`, then sat in `audio: opening playback` for **three full minutes** until the
player quit. Neither `audio: opened in N ms` nor `audio: no playback device` ever printed.

That last detail is the diagnosis. §20 bounded the *activation* wait inside SDL's WASAPI management
thread, and the run still hung — so the wedge was never only there:

```c
if (wait_on_result) {
    SDL_WaitSemaphore(pending->task_complete_sem);   // SDL_wasapi.c, no timeout
```

`SDL_OpenAudioDevice` runs on the **game** thread and blocks in `WASAPI_ProxyToManagementThread`
waiting for a task-completion semaphore. If the management thread cannot finish the task — because
`ActivateAudioInterfaceAsync` never completes for playback endpoints on the console — the game
thread waits for ever. Bounding the inner wait changes nothing about the outer one, and neither
wait can be rescued without rewriting SDL's WinRT audio backend. `SDL_WasapiDeviceEventHandler`
(enumeration, used by `SDL_GetAudioPlaybackDevices`) has the same unbounded shape.

**Fix: stop using SDL audio on Xbox.** `engine/audio/uwp_audio_xaudio2.cpp` implements the playback
path on **XAudio2 2.9**, the console's own in-process mixer:

- `XAudio2Create` -> `CreateMasteringVoice` (48 kHz, stereo, `AudioCategory_GameEffects`) ->
  `CreateSourceVoice` (48 kHz, 2 ch, IEEE float — the renderer's own format, so there is no
  conversion stage).
- A 3-slot ring, **two buffers queued before `Start`**. This part is load-bearing: XAudio2 only
  signals `OnBufferEnd` for a buffer that actually finished, so a single-buffer ring starves after
  one ~10 ms period and then plays silence for ever. A host simulation of the ring (300 mixer
  ticks) confirms 151 refills per buffer with no starvation and no double submit.
- `#ifdef PT_XBOX_UWP` returns from `AudioOutput::Open` on **both** the success and the failure
  path, so SDL's endpoint enumeration, `SDL_OpenAudioDevice` and WASAPI_ProxyToManagementThread are
  unreachable on the console. `StartAudioHere` also no longer calls
  `SDL_InitSubSystem(SDL_INIT_AUDIO)`, so the management thread is never even spawned.
- `Poll()` is a no-op on UWP: hotplug polling would call `SDL_GetAudioPlaybackDevices`, i.e. the
  other unbounded wait.
- Every failure (`XAudio2Create`, `CreateMasteringVoice`, `CreateSourceVoice`, `Start`,
  `SubmitSourceBuffer`, `OnVoiceError`) logs its `HRESULT` by name and returns `false`, which
  `SoundSystem::OpenDevice` already turns into "no playback device, offline rendering only".

**Rule:** when a third-party backend deadlocks, bounding its internal waits is not a fix — the
unbounded wait is often on *your* side of the call. Verify by asking what the caller blocks on.
Rule out the hang locally with a host simulation of the algorithm before spending a hardware trip.

**Breadcrumbs that survive a hang.** `pt.log` is written with `fflush` per line, but the
`pt_boot.log` mirror only relays Warn/Error. `uwp::BootLog` opens, writes and closes per call, so it
survives any later hang. Builds now write `audio init: begin`, `audio init: done -- ready=..`,
`audio: xaudio2: ...` step lines, and `gameplay frame 1/2/3 presented` for the first three presents.

## P.T.Xbox-specific lesson 8 — `<xaudio2.h>` is APP-partition, but it drags in the desktop COM surface

Adding the XAudio2 backend passed compilation and then failed the AppContainer audit:

```
Disallowed import symbol 'LoadLibraryExW' (from 'api-ms-win-core-libraryloader-l1-2-0.dll')
```

`xaudio2.h` itself is correctly scoped — `XAudio2Create` is a plain `__declspec(dllimport)` and the
whole body sits inside `WINAPI_PARTITION_APP`. The problem is one line of its include list:

```c
#include <objbase.h>   // -> combaseapi.h, coml2api.h, objidl.h, urlmon.h, propidl.h
```

`objbase.h` reaches into the **Desktop Partition** for the COM/urlmon declarations. Because the
project never defines `WINAPI_FAMILY` (the WindowsStore CMake platform and the CI's
`vcvars x64 uwp` do not set it for a Ninja configure — only MSBuild project templates do), those
desktop declarations were visible, and a desktop-only loader entry point ended up referenced from
the new translation unit.

**Fix, matching the pattern already used for ImGui and HarfBuzz:**

```cmake
set_source_files_properties("src/engine/audio/uwp_audio_xaudio2.cpp"
  PROPERTIES COMPILE_DEFINITIONS "WINAPI_FAMILY=WINAPI_FAMILY_APP")
```

**Do not "fix" this in the audit whitelist.** `tests/audit_uwp_imports_test.py` deliberately
asserts that `LoadLibraryExW` fails *even from an allowed DLL* (`test_banned_symbols_fail_even_in_allowed_dll`).
That is the guardrail doing its job, and widening `ALLOWED_APISET_SYMBOLS` to accommodate a backend
would disable it for every future change.

Wider note: ~25 engine files still call `LoadLibraryExW` / `GetModuleHandleW` / `CreateFileW`
outside any `PT_XBOX_UWP` guard, so `WINAPI_FAMILY=WINAPI_FAMILY_APP` cannot be turned on for the
whole build without first auditing all of them. Until then the import audit remains the backstop
that catches a desktop-only reference *after* a build rather than at compile time.

## P.T.Xbox-specific lesson 9 — `controllers 0.000 s (0 gamepads connected)` with no error anywhere

**Symptom (verified on Xbox Series S, build `d95cfab`):** audio and rendering were fully working,
but the pad did nothing and every on-screen prompt showed PC keys. The log said only:

```
[0.283] info  boot: controllers 0.000 s (0 gamepads connected)
[7.754] info  input: no gamepad connected
```

`SDLCALL SDL_InitSubSystem(SDL_INIT_GAMEPAD)` returned **success**, so the `else` branch that would
have logged an error never ran. That silence is the tell.

**Cause: SDL3's WGI joystick driver is opt-in and fails silently.**

```c
static bool WGI_JoystickInit(void)
{
    if (!SDL_GetHintBoolean(SDL_HINT_JOYSTICK_WGI, false)) {
        return true;        // "succeeded" without doing anything at all
    }
```

`SDL_HINT_JOYSTICK_WGI` defaults to **false**, so on the console SDL's WGI driver returned success
and enumerated nothing. DirectInput (which defaults to *true* and "can take a minute even with no
controllers") was the only other candidate and cannot enumerate in AppContainer.

**Fix — set the hint before `SDL_Init`:**

```c
SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "1");
SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");
SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
```

Hints are read at init, so this has to happen before `SDL_Init(SDL_INIT_VIDEO)`, not at gamepad
startup. Also force `SDL_JOYSTICK=ON` in the SDL CMake cache: with it off the WGI source is never
compiled and the failure is identical.

**Verify every hint name against the pinned SDL.** `SDL_HINT_JOYSTICK_XINPUT` does not exist
(it is `SDL_HINT_XINPUT_ENABLED`), and a wrong name is silently ignored — the same class of bug
this section is about.

**Prompts** were PC keys because `InputDevice::Init` calls
`UsePrompts(pads_.front().style, ...)` only when a pad exists, leaving the default Keyboard style.
On UWP default to `PromptStyle{PromptDevice::Xbox, {'A','B','X','Y'}}` so the couch UI is right
from frame one; a real pad refines it when it enumerates.

**The pad itself was never the problem.** Movement (left stick), camera (right stick), LT/RT,
R3, Menu/View and B were already mapped in `input.cpp`, and `ApplyRadialDeadZone` was already
applied in `Stick()`. Nothing could reach that code because no pad had ever been enumerated.
Check the plumbing before adding a second input backend: prefer the one that already feeds
ImGui navigation (`ImGui_ImplSDL3_SetGamepadMode(AutoAll)` + `ImGuiKey_Gamepad*`) and rumble.

**Log the backend, not just the count.** `boot: controllers` now prints the WGI hint value and both
the gamepad and joystick counts, and `input: WGI gamepad connected (count=N)` goes to `pt.log` and
`pt_boot.log` the moment a pad opens. "0 gamepads" alone cannot distinguish "hint not set" from
"pad genuinely absent" — which is what cost this hardware trip.

## P.T.Xbox-specific lesson 10 — Turning VSync off presents with `DXGI_ERROR_DEVICE_RESET` (`0x887A0007`)

The Xbox crash in `pt.log.txt` was a three-line sequence that looks completely benign:

```
render: VSync off (applied at next frame)
render: swapchain 1920x1080, 3 buffers, v-sync off, tearing allowed
render: Present returned 0x887a0005 / device lost at present
```

`0x887A0005` is `DXGI_ERROR_DEVICE_REMOVED` surfacing from `Present`; the reset underneath it is
`0x887A0007`. The trigger is the *tearing* flag, not VSync itself.

**On a CoreWindow swapchain there is no tear-out.** `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` plus
`DXGI_PRESENT_ALLOW_TEARING` is a desktop exclusive-fullscreen feature. On a UWP CoreWindow the
compositor owns the presentation surface; asking for tearing makes the display driver renegotiate
the swapchain underneath DirectDisplay, `SraKmd_arden` faults, and the device resets. The cost is
the whole session — D3D12 never recovers from a removed device.

**The rule.** VSync on console is `SyncInterval` and nothing else:

| Do | Don't |
|---|---|
| `Present(syncInterval, 0)` with `syncInterval` 1 (on) or 0 (off) | `DXGI_PRESENT_ALLOW_TEARING` in `PresentFlags` |
| Create the swapchain with `flags = 0` on UWP | `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` in the swapchain desc |
| Switch `SyncInterval` on the *existing* flip-model swapchain | Recreate the swapchain to change VSync |

`DXGI_SWAP_EFFECT_FLIP_DISCARD` already lets a 3-buffer chain run tearing-free at `SyncInterval=0`.

### The second bug underneath the first

Making `Renderer::SetVsync` early-return on UWP stops the crash but makes the toggle a silent
no-op, because every presenter reads `desc_.vsync` at `Present` time and `desc_.vsync` is only ever
assigned inside `Create()`. The setting would appear to save and then do nothing.

The fix is a chain, not a branch — `Renderer::SetVsync` → `Device::SetVsync` → `SwapchainOwner::SetVsync`
→ the presenter writing `desc_.vsync`. Both `Device::SetVsync` and `SwapchainOwner::SetVsync` are
non-pure defaults that do nothing, so presenters which genuinely cannot retune (the DLSS-G and FSR-FG
wrappers) keep compiling untouched.

### Recreates must be fully idle first

Any real swapchain rebuild — a resize, an HDR-mode switch — has to release every back-buffer
reference before `ResizeBuffers`, or DXGI returns `DXGI_ERROR_INVALID_CALL` and the app presents
into a dead chain:

1. `WaitIdle(1800)` — blocks until the present queue's idle fence is signalled.
2. Drop the RTV handles and `buffers_.clear()`, so no `ID3D12Resource` ref survives.
3. `ResizeBuffers` with the new size; only fall back to a full recreate if it fails.

A VSync toggle is never allowed to take this path.

### Safe Mode has to un-latch itself

Safe Mode was entered by leaving a guard marker on disk and checking for it at boot. On a console,
almost no session exits through our own shutdown path — the player quits from the guide, or the
system suspends and terminates the app — so the marker survived every healthy session and one past
crash latched Safe Mode forever.

The marker now records `started-utc-ms=<epoch ms>`, and a boot that finds it subtracts to learn how
long the previous session ran. Past 30 s the session is *proven* healthy, so Safe Mode clears and the
marker is rewritten for the new run. Under 30 s, or a marker with no timestamp (the old format),
still counts as a crash. Failing toward Safe Mode is the safe direction.

### Tearing is a trapdoor under *every* presenter, not just the default one

Only `dxgi_presenter.cpp` had the console guard, so it was the only one that could not reset the
device. The other three — `sl_dlssg_presenter.cpp`, `xefg_presenter.cpp`, and `d3d12_fsr_fg.cpp` —
each build their swapchain flags from `device_.TearingSupported()`, which returns whatever
`IDXGIFactory5::CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING)` said. On a CoreWindow that
answer is not a licence to tear. Any of those paths could have re-created the same device reset the
moment a 3D frame-generation mode was enabled.

Patching three call sites invites a fourth. `Device::TearingSupported()` now returns **false** under
`PT_XBOX_UWP` regardless of the factory, so every presenter that trusts it — present and future —
gets a safe answer, and `Present` still runs at `SyncInterval 0` when VSync is off.

**Audit the invariant, not the token.** A plain grep for `ALLOW_TEARING` is useless here: the desktop
presenters legitimately name it. The pre-flight gate therefore checks *provenance* — a tearing flag
may only be derived from `TearingSupported()`, from a `flags_` member that `Create()` vetted, or from
the `tear` predicate built from it. A hardcoded `sc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING` or
`Present(0, DXGI_PRESENT_ALLOW_TEARING)` still fails the audit, which is the case that matters.

## P.T.Xbox-specific lesson 11 — A dashboard tile that is a stretched photo (and a splash that is a box)

The dashboard renders each asset at the console's DPI scale, so a 1x-only asset set is blurry on a
4K TV and a 16:9 photo squashed into a 1:1 tile is worse. Both were shipped here before this task.

**Every tile needs a `scale-200` twin.** Windows resolves `Assets\Wide310x150Logo.png` to
`Wide310x150Logo.scale-200.png` at 200% automatically — no manifest change, the file just has to
exist beside the base one. Stage the whole `Assets/` directory (`copy_directory`), never a named list
of files, or the variants never reach the package.

| Asset | Base | `scale-200` |
|---|---|---|
| `Square44x44Logo` | 44×44 | 88×88 |
| `Square150x150Logo` | 150×150 | 300×300 |
| `Wide310x150Logo` | 310×150 | 620×300 |
| `Square310x310Logo` (LargeTile) | 310×310 | 620×620 |
| `StoreLogo` | 50×50 | 100×100 |
| `SplashScreen` | 620×300 | 1240×600 |

Never `resize()` art across aspect ratios — center-crop (`cover`) and resample with Lanczos.

**The splash is not a background image.** Windows *centers* `SplashScreen.png` over
`<uap:SplashScreen BackgroundColor="..."/>`; it does not stretch it. A full-bleed photo therefore
appears as a floating rectangle inside a field of `BackgroundColor`. Ship a **transparent** PNG
holding only the wordmark and a glow that reaches alpha 0 before the edge, and let
`BackgroundColor` be the background.

### Zero-flash requires three colours to match

Dashboard → splash → first frame only reads as one screen if nothing changes colour in between:

1. `BackgroundColor` in the manifest,
2. `ui::ThemeTokens::background` (which Frame 0 clears to),
3. the splash art's own glow, which must fade *into* that colour.

Frame 0 originally cleared to pure black while the theme background is `#0E0D0C`, so the handoff
dipped darker than the splash. `SetBootstrapClear(true)` now runs before Frame 0. Changing any one of
these three without the others puts the seam straight back.

**Measure the transparency; don't eyeball it.** A blurred alpha "guard" left border alpha at 5/255,
which is a faint but real edge on a dark TV. Assert `max(border_alpha) == 0` on the saved PNG.

Art is generated by `tools/ci/make_uwp_assets.py` (deterministic seed, so a re-run is
byte-identical). Two composition lessons that cost real iterations: a stroked text outline leaves a
pale box behind the glyphs at tile scale, and "distressing" with random horizontal slashes reads as
corrupted-scanline glitch art rather than wear.

## P.T.Xbox-specific lesson 12 — Clipped launcher rows and incorrect GPU units

An Xbox Series S screenshot of `a488407` showed Home and Options row text as a
one-pixel sliver. Dear ImGui `Selectable` does **not** implement the negative-width
fill convention that `Button` does: `ImVec2(-1, height)` clips its label. Give it
a positive available width (see `XboxSelectable`) and use
`ImGuiChildFlags_AlwaysUseWindowPadding` for borderless padded panels. The pinned
Dear ImGui host test exercises real selectable geometry and scrolling at multiple
resolutions; the source check keeps the tested helper connected to each Xbox menu.
Do not confuse this with harmless negative sizing of `Button` or `BeginChild`.

`DeviceLocalUsage` returns **bytes**. Convert both values to MiB before labeling
them as MiB; the screenshot showed 53,010,432 / 3,986,266,522 displayed as MiB
instead of roughly 51 / 3,802 MiB. These fixes still require on-console visual
verification after deployment.
