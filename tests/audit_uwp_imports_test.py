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


class PreflightTearingAndAssetGateTest(unittest.TestCase):
    """Regression cover for the two gates added by the VSync / dashboard-asset work.

    Both checks are the kind that pass silently when they are broken, so each one is verified
    against a deliberately bad input as well as against the real tree.
    """

    @classmethod
    def setUpClass(cls) -> None:
        spec = importlib.util.spec_from_file_location(
            "xbox_preflight_audit", REPO_ROOT / "scripts" / "xbox_preflight_audit.py")
        assert spec and spec.loader
        cls.mod = importlib.util.module_from_spec(spec)
        sys.modules["xbox_preflight_audit"] = cls.mod
        spec.loader.exec_module(cls.mod)

    def test_tearing_flags_are_rejected_in_both_spellings(self) -> None:
        mod = self.mod
        for snippet in (
            "auto flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;",
            "Present(0, DXGI_PRESENT_ALLOW_TEARING);",
        ):
            with tempfile.TemporaryDirectory() as temp:
                root = pathlib.Path(temp)
                (root / "tear.cpp").write_text(snippet, encoding="utf-8")
                errors, warnings = mod.audit_sources(root)
                self.assertTrue(
                    any("Rule 5" in e for e in errors),
                    msg=f"{snippet!r} was not rejected: errors={errors}, warnings={warnings}",
                )

    def test_tearing_flag_derived_from_tearing_supported_is_allowed(self) -> None:
        # The desktop presenters all build their flags from Device::TearingSupported(). Flagging
        # that shape would make the gate unusable, and the console safety already lives inside
        # TearingSupported(), which returns false under PT_XBOX_UWP.
        mod = self.mod
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "ok.cpp").write_text(
                "const UINT flags = device_.TearingSupported() ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;\n",
                encoding="utf-8",
            )
            errors, warnings = mod.audit_sources(root)
            self.assertEqual(errors, [])
            self.assertEqual(len(warnings), 1)
            self.assertIn("Landmine #18", warnings[0])

    def test_tearing_supported_is_hard_false_on_uwp(self) -> None:
        # The whole gate rests on this one function: every presenter trusts it.
        header = (REPO_ROOT / "src" / "engine" / "render" / "d3d12" / "present" / "d3d12_device.h").read_text(
            encoding="utf-8")
        # Anchor on the accessor itself: the header has other earlier #ifdef blocks, so splitting
        # on the first one lands on unrelated code.
        idx = header.index("TearingSupported()")
        window = header[max(0, idx - 400) : idx + 400]
        self.assertIn("#ifdef PT_XBOX_UWP", window, msg="TearingSupported is not UWP-gated")
        self.assertIn("bool TearingSupported() const { return false; }", window)

    def test_tearing_pattern_ignores_comments(self) -> None:
        # The rule exists in prose throughout docs and in the audit's own rule text; a comment or
        # a string in a source file must not trip the gate, or the gate becomes unmaintainable.
        mod = self.mod
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            (root / "ok.cpp").write_text(
                "// never use DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING on a CoreWindow\n"
                "/* DXGI_PRESENT_ALLOW_TEARING is desktop-only */\n"
                "int x = 0;\n",
                encoding="utf-8",
            )
            self.assertEqual(mod.audit_sources(root), ([], []))

    def test_repo_splash_background_matches_theme(self) -> None:
        mod = self.mod
        manifest = REPO_ROOT / "uwp" / "Package.appxmanifest"
        self.assertEqual(mod.audit_manifest(manifest), [], msg=str(mod.audit_manifest(manifest)))

    def test_splash_background_mismatch_is_rejected(self) -> None:
        mod = self.mod
        with tempfile.TemporaryDirectory() as temp:
            stage = pathlib.Path(temp)
            manifest_text = (REPO_ROOT / "uwp" / "Package.appxmanifest").read_text(encoding="utf-8")
            bad = manifest_text.replace(mod.THEME_BG_HEX, "#0a0a0c")
            self.assertNotEqual(bad, manifest_text)
            (stage / "Package.appxmanifest").write_text(bad, encoding="utf-8")
            errors = mod.audit_manifest(stage / "Package.appxmanifest")
            self.assertTrue(any("Zero-Flash" in e for e in errors), msg=str(errors))

    def test_missing_scale_200_twin_is_rejected(self) -> None:
        mod = self.mod
        import shutil

        with tempfile.TemporaryDirectory() as temp:
            stage = pathlib.Path(temp)
            shutil.copytree(REPO_ROOT / "uwp" / "Assets", stage / "Assets")
            shutil.copy(REPO_ROOT / "uwp" / "Package.appxmanifest", stage / "Package.appxmanifest")
            (stage / "Assets" / "StoreLogo.scale-200.png").unlink()
            errors = mod.audit_manifest(stage / "Package.appxmanifest")
            self.assertTrue(
                any("StoreLogo.scale-200.png" in e and "Missing" in e for e in errors),
                msg=str(errors),
            )

    def test_committed_tiles_are_the_exact_expected_pixel_sizes(self) -> None:
        mod = self.mod
        assets = REPO_ROOT / "uwp" / "Assets"
        for logical, base_size, scaled_size in mod.REQUIRED_TILE_ASSETS:
            stem = mod.TILE_FILENAME_OVERRIDES.get(logical, logical)
            for suffix, want in (("", base_size), (".scale-200", scaled_size)):
                path = assets / f"{stem}{suffix}.png"
                self.assertTrue(path.exists(), msg=f"missing {path.name}")
                self.assertEqual(mod._png_size(path), want, msg=f"{path.name} has the wrong size")

    def test_gate2_previews_are_present_and_1080p(self) -> None:
        mod = self.mod
        preview_dir = REPO_ROOT / "docs" / "ui-previews"
        self.assertEqual(mod.audit_gate2_previews(preview_dir), [])
        for name in mod.REQUIRED_UI_PREVIEWS:
            self.assertEqual(mod._png_size(preview_dir / name), (1920, 1080), msg=name)

    def test_gate2_preview_gate_rejects_missing_and_wrong_size_images(self) -> None:
        mod = self.mod
        with tempfile.TemporaryDirectory() as temp:
            preview_dir = pathlib.Path(temp)
            errors = mod.audit_gate2_previews(preview_dir)
            self.assertEqual(len(errors), len(mod.REQUIRED_UI_PREVIEWS))
            for name in mod.REQUIRED_UI_PREVIEWS:
                header = bytes.fromhex("89504e470d0a1a0a") + struct.pack(">I4sII", 13, b"IHDR", 1920, 1080)
                (preview_dir / name).write_bytes(header)
            self.assertEqual(mod.audit_gate2_previews(preview_dir), [])
            bad = bytes.fromhex("89504e470d0a1a0a") + struct.pack(">I4sII", 13, b"IHDR", 1280, 720)
            (preview_dir / mod.REQUIRED_UI_PREVIEWS[0]).write_bytes(bad)
            self.assertTrue(any("expected a 1920x1080" in error for error in mod.audit_gate2_previews(preview_dir)))

    def test_packaged_bootstrap_art_is_present_and_well_sized(self) -> None:
        mod = self.mod
        self.assertEqual(mod.audit_bootstrap_assets(REPO_ROOT), [])
        for name in mod.REQUIRED_BOOTSTRAP_PROMPTS:
            self.assertEqual(mod._png_size(REPO_ROOT / "uwp" / "Assets" / "icons" / name), (128, 128), msg=name)
        self.assertEqual(mod._png_size(REPO_ROOT / "uwp" / "Assets" / "SetupBackground.png"), (960, 540))
        for name in mod.REQUIRED_BOOTSTRAP_FONTS:
            self.assertGreater((REPO_ROOT / "assets" / "fonts" / name).stat().st_size, 0, msg=name)

    def test_bootstrap_art_gate_rejects_missing_and_wrong_sized_assets(self) -> None:
        mod = self.mod
        with tempfile.TemporaryDirectory() as temp:
            root = pathlib.Path(temp)
            icon_dir = root / "uwp" / "Assets" / "icons"
            icon_dir.mkdir(parents=True)
            font_dir = root / "assets" / "fonts"
            font_dir.mkdir(parents=True)
            for name in mod.REQUIRED_BOOTSTRAP_PROMPTS:
                header = bytes.fromhex("89504e470d0a1a0a") + struct.pack(">I4sII", 13, b"IHDR", 128, 128)
                (icon_dir / name).write_bytes(header)
            for name in mod.REQUIRED_BOOTSTRAP_FONTS:
                (font_dir / name).write_bytes(b"font")
            bg = root / "uwp" / "Assets" / "SetupBackground.png"
            bg.write_bytes(bytes.fromhex("89504e470d0a1a0a") + struct.pack(">I4sII", 13, b"IHDR", 960, 540))
            self.assertEqual(mod.audit_bootstrap_assets(root), [])
            (icon_dir / mod.REQUIRED_BOOTSTRAP_PROMPTS[0]).unlink()
            (font_dir / mod.REQUIRED_BOOTSTRAP_FONTS[0]).write_bytes(b"")
            bg.write_bytes(bytes.fromhex("89504e470d0a1a0a") + struct.pack(">I4sII", 13, b"IHDR", 800, 450))
            errors = mod.audit_bootstrap_assets(root)
            self.assertTrue(any("Xbox controller prompt asset is missing" in error for error in errors), msg=str(errors))
            self.assertTrue(any("font is missing or empty" in error for error in errors), msg=str(errors))
            self.assertTrue(any("expected a 960x540" in error for error in errors), msg=str(errors))


if __name__ == "__main__":
    unittest.main()
