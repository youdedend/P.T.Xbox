# Port Intake Questionnaire — Answer These BEFORE Writing Line 1

Run this intake on **every** new Xbox UWP port (or let `scripts/xbox_port_intake.py` do it and emit a tailored `PORT_CHECKLIST.md`). The answers slice the playbook down to the exact gates, guard sets, and landmine subsets that apply — see `references/port-class-matrix.md` for how each answer maps.

A wrong or missing answer here costs days on hardware later. Where the answer is "unknown", the spike that resolves it becomes **Spike #0**.

---

## The 12 Questions

### Q1. What is the source project, and what license governs it?
Upstream repo/URL + exact commit, and the license (affects what can be redistributed inside the MSIX and whether closed-source engine runtimes may be bundled).

### Q2. What is the port class?
`emulator/recomp` · `sdl/native game` · `engine (Unity / Godot 3 / GameMaker / Unreal)` · `.NET (MonoGame / FNA / UWP XAML)` · `Qt` · `WebView2 shell` · `media player` · `CLI tool` · `other`.
*(Drives everything — jump to the matching §5 recipe in `port-class-matrix.md`.)*

### Q3. Language & runtime — and does ANY code generate code at runtime?
C/C++/Rust/C#/JS/scripting VMs. Explicitly: JIT, dynarec, self-modifying code, `mmap`+`PROT_EXEC`, or VMs like **LuaJIT** (must run interpreter-only).
*(YES → full W^X gate set: Gate B #2–3, landmines #3, #59, #64. NO → those are waived.)*

### Q4. Build system & toolchain?
CMake / MSBuild / meson / engine exporter version. Note MSVC vs `clang-cl`, C++ standard (remember `/ZW` TUs are C++17-only), and whether the build already produces a UWP/`WindowsStore` target.
*(Engine exporters: the exact engine version matters — UE5 and Godot 4 have no UWP export; Qt 6 has no UWP backend.)*

### Q5. Renderer API?
`D3D11` · `D3D12` · `OpenGL/GLES` · `Vulkan` · `WebGPU` · `software/GDI` · `engine-managed` · `none`.
*(→ graphics decision tree in `port-class-matrix.md` §3. D3D11/engine-managed = D3D11 guard set only; D3D12/Dozen/dawn = full `SraKmd_arden` guard list; GDI = rework.)*

### Q6. Audio API?
`XAudio2` · `WASAPI` · `DirectSound` · `OpenAL` · `SDL audio` · `engine default` · `none`.
*(Anything except XAudio2/none is presumed broken until proven otherwise — landmine #17. Plan the XAudio2 redirect (landmine #61) up front.)*

### Q7. UI layer & text input?
`ImGui` · `UWP XAML` · `engine UI` · `Qt Quick/Widgets` · `WebView2` · `custom` · `headless`. Does the app need on-screen text entry (search, save names, chat)?
*(Text entry → `CoreTextEditContext` + `InputPane` (landmine #34). All UIs → 10-foot rules, landmine #28 `BackRequested`, #53 input debounce.)*

### Q8. Input devices?
Gamepad-only, or mouse/keyboard HID too?
*(Mouse/keyboard HID requires the Microsoft CN on the signing cert (`DesktopMode_uwp`) — or a gamepad-first redesign. WebView2 shells need the native gamepad→JS bridge (landmine #36).)*

### Q9. Memory footprint?
Rough peak working set: `< 1 GiB` (App Mode fine) · `< 5,120 MiB` (Game Mode + `expandedResources`) · `> 5,120 MiB` (swap lane).
*(>5 GiB → `xbox-swap`, LZ4 cache, demand-commit, landmines #31, #32, #37, #64. Remind users about the Game Mode toggle (landmine #33).)*

### Q10. Asset footprint & content model?
How many GB of packaged assets? Does the user supply external content (ROMs, dumps, media libraries)? Where does it live — USB `E:\`, `D:\DevelopmentFiles`, Wi-Fi upload?
*(MSIX ≤ 4 GB (landmine #44); auto-discovery + ACL probe (landmines #31, `references/filesystem.md`); zero-USB Wi-Fi receiver for phone-only users.)*

### Q11. Networking needs?
`none` · `client (internet)` · `LAN server (phone workflow)` · `LAN multiplayer` · `loopback for dev tooling`.
*(Loopback is blocked in AppContainer — `CheckNetIsolation` exemption via SSH. LAN HTTP/WebSocket = `references/phone-to-xbox-workflow.md`. Full capability matrix: `references/xbox-networking.md`.)*

### Q12. Distribution & support floor?
Dev Mode sideload only, or Store ambitions? Target consoles: Series S floor? PAL/50 Hz TVs? HDR?
*(UWP games are no longer accepted in the Xbox Store — confirm the user knows this playbook = Dev Mode. Series S floor = 5,120 MiB + 4-core-ish realities (landmines #18, #30). HDR/VRR → `references/xbox-hdr-vrr-framepacing.md`.)*

---

## How Answers Map to the Rule Slice

| Answer | Unlocks / waives |
|---|---|
| Q3 = NO JIT | Waives Gate B #2–3 and landmines #3, #59, #64 |
| Q5 = D3D11 / engine-managed / none | Waives the entire D3D12 guard list (G-guard set + landmines #2, #4, #22–27, #38, #40, #42–43, #47, #51, #57–58, #62, #68); adds D3D11 guard set (#16, #35, #50, #65) |
| Q5 = Vulkan | Adds Dozen patch checklist (landmine #51) |
| Q6 ≠ XAudio2 | Adds audio redirect work (landmines #17, #61) |
| Q7 = WebView2 | Adds landmine #36 (native gamepad→JS bridge) |
| Q8 = mouse/keyboard HID | Adds cert-CN requirement (`DesktopMode_uwp`) |
| Q9 = large | Adds memory survival lane (landmines #31, #32, #37, #64) |
| Q10 = multi-GB/external | Adds storage lane (landmines #31, #44, #69, `references/filesystem.md`) |
| Q11 ≠ none | Adds networking lane (loopback exemption / phone workflow) |
| Q2 = engine/.NET/Qt/WebView2 | Adds class-specific gotchas (`port-class-matrix.md` §5) |

Everything not listed as "waived" stays mandatory: **Gate A and Gate C are never waived.**

---

## Output: the Intake Dossier

Produce (by hand or via `scripts/xbox_port_intake.py`) a `PORT_CHECKLIST.md` containing:

1. **Diagnosis** — class + backend lane + memory/storage lanes chosen.
2. **Stack recommendation** — exact libraries (`SDL3-UWP uwp-3.4.20`, `mesa-uwp`, `angle`, `dawn-uwp`, `libuwp`, XAudio2, …) and why.
3. **Tailored gate list** — which Gate A/B/C items apply, with waivers stated explicitly.
4. **Landmine subset** — the numbered rules from `docs/XBOX_LANDMINES.md` that apply to this port, as a checkbox list.
5. **Disqualifier report** — any §7 hit from `port-class-matrix.md`, with evidence.
6. **Spike plan** — ordered spikes (`references/spikes-sdl3.md`, `references/spikes-rust.md`, plus class-specific Spike #0 for unknowns).

### Worked slice: two examples (condensed)

- **PS3 recomp:** Q3 = AOT but heavy guest memory + D3D12 backend → *no W^X waiver for hooks/patchers (there are none post-seal? — there are relocation patchers → keep W^X helper)*, full D3D12 list, full clamp, ATRAC9→XAudio2, gamepad UI, USB/D-devfile content → full-fat checklist.
- **Qt media browser:** Q3 = NO JIT, Q5 = ANGLE/D3D11, Q6 = libmpv→XAudio2 redirect, Q7 = Qt Quick + OSK, Q10 = multi-GB USB library → Gates A+C full, Gate B = dirs/IO/storage only, D3D11 guard set, landmines #19, #34, #50, #56, #60-ish logging set.

Run the intake, slice the rules, then execute. Never write code against the full-fat checklist when the port is a thin one — and never skip rules that the intake says apply.
