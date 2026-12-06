#!/usr/bin/env python3
"""Host unit tests for scripts/audit-uwp-imports.py."""

from __future__ import annotations

import importlib.util
import pathlib
import struct
import sys
import tempfile
import unittest

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
SPEC = importlib.util.spec_from_file_location("audit_uwp_imports", REPO_ROOT / "scripts" / "audit-uwp-imports.py")
assert SPEC and SPEC.loader
audit_mod = importlib.util.module_from_spec(SPEC)
sys.modules["audit_uwp_imports"] = audit_mod
SPEC.loader.exec_module(audit_mod)


def build_synthetic_pe32plus(
    imports: list[tuple[str, list[str]]],
    *,
    subsystem: int = 2,
    dll_chars: int = 0x1160,
) -> bytes:
    """Synthesize a minimal valid x64 PE32+ binary with a populated .idata section."""
    pe_off = 0x80
    opt_size = 240
    sec_off = pe_off + 24 + opt_size
    rdata_va = 0x1000
    rdata_raw = 0x200

    idata = bytearray()
    num_dlls = len(imports)
    desc_table_size = (num_dlls + 1) * 20
    idata.extend(b"\x00" * desc_table_size)

    for idx, (dll_name, syms) in enumerate(imports):
        dll_name_rva = rdata_va + len(idata)
        idata.extend(dll_name.encode("ascii") + b"\x00")
        if len(idata) % 2:
            idata.append(0)

        hint_rvas: list[int] = []
        for sym in syms:
            hint_rvas.append(rdata_va + len(idata))
            idata.extend(struct.pack("<H", 0) + sym.encode("ascii") + b"\x00")
            if len(idata) % 2:
                idata.append(0)

        while len(idata) % 8:
            idata.append(0)
        ilt_rva = rdata_va + len(idata)
        for hrva in hint_rvas:
            idata.extend(struct.pack("<Q", hrva))
        idata.extend(struct.pack("<Q", 0))

        struct.pack_into("<IIIII", idata, idx * 20, ilt_rva, 0, 0, dll_name_rva, ilt_rva)

    raw_size = max(0x200, (len(idata) + 0x1FF) & ~0x1FF)
    idata_padded = bytes(idata) + b"\x00" * (raw_size - len(idata))

    buf = bytearray(rdata_raw + raw_size)
    buf[0:2] = b"MZ"
    struct.pack_into("<I", buf, 0x3C, pe_off)
    buf[pe_off : pe_off + 4] = b"PE\x00\x00"
    struct.pack_into("<HHIIIHH", buf, pe_off + 4, 0x8664, 1, 0, 0, 0, opt_size, 0x0022)

    opt_off = pe_off + 24
    struct.pack_into("<H", buf, opt_off + 0, 0x20B)  # PE32+
    struct.pack_into("<HH", buf, opt_off + 68, subsystem, dll_chars)
    struct.pack_into("<I", buf, opt_off + 108, 16)  # NumberOfRvaAndSizes
    struct.pack_into("<II", buf, opt_off + 112 + 1 * 8, rdata_va, len(idata))  # Import Directory

    buf[sec_off : sec_off + 6] = b".idata"
    struct.pack_into("<IIII", buf, sec_off + 8, len(idata), rdata_va, raw_size, rdata_raw)
    buf[rdata_raw : rdata_raw + raw_size] = idata_padded
    return bytes(buf)


class AuditUwpImportsTest(unittest.TestCase):
    def test_clean_uwp_binary_passes(self) -> None:
        pe = build_synthetic_pe32plus(
            [
                ("d3d12.dll", ["D3D12CreateDevice", "D3D12SerializeRootSignature"]),
                ("dxgi.dll", ["CreateDXGIFactory2"]),
                ("WS2_32.dll", ["WSAStartup", "socket", "bind"]),
                ("api-ms-win-core-file-fromapp-l1-1-0.dll", ["CreateFile2FromAppW"]),
                ("api-ms-win-gaming-deviceinformation-l1-1-0.dll", ["GetGamingDeviceModelInformation"]),
                ("vccorlib140_app.dll", ["?InitializeData@Details@Platform@@YAJXZ"]),
                ("VCRUNTIME140_APP.dll", ["memcpy"]),
                ("MSVCP140_APP.dll", ["?_Xlength_error@std@@YAXPEBD@Z"]),
            ]
        )
        res = audit_mod.audit_pe_bytes(pe, "clean_pt.exe")
        self.assertTrue(res.ok, msg=f"Unexpected errors: {res.errors}")

    def test_missing_appcontainer_flag_fails(self) -> None:
        pe = build_synthetic_pe32plus([("d3d12.dll", ["D3D12CreateDevice"])], dll_chars=0x0160)
        res = audit_mod.audit_pe_bytes(pe, "no_appcontainer.exe")
        self.assertFalse(res.ok)
        self.assertTrue(any("APPCONTAINER" in e for e in res.errors))

    def test_banned_dlls_and_desktop_crt_fail(self) -> None:
        for bad_dll, sym in (
            ("KERNEL32.dll", "GetTickCount64"),
            ("USER32.dll", "MessageBoxW"),
            ("vulkan-1.dll", "vkCreateInstance"),
            ("d3dcompiler_47.dll", "D3DCompile"),
            ("D3D12Core.dll", "D3D12GetInterface"),
            ("VCRUNTIME140.dll", "memcpy"),  # non-_app desktop CRT!
        ):
            pe = build_synthetic_pe32plus([(bad_dll, [sym])])
            res = audit_mod.audit_pe_bytes(pe, f"bad_{bad_dll}.exe")
            self.assertFalse(res.ok, msg=f"Expected failure for {bad_dll}")

    def test_banned_symbols_fail_even_in_allowed_dll(self) -> None:
        for bad_sym in ("VirtualAlloc", "OpenExistingHeapFromAddress", "LoadLibraryExW", "LoadLibraryA"):
            pe = build_synthetic_pe32plus([("api-ms-win-core-memory-l1-1-0.dll", [bad_sym])])
            res = audit_mod.audit_pe_bytes(pe, f"bad_{bad_sym}.exe")
            self.assertFalse(res.ok, msg=f"Expected failure for {bad_sym}")
        # CreateFile2 / GetModuleHandleW are permitted ONLY via WindowsApp.lib api-ms-win-core-* API sets, never kernel32.dll:
        ok_pe = build_synthetic_pe32plus([("api-ms-win-core-file-l1-2-0.dll", ["CreateFile2"]), ("ole32.dll", ["CoTaskMemFree"])])
        self.assertTrue(audit_mod.audit_pe_bytes(ok_pe, "apiset_ok.exe").ok)
        bad_pe = build_synthetic_pe32plus([("KERNEL32.dll", ["CreateFileW"])])
        self.assertFalse(audit_mod.audit_pe_bytes(bad_pe, "kernel32_bad.exe").ok)

    def test_repo_manifest_and_assets_validate_cleanly(self) -> None:
        # Verify the committed uwp/ directory's Package.appxmanifest + Assets/ pass exact dimension & capability checks!
        errs = audit_mod.audit_stage_dir(REPO_ROOT / "uwp", expect_shader_count=None)
        self.assertEqual(errs, [], msg=f"uwp/ manifest/assets validation failed: {errs}")

    def test_manifest_rejects_unapproved_restricted_capability(self) -> None:
        import shutil

        with tempfile.TemporaryDirectory() as temp:
            stage = pathlib.Path(temp)
            shutil.copytree(REPO_ROOT / "uwp" / "Assets", stage / "Assets")
            manifest = (REPO_ROOT / "uwp" / "Package.appxmanifest").read_text(encoding="utf-8")
            manifest = manifest.replace(
                '</Capabilities>',
                '    <rescap:Capability Name="runFullTrust" />\n  </Capabilities>',
            )
            (stage / "AppxManifest.xml").write_text(manifest, encoding="utf-8")
            errors = audit_mod.audit_stage_dir(stage)
            self.assertTrue(any("runFullTrust" in error for error in errors), msg=str(errors))


if __name__ == "__main__":
    unittest.main()
