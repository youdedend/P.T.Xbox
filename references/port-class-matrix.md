# Port Class Matrix — Tailoring the Playbook to ANY Xbox UWP Port

The Zero-Crash Gates A/B/C and the 70 hardware landmines are universal, but **which subset applies** and **which stack to pick** depend entirely on *what* you are porting. This matrix bridges "generic UWP rules" and "the right recipe for this specific project".

Pair it with:
- `references/port-intake.md` — the intake questionnaire (ask before line 1).
- `scripts/xbox_port_intake.py` — automated intake → tailored `PORT_CHECKLIST.md`.

---

## 1. Classify Before You Code — the 7 Decisive Axes

| Axis | Answers that change the recipe |
|---|---|
| **Source language / runtime** | C/C++/Rust/Zig → native lane; C#/MonoGame → .NET lane; engine scripts (GDScript / C# IL2CPP) → engine lane; JS/TS → WebView2 lane; desktop .NET 5+, Node/Electron, JVM, full CPython → usually **disqualifying** (§7) |
| **Dynamic code generation** | JIT / dynarec / self-modifying code / VM with `mmap`-RX → full **W^X gate set** (Gate B items 2–3, landmines #3, #59, #64). AOT or pure interpretation → those items shrink to *"none required"*. **LuaJIT must run interpreter-only** (`-DLUAJIT_DISABLE_JIT`) or go through the central W^X helper. |
| **Renderer API** | D3D11 / D3D12 / OpenGL(GLES) / Vulkan / WebGPU / software / engine-managed → picks the backend lane (§3). This is the single biggest driver of landmine exposure. |
| **Audio API** | XAudio2 → done. WASAPI / DirectSound / OpenAL / SDL-audio / engine default → **redirect to XAudio2 2.9** (landmines #17, #61). Media Foundation for decode-only pipelines. |
| **Memory footprint** | ≤ ~1 GiB → App Mode is fine; ≤ 5,120 MiB → Game Mode + `<rescap:Capability Name="expandedResources" />`; **> 5,120 MiB** → `xbox-swap` + LZ4 compressed cache + demand-commit (landmines #31, #32, #37, #64). |
| **Asset footprint** | MSIX body **≤ 4 GB** (landmine #44, #69). Multi-GB assets live on USB `E:\` / `D:\DevelopmentFiles`, never in the package. `LocalState` (`Q:`) free space is limited (landmine #31). |
| **UI & input** | ImGui / UWP XAML / engine UI / Qt / WebView2 → the 10-foot rules (SKILL.md §9) apply to all game-ish apps. Mouse/keyboard HID needs Microsoft's CN on the signing cert (`DesktopMode_uwp`); otherwise design gamepad-first — USB mouse/keyboard is per-title whitelisted and the default cursor is gamepad-simulated (FAQ Q112). `B` = `BackRequested` for **every** class (landmine #28). |

---

## 2. Universal Baseline — EVERY Class Must Do These

These are class-independent and are the *minimum* for any Xbox UWP package:

1. **Gate A** in full (line-1 boot log, `winrt::make<T>()`/`[Platform::MTAThread]`, heap-allocated `App`, Frame 1 before heavy init, CI import audit, stable `.pfx` + auto-version).
2. **Gate C** in full (first-try-green CI — manifest order, `\x64\` tools, `/ZW` as C++17, CRT `_APP` audit).
3. **PLM**: `Suspending` 5 s deferral → `IDXGIDevice3::Trim()` + `IXAudio2::StopEngine()`; `Resuming` → `StartEngine()` + reset `dt` (landmine #41).
4. **Navigation**: handle `SystemNavigationManager::BackRequested` or `B` kills the app (landmine #28).
5. **Signing/upgrade hygiene**: ONE stable Dev Mode `.pfx`, `0.1.${{ github.run_number }}.0`, never force-uninstall (landmine #9).
6. **Audio via XAudio2 2.9** static (`xaudio2.lib`), `CoInitializeEx(COINIT_MULTITHREADED)` on audio worker threads (landmines #17, #61).
7. **Logging**: write-through `LocalState` log, `FILE_SHARE_READ|WRITE|DELETE`, async ring, single handle duplicated to `stdout`/`stderr` (landmines #20, #60, #63, #66).
8. **Filesystem**: `...FromApp` APIs only, leaf-first `CreateDirectories`, auto-scan `D:\DevelopmentFiles` + USB, probe ACLs (landmines #6, #29; `references/filesystem.md`).
9. **Game Mode toggle**: tell users to enable `Settings → Dev Home → "Treat UWP apps as games by default"` (landmine #33).
10. **No `ALLOW_TEARING`** on `CoreWindow` swapchains, ever (landmine #16).

---

## 3. Graphics Backend Decision Tree

Walk this top-down and stop at the first YES:

**Before choosing a lane — does a better BASE exist?** If the game/software already has ports or versions elsewhere (a D3D12 recompilation, a source port, a homebrew port), one of them may pre-prove the hardest lanes. Run the advisory port-base survey (intake Q2f, `references/port-base-selection.md`, `ports.matheusbrauna.com.br`) — **recommend the better base with an effort delta; never force it.**

1. **Does the stack already produce D3D11?** (Unity UWP, GameMaker UWP, MonoGame/Win2D, Qt 5.15 winrt via ANGLE-D3D11, SDL3-UWP default) → **stay on D3D11 FL 11.0** with a `CoreWindow` DXGI swapchain. Apply the **D3D11 guard set** (below), NOT the D3D12 guard list. This dodges most `SraKmd_arden` landmines by construction.
2. **OpenGL / OpenGL ES source?** → **ANGLE** (`XboxEmulationHub/angle`, GLES 2/3 → D3D11) or **mesa-uwp** WGL (`--uwp`, delayload `user32/gdi32/shell32/version`). Prefer ANGLE when the app only needs GLES2/3; mesa-uwp for desktop-GL coverage.
3. **Vulkan source?** → **Mesa Dozen** (`vulkan_dzn.dll` on D3D12). Apply the Dozen patch checklist (landmine #51: 16-bit precision handling, aligned vertex inputs, depth-surface handling, PSO compatibility) and the `dzn_descriptor_set.c` `used_set_count` patch (`WWHD-UWP`).
4. **WebGPU?** → **dawn-uwp**.
5. **You own the renderer and need native D3D12?** → full **`SraKmd_arden` guard list**: the G-guard set (`references/ps4-ps5-recomp-ports.md`) + landmines #2, #4, #12, #22–27, #38, #40, #42, #43, #47, #57, #58, #62, #68. This is the highest-risk lane — take it only with a real reason.
6. **Software rendering / GDI source?** → GDI does not exist in UWP. Blit CPU pixels into a D3D11 dynamic texture, or use the D3D11On12 + D2D/DWrite overlay pattern (landmine #65).

### D3D11 guard set (the "simple lane" checklist)

- sRGB correctness: create `DXGI_FORMAT_R8G8B8A8_UNORM_SRGB` RTV views on `R8G8B8A8_UNORM` backbuffers; ignore `ResizeTarget(0, 0)` (landmine #50).
- VSync toggle via `Present(sync_interval, 0)` (`1` vs `0`) only — **never** `ALLOW_TEARING` (landmine #16).
- Video decode: `ID3D11VideoDevice` (Media Foundation / DXVA via D3D11) — the desktop DXVA2 path is unavailable in AppContainer.
- Keep FL 11.0 feature usage conservative; `CoreWindow` always reports `1920×1080` (landmine #35) — query `HdmiDisplayInformation` or `libuwp`'s cached refresh rate for real output size.
- D3D11On12 overlay users: the full overlay barrier/fence set (landmine #65).

---

## 4. Audio, Input & Networking Lanes (class-independent)

- **Audio:** XAudio2 2.9 `xaudio2.lib` static link. `WASAPI` deadlocks forever on Xbox UWP (`WASAPI_ProxyToManagementThread`, landmine #17). OpenAL-soft → build its XAudio2 backend. SDL audio → verify it routes to XAudio2 on UWP (SDL3-UWP), else bypass.
- **Input:** `Windows.Gaming.Input.Gamepad` + `xinputuap.lib` or SDL3-UWP. Cache pads via `GamepadAdded`/`GamepadRemoved` (landmine #63); rising-edge UI debounce (landmine #53); radial deadzones + Impulse Triggers (SKILL.md §10). Mouse/keyboard HID requires the Microsoft CN on the cert (`DesktopMode_uwp`) — otherwise gamepad-first.
- **Networking:** WinSock TCP/UDP works in AppContainer. **Loopback is blocked** — exempt with `CheckNetIsolation.exe LoopbackExempt -a -n="<PFN>"` over SSH (`DevToolsUser`, `references/xbox-networking.md`, `references/devmode-limitations.md`). LAN HTTP/WebSocket servers are the proven phone-to-Xbox workflow (`references/phone-to-xbox-workflow.md`). Full capability matrix: `references/xbox-networking.md`.

---

## 5. Class Recipes

### 5.1 Emulators & Static Recompilations (the full-fat lane)
- **Verdict:** best-supported class; most of the playbook was written here.
- **Stack:** C++/Rust staticlib core + UWP shell; D3D12 or Vulkan-Dozen renderer; XAudio2; ImGui or custom 10-foot UI.
- **Rules:** ALL gates in full. W^X helper for every post-seal hook (Gate B #2); 5,120 MiB clamp + `xbox-swap` for >5 GiB guests (Gate B #3); full D3D12 guard list if renderer is native D3D12.
- **Precedents:** `KytyPS5`, `XBSX2`, `dolphin`, `RetroArch`, `xenia-uwp-netplay`, `DemonSoulsXbox`, `GR2TOXBOX`, `BloodborneXbox`, `TTT2-UWP`, `Cemu-UWP`, `rpcs3-xbox`, `Eden-UWP`, `xemu-uwp`.
- **Class gotchas:** HLE import/NID gating (landmine #55); fastmem double-counting (#37); `boost::icl::size()` cardinality (#21); VEH may return NULL — plan explicit-commit fallback (#59, #64).

### 5.2 Native SDL / Engine-less Games (C/C++/Rust/Zig)
- **Verdict:** straightforward; the 5-step recipe applies nearly verbatim.
- **Stack:** `XboxEmulationHub/SDL3-UWP` (`uwp-3.4.20`) + `SDL_WinRTRunApp` entry; renderer D3D11/OpenGL-ANGLE as the tree says; XAudio2 (or verified SDL audio path).
- **Rules:** Gate A + C full; Gate B shrinks to leaf-first dirs, zero I/O under mutex, storage discovery. W^X only for embedded script VMs (LuaJIT → interpreter mode; WASM → AOT/wasm3 interpreter).
- **Class gotchas:** SDL3 HIDAPI `LoadLibraryA` guard (Gate C); joystick busy-loop fix is already in `uwp-3.4.20`; landmine #53 (A-button dialog double-trigger) bites every SDL game UI.

### 5.3 Engine Ports
- **Unity (IL2CPP UWP export):** viable and common. Export the **UWP (D3D11)** player; post-process the generated `Package.appxmanifest` to add `rescap` capabilities (`expandedResources`, `codeGeneration` if needed) + your stable `.pfx`; IL2CPP is **AOT** → no W^X work; memory ceiling rules still apply to `Application.targetFrameRate`-era big scenes (clamp Unity's memory settings for Series S). Wire `BackRequested` (landmine #28) even though Unity "owns" the loop.
- **Godot 3.x:** community UWP path exists (see the Godot 3 lessons cited in `references/devmode-limitations.md` from `Mega-Man-X8-16-bit-uwp-edition`); GLES2 via ANGLE is the sane renderer choice. **Godot 4 has no UWP export** — treat as disqualifying unless you plan a heavy custom shell port.
- **GameMaker (GMS2 UWP export):** viable; the export generates a VS C++/CX package — apply Gate C and the static-CRT/zero-VCLibs option (landmine #34) where useful.
- **Unreal:** **UE5 has no UWP platform target** (the old Microsoft UE4 UWP fork is no longer published) — disqualifying question #1 (§7). Only ancient UE4-UWP-fork builds could ever work; do not plan a UE5 UWP port.
- **Class gotchas (all engines):** engine-managed audio may default to WASAPI-family paths — verify on hardware early (landmine #17); engine splash/asset loads can trip the ~250 ms activation watchdog (Gate A #3); built-in back-key handling must still mark `BackRequested` handled.

### 5.4 .NET / C# (MonoGame, FNA, UWP XAML)
- **Verdict:** viable only in the **UWP .NET** lane.
- **Stack:** `Microsoft.NETCore.UniversalWindowsPlatform` + .NET Native, or **MonoGame's `WindowsUniversal` template** (D3D11). UWP XAML + Win2D for app-style UIs. C#/WinRT for interop.
- **Rules:** Gate A + C (manifest/signing identical); no W^X concerns (AOT/IL interpreted). `.csproj` packaging must still pass the CI import/CRT audit (Gate A #6) on any bundled native DLLs.
- **Disqualifier:** **desktop .NET 5/6/7/8 does not run in UWP AppContainer** — a desktop-.NET source must be ported to UWP .NET or rewritten. **FNA** is desktop-first (FNA3D desktop interop) and needs real porting work to UWP — budget for it or pick MonoGame.
- **Class gotchas:** .NET Native compile times in CI (cache the NuGet + ILCompiler); `expandedResources` must be hand-added to the manifest; landmine #34 static-CRT option avoids VCLibs dependency for bundled native parts.

### 5.5 Qt & Desktop-UI Apps
- **Verdict:** possible on **Qt 5.15 only**.
- **Stack:** Qt 5.15 `winrt` platform plugin (ANGLE/D3D11) — **Qt 6 removed the UWP backend** (official Qt announcement: 5.15 is the last release with native Qt UWP). GTK has no realistic UWP lane.
- **Rules:** Gate A + C; Qt handles its own event loop → map `IFrameworkView` activation carefully (Frame 1 before QML/asset load). XAudio2 via QtMultimedia replacement if audio needed (Qt audio backends are WASAPI-class → landmine #17).
- **Disqualifier:** Qt 6 source → either maintain a community `winrt` fork or disqualify (§7).
- **Class gotchas:** packaged fonts only (landmine #56 DirectWrite `0x8007067D`); `CoreTextEditContext` OSK for text entry (landmine #34); Qt's `QFileDialog` needs the 10-foot folder browser replacement (landmine #19).

### 5.6 Web-Tech Shells (WebView2; Electron = no)
- **Verdict:** WebView2 UWP (`Microsoft.Web.WebView2`) is viable for app-style shells; **Electron/Node cannot run in AppContainer** — disqualifying.
- **Rules:** Gate A + C; WebView2 runtime is inbox on Xbox — still package the right `Microsoft.Web.WebView2` framework dependency in the manifest.
- **Debugging:** built-in DevTools can't launch inside store-signed UWP apps — use the official `edge://inspect` remote-debug recipe (FAQ Q107, `learn-uwp-xbox-deep-dive.md` §2b.1), and set `navigator.gamepadInputEmulation = 'keyboard'` so the controller drives the page.
- **Class gotchas:** **WebView2 never receives Gamepad API input on Xbox** (landmine #36, `WebView2Feedback#4366`) — poll `Windows.Gaming.Input.Gamepad` natively at 60 Hz and bridge state to JS; no Node APIs, no filesystem from JS (bridge via `postMessage` → `...FromApp` calls); heavy Chromium shells need the memory lane.

### 5.7 Media Players (libmpv / ffmpeg / VLC-class)
- **Verdict:** viable; decode on GPU, don't decode on CPU.
- **Stack:** ffmpeg winrt-compatible build (no `LoadLibrary`/registry/GDI assumptions) + **Media Foundation / `ID3D11VideoDevice`** hardware decode; libmpv with a D3D11 render context; audio through XAudio2.
- **Rules:** Gate A + C; large media files **never** in MSIX (landmine #44) — USB `E:\` / `D:\DevelopmentFiles` with the writable-ACL probe; big read buffers on the async I/O pattern (landmines #5, #63).
- **Class gotchas:** WASAPI-based players deadlock (landmine #17); DXVA2 desktop decode paths don't exist — use D3D11 Video; HDR output needs the HDR10 path (`references/xbox-hdr-vrr-framepacing.md`); landmine #50 sRGB view for correct color.
- **4K/HEVC lane (official, `references/learn-uwp-xbox-deep-dive.md` §2):** the `hevcPlayback` capability grants **3.25 GB** memory for 4K playback apps but forbids running simultaneously with games and forces a background-music-vs-4K choice. Switch display modes via `HdmiDisplayInformation` before playback and **restore the default SDR mode after** (UI text breaks in HDR modes); 60 Hz modes only — **120 Hz is unsupported for media playback**; set `MF_MT_DECODER_USE_MAX_RESOLUTION=TRUE`, `MF_MT_DECODER_MAX_DPB_COUNT=3` on custom sources. **PlayReady is the only DRM** (no Widevine/FairPlay); codec matrix + `ProtectionCapabilities.IsTypeSupported` detection in FAQ Q102. **HDMI-in capture/passthrough is impossible** (output-info only — FAQ Q108).

### 5.8 CLI Tools & Utilities
- **Verdict:** viable, but "console" must be reimagined.
- **Rules:** UWP has no console — `stdout`/`stderr` are absent; bootstrap them against `NUL` then `_dup2` one shared log handle (landmine #60). Expose output via the Wi-Fi log server (`templates/xbox_wifi_log_server.h`) or a minimal 10-foot text UI. Accept arguments via protocol activation ([handle URI activation](https://github.com/MicrosoftDocs/windows-dev-docs/blob/main/hub/apps/develop/launch/handle-uri-activation.md), `uap:Protocol`) or an AppService.
- **Class gotchas:** device discovery of the tool's log page needs the phone workflow (`references/phone-to-xbox-workflow.md`); keep the tool's MSIX tiny (landmine #69); auto-updater pattern is optional (landmine #49).

---

## 6. Per-Class Rule Applicability Table

| Class | Gate A | Gate B (dirs/IO) | W^X (B#2) | 5 GB clamp (B#3) | D3D12 guard list | D3D11 guard set | Extra focus |
|---|---|---|---|---|---|---|---|
| Emulator / recomp | ✅ | ✅ | ✅ (if JIT) | ✅ | ✅ (if D3D12) | ✅ (if D3D11) | #21, #37, #55, #59, #64 |
| SDL/native game | ✅ | ✅ | ⚠️ (script VMs) | ⚠️ (large games) | ⚠️ (if D3D12) | ✅ | #53, #35, #28 |
| Unity (IL2CPP) | ✅ | ✅ | ❌ (AOT) | ⚠️ (big scenes) | ❌ (D3D11) | ✅ | #28, #17, manifest post-processing |
| Godot 3.x | ✅ | ✅ | ❌ | ⚠️ | ❌ (ANGLE) | ✅ | #56, #19 |
| GameMaker UWP | ✅ | ✅ | ❌ | ⚠️ | ❌ | ✅ | #34 |
| Unreal (UE5) | — | — | — | — | — | — | **disqualified** (§7) |
| MonoGame / UWP .NET | ✅ | ✅ | ❌ | ⚠️ | ❌ (D3D11) | ✅ | .NET Native CI, #34 |
| Qt 5.15 winrt | ✅ | ✅ | ❌ | ❌ | ❌ (ANGLE) | ✅ | #56, #19, #34 |
| WebView2 shell | ✅ | ✅ | ❌ | ⚠️ (Chromium) | ❌ | ⚠️ | **#36**, #28 |
| Media player | ✅ | ✅ | ❌ | ⚠️ (buffers) | ❌ | ✅ | #17, #44, #50, HDR |
| CLI tool | ✅ | ✅ | ❌ | ❌ | ❌ | ❌ | #60, #63, #69 |

✅ = full subset required · ⚠️ = conditional (answer intake questions) · ❌ = not applicable

---

## 7. Disqualifying Questions (fail fast, before day 1)

Answer these in the intake dossier with `file:line` evidence where possible. A YES on any of these means the project needs a *rewrite lane*, not a port:

1. **Engine without a UWP export?** UE5 (no UWP target; UE4 UWP fork unpublished) and Godot 4 (no UWP export) → disqualify unless the plan explicitly includes building a custom UWP shell around the engine's renderer.
2. **Desktop .NET 5+/Node/Electron/JVM/full CPython dependency?** None of these run in AppContainer → disqualify or rewrite the runtime layer (MonoGame/UWP-.NET, C++ core + thin interpreter, etc.).
3. **Desktop-only Win32 features?** GDI/GDI+, registry writes, services/drivers, `LoadLibrary` from arbitrary paths, `GetModuleHandle`, shell extensions → each needs a documented replacement or is disqualifying.
4. **Bundled assets > 4 GB with no external-storage story?** (landmine #44) → must move to USB/`D:\DevelopmentFiles` or disqualify for a self-contained package.
5. **Mouse/keyboard-HID-first UX with no gamepad path?** Requires the Microsoft CN on the cert (`DesktopMode_uwp`) or an input redesign — decide explicitly.
6. **Store distribution required?** Note: Microsoft no longer accepts UWP games in the Xbox Store — this playbook targets **Dev Mode sideloading**. If Store publication is the goal, the whole UWP lane is wrong (GDK/XVC is the Store path).

---

## 8. Worked Example — Same Recipe, Two Very Different Ports

**Port A: PS3 static recomp (`ps3recomp`-class).** Axes: C/C++ AOT + SPU workloads (no JIT, landmine #67) · D3D12 RSX backend → full D3D12 guard list · guest RAM 512 MiB fits 5,120 MiB (clamp still unit-tested) · ATRAC9 audio → XAudio2 (landmine #15/#61) · gamepad UI. → Full Gates A/B/C, D3D12 lane, precedents `DemonSoulsXbox`.

**Port B: Qt 5.15 media browser.** Axes: C++/Qt (no JIT) · ANGLE/D3D11 → D3D11 guard set only · UI Qt Quick + custom 10-foot folder browser (landmine #19) · libmpv D3D11 render + XAudio2 · multi-GB library on USB (landmines #31, #44) · WebView2 not involved. → Gates A + C full; Gate B shrinks to dirs/IO/storage; no W^X, no clamp, no D3D12 list.

Same playbook. Different subsets. That's the point of this matrix — run the intake, slice the rules, then execute.
