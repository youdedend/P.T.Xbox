# Xbox performance and log troubleshooting

Choose **Render resolution** in launcher **Options**, or open the in-game
Xbox Debug Menu with **LS + RS**, select Render resolution and press **A** to
cycle 720p, 900p, 1080p and Native. Changes apply during gameplay and are saved;
the menu reports if saving fails. Existing settings default to 720p. The first
three choices limit the gameplay scene to 1280×720, 1600×900 or 1920×1080,
preserving aspect ratio and never enlarging a smaller display. Native uses the
actual display render extent (potentially 4K). The system HDMI mode and
swapchain remain unchanged; the existing D3D12 fitted composite scales the
scene to the display. The launcher continues at display resolution. Higher
settings may reduce FPS, use more memory and affect in-game overlay resolution.
The 60 FPS target is not a guarantee: CPU stalls, shader compilation, streaming,
a 30 FPS cap, VSync, display refresh and Xbox Dev Mode limits can all affect it.

## Experimental FSR 1 EASU

Turn **FSR 1 EASU** on in launcher **Options**, or use **LS + RS** in game and
select that row. It is off by default, saved and can be toggled live. Set
**Render resolution** below the actual display extent (for example, 720p on
a 1080p output); Native at 1:1 has nothing to upscale. The debug menu shows
whether EASU is active, waiting for SDR or a lower resolution, or unavailable.

This is AMD's FSR 1 **EASU spatial scaling only**; RCAS sharpening is not
implemented. It runs only for SDR presentation. HDR, 1:1, downscaling, XR and
screenshots use the existing composite path; a failed pipeline also falls
back to that path. Some game overlays already drawn into the scene are scaled;
the top UI layer remains separately composited. The launcher is unaffected.
EASU adds GPU work compared with the previous basic scaler. Any performance
benefit comes from the lower render resolution, not from EASU itself, and a 4K
upscale or the first pipeline creation may be costly. No performance or visual
quality result is confirmed until tested on the console.

The gameplay HUD's milliseconds are **present intervals**, not GPU time. Every
ten seconds `pt.log` records average CPU/GPU timings and a separate present
interval summary (p95, p99, maximum and intervals above 17.5 ms). For a useful
comparison, run the same hallway section for at least 30 seconds, with the same
settings and display mode. The first run can include asset and shader warmup.

## Where the current logs are

* Device Portal → the installed package's **LocalState** → `pt_boot.log` and
  `pt.log`. Each new *process* starts with a UTC/build session banner. Resuming
  a suspended app is not a new process; its lifecycle events are appended.
* `pt_boot.prev.log` and `pt.prev.log` are previous-session backups. If rotation
  fails, the app reports the error and starts a fresh current file; the last
  good backup is not intentionally overwritten by a partial copy.
* A separate asynchronous `pt.log` mirror is opened **only in the active game
  folder when it is outside LocalState and on a drive path**. LocalState often
  resides on Q:; it is not a USB drive. If game files were copied from USB to
  LocalState, the original USB folder is not automatically a live mirror.
  Choose the USB game folder in the storage browser if a mirror there is needed.
  The mirror can lag behind LocalState, and on a full queue or failed drive
  writes it can be incomplete. Diagnostics shows errors, rotation errors and
  dropped mirror lines.
* Launcher **Debug → X Details** shows exact paths and sink state. The export
  action flushes the LocalState session log and copies it and the boot log to
  the active USB game folder as `pt-export.log` and `pt_boot-export.log`.
  Those exports are snapshots, not live files. Slow USB writes do not block the
  gameplay producer, but clean shutdown may wait while the queue drains.

If both current files still show an old build/session after a full quit and
relaunch (rather than resume), send both files plus a photo of Debug → Details.
Check the installed package family and file path before comparing timestamps;
a reinstall or multiple installed packages may have different LocalState
folders. Until this is tested on console, the root cause of stale files remains
unconfirmed.
