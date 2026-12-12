# Logging & Diagnostics Contract (applies from BUILD #1)

> **The rule:** after the first build runs once, every failure is *already* written
> somewhere retrievable. You never retrofit logging, and you never chase an error
> that never hit disk. If a debugging session starts with "we should add some
> logging", the contract was not applied — stop and apply it (30 minutes now saves
> days later).

This contract is **mandatory for every port class** (Gate A1 covers the boot log;
this doc is the full contract). `templates/xbox_boot_log.h` implements the code
side — copy it in and call three functions.

---

## 1. The four sinks — ALL live from build #1

| # | Sink | What it captures | Set up |
|---|---|---|---|
| 1 | **App boot log** `LocalState\<app>_boot.log` | Build identity, startup milestones, every logged HRESULT, PLM events, watchdog trips, fatal context | `templates/xbox_boot_log.h`: `BootLog::Get().Open(LocalState)` on **line 1** of `WinMain`, then `InstallCrashHandlers()` |
| 2 | **Crash handler set** | SEH, `std::terminate`, CRT invalid-parameter/purecall, allocation failure — each writes `FATAL …` + code + **stage** + flush before dying | `xbox_boot_log.h` `InstallCrashHandlers()` + wrap `WinMain` body in `__try/__except` calling `WriteException` |
| 3 | **Device Portal crash dumps** | Hard crashes that kill the process *before* any handler runs | Enable per-app crash-dump collection on the Dev Mode Device Portal (the *Crash dumps* setting — verify the exact page name on your build) on day one |
| 4 | **Live tail** | Real-time view without a debugger | `templates/xbox_wifi_log_server.h` TCP sidecar (`privateNetworkClientServer`) — the `devmode-limitations.md` log-sidecar pattern |

**Why sink 3 is non-negotiable:** `dbghelp.dll`/`MiniDumpWriteDump` are **not
loadable in AppContainer** — you cannot write your own minidumps. If crash dumps
are not enabled on the portal, a hard crash leaves *nothing*. (OutputDebugString
is debugger-only and guarded in release builds — it is **not** a sink.)

**Live diagnostics beyond your own log** (official Device Portal doc, 2025; FAQ Q125):
the portal's **Performance** page (CPU/mem/IO/net/GPU), the **ETW logging** page (live
providers by GUID, five trace levels, event table + CSV export — great for third-party
subsystems you can't instrument), and **Performance tracing** (WPR `.ETL` → WPA). For
REST scripting, CSRF blocks non-GETs — use an **`auto-` prefixed username**
(`curl -u auto-admin:pw`) to bypass, and remember WebSockets need `Origin == Host`.

## 2. Silent-failure ban (the "non-writing errors" rule)

Errors that never reach a sink are the expensive ones. Therefore:

1. **Every failing HRESULT is logged before it is returned, ignored, or swallowed.**
   Use `XLOG_HR(expr)` (from `xbox_boot_log.h`) — it evaluates once, logs
   `HR <fn>:<line> hr=0x… stage=<stage>` only on `FAILED(hr)`, and returns the
   value for further handling:
   ```cpp
   HRESULT hr = device->CreateSwapChain(...);
   XLOG_HR(hr);              // logs on failure — even if you ignore it below
   if (FAILED(hr)) return;   // fine now: the failure is on disk
   ```
2. **Banned patterns:** empty `catch (...) {}`, `if (FAILED(hr)) return;` with no
   log line, discarding `[[nodiscard]]` failures via casts on I/O or device paths.
3. **Expected failures** (capability probes, ACL checks, first-chance retries) are
   logged **once** with their outcome (`probe usb: readable=yes writeable=no`), not
   per-frame.
4. **Fatal paths flush and close** before aborting (`Fatal()` does this) — buffered
   writes die with the process.

## 3. Stage markers + lifecycle events (triage accelerators)

- **`XBOX_LOG_STAGE("name")`** at every init/loop phase (`"boot"`, `"d3d12-device"`,
  `"audio-init"`, `"usb-scan"`, `"guest-loop"`…). Every HR and FATAL line then says
  *where* the app was — this alone usually identifies the failing subsystem without
  a repro.
- **Log these events explicitly** (they explain crashes that look unrelated):
  - PLM: `suspend` / `resume` / `terminate` + reason (landmine #21/#33 family)
  - Audio device changes, render-thread stalls (audio lane)
  - USB discovery results + ACL probe outcome (filesystem lane, Linux-copy trap)
  - Startup milestones with QPC/`GetTickCount64` deltas vs the ~250 ms activation watchdog
  - Memory telemetry where available (`appMemory`, `extendedMemory` on the HEVC lane)
- On the crash path, the **last stage marker** is already in the FATAL line; keep
  hot-path logs to milestones so the file stays readable.

## 4. Retrieval map (where errors live, in order)

1. **`LocalState\<app>_boot.log`** — Device Portal **File Explorer** (or
   `scripts/xbox_deploy.py` log pull / Wi-Fi sidecar). Path on console:
   `LocalState` of your package family.
2. **Crash `.dmp`** from Device Portal crash-dump collection — opened in WinDbg
   (desktop). This is the only witness when even the FATAL line is missing.
3. **`scripts/xbox_log_triage.py <log>`** — HRESULT + landmine-signature decoder;
   maps log lines to landmine IDs and fixes.
4. **CI artifacts** — build/makeappx/signtool logs upload on failure (Gate C,
   `references/ci-uwp-failure-playbook.md`).

A missing `app_boot.log` after a run is itself a finding (sink 1 broken); a crash
with no FATAL line but a `.dmp` means a hard kill before handlers — use sink 3.

## 5. Logging smoke test — run after build #1, never again

- [ ] App launched once, then `app_boot.log` exists in `LocalState`
- [ ] It contains `=== BOOT SESSION START ===` **and** a build-identity line
      (add `XLOG("build " __DATE__ " " __TIME__ " ver 0.1.<run>.0")` at startup)
- [ ] Deliberate test failure logged: call `XLOG_HR(E_FAIL)` once in a debug path,
      confirm the `HR …` line appears, remove the call
- [ ] Crash dumps enabled on Device Portal for the package (sink 3)
- [ ] `xbox_log_triage.py` runs against the pulled log without errors
- [ ] `PORT_STATE.md` logging checkbox ticked

Once green, **stop touching logging** and debug everything from the map in §4.

## 6. CI & state integration

- CI must **upload logs as artifacts on failure** (build, makeappx, signtool) —
  a red run without its logs violates this contract.
- `templates/PORT_STATE.md` tracks the smoke test; the resume protocol
  (`references/port-state-and-resume.md`) reads logs **before** touching source.
