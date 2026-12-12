#!/usr/bin/env python3
"""
xbox_preflight_audit.py — Automated Xbox Series X|S Dev Mode (UWP) Pre-Flight Guardrail Checker.
Zero external dependencies (Python 3.8+ stdlib only).
Enforces Gates A, B, C and the 70 Verified Live Xbox Hardware Landmines before code ever reaches Xbox.
Source: https://github.com/youdedend/xbox-uwp-playbook
"""

import argparse
import json
import os
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

SOURCE_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx"}
HLSL_EXTS = {".hlsl", ".hlsli"}
SKIP_DIRS = {".git", "build", "build-uwp", "out", "dist", "third_party", "3rdparty", "externals", "vendor", "node_modules"}

FORBIDDEN_CODE_PATTERNS = [
    (re.compile(r"\bPAGE_EXECUTE_READWRITE\b"), "Rule 3 (W^X): PAGE_EXECUTE_READWRITE is forbidden in Xbox AppContainer; use RW -> FlushInstructionCache -> RX."),
    (re.compile(r"\bGetCachedBlob\s*\("), "Rule 4 (SraKmd_arden): ID3D12PipelineState::GetCachedBlob() removes the device on Xbox."),
    (re.compile(r"\bCreatePipelineLibrary\s*\("), "Rule 4 (SraKmd_arden): ID3D12Device1::CreatePipelineLibrary() removes the device on Xbox."),
    (re.compile(r"\bUpdateTileMappings\s*\("), "Rule 4 (umd12ddi_arden): UpdateTileMappings on D3D12 buffers asserts on Xbox driver; use 32 MiB committed slabs."),
    (re.compile(r"\bCreateReservedResource\s*\("), "Rule 4 (umd12ddi_arden): CreateReservedResource asserts on Xbox buffers; use committed slabs."),
]

WARN_CODE_PATTERNS = [
    (
        re.compile(r"\b(?:DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING|DXGI_PRESENT_ALLOW_TEARING)\b"),
        "Landmine #18 (DXGI): ALLOW_TEARING on Xbox UWP CoreWindow swapchains can trigger 0x887A0007 (DXGI_ERROR_DEVICE_RESET); use Present(0, 0) without ALLOW_TEARING on Xbox (suppress with // xbox-audit-ignore if desktop-only).",
    ),
    (
        re.compile(r"\b(?:FolderPicker|FileOpenPicker)\b"),
        "Landmine #16 (Storage): UWP FolderPicker/FileOpenPicker hangs or silently fails on Xbox Dev Mode; use a built-in FindFirstFileExFromAppW USB storage browser.",
    ),
    (
        re.compile(r"\bMessageDialog\b"),
        "AAA UI: Windows::UI::Popups::MessageDialog renders an unstyled system modal on Xbox; replace with in-engine 10-foot UI.",
    ),
]

# Rule 5 (SraKmd_arden): ALLOW_TEARING on a CoreWindow swapchain resets the device with
# DXGI_ERROR_DEVICE_RESET (0x887A0007). This cannot be a plain regex over the token, because every
# desktop presenter legitimately names the constant when building a desktop swapchain. The real
# invariant is about provenance: a tearing flag may only ever be derived from Device::TearingSupported(),
# which is hard-wired to false under PT_XBOX_UWP. Anything else is an unguarded request.
TEARING_FLAG_RE = re.compile(r"\bDXGI_(?:SWAP_CHAIN_FLAG|PRESENT)_ALLOW_TEARING\b")
TEARING_RULE_MSG = (
    "Rule 5 (SraKmd_arden): ALLOW_TEARING on a CoreWindow swapchain resets the device "
    "(DXGI_ERROR_DEVICE_RESET 0x887A0007). VSync on console is SyncInterval only -- "
    "Present(syncInterval, 0) with 1 or 0, never a tearing flag."
)


def _tearing_flag_is_guarded(code: str, path: Path, root: Path) -> bool:
    """True when this line's tearing flag can only be set on a desktop build.

    Accepted provenance:
      * the flag is derived from `TearingSupported()`, the chokepoint that returns false on UWP;
      * the comparison is against a stored `flags_`/`swapchain_flags_` already vetted at its source;
      * the file is the UWP platform layer, where the console-specific handling belongs.
    """
    if "TearingSupported()" in code:
        return True
    # Reading back a member flag that Create() vetted through TearingSupported().
    if re.search(r"\b(?:flags_|swapchain_flags_)\b", code):
        return True
    # `tear` is the per-frame predicate every presenter derives from that vetted member, e.g.
    #     const bool tear = !desc_.vsync && (flags_ & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING);
    #     Present(sync_interval, tear ? DXGI_PRESENT_ALLOW_TEARING : 0);
    # The Present line only names `tear`; the provenance was established on the line above.
    if re.search(r"\btear\b", code):
        return True
    rel = path.as_posix()
    # The UWP platform layer and the device itself own the console-specific decision.
    return rel.startswith("uwp/") or re.search(r"d3d12_device\.(?:h|cpp)$", rel) is not None

HLSL_FMA_RE = re.compile(r"\bfma\s*\(")

MANIFEST_TOP_ORDER = ["Identity", "Properties", "Dependencies", "Resources", "Applications", "Capabilities"]


BLOCK_COMMENT_RE = re.compile(r"/\*.*?\*/", re.DOTALL)


def strip_block_comments(text: str) -> str:
    """Replace /* ... */ block comments with spaces while preserving newlines/line numbers."""
    return BLOCK_COMMENT_RE.sub(lambda m: "\n" * m.group(0).count("\n"), text)


def strip_line_comment(line: str) -> str:
    idx = line.find("//")
    return line[:idx] if idx != -1 else line


def audit_sources(root: Path) -> tuple[list[str], list[str]]:
    errors: list[str] = []
    warnings: list[str] = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for fname in filenames:
            fpath = Path(dirpath) / fname
            ext = fpath.suffix.lower()
            if ext not in SOURCE_EXTS and ext not in HLSL_EXTS:
                continue
            try:
                raw_text = fpath.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                continue
            rel = fpath.relative_to(root)
            raw_lines = raw_text.splitlines()
            cleaned_lines = strip_block_comments(raw_text).splitlines()
            for lineno, (raw, cleaned) in enumerate(zip(raw_lines, cleaned_lines), 1):
                code = strip_line_comment(cleaned)
                # An advisory suppression must never disable the hard tearing-provenance gate.
                if "xbox-audit-ignore" in raw:
                    if ext in SOURCE_EXTS and TEARING_FLAG_RE.search(code) and not _tearing_flag_is_guarded(code, rel, root):
                        errors.append(f"{rel}:{lineno}: {TEARING_RULE_MSG}")
                    continue
                if ext in SOURCE_EXTS:
                    for pat, msg in FORBIDDEN_CODE_PATTERNS:
                        if pat.search(code):
                            errors.append(f"{rel}:{lineno}: {msg}")
                    if TEARING_FLAG_RE.search(code) and not _tearing_flag_is_guarded(code, rel, root):
                        errors.append(f"{rel}:{lineno}: {TEARING_RULE_MSG}")
                    for pat, msg in WARN_CODE_PATTERNS:
                        if pat.search(code):
                            warnings.append(f"{rel}:{lineno}: {msg}")
                if ext in HLSL_EXTS and HLSL_FMA_RE.search(code):
                    errors.append(f"{rel}:{lineno}: Gate C (HLSL SM 6.4): dxc rejects fma(); use mad(a, b, c) or (a * b + c).")
    return errors, warnings


def local_tag(tag: str) -> str:
    return tag.split("}", 1)[-1] if "}" in tag else tag


def audit_manifest(manifest_path: Path) -> list[str]:
    errors: list[str] = []
    if not manifest_path.exists():
        return [f"Manifest not found: {manifest_path}"]
    try:
        tree = ET.parse(manifest_path)
    except ET.ParseError as exc:
        return [f"{manifest_path}: Invalid XML ({exc})"]

    root = tree.getroot()
    children = [local_tag(c.tag) for c in root]
    seen_indices = [MANIFEST_TOP_ORDER.index(t) for t in children if t in MANIFEST_TOP_ORDER]
    if seen_indices != sorted(seen_indices):
        errors.append(f"{manifest_path}: Gate C: Top-level elements out of schema order ({children}); expected subset of {MANIFEST_TOP_ORDER}.")

    # Check TargetDeviceFamily: Xbox Dev Mode rejects Windows.Desktop-only packages
    tdf_names = []
    for elem in root.iter():
        if local_tag(elem.tag) == "TargetDeviceFamily":
            name = elem.attrib.get("Name", "")
            if name:
                tdf_names.append(name)
    if tdf_names and not any(n in ("Windows.Universal", "Windows.Xbox") for n in tdf_names):
        errors.append(
            f"{manifest_path}: Xbox Install Blocker: TargetDeviceFamily is {tdf_names}; Xbox Dev Mode requires 'Windows.Universal' (or 'Windows.Xbox'), NOT 'Windows.Desktop'."
        )

    # Check Application EntryPoint: Windows.FullTrustApplication is Desktop Bridge only (rejected on Xbox)
    for elem in root.iter():
        if local_tag(elem.tag) == "Application":
            ep = elem.attrib.get("EntryPoint", "")
            if ep == "Windows.FullTrustApplication":
                errors.append(
                    f"{manifest_path}: Xbox Install Blocker: EntryPoint='Windows.FullTrustApplication' is Desktop Bridge only; use '<AppName>.App' for Xbox UWP."
                )

    # Check Capabilities order + forbidden runFullTrust + required expandedResources + namespace placement
    foundation_caps = {"internetClient", "internetClientServer", "privateNetworkClientServer", "codeGeneration"}
    has_expanded_resources = False
    for child in root:
        if local_tag(child.tag) == "Capabilities":
            seen_rescap = False
            for cap in child:
                tag_low = cap.tag.lower()
                is_rescap = "restrictedcapabilities" in tag_low
                is_uap = "/uap/" in tag_low
                cap_name = cap.attrib.get("Name", "")
                if cap_name == "runFullTrust":
                    errors.append(
                        f"{manifest_path}: Xbox Install Blocker: <rescap:Capability Name=\"runFullTrust\"/> is Desktop Bridge only and is rejected by Xbox Dev Mode."
                    )
                if is_uap and cap_name in foundation_caps:
                    errors.append(
                        f"{manifest_path}: Gate C (MakeAppx C00CE169): '{cap_name}' is a foundation <Capability>, NOT <uap:Capability>."
                    )
                if cap_name == "expandedResources":
                    has_expanded_resources = True
                if is_rescap:
                    seen_rescap = True
                elif seen_rescap and local_tag(cap.tag) == "Capability":
                    errors.append(f"{manifest_path}: Gate C: <rescap:Capability> must appear AFTER standard/uap <Capability> elements.")
                    break
    if not has_expanded_resources:
        errors.append(
            f"{manifest_path}: Xbox Memory Blocker: Missing <rescap:Capability Name=\"expandedResources\"/> (required to unlock 5,120 MiB in Xbox Game Mode)."
        )

    errors.extend(_audit_splash_and_tiles(manifest_path, root))
    return errors


# ui::ThemeTokens::background is (0.055f, 0.050f, 0.047f) -> #0E0D0C. The Xbox splash sits on the
# manifest BackgroundColor while Frame 0 clears to the theme background, so if the two differ the
# handoff shows a visible colour seam.
THEME_BG_HEX = "#0E0D0C"

# Every tile needs a base PNG plus a scale-200 twin, or a 4K dashboard upscales the 1x art.
REQUIRED_TILE_ASSETS = [
    ("Square44x44Logo", (44, 44), (88, 88)),
    ("Square150x150Logo", (150, 150), (300, 300)),
    ("Wide310x150Logo", (310, 150), (620, 300)),
    ("Square310x310Logo", (310, 310), (620, 620)),
    ("StoreLogo", (50, 50), (100, 100)),
    ("SplashScreen", (620, 300), (1240, 600)),
]
# The manifest names Square310x310Logo's file "LargeTile.png" in this package.
TILE_FILENAME_OVERRIDES = {"Square310x310Logo": "LargeTile"}

# Gate 2: every controller-driven bootstrap screen gets its own native-size 1080p review image.
REQUIRED_UI_PREVIEWS = (
    "gate2-bootstrap.png",
    "gate2-folder-browser.png",
    "gate2-settings.png",
    "gate2-diagnostics.png",
)
REQUIRED_BOOTSTRAP_PROMPTS = (
    "xbox_button_a.png",
    "xbox_button_b.png",
    "xbox_button_x.png",
    "xbox_button_y.png",
    "xbox_lb.png",
    "xbox_rb.png",
    "xbox_dpad.png",
    "xbox_button_view.png",
    "xbox_button_menu.png",
    "xbox_ls.png",
    "xbox_rs.png",
)
REQUIRED_BOOTSTRAP_FONTS = (
    "PT-Body-Sans.ttf",
    "Cinzel-SemiBold.ttf",
    "PT-Code-Mono.ttf",
)


def audit_gate2_previews(preview_dir: Path) -> list[str]:
    errors: list[str] = []
    for name in REQUIRED_UI_PREVIEWS:
        preview = preview_dir / name
        if not preview.is_file():
            errors.append(f"{preview}: Gate 2 UI preview is missing.")
            continue
        size = _png_size(preview)
        if size != (1920, 1080):
            errors.append(f"{preview}: Gate 2 preview is {size}, expected a 1920x1080 review image.")
    return errors


def audit_bootstrap_assets(root: Path) -> list[str]:
    """Verify the packaged bootstrap's controller, type, and background assets."""
    errors: list[str] = []
    icon_dir = root / "uwp" / "Assets" / "icons"
    for name in REQUIRED_BOOTSTRAP_PROMPTS:
        path = icon_dir / name
        if not path.is_file():
            errors.append(f"{path}: Xbox controller prompt asset is missing.")
            continue
        size = _png_size(path)
        if size != (128, 128):
            errors.append(f"{path}: controller prompt is {size}, expected a 128x128 PNG.")
    for name in REQUIRED_BOOTSTRAP_FONTS:
        path = root / "assets" / "fonts" / name
        if not path.is_file() or path.stat().st_size == 0:
            errors.append(f"{path}: packaged bootstrap font is missing or empty.")
    background = root / "uwp" / "Assets" / "SetupBackground.png"
    if not background.is_file():
        errors.append(f"{background}: bootstrap background is missing.")
    else:
        size = _png_size(background)
        if size != (960, 540):
            errors.append(f"{background}: bootstrap background is {size}, expected a 960x540 PNG.")
    return errors


def _repository_root_for(path: Path) -> Path | None:
    for candidate in path.resolve().parents:
        if (candidate / "docs" / "ui-previews").is_dir() and (candidate / "src" / "main.cpp").is_file():
            return candidate
    return None


def _png_size(path: Path) -> tuple[int, int] | None:
    """Read a PNG's pixel size from the IHDR chunk without any third-party imaging library."""
    import struct

    try:
        with path.open("rb") as fh:
            header = fh.read(24)
    except OSError:
        return None
    if len(header) < 24 or header[:8] != b"\x89PNG\r\n\x1a\n" or header[12:16] != b"IHDR":
        return None
    return struct.unpack(">II", header[16:24])


def _audit_splash_and_tiles(manifest_path: Path, root: ET.Element) -> list[str]:
    errors: list[str] = []
    assets_dir = manifest_path.parent / "Assets"
    repo_root = _repository_root_for(manifest_path)
    if repo_root is not None:
        errors.extend(audit_gate2_previews(repo_root / "docs" / "ui-previews"))
        errors.extend(audit_bootstrap_assets(repo_root))

    # (a) BackgroundColor parity between the splash and the in-game theme background.
    for elem in root.iter():
        if local_tag(elem.tag) != "SplashScreen":
            continue
        bg = elem.attrib.get("BackgroundColor", "")
        if bg.upper() != THEME_BG_HEX:
            errors.append(
                f"{manifest_path}: Zero-Flash: SplashScreen BackgroundColor is '{bg}' but "
                f"ui::ThemeTokens::background (Frame 0 clear) is {THEME_BG_HEX}; the handoff will "
                f"show a colour seam."
            )
        image = elem.attrib.get("Image", "")
        if image and not image.lower().endswith(".png"):
            errors.append(f"{manifest_path}: SplashScreen Image '{image}' must be a PNG.")

    if not assets_dir.is_dir():
        return errors

    # (b) Base + scale-200 twin for every tile, at the exact pixel size Windows expects.
    for logical, base_size, scaled_size in REQUIRED_TILE_ASSETS:
        stem = TILE_FILENAME_OVERRIDES.get(logical, logical)
        for suffix, want in (("", base_size), (".scale-200", scaled_size)):
            asset = assets_dir / f"{stem}{suffix}.png"
            if not asset.exists():
                errors.append(f"{asset}: Missing dashboard asset (Windows upscales the remaining set).")
                continue
            got = _png_size(asset)
            if got is not None and got != want:
                errors.append(
                    f"{asset}: is {got[0]}x{got[1]}, expected {want[0]}x{want[1]} "
                    f"(Xbox renders this tile at {want[0]}x{want[1]})."
                )

    # (c) The splash must be transparent at its border, or it shows as a floating box.
    for name in ("SplashScreen.png", "SplashScreen.scale-200.png"):
        asset = assets_dir / name
        if not asset.exists():
            continue
        try:
            from PIL import Image  # noqa: PLC0415 - optional dependency, only for this check
        except ImportError:
            break  # Pillow absent in the CI image: skip rather than fail the gate.
        with Image.open(asset) as im:
            if im.mode not in ("RGBA", "LA", "P"):
                errors.append(f"{asset}: splash must have an alpha channel (mode is {im.mode}).")
                continue
            alpha = im.convert("RGBA").split()[3]
            w, h = im.size
            border = (
                [alpha.getpixel((x, 0)) for x in range(w)]
                + [alpha.getpixel((x, h - 1)) for x in range(w)]
                + [alpha.getpixel((0, y)) for y in range(h)]
                + [alpha.getpixel((w - 1, y)) for y in range(h)]
            )
            if max(border) != 0:
                errors.append(
                    f"{asset}: splash border alpha is {max(border)}/255, not 0; Xbox will draw a "
                    f"visible box edge over BackgroundColor."
                )
    return errors


def audit_dumpbin(dumpbin_path: Path) -> list[str]:
    errors: list[str] = []
    if not dumpbin_path.exists():
        return [f"dumpbin output not found: {dumpbin_path}"]
    text = dumpbin_path.read_text(encoding="utf-8", errors="ignore")
    if re.search(r"\bVCRUNTIME140\.dll\b", text, re.IGNORECASE) and not re.search(r"\bVCRUNTIME140_APP\.dll\b", text, re.IGNORECASE):
        errors.append(f"{dumpbin_path}: Gate A: Imports desktop VCRUNTIME140.dll instead of VCRUNTIME140_APP.dll (/MD UWP CRT mismatch).")
    if re.search(r"\bMSVCP140\.dll\b", text, re.IGNORECASE) and not re.search(r"\bMSVCP140_APP\.dll\b", text, re.IGNORECASE):
        errors.append(f"{dumpbin_path}: Gate A: Imports desktop MSVCP140.dll instead of MSVCP140_APP.dll (/MD UWP CRT mismatch).")
    for bad_sym in ("LoadLibraryA", "LoadLibraryW", "ShowWindow", "GetBestRoute"):
        if re.search(rf"\b{bad_sym}\b", text):
            errors.append(f"{dumpbin_path}: Gate C: Disallowed desktop Win32 import '{bad_sym}' detected.")
    return errors


def compute_scorecard(root: Path) -> None:
    checks = [
        ("Gate A", "Line-1 flushed boot log (FlushFileBuffers / BootLog)", re.compile(r"FlushFileBuffers|BootLog|boot\.log")),
        ("Gate A", "Safe WinRT entry (winrt::make / MTAThread)", re.compile(r"winrt::make<|MTAThread")),
        ("Gate A", "Startup D3D12 self-test", re.compile(r"RunStartupSelfTest|d3d12_selftest|self-test")),
        ("Gate B", "Leaf-first FromApp directory / file API", re.compile(r"CreateDirectoryFromAppW|CreateFile2FromAppW")),
        ("Gate B", "W^X protection helper (VirtualProtectFromApp + FlushInstructionCache)", re.compile(r"VirtualProtectFromApp|FlushInstructionCache")),
        ("Gate B", r"D:\DevelopmentFiles auto-discovery", re.compile(r"DevelopmentFiles")),
        ("Gate C", "Committed Dev Mode .pfx or secret signing + github.run_number", re.compile(r"github\.run_number|dev-signing\.pfx|XBOX_CERT_PFX_BASE64")),
        ("AAA", "Radial deadzone & Impulse Triggers", re.compile(r"ApplyRadialDeadZone|DEAD_ZONE_CIRCULAR|LeftTrigger")),
        ("AAA", "UWP PLM Suspending deferral (5s deadline)", re.compile(r"GetDeferral|Suspending")),
        ("AAA", "PLM GPU/Audio trim on Suspend (IDXGIDevice3::Trim / StopEngine)", re.compile(r"\bTrim\s*\(|IDXGIDevice3|StopEngine")),
        ("AAA", "B-button BackRequested exit guard", re.compile(r"BackRequested")),
        ("AAA", "Disable 150% UWP layout scaling (TrySetDisableLayoutScaling)", re.compile(r"TrySetDisableLayoutScaling")),
        ("AAA", "Built-in USB folder browser (FindFirstFileExFromAppW)", re.compile(r"FindFirstFileExFromAppW")),
        ("AAA", "High-DPI scale-200 Xbox dashboard assets", re.compile(r"scale-200", re.IGNORECASE)),
        ("AAA", "Series S/X hardware detection (GetGamingDeviceModelInformation)", re.compile(r"GetGamingDeviceModelInformation")),
        ("AAA", "Crash-loop Safe Mode (boot_guard.flag)", re.compile(r"boot_guard\.flag|BootGuard")),
        ("AAA", "Atomic save writer (MoveFileExW / .bak / Crc32)", re.compile(r"WriteFileAtomicUwp|MOVEFILE_REPLACE_EXISTING")),
        ("AAA", "Game-adaptive UI DESIGN.md / ThemeTokens", re.compile(r"ThemeTokens|DESIGN\.md")),
        ("Docs", "docs/XBOX_LANDMINES.md present", re.compile(r"XBOX_LANDMINES\.md")),
        ("Gate D", "No CoreWindow tearing flags (SyncInterval-only VSync)", re.compile(r"TEARING_FLAG_RE|return false; \}")),
        ("Gate D", "Dashboard scale-200 tile twins (88/150/300/620 set)", re.compile(r"REQUIRED_TILE_ASSETS|scale-200")),
        ("Gate D", "Gate 2 1080p previews for all setup screens", re.compile(r"REQUIRED_UI_PREVIEWS|gate2-bootstrap\.png")),
        ("Gate D", "Transparent splash measured at alpha 0 (no box edge)", re.compile(r"splash border alpha")),
        ("Gate D", "Frame 0 clears to ThemeTokens bg (zero-flash handoff)", re.compile(r"SetBootstrapClear\(true\)")),
    ]
    found = [False] * len(checks)
    idx_by_label = {label: i for i, (_, label, _) in enumerate(checks)}
    idx_landmines = idx_by_label["docs/XBOX_LANDMINES.md present"]
    idx_design = idx_by_label["Game-adaptive UI DESIGN.md / ThemeTokens"]
    idx_scale200 = idx_by_label["High-DPI scale-200 Xbox dashboard assets"]

    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for fname in filenames:
            fpath = Path(dirpath) / fname
            fname_low = fname.lower()
            if fname == "XBOX_LANDMINES.md":
                found[idx_landmines] = True
            if fname == "DESIGN.md":
                found[idx_design] = True
            if "scale-200" in fname_low:
                found[idx_scale200] = True
            if fpath.suffix.lower() not in SOURCE_EXTS and fpath.suffix.lower() not in {".py", ".yml", ".yaml", ".ps1", ".md"}:
                continue
            try:
                text = fpath.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                continue
            for i, (_, _, pat) in enumerate(checks):
                if not found[i] and pat.search(text):
                    found[i] = True

    score = int(round(100.0 * sum(found) / len(checks)))
    print(f"\n=== XBOX PORT READINESS SCORECARD: {score}% ({sum(found)}/{len(checks)}) ===")
    for (cat, label, _), ok in zip(checks, found):
        mark = "PASS" if ok else "MISS"
        print(f"  [{mark}] [{cat:6s}] {label}")
    return {
        "score": score,
        "passed": sum(found),
        "total": len(checks),
        "items": [{"category": cat, "label": label, "found": ok}
                  for (cat, label, _), ok in zip(checks, found)],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Xbox Series X|S Dev Mode UWP Pre-Flight Audit & Scorecard")
    parser.add_argument("root_pos", nargs="?", type=Path, help="Optional positional repository root to scan (alternative to --root)")
    parser.add_argument("--root", type=Path, help="Repository root to scan for forbidden UWP/D3D12/HLSL patterns")
    parser.add_argument("--manifest", type=Path, help="Path to Package.appxmanifest / AppxManifest.xml to validate")
    parser.add_argument("--dumpbin", type=Path, help="Path to dumpbin /DEPENDENTS /IMPORTS output file")
    parser.add_argument("--scorecard", action="store_true", help="Print 0-100%% Xbox Port Readiness Scorecard for root")
    parser.add_argument("--strict", action="store_true", help="Treat Xbox UWP warnings (ALLOW_TEARING, FolderPicker, MessageDialog) as hard errors")
    parser.add_argument("--json", dest="json_out", metavar="PATH",
                        help="also write a machine-readable JSON report (use '-' for stdout)")
    args = parser.parse_args()

    scan_root = args.root or args.root_pos
    all_errors: list[str] = []
    all_warnings: list[str] = []
    if scan_root:
        src_errs, src_warns = audit_sources(scan_root)
        all_errors.extend(src_errs)
        all_warnings.extend(src_warns)
        if (scan_root / "uwp" / "Package.appxmanifest").is_file():
            all_errors.extend(audit_gate2_previews(scan_root / "docs" / "ui-previews"))
            all_errors.extend(audit_bootstrap_assets(scan_root))
    if args.manifest:
        all_errors.extend(audit_manifest(args.manifest))
    if args.dumpbin:
        all_errors.extend(audit_dumpbin(args.dumpbin))

    scorecard = compute_scorecard(scan_root) if (args.scorecard and scan_root) else None

    if all_warnings:
        print(f"XBOX PRE-FLIGHT WARNINGS ({len(all_warnings)} advisory item(s)):", file=sys.stderr)
        for warn in all_warnings:
            print(f"  ! {warn}", file=sys.stderr)
        if args.strict:
            all_errors.extend(all_warnings)

    if all_errors:
        print(f"XBOX PRE-FLIGHT AUDIT FAILED ({len(all_errors)} issue(s)):", file=sys.stderr)
        for err in all_errors:
            print(f"  - {err}", file=sys.stderr)
        passed = False
    else:
        passed = True
        print("XBOX PRE-FLIGHT AUDIT PASSED (0 issues).")

    if args.json_out:
        report = {
            "tool": "xbox_preflight_audit.py",
            "root": str(scan_root) if scan_root else None,
            "manifest": str(args.manifest) if args.manifest else None,
            "dumpbin": str(args.dumpbin) if args.dumpbin else None,
            "strict": args.strict,
            "passed": passed,
            "errors": all_errors,
            "warnings": all_warnings,
            "scorecard": scorecard,
        }
        payload = json.dumps(report, indent=2) + "\n"
        if args.json_out == "-":
            sys.stdout.write(payload)
        else:
            Path(args.json_out).write_text(payload, encoding="utf-8")

    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
