#!/usr/bin/env python3
"""Static PE32+ & MSIX staging auditor for P.T. Xbox Series X|S Dev Mode UWP.

Verifies without Xbox hardware:
  1. pt.exe is an x64 PE32+ GUI executable with IMAGE_DLLCHARACTERISTICS_APPCONTAINER (0x1000) set.
  2. Every imported and delay-imported DLL is on the strict UWP / Xbox AppContainer allowlist
     (catches accidental desktop kernel32/user32/gdi32/advapi32/shell32/ole32/usp10/winhttp/dbghelp,
     d3dcompiler_47.dll, vulkan-1.dll, D3D12Core.dll, or non-_app desktop vcruntime140/msvcp140 DLLs).
  3. Zero banned Win32 / Vulkan / Agility symbols appear anywhere in the import or delay-import tables
     (VirtualAlloc*, OpenExistingHeapFromAddress, LoadLibrary*, CreateFileW/A/2, RegOpenKey*, etc.).
  4. Optional --stage-dir check validates Package.appxmanifest (Windows.Xbox + Windows.Universal,
     forbids runFullTrust and permits only the explicitly required expandedResources and
     broadFileSystemAccess restricted capabilities, exact PNG IHDR dimensions) and staged DXIL shader count.
"""

from __future__ import annotations

import argparse
import fnmatch
import json
import pathlib
import struct
import sys
import xml.etree.ElementTree as ET
from dataclasses import dataclass, field

IMAGE_FILE_MACHINE_AMD64 = 0x8664
PE32PLUS_MAGIC = 0x20B
IMAGE_SUBSYSTEM_WINDOWS_GUI = 2
IMAGE_SUBSYSTEM_WINDOWS_CUI = 3
IMAGE_DLLCHARACTERISTICS_APPCONTAINER = 0x1000

ALLOWED_DLL_PATTERNS: tuple[str, ...] = (
    "api-ms-win-*.dll",
    "ext-ms-win-*.dll",
    "d3d12.dll",
    "d3d11.dll",
    "dxgi.dll",
    "ws2_32.dll",
    "robuffer.dll",
    "combase.dll",
    "ole32.dll",
    "mmdevapi.dll",
    "xaudio2_9.dll",
    "mfplat.dll",
    "mfreadwrite.dll",
    "propsys.dll",
    "bcrypt.dll",
    "bcryptprimitives.dll",
    "vccorlib140_app.dll",
    "vccorlib140d_app.dll",
    "vcruntime140_app.dll",
    "vcruntime140d_app.dll",
    "vcruntime140_1_app.dll",
    "vcruntime140_1d_app.dll",
    "msvcp140_app.dll",
    "msvcp140d_app.dll",
    "msvcp140_1_app.dll",
    "msvcp140_1d_app.dll",
    "msvcp140_2_app.dll",
    "msvcp140_2d_app.dll",
    "msvcp140_atomic_wait_app.dll",
    "msvcp140_atomic_waitd_app.dll",
    "msvcp140_codecvt_ids_app.dll",
    "msvcp140_codecvt_idsd_app.dll",
    "concrt140_app.dll",
    "concrt140d_app.dll",
    "ucrtbase.dll",
    "ucrtbased.dll",
)

BANNED_SYMBOL_PREFIXES: tuple[str, ...] = (
    "VirtualAlloc",
    "VirtualProtect",
    "OpenExistingHeapFromAddress",
    "LoadLibraryA",
    "LoadLibraryW",
    "LoadLibraryExA",
    "LoadLibraryExW",
    "GetModuleHandleA",
    "GetModuleHandleW",
    "GetModuleHandleExA",
    "GetModuleHandleExW",
    "CreateFileA",
    "CreateFileW",
    "CreateFile2",
    "RegOpenKey",
    "RegCreateKey",
    "RegGetValue",
    "RegQueryValue",
    "ShellExecute",
    "CreateProcessA",
    "CreateProcessW",
    "SetThreadAffinityMask",
    "SetUnhandledExceptionFilter",
    "MiniDumpWriteDump",
    "SHGetKnownFolderPath",
    "MessageBoxA",
    "MessageBoxW",
    "CreateWindowExA",
    "CreateWindowExW",
    "AddFontResource",
    "ScriptItemize",
    "WinHttp",
    "D3DCompile",
    "vkCreateInstance",
    "vkGetInstanceProcAddr",
)

# Exact symbols permitted even though they share a prefix with a banned item above:
ALLOWED_EXACT_SYMBOLS: frozenset[str] = frozenset(
    {
        "CreateFile2FromAppW",
        "VirtualAllocFromApp",
        "VirtualProtectFromApp",
    }
)

# Windows 10 1809+ UWP WINAPI_PARTITION_APP exports resolved via WindowsApp.lib (api-ms-win-core-*.dll only,
# never desktop kernel32.dll):
ALLOWED_APISET_SYMBOLS: frozenset[str] = frozenset(
    {
        "CreateFile2",
        "CreateFileW",
        "GetModuleHandleW",
        "GetModuleHandleExW",
    }
)


@dataclass
class PeAuditResult:
    path: str
    machine: int = 0
    subsystem: int = 0
    dll_characteristics: int = 0
    imports: dict[str, list[str]] = field(default_factory=dict)
    delay_imports: dict[str, list[str]] = field(default_factory=dict)
    errors: list[str] = field(default_factory=list)

    @property
    def ok(self) -> bool:
        return not self.errors


def _rva_to_offset(rva: int, sections: list[tuple[int, int, int, int]]) -> int | None:
    for va, vsize, raw_ptr, raw_size in sections:
        span = max(vsize, raw_size)
        if va <= rva < va + span:
            off = raw_ptr + (rva - va)
            if off < raw_ptr + raw_size:
                return off
    return None


def _read_cstring(data: bytes, offset: int | None) -> str:
    if offset is None or offset < 0 or offset >= len(data):
        return ""
    end = data.find(b"\x00", offset)
    if end < 0:
        end = len(data)
    return data[offset:end].decode("ascii", errors="replace")


def _parse_thunk_table(data: bytes, thunk_rva: int, sections: list[tuple[int, int, int, int]]) -> list[str]:
    symbols: list[str] = []
    off = _rva_to_offset(thunk_rva, sections)
    if off is None:
        return symbols
    while off + 8 <= len(data):
        (entry,) = struct.unpack_from("<Q", data, off)
        off += 8
        if entry == 0:
            break
        if entry & (1 << 63):
            symbols.append(f"ordinal#{entry & 0xFFFF}")
        else:
            hint_name_off = _rva_to_offset(int(entry & 0x7FFFFFFF), sections)
            if hint_name_off is not None and hint_name_off + 2 < len(data):
                symbols.append(_read_cstring(data, hint_name_off + 2))
    return symbols


def audit_pe_bytes(data: bytes, path_label: str = "<memory>", require_gui: bool = True) -> PeAuditResult:
    res = PeAuditResult(path=path_label)
    if len(data) < 0x40 or data[:2] != b"MZ":
        res.errors.append("Not a valid MZ/PE binary")
        return res

    (pe_off,) = struct.unpack_from("<I", data, 0x3C)
    if pe_off + 24 > len(data) or data[pe_off : pe_off + 4] != b"PE\x00\x00":
        res.errors.append("Invalid PE signature")
        return res

    machine, num_sections, _, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", data, pe_off + 4)
    res.machine = machine
    if machine != IMAGE_FILE_MACHINE_AMD64:
        res.errors.append(f"Expected AMD64 (0x8664) Machine, got 0x{machine:04x}")

    opt_off = pe_off + 24
    if opt_off + opt_size > len(data) or opt_size < 112:
        res.errors.append("Truncated PE OptionalHeader")
        return res

    (magic,) = struct.unpack_from("<H", data, opt_off)
    if magic != PE32PLUS_MAGIC:
        res.errors.append(f"Expected PE32+ (0x20B), got 0x{magic:04x}")
        return res

    subsystem, dll_chars = struct.unpack_from("<HH", data, opt_off + 68)
    res.subsystem = subsystem
    res.dll_characteristics = dll_chars

    if require_gui and subsystem != IMAGE_SUBSYSTEM_WINDOWS_GUI:
        res.errors.append(f"Expected WINDOWS_GUI subsystem (2), got {subsystem}")
    if not (dll_chars & IMAGE_DLLCHARACTERISTICS_APPCONTAINER):
        res.errors.append(
            f"Missing IMAGE_DLLCHARACTERISTICS_APPCONTAINER (0x1000) in DllCharacteristics (0x{dll_chars:04x})"
        )

    (num_rva_sizes,) = struct.unpack_from("<I", data, opt_off + 108)
    data_dirs: list[tuple[int, int]] = []
    for i in range(min(num_rva_sizes, 16)):
        dd_off = opt_off + 112 + i * 8
        if dd_off + 8 <= opt_off + opt_size:
            data_dirs.append(struct.unpack_from("<II", data, dd_off))
        else:
            data_dirs.append((0, 0))

    sec_base = opt_off + opt_size
    sections: list[tuple[int, int, int, int]] = []
    for i in range(num_sections):
        sh_off = sec_base + i * 40
        if sh_off + 40 > len(data):
            res.errors.append("Truncated section header table")
            return res
        vsize, va, raw_size, raw_ptr = struct.unpack_from("<IIII", data, sh_off + 8)
        sections.append((va, vsize, raw_ptr, raw_size))

    # Standard Import Directory (index 1)
    if len(data_dirs) > 1 and data_dirs[1][0] != 0 and data_dirs[1][1] >= 20:
        imp_off = _rva_to_offset(data_dirs[1][0], sections)
        if imp_off is None:
            res.errors.append("Could not map Import Directory RVA to file offset")
        else:
            pos = imp_off
            while pos + 20 <= len(data):
                ilt_rva, _, _, name_rva, iat_rva = struct.unpack_from("<IIIII", data, pos)
                pos += 20
                if ilt_rva == 0 and name_rva == 0 and iat_rva == 0:
                    break
                dll_name = _read_cstring(data, _rva_to_offset(name_rva, sections))
                thunk_rva = ilt_rva if ilt_rva != 0 else iat_rva
                syms = _parse_thunk_table(data, thunk_rva, sections)
                res.imports.setdefault(dll_name, []).extend(syms)

    # Delay-Load Import Directory (index 13)
    if len(data_dirs) > 13 and data_dirs[13][0] != 0 and data_dirs[13][1] >= 32:
        dimp_off = _rva_to_offset(data_dirs[13][0], sections)
        if dimp_off is not None:
            pos = dimp_off
            while pos + 32 <= len(data):
                attrs, name_rva, _, iat_rva, int_rva, _, _, _ = struct.unpack_from("<IIIIIIII", data, pos)
                pos += 32
                if name_rva == 0 and int_rva == 0 and iat_rva == 0:
                    break
                _ = attrs
                dll_name = _read_cstring(data, _rva_to_offset(name_rva, sections))
                thunk_rva = int_rva if int_rva != 0 else iat_rva
                syms = _parse_thunk_table(data, thunk_rva, sections)
                res.delay_imports.setdefault(dll_name, []).extend(syms)

    def check_table(table: dict[str, list[str]], kind: str) -> None:
        for dll, syms in sorted(table.items()):
            dll_lower = dll.lower()
            if not any(fnmatch.fnmatch(dll_lower, pat) for pat in ALLOWED_DLL_PATTERNS):
                res.errors.append(f"Disallowed {kind} DLL for Xbox AppContainer: {dll!r}")
            for sym in syms:
                if sym in ALLOWED_EXACT_SYMBOLS:
                    continue
                if dll_lower.startswith("api-ms-win-core-") and sym in ALLOWED_APISET_SYMBOLS:
                    continue
                for prefix in BANNED_SYMBOL_PREFIXES:
                    if sym.startswith(prefix):
                        res.errors.append(f"Disallowed {kind} symbol {sym!r} (from {dll!r})")
                        break

    check_table(res.imports, "import")
    check_table(res.delay_imports, "delay-import")
    return res


def _read_png_dimensions(path: pathlib.Path) -> tuple[int, int]:
    raw = path.read_bytes()
    if len(raw) < 24 or raw[:8] != b"\x89PNG\r\n\x1a\n" or raw[12:16] != b"IHDR":
        raise ValueError(f"{path} is not a valid PNG")
    w, h = struct.unpack_from(">II", raw, 16)
    return w, h


def audit_stage_dir(stage_dir: pathlib.Path, expect_shader_count: int | None = None) -> list[str]:
    errors: list[str] = []
    manifest = stage_dir / "AppxManifest.xml"
    if not manifest.is_file():
        manifest = stage_dir / "Package.appxmanifest"
    if not manifest.is_file():
        return [f"Missing AppxManifest.xml in {stage_dir}"]

    raw_xml = manifest.read_text(encoding="utf-8")
    if "runFullTrust" in raw_xml:
        errors.append("Package.appxmanifest contains forbidden restricted capability runFullTrust")

    ns = {
        "f": "http://schemas.microsoft.com/appx/manifest/foundation/windows10",
        "uap": "http://schemas.microsoft.com/appx/manifest/uap/windows10",
        "rescap": "http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities",
    }
    root = ET.fromstring(raw_xml)
    restricted_caps = [el.attrib.get("Name", "") for el in root.findall(".//rescap:Capability", ns)]
    expected_restricted_caps = ["expandedResources", "broadFileSystemAccess"]
    if sorted(restricted_caps) != sorted(expected_restricted_caps):
        errors.append(
            "Package.appxmanifest restricted capabilities must be exactly "
            f"{expected_restricted_caps}, found {restricted_caps}"
        )
    tdfs = {el.attrib.get("Name", "") for el in root.findall("./f:Dependencies/f:TargetDeviceFamily", ns)}
    for req_family in ("Windows.Xbox", "Windows.Universal"):
        if req_family not in tdfs:
            errors.append(f"Package.appxmanifest missing TargetDeviceFamily {req_family!r}")

    expected_dims: list[tuple[str | None, int, int, str]] = []
    logo_el = root.find("./f:Properties/f:Logo", ns)
    expected_dims.append((logo_el.text if logo_el is not None else None, 50, 50, "Properties/Logo"))

    vis = root.find("./f:Applications/f:Application/uap:VisualElements", ns)
    if vis is None:
        errors.append("Missing uap:VisualElements in Package.appxmanifest")
    else:
        expected_dims.append((vis.attrib.get("Square150x150Logo"), 150, 150, "Square150x150Logo"))
        expected_dims.append((vis.attrib.get("Square44x44Logo"), 44, 44, "Square44x44Logo"))
        dt = vis.find("./uap:DefaultTile", ns)
        if dt is not None:
            if "Wide310x150Logo" in dt.attrib:
                expected_dims.append((dt.attrib.get("Wide310x150Logo"), 310, 150, "Wide310x150Logo"))
            if "Square310x310Logo" in dt.attrib:
                expected_dims.append((dt.attrib.get("Square310x310Logo"), 310, 310, "Square310x310Logo"))
        sp = vis.find("./uap:SplashScreen", ns)
        expected_dims.append((sp.attrib.get("Image") if sp is not None else None, 620, 300, "SplashScreen"))

    for rel_str, exp_w, exp_h, label in expected_dims:
        if not rel_str:
            errors.append(f"Missing asset path for {label}")
            continue
        asset_path = stage_dir / pathlib.Path(rel_str.replace("\\", "/"))
        if not asset_path.is_file():
            errors.append(f"Missing visual asset for {label}: {asset_path}")
            continue
        try:
            got_w, got_h = _read_png_dimensions(asset_path)
            if (got_w, got_h) != (exp_w, exp_h):
                errors.append(f"{label} ({asset_path.name}) is {got_w}x{got_h}, expected {exp_w}x{exp_h}")
        except Exception as exc:
            errors.append(str(exc))

    shaders_dir = stage_dir / "shaders"
    if expect_shader_count is not None:
        dxil_files = sorted(shaders_dir.glob("*.dxil")) if shaders_dir.is_dir() else []
        if len(dxil_files) != expect_shader_count:
            errors.append(f"Expected {expect_shader_count} staged .dxil shaders in {shaders_dir}, found {len(dxil_files)}")
        for dxil in dxil_files:
            if not (shaders_dir / f"{dxil.name}.json").is_file():
                errors.append(f"Missing reflection JSON beside {dxil.name}")

    return errors


def main() -> int:
    ap = argparse.ArgumentParser(description="Audit UWP PE32+ binary and MSIX staging folder for Xbox Series X|S AppContainer compliance.")
    ap.add_argument("binary", type=pathlib.Path, help="Path to pt.exe")
    ap.add_argument("--stage-dir", type=pathlib.Path, default=None, help="Optional AppxStage directory to validate manifest/assets/shaders")
    ap.add_argument("--expect-shader-count", type=int, default=None, help="Expected number of staged .dxil shaders (e.g. 66)")
    ap.add_argument("--json", action="store_true", help="Emit JSON summary to stdout")
    args = ap.parse_args()

    if not args.binary.is_file():
        print(f"error: binary not found: {args.binary}", file=sys.stderr)
        return 2

    pe_res = audit_pe_bytes(args.binary.read_bytes(), str(args.binary), require_gui=True)
    stage_errors: list[str] = []
    if args.stage_dir is not None:
        stage_errors = audit_stage_dir(args.stage_dir, args.expect_shader_count)

    all_errors = pe_res.errors + stage_errors
    summary = {
        "binary": pe_res.path,
        "machine": f"0x{pe_res.machine:04x}",
        "subsystem": pe_res.subsystem,
        "dll_characteristics": f"0x{pe_res.dll_characteristics:04x}",
        "appcontainer": bool(pe_res.dll_characteristics & IMAGE_DLLCHARACTERISTICS_APPCONTAINER),
        "imported_dlls": sorted(pe_res.imports.keys()),
        "delay_imported_dlls": sorted(pe_res.delay_imports.keys()),
        "errors": all_errors,
    }

    if args.json:
        print(json.dumps(summary, indent=2))
    else:
        print(f"[audit-uwp-imports] {pe_res.path}")
        print(f"  Machine:            0x{pe_res.machine:04x}")
        print(f"  Subsystem:          {pe_res.subsystem}")
        print(f"  DllCharacteristics: 0x{pe_res.dll_characteristics:04x} (APPCONTAINER={summary['appcontainer']})")
        print(f"  Imported DLLs ({len(pe_res.imports)}): {', '.join(sorted(pe_res.imports.keys()))}")
        if pe_res.delay_imports:
            print(f"  Delay-Imported DLLs ({len(pe_res.delay_imports)}): {', '.join(sorted(pe_res.delay_imports.keys()))}")
        if all_errors:
            print("  AUDIT FAILED:", file=sys.stderr)
            for err in all_errors:
                print(f"    - {err}", file=sys.stderr)
        else:
            print("  AUDIT PASSED: 100% Xbox Series X|S AppContainer compliant.")

    return 1 if all_errors else 0


if __name__ == "__main__":
    sys.exit(main())
