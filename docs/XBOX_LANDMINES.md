# Xbox Series X|S Dev Mode (UWP) — Mandatory Pre-Flight Gates & 15 Verified Hardware Landmines

> **MANDATORY FOR ALL CONTRIBUTORS & AI AGENTS:** Read this entire checklist before writing or shipping any Xbox UWP code. Every rule below was verified on real **Xbox Series S / Series X Developer Mode** hardware.

---

## Zero-Crash v1 & First-Launch Pre-Flight Gates

### Gate A — App Startup Survival (Zero Crash Before Frame 1)
1. **Line-1 write-through boot log:** Open append-only `LocalState\<app>_boot.log` (`CreateFile2FromAppW` + `WriteFile` + `FlushFileBuffers`) on line 1 of `WinMain`/`wWinMain`, wrapped in SEH + `winrt::hresult_error`/`Platform::Exception^` + `std::exception` handlers, BEFORE SDL/D3D12/window init.
2. **Safe WinRT entry + heap allocation:** Always `winrt::make<T>()` (never stack-allocated `winrt::implements`) or `[Platform::MTAThread]` in C++/CX; heap-allocate large `App`/emulator structs (`std::make_unique`) to avoid overflowing the 1 MiB UWP main-thread stack.
3. **Present Frame 1 first:** Activate `CoreWindow` and present Frame 1 **before** any USB scan, asset loading, or shader warming (beats Xbox's ~250 ms PLM activation watchdog).
4. **Compile-time D3D12 wiring `#error`:** Add `#if defined(<UWP_MACRO>) && !defined(<D3D12_MACRO>) #error ... #endif` so D3D12 factories can never silently compile out.
5. **Startup D3D12 self-test:** Verify FL 11.0 / SM 6.4, non-null `pAdapter` passed to `D3D12MA::CreateAllocator` (with `ALLOCATOR_FLAG_NONE` fallback), and a 1-dispatch compute + fence round-trip before touching guest code.
6. **Automated CI binary/import audit:** Fail CI if any packaged `.exe`/`.dll` imports desktop `VCRUNTIME140.dll` (must be `VCRUNTIME140_APP.dll` / `/MD`), forbidden desktop DLLs, or misses required packaged DLLs (`dxil.dll`, `SDL3.dll`, VCLibs).
7. **In-place upgrade signing from Build #1:** Commit ONE stable Dev Mode test `.pfx` (preferring GitHub Secrets if set) + auto-increment `Package.appxmanifest` `Version` via `0.1.${{ github.run_number }}.0`.

### Gate B — First-Game-Launch Survival (Zero Crash Entering Guest Code)
1. **Leaf-first `CreateDirectories`:** Create leaf first; recurse to parent ONLY on `ERROR_PATH_NOT_FOUND` (never walk from drive root `Q:\Users\...`).
2. **Unit-tested central W^X helper:** Every post-seal hook, detour, relocation, or patcher goes through `VirtualProtectFromApp(PAGE_READWRITE)` → write → `FlushInstructionCache` → `VirtualProtectFromApp(PAGE_EXECUTE_READ)`. Zero `PAGE_EXECUTE_READWRITE` anywhere; verify with a host unit test + CI grep gate.
3. **Unit-tested 5,120 MiB memory clamp:** Clamp guest memory cleanly to Xbox's 5,120 MiB pool AND test BOTH `new_size < old_size` and `new_size == old_size` (equal-ceiling no-shrink) in host unit tests.
4. **Hardwired Xbox D3D12 (`SraKmd_arden`) guards:** Zero `CreateReservedResource`/`UpdateTileMappings` on buffers (use 32 MiB slabs), zero `GetCachedBlob()`, zero `CreatePipelineLibrary()`, `bSupportsLogicOp = false`, no 96-bit RGB32 textures, no constant-alpha blend factors, swapchain ≤ `3840×2160`, compute LDS ≤ 32 KiB, bounded 1.5–2s GPU fence waits.
5. **Zero I/O under mutexes & zero cross-thread GPU/copy deadlocks:** Snapshot under mutex, write/rename unlocked; present thread never runs guest copies; copy threads never wait on GPU thread.
6. **Auto-scan `D:\DevelopmentFiles` + USB** and validate folder writability before saving caches.

### Gate C — First-Try-Green GitHub Actions UWP CI Gate (Zero Wasted Runs)
*(Full 15-item catalog in `references/ci-uwp-failure-playbook.md`)*
1. Stage manifest strictly as **`AppxManifest.xml`** (strict XML order: `Identity`→`Properties`→`Dependencies`→`Resources`→`Applications`→`Capabilities`, `<rescap:Capability>` last).
2. Explicitly select **`...\x64\{makeappx,signtool}.exe`** (never blind `-Recurse`), find `dumpbin` via `vswhere`, never pass `signtool /td` without `/tr`, and never let PowerShell pipes swallow `$LASTEXITCODE`.
3. Compile `/ZW` files as **C++17** (never C++20), define **`NOMINMAX`** + **`_CRT_SECURE_NO_WARNINGS`**, build Lua 5.1 with **`-DLUA_ANSI`**, guard ImGui `ShowWindow` + SDL3 HIDAPI `LoadLibraryA`, and use HLSL **`mad()`** (not `fma()`).
4. Run Ninja with **`-k 0`** in CI (shows all compile errors in 1 run) + run local syntax/`dxc`/unit-test precheck BEFORE pushing.

---

## 15 Verified Live Xbox Series S/X Hardware Landmines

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

## 16. Adapter enumeration on the console GPU (`SraKmd_arden` reports 128 MiB, not a desktop GPU)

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

## 17. ImGui's D3D12 backend fails *lazily*, and its asserts are no-ops in Release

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

## 18. A silently-blank ImGui screen: the lazy backend is never given a frame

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

## 19. A bootstrap asset scan that waits silently for minutes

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

## 20. `audio: opening playback` hangs the process (unbounded WinRT WASAPI wait)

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

## 21. Blank 13 px ImGui UI, missing controller input, and a scanner that never looked deep

**Symptom (from the TV screenshot of `81d4c48`):** a tiny 13 px bitmap font with `?` where
em-dashes should be, one huge empty dark box, no controller buttons, and a 15 s rescan loop that
never let the user choose a folder. Drives were only probed at their roots.

**Fixes:**
- **Font:** `ui::LoadBootstrapFont()` loads the bundled `fonts/NotoSans.ttf` at 30 px for a 1080p
  target *before* the atlas is first built (order matters; afterwards ImGui has already locked in
  the bitmap font). Falls back to `AddFontDefault()`. All bootstrap text is ASCII-only, so a font
  fallback can never produce `?` again.
- **Depth:** `ScanForGameData(depth)` walks LocalState, every drive, and every
  `<drive>\DevelopmentFiles` up to 3 levels, so `E:\PT`, `E:\XStation\...` and
  `D:\DevelopmentFiles\<anything>` are found without copying 1.3 GB into `LocalState\game`.
  `BootstrapGameAssets` falls back to it when the shallow anchors miss.
- **Persisted choice:** the chosen folder is saved as `game_dir=` in an `[xbox]` section of
  `pt.ini` (other sections are copied through untouched) and honoured on the next boot.
- **Menu:** a real 10-foot layout inside the 5% TV safe area with `(A) Choose Game Folder`
  (WinRT `FolderPicker` via `IInitializeWithWindow` + `IWindowNative` for the HWND),
  `(X) Rescan USB and DevelopmentFiles`, `(B) Exit`, the exact expected filenames
  (`chunk1.psarc` + `texture.qar`), and status text. Gamepad buttons and keyboard equivalents both
  drive it.

## 22. Bounding the waits inside the management thread is not enough (XAudio2 replaces WASAPI)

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

## 23. `<xaudio2.h>` is APP-partition, but it drags in the desktop COM surface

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

## 24. `controllers 0.000 s (0 gamepads connected)` with no error anywhere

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
